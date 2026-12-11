#!/usr/bin/env python3
"""Drives the Azahar window under Xvfb from a steps file. Run by run.sh; not meant to be started by hand.

usage: drive.py OUTDIR STEPS_FILE        (env FS_SD_LOG = the emulated SD's log.txt, for `until`)

steps (one per line, '#' starts a comment):
  key NAME [HOLD_S]          press and release a key (X keysym name: a, b, x, Return, Up ...)
  click X Y                  click at screen coordinates
  shot NAME                  screenshot of the whole screen to OUTDIR/NAME.png
  until TEXT [TIMEOUT_S]     wait until log.txt has a line containing TEXT (default timeout 300); fails the run when it
                             never shows up. Polling, never a fixed sleep.
  clickuntil X Y TEXT [@S]   click, then wait for the log line; a click the emulator dropped (it does, under load) is
                             repeated every 12 s until the line shows or the timeout (default 120) ends. Only for
                             steps that are safe to repeat (never a confirmation's Yes).
  untilframe [TIMEOUT_S]     wait until the emulator window shows something other than black, then 3 s more (input before that is lost)
  untilfile PATH [TIMEOUT_S] the same for a file that must exist
  dismiss                   click OK on Azahar's crash dialog (also done before every shot)
  pause SECONDS              a short fixed pause (a key repeat, an animation); not for waiting on the program
  sh COMMAND                 a shell command (FS_SD = the emulated SD root)
  record NAME SECONDS        start recording the two emulated screens (x11grab of the display, cropped to 400x480 at 440,245,
                             30 fps) and go on with the next step; NAME.mp4 and NAME.gif (palette-based, 30 fps) are written to
                             OUTDIR when the steps end, which waits for the recording (SECONDS after its start at most).
                             Evidence only: never commit a video or a GIF.
"""
import atexit, os, subprocess, sys, time
from Xlib import X, display, XK
from Xlib.ext import xtest

d = display.Display()
OUT, STEPS = sys.argv[1], sys.argv[2]
LOG = os.environ.get("FS_SD_LOG", "")


RECORDINGS = []  # (name, Popen of the ffmpeg grabbing the mp4)


def record_start(name, seconds):
    """ffmpeg grabs the emulated screens (400x480 at 440,245 of the virtual display; the layout of run.sh) into OUTDIR/NAME.mp4."""
    mp4 = os.path.join(OUT, name + ".mp4")
    cmd = ["ffmpeg", "-y", "-loglevel", "error", "-f", "x11grab", "-framerate", "30", "-video_size", "400x480",
           "-i", os.environ["DISPLAY"] + ".0+440,245", "-t", str(seconds), "-c:v", "libx264", "-preset", "ultrafast",
           "-pix_fmt", "yuv420p", mp4]
    RECORDINGS.append((name, subprocess.Popen(cmd, stdin=subprocess.DEVNULL)))


def record_finish():
    """Waits for each recording (it stops by itself after its -t), then makes the GIF. A failure never leaves ffmpeg running."""
    while RECORDINGS:
        name, proc = RECORDINGS.pop(0)
        try:
            proc.wait(timeout=600)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        if proc.returncode not in (0, 255):
            print(f"record {name}: ffmpeg failed ({proc.returncode})", file=sys.stderr)
            continue
        mp4, gif = os.path.join(OUT, name + ".mp4"), os.path.join(OUT, name + ".gif")
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", mp4, "-vf",
                        "fps=30,scale=400:-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse", gif], check=False)


def record_abort():
    for _, proc in RECORDINGS:
        if proc.poll() is None:
            proc.terminate()
    for _, proc in RECORDINGS:
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
    RECORDINGS.clear()


atexit.register(record_abort)  # a failed step (sys.exit) or a signal-free crash: no ffmpeg is left behind


def key(k, hold=0.25):
    kc = d.keysym_to_keycode(XK.string_to_keysym(k))
    xtest.fake_input(d, X.KeyPress, kc); d.sync(); time.sleep(hold)
    xtest.fake_input(d, X.KeyRelease, kc); d.sync(); time.sleep(0.5)


def click(x, y, hold=0.4):
    xtest.fake_input(d, X.MotionNotify, x=x, y=y); d.sync(); time.sleep(0.2)
    xtest.fake_input(d, X.ButtonPress, 1); d.sync(); time.sleep(hold)
    xtest.fake_input(d, X.ButtonRelease, 1); d.sync(); time.sleep(0.5)


def poll(cond, timeout, what):
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            return
        time.sleep(0.5)
    print(f"TIMEOUT waiting for {what}", file=sys.stderr)
    open(os.path.join(OUT, "FAILED"), "w").write(f"timeout: {what}\n")
    sys.exit(2)


def frame_drawn():
    root = d.screen().root
    img = root.get_image(300, 260, 640, 400, X.ZPixmap, 0xFFFFFFFF)
    return any(b > 40 for b in img.data[::997])


def log_has(text):
    try:
        return text in open(LOG, errors="replace").read()
    except OSError:
        return False


def dismiss_crash_dialog():
    """Azahar's "Unfortunately, Azahar seems to have crashed" box (its crash handler, seen in most runs although the emulated
    app keeps running) covers the screens. Its OK button is at 1069 577 on the 1280x960 display, outside both emulated screens,
    so the click is harmless when the box is absent."""
    click(1069, 577)


for ln in open(STEPS).read().splitlines():
    line = ln.split("#")[0].strip()
    if not line:
        continue
    p = line.split()
    if p[0] == "key":
        key(p[1], float(p[2]) if len(p) > 2 else 0.25)
    elif p[0] == "click":
        click(int(p[1]), int(p[2]))
    elif p[0] == "dismiss":
        dismiss_crash_dialog()
    elif p[0] == "shot":
        dismiss_crash_dialog()  # a capture is never covered by Azahar's crash dialog
        subprocess.run(["import", "-window", "root", os.path.join(OUT, p[1] + ".png")], check=False)
    elif p[0] == "until":
        rest = line.split(None, 1)[1]
        text, timeout = rest, 300.0
        if " @" in rest:  # "until some text @120"
            text, t = rest.rsplit(" @", 1)
            timeout = float(t)
        poll(lambda: log_has(text), timeout, f"log line '{text}'")
    elif p[0] == "clickuntil":
        x, y = int(p[1]), int(p[2])
        text, timeout = line.split(None, 3)[3], 120.0
        if " @" in text:
            text, t = text.rsplit(" @", 1)
            timeout = float(t)
        end = time.time() + timeout
        while True:
            click(x, y)
            if any(log_has(text) or time.sleep(0.5) for _ in range(24)):
                break
            if time.time() > end:
                poll(lambda: False, 0, f"log line '{text}' after clicking")
    elif p[0] == "untilframe":
        poll(frame_drawn, float(p[1]) if len(p) > 1 else 300, "the first frame")
        time.sleep(3)  # the emulator drops input for a moment after the first frame (measured: a click at once is lost)
    elif p[0] == "untilfile":
        poll(lambda: os.path.exists(p[1]), float(p[2]) if len(p) > 2 else 300, f"file {p[1]}")
    elif p[0] == "pause":
        time.sleep(float(p[1]))
    elif p[0] == "record":
        record_start(p[1], float(p[2]))
    elif p[0] == "sh":
        subprocess.run(line.split(None, 1)[1], shell=True, check=False)
    else:
        print("unknown step:", line, file=sys.stderr)
        sys.exit(3)

record_finish()
