#!/usr/bin/env python3
"""Generates the UI sprites of src/ui.c: white anti-aliased shapes (tinted at draw time) and the header logo.

  tools/gen-ui-sprites.py            writes gfx/ui/*.png, gfx/ui.t3s and src/ui_sprites.inc
  tools/gen-ui-sprites.py --check    regenerates in memory and compares with the committed files (exit 1 on the first difference)
  tools/gen-ui-sprites.py --selftest checks the rasteriser and the PNG encoder/decoder

Stdlib only, deterministic. A pixel's alpha is the fraction of an 8x8 grid of sample points inside the shape; the RGB
is white (the logo: its own colours). The radii are the table of include/core/shape.h (half pixels); tests/test_shape.c
fails when that table and gfx/ui.t3s differ. The logo has no letters: "FS" is drawn at run time with the UI font.
"""
import math
import pathlib
import struct
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
RADII2 = (3, 6, 8, 12, 14, 16, 18, 20, 24, 26)  # half pixels: keep equal to fs_shape_radii2
SS = 8  # samples per pixel side
WHITE = (255, 255, 255)
BG = (24, 32, 56)  # tools/gen-resources.py icon()
ACCENT = (98, 196, 160)
T3S_HEAD = "--atlas -f rgba8888 -z auto\n"


def rname(r2):
    return "%d_5" % (r2 // 2) if r2 % 2 else "%d" % (r2 // 2)


def raster(w, h, layers):
    """RGBA rows of w x h. layers: [(inside(x, y) -> bool, (r, g, b)), ...], later ones paint over earlier ones."""
    rows = []
    for py in range(h):
        row = bytearray()
        for px in range(w):
            # coverage, and the summed colour of the topmost layer hit at each sample
            acc = [0, 0, 0]
            cov = 0
            for sy in range(SS):
                for sx in range(SS):
                    x = px + (sx + 0.5) / SS
                    y = py + (sy + 0.5) / SS
                    top = None
                    for inside, rgb in layers:
                        if inside(x, y):
                            top = rgb
                    if top is not None:
                        cov += 1
                        for k in range(3):
                            acc[k] += top[k]
            if cov == 0:
                row += bytes((0, 0, 0, 0))
            else:
                row += bytes([round(acc[k] / cov) for k in range(3)])
                row.append(round(255 * cov / (SS * SS)))
        rows.append(bytes(row))
    return rows


def disc(cx, cy, r):
    return lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def annulus(cx, cy, ro, ri):
    return lambda x, y: ri * ri < (x - cx) ** 2 + (y - cy) ** 2 <= ro * ro


def segment(ax, ay, bx, by, width):
    """Capsule: points within width / 2 of the segment a-b."""
    dx, dy = bx - ax, by - ay
    ll = dx * dx + dy * dy
    half = width / 2

    def inside(x, y):
        t = 0.0 if ll == 0 else max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / ll))
        return (x - ax - t * dx) ** 2 + (y - ay - t * dy) ** 2 <= half * half
    return inside


def rect(x0, y0, x1, y1):
    return lambda x, y: x0 <= x < x1 and y0 <= y < y1


def triangle(p1, p2, p3):
    def side(a, b, x, y):
        return (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])

    def inside(x, y):
        d = (side(p1, p2, x, y), side(p2, p3, x, y), side(p3, p1, x, y))
        return all(v >= 0 for v in d) or all(v <= 0 for v in d)
    return inside


def arc(cx, cy, r, width, a0, a1):
    """Ring segment between angles a0..a1 (degrees, clockwise from 3 o'clock, y down), width inward from r (Pillow's arc)."""
    def inside(x, y):
        d2 = (x - cx) ** 2 + (y - cy) ** 2
        if not (r - width) ** 2 <= d2 <= r * r:
            return False
        a = math.degrees(math.atan2(y - cy, x - cx)) % 360
        return a0 <= a <= a1
    return inside


