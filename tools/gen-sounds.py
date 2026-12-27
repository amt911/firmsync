#!/usr/bin/env python3
"""Makes the menu sounds of src/sound.c from plain sine waves: 16-bit signed little-endian mono PCM at 22050 Hz.

  tools/gen-sounds.py             writes data/cue_*.pcm
  tools/gen-sounds.py --check     the committed files are exactly what this script makes (exit 1 if not)
  tools/gen-sounds.py --selftest  length, peak, silent ends and fades of every cue
  tools/gen-sounds.py --wav DIR   .wav previews for a PC

Stdlib only, deterministic. No recorded or third-party sound is used.
"""
import array
import math
import pathlib
import sys
import wave

ROOT = pathlib.Path(__file__).resolve().parent.parent
RATE = 22050
MAX_PEAK = 0.35
FADE_MS = 2
# cue: (length in ms, [(start ms, length ms, Hz, peak 0..1, decay per second)])
CUES = {
    "move": (25, [(0, 25, 1180.0, 0.14, 90.0)]),
    "accept": (90, [(0, 45, 784.0, 0.22, 18.0), (40, 50, 1174.7, 0.22, 22.0)]),
    "back": (90, [(0, 45, 784.0, 0.20, 18.0), (40, 50, 523.3, 0.22, 22.0)]),
    "error": (180, [(0, 80, 196.0, 0.32, 10.0), (100, 80, 196.0, 0.32, 10.0)]),
}


def samples_of(ms):
    return RATE * ms // 1000


def render(name):
    total_ms, notes = CUES[name]
    n = samples_of(total_ms)
    mix = [0.0] * n
    for start, length, hz, peak, decay in notes:
        first, count = samples_of(start), samples_of(length)
        fade = samples_of(FADE_MS)
        for i in range(count):
            if first + i >= n:
                break
            t = i / RATE
            edge = min(1.0, i / fade, (count - 1 - i) / fade)
            tone = 0.85 * math.sin(2 * math.pi * hz * t) + 0.15 * math.sin(4 * math.pi * hz * t)
            mix[first + i] += peak * edge * math.exp(-decay * t) * tone
    return [round(v * 32767) for v in mix]


def pcm(name):
    a = array.array("h", render(name))
    if sys.byteorder == "big":
        a.byteswap()
    return a.tobytes()


def path(name):
    return ROOT / "data" / ("cue_%s.pcm" % name)


def faults(name, s):
    """What is wrong with the samples `s` of a cue."""
    bad = []
    if len(s) != samples_of(CUES[name][0]):
        bad.append("%d samples, expected %d" % (len(s), samples_of(CUES[name][0])))
    if max(map(abs, s)) > MAX_PEAK * 32767:
        bad.append("too loud: peak %d" % max(map(abs, s)))
    if max(map(abs, s)) < 0.05 * 32767:
        bad.append("almost silent")
    if s[0] != 0 or s[-1] != 0:
        bad.append("does not start and end at 0 (a click)")
    return bad


def selftest():
    bad = ["%s: %s" % (n, f) for n in CUES for f in faults(n, render(n))]
    good = render("move")
    for what, s in (("short", good[:-1]), ("loud", [0] + [20000] * (len(good) - 2) + [0]), ("silent", [0] * len(good)),
                    ("click", [9000] + good[1:])):  # each fault is seen once
        if not faults("move", s):
            bad.append("the %s sample was accepted" % what)
    for m in bad:
        print("selftest: " + m, file=sys.stderr)
    if not bad:
        print("gen-sounds selftest: OK")
    return 1 if bad else 0


def main(argv):
    if argv == ["--selftest"]:
        return selftest()
    if argv == ["--check"]:
        for n in CUES:
            if not path(n).is_file() or path(n).read_bytes() != pcm(n):
                print("gen-sounds --check: %s differs (run tools/gen-sounds.py)" % path(n).relative_to(ROOT), file=sys.stderr)
                return 1
        print("gen-sounds --check: OK")
        return 0
    if len(argv) == 2 and argv[0] == "--wav":
        out = pathlib.Path(argv[1])
        out.mkdir(parents=True, exist_ok=True)
        for n in CUES:
            with wave.open(str(out / (n + ".wav")), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(RATE)
                w.writeframes(pcm(n))
        return 0
    if argv:
        print(__doc__, file=sys.stderr)
        return 2
    for n in CUES:
        path(n).parent.mkdir(exist_ok=True)
        path(n).write_bytes(pcm(n))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
