#!/usr/bin/env python3
"""Generate the placeholder icon, banner and banner sound in resources/.

The outputs are committed; re-run only to change them:  python3 -I tools/gen-resources.py
Needs Pillow. Everything is drawn here, so there is no third-party art to license.
"""
import math
import struct
import sys
import wave
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parent.parent / "resources"
BG = (24, 32, 56)
FG = (236, 240, 248)
ACCENT = (98, 196, 160)


def font(size):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:  # Pillow < 10.1
        return ImageFont.load_default()


def sync_arrows(draw, cx, cy, r, width):
    """Two half-circle arrows chasing each other: the 'sync' mark."""
    box = (cx - r, cy - r, cx + r, cy + r)
    draw.arc(box, 200, 340, fill=ACCENT, width=width)
    draw.arc(box, 20, 160, fill=ACCENT, width=width)
    for angle, direction in ((340, 1), (160, 1)):
        a = math.radians(angle)
        tip = (cx + r * math.cos(a), cy + r * math.sin(a))
        t = math.radians(angle + 90 * direction)
        n = math.radians(angle)
        s = width * 1.6
        p1 = (tip[0] + s * math.cos(n), tip[1] + s * math.sin(n))
        p2 = (tip[0] - s * math.cos(n), tip[1] - s * math.sin(n))
        p3 = (tip[0] + 1.8 * s * math.cos(t), tip[1] + 1.8 * s * math.sin(t))
        draw.polygon([p1, p2, p3], fill=ACCENT)


def icon():
    img = Image.new("RGBA", (48, 48), BG + (255,))
    d = ImageDraw.Draw(img)
    sync_arrows(d, 24, 24, 18, 3)
    d.text((24, 24), "FS", font=font(16), fill=FG, anchor="mm")
    img.save(OUT / "icon.png")


def banner():
    img = Image.new("RGBA", (256, 128), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((16, 24, 240, 104), radius=14, fill=BG + (255,))
    sync_arrows(d, 58, 64, 26, 4)
    d.text((58, 64), "FS", font=font(20), fill=FG, anchor="mm")
    d.text((100, 52), "FirmSync", font=font(26), fill=FG, anchor="lm")
    d.text((101, 80), "Luma3DS + GodMode9", font=font(12), fill=ACCENT, anchor="lm")
    img.save(OUT / "banner.png")


def audio():
    rate, seconds = 22050, 1.2
    notes = ((0.0, 659.25), (0.18, 987.77))  # E5 then B5
    frames = bytearray()
    for i in range(int(rate * seconds)):
        t = i / rate
        v = 0.0
        for start, freq in notes:
            if t >= start:
                v += math.sin(2 * math.pi * freq * (t - start)) * math.exp(-4.0 * (t - start))
        frames += struct.pack("<h", int(max(-1.0, min(1.0, 0.25 * v)) * 32767))
    with wave.open(str(OUT / "audio.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes(frames))


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    icon()
    banner()
    audio()
    print(f"wrote icon.png, banner.png, audio.wav to {OUT}", file=sys.stderr)