def union(*fs):
    return lambda x, y: any(f(x, y) for f in fs)


def sprites():
    """{file stem: (w, h, rows)} of every sprite."""
    out = {}
    for r2 in RADII2:
        r = r2 / 2
        n = math.ceil(2 * r)
        out["disc_r" + rname(r2)] = (n, n, raster(n, n, [(disc(n / 2, n / 2, r), WHITE)]))
    out["ring_r8_w2"] = (16, 16, raster(16, 16, [(annulus(8, 8, 8, 6), WHITE)]))
    out["dot"] = (4, 4, raster(4, 4, [(disc(2, 2, 1.8), WHITE)]))
    # mark(): the check and the "!" of src/ui.c, centred in 12x12 over a disc of r 6
    c = 6
    out["mark_ok"] = (12, 12, raster(12, 12, [(union(segment(c - 3, c, c - 1, c + 3, 1.8),
                                                      segment(c - 1, c + 3, c + 4, c - 3, 1.8)), WHITE)]))
    out["mark_warn"] = (12, 12, raster(12, 12, [(union(rect(c - 0.8, c - 3.5, c + 0.8, c + 1.0),
                                                        rect(c - 0.8, c + 2.0, c + 0.8, c + 3.6)), WHITE)]))
    # the sound chip: an eighth note
    out["note"] = (12, 12, raster(12, 12, [(union(disc(4.2, 9.0, 2.3), segment(5.8, 9.0, 5.8, 1.8, 1.4),
                                                   segment(5.8, 1.8, 9.2, 4.6, 1.6)), WHITE)]))
    out["logo"] = (22, 22, raster(22, 22, logo_layers()))
    return out


def logo_layers():
    """resources/icon.png without its letters, geometry x 22/48: the square and the two sync arrows."""
    k = 22 / 48
    cx = cy = 24 * k
    r, width = 18 * k, 3 * k
    layers = [(rect(0, 0, 22, 22), BG),
              (arc(cx, cy, r, width, 200, 340), ACCENT),
              (arc(cx, cy, r, width, 20, 160), ACCENT)]
    for angle in (340, 160):
        a = math.radians(angle)
        tip = (cx + r * math.cos(a), cy + r * math.sin(a))
        t = math.radians(angle + 90)
        s = width * 1.6
        p1 = (tip[0] + s * math.cos(a), tip[1] + s * math.sin(a))
        p2 = (tip[0] - s * math.cos(a), tip[1] - s * math.sin(a))
        p3 = (tip[0] + 1.8 * s * math.cos(t), tip[1] + 1.8 * s * math.sin(t))
        layers.append((triangle(p1, p2, p3), ACCENT))
    return layers


# ---- PNG: RGBA8, filter 0 on every row ---------------------------------------------------------

def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def png_encode(w, h, rows):
    raw = b"".join(b"\x00" + r for r in rows)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def png_decode(data):
    """(w, h, rows) of a PNG this tool wrote; ValueError on anything else (other colour type, filters, interlace)."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, idat, ihdr = 8, b"", None
    while pos + 8 <= len(data):
        (n,) = struct.unpack(">I", data[pos:pos + 4])
        tag, body = data[pos + 4:pos + 8], data[pos + 8:pos + 8 + n]
        if zlib.crc32(tag + body) & 0xFFFFFFFF != struct.unpack(">I", data[pos + 8 + n:pos + 12 + n])[0]:
            raise ValueError("bad CRC in " + tag.decode("latin1"))
        if tag == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", body)
        elif tag == b"IDAT":
            idat += body
        pos += 12 + n
    if ihdr is None or ihdr[2:] != (8, 6, 0, 0, 0):
        raise ValueError("not RGBA8 non-interlaced")
    w, h = ihdr[0], ihdr[1]
    raw = zlib.decompress(idat)
    stride = 4 * w + 1
    if len(raw) != stride * h:
        raise ValueError("wrong data length")
    rows = []
    for y in range(h):
        if raw[y * stride] != 0:
            raise ValueError("row %d uses filter %d (only 0 is supported)" % (y, raw[y * stride]))
        rows.append(raw[y * stride + 1:(y + 1) * stride])
    return w, h, rows


# ---- generated text files ----------------------------------------------------------------------

def t3s_text(stems):
    return T3S_HEAD + "".join("ui/%s.png\n" % s for s in sorted(stems))


def inc_text():
    # tex3ds names each sub-image <t3s name>_<image name>_idx in build/ui.h
    return "".join("{ %d, ui_disc_r%s_idx },\n" % (r2, rname(r2)) for r2 in RADII2)


def expected():
    """{path relative to the repo root: bytes} of every output."""
    sp = sprites()
    files = {"gfx/ui/%s.png" % s: png_encode(*v) for s, v in sp.items()}
    files["gfx/ui.t3s"] = t3s_text(sp).encode()
    files["src/ui_sprites.inc"] = inc_text().encode()
    return files


def write_all():
    for rel, data in expected().items():
        p = ROOT / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
    print("wrote %d files" % len(expected()))


def check(root=ROOT):
    """First difference between the committed files and a fresh generation, or None."""
    for rel, data in expected().items():
        p = root / rel
        if not p.is_file():
            return "%s is missing" % rel
        have = p.read_bytes()
        if rel.endswith(".png"):
            try:
                got = png_decode(have)
            except (ValueError, zlib.error) as e:
                return "%s: %s" % (rel, e)
            want = png_decode(data)
            if got[:2] != want[:2]:
                return "%s: size %dx%d, expected %dx%d" % (rel, got[0], got[1], want[0], want[1])
            for y, (a, b) in enumerate(zip(got[2], want[2])):
                if a != b:
                    x = next(i for i in range(0, len(a), 4) if a[i:i + 4] != b[i:i + 4]) // 4
                    return "%s: pixel (%d, %d) differs" % (rel, x, y)
        elif have != data:
            return "%s differs" % rel
    return None


def selftest():
    bad = []
    n, r = 16, 8
    rows = raster(n, n, [(disc(8, 8, r), WHITE)])
    total = sum(row[i] for row in rows for i in range(3, len(row), 4)) / 255
    if abs(total - math.pi * r * r) > 0.01 * math.pi * r * r:
        bad.append("disc r 8 alpha sum %.2f, expected %.2f" % (total, math.pi * r * r))
    if rows[8][8 * 4 + 3] != 255:
        bad.append("centre pixel is not opaque")
    if rows[0][3] != 0:
        bad.append("corner pixel is not transparent")
    if rows[8][0:3] != bytes(WHITE):
        bad.append("disc is not white")
    sp = sprites()
    if sp["logo"][2][11][4 * 11 + 3] != 255 or sp["logo"][2][0][3] != 255:
        bad.append("logo is not opaque")
    w, h, back = png_decode(png_encode(n, n, rows))
    if (w, h, back) != (n, n, rows):
        bad.append("PNG encode/decode does not round-trip")
    raw = b"\x01" + bytes(4)
    ok = False
    try:
        png_decode(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
                   + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
    except ValueError:
        ok = True
    if not ok:
        bad.append("a filtered row was accepted")
    for m in bad:
        print("selftest: " + m, file=sys.stderr)
    if not bad:
        print("gen-ui-sprites selftest: OK")
    return 1 if bad else 0


def main(argv):
    if argv == ["--selftest"]:
        return selftest()
    if argv == ["--check"]:
        diff = check()
        if diff:
            print("gen-ui-sprites --check: %s (run tools/gen-ui-sprites.py)" % diff, file=sys.stderr)
            return 1
        print("gen-ui-sprites --check: OK")
        return 0
    if argv:
        print(__doc__, file=sys.stderr)
        return 2
    write_all()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
