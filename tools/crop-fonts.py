#!/usr/bin/env python3
"""Cuts the empty part off the glyph sheet of baked UI fonts (romfs/fonts/*.bcfnt, made by mkbcfnt), in place.

  tools/crop-fonts.py FONT...     rewrites each font; exits 1 on a font it cannot read
  tools/crop-fonts.py --selftest  checks the cut on planted fonts

mkbcfnt writes 1024x1024 sheets whatever the font needs: about 0.5 MB of romfs and of linear memory each, nearly all of it
empty at UI sizes (docs/FACTS.md). A sheet is stored top row first (rows of 8x8 tiles), so its height can be halved while the
rows in use still fit; textures need a power-of-two height. libctru finds a glyph from its cell and the sheet's height, which
is updated together with the sheet and file sizes. The width and character tables (CWDH, CMAP) follow the sheet: they move up
and the file offsets that point at them are lowered by the same amount. A cut that would drop a lit texel is refused. A font
with more than one sheet is left as it is (all its sheets share one size).
"""
import struct, sys

FINF = 0x14
FORMAT_A4 = 0xB
MIN_H = 8


def crop(d):
    if d[:4] != b"CFNT" or d[FINF:FINF + 4] != b"FINF":
        raise ValueError("not a BCFNT")
    tglp = struct.unpack_from("<I", d, FINF + 0x10)[0] - 8
    cwdh = struct.unpack_from("<I", d, FINF + 0x14)[0] - 8
    if d[tglp:tglp + 4] != b"TGLP":
        raise ValueError("bad TGLP at 0x%x" % tglp)
    cell_h = d[tglp + 9]
    size, n, fmt, per_row, _, w, h, off = struct.unpack_from("<IHHHHHHI", d, tglp + 0x0C)
    if fmt != FORMAT_A4:
        raise ValueError("sheet format 0x%x, only 4-bit alpha (0xB) is handled" % fmt)
    if size != w * h // 2 or off + size * n > len(d):
        raise ValueError("bad sheet size %d for %dx%d" % (size, w, h))
    if n != 1:
        return d
    cmap = struct.unpack_from("<I", d, FINF + 0x18)[0] - 8
    pointers = [FINF + 0x14, FINF + 0x18]  # places holding a file offset (of a block's data, 8 bytes into it)
    last = 0  # highest glyph index
    while cwdh > 0:
        if d[cwdh:cwdh + 4] != b"CWDH":
            raise ValueError("bad CWDH at 0x%x" % cwdh)
        end, nxt = struct.unpack_from("<HI", d, cwdh + 10)
        last = max(last, end)
        pointers.append(cwdh + 12)
        cwdh = nxt - 8
    while cmap > 0:
        if d[cmap:cmap + 4] != b"CMAP":
            raise ValueError("bad CMAP at 0x%x" % cmap)
        pointers.append(cmap + 16)
        cmap = struct.unpack_from("<I", d, cmap + 16)[0] - 8
    used = (last // per_row + 1) * (cell_h + 1) + 1  # one empty texel around every cell
    new_h = h
    while new_h // 2 >= max(used, MIN_H):
        new_h //= 2
    new_size = w * new_h // 2
    if any(d[off + new_size:off + size]):
        raise ValueError("lit texels below row %d" % new_h)
    cut = size - new_size
    out = bytearray(d)
    for p in pointers:
        v = struct.unpack_from("<I", d, p)[0]
        if v > off:
            struct.pack_into("<I", out, p, v - cut)
    struct.pack_into("<I", out, 0x0C, len(d) - cut)
    struct.pack_into("<I", out, tglp + 0x0C, new_size)
    struct.pack_into("<H", out, tglp + 0x1A, new_h)
    del out[off + new_size:off + size]
    return bytes(out)


def planted(last, h=64, n=1, cell_h=15, per_row=4):
    """A BCFNT with 64 px wide sheets, glyphs 0..last, `per_row` cells of `cell_h` px a row; byte 0 of each sheet is lit. After the
    sheets: two CWDH blocks (the second has the last glyph) and two CMAP blocks, chained."""
    tglp, off, size = 0x40, 0x80, 64 * h // 2
    end = off + size * n
    d = bytearray(end + 0x60)
    d[0:4], d[FINF:FINF + 4], d[tglp:tglp + 4] = b"CFNT", b"FINF", b"TGLP"
    struct.pack_into("<I", d, 0x0C, len(d))
    struct.pack_into("<III", d, FINF + 0x10, tglp + 8, end + 8, end + 0x20 + 8)
    d[tglp + 9] = cell_h
    struct.pack_into("<IHHHHHHI", d, tglp + 0x0C, size, n, FORMAT_A4, per_row, h // (cell_h + 1), 64, h, off)
    for at, sig in ((0, b"CWDH"), (0x10, b"CWDH"), (0x20, b"CMAP"), (0x40, b"CMAP")):
        d[end + at:end + at + 4] = sig
    struct.pack_into("<HHI", d, end + 8, 0, 0, end + 0x10 + 8)
    struct.pack_into("<HHI", d, end + 0x18, 1, last, 0)
    struct.pack_into("<I", d, end + 0x20 + 16, end + 0x40 + 8)
    for i in range(n):
        d[off + size * i] = 0xFF
    return bytes(d)


def height(d):
    return struct.unpack_from("<H", d, 0x40 + 0x1A)[0]


def selftest():
    # one row of glyphs needs 17 px: 32 is the smallest power of two; the sheet loses its lower 1024 bytes
    d = planted(3)
    c = crop(d)
    assert height(c) == 32 and len(c) == len(d) - 1024, (height(c), len(c))
    assert c == planted(3, h=32, cell_h=15)[:0x54 + 2] + d[0x56:0x58] + planted(3, h=32)[0x58:]  # nLines is not touched
    assert crop(c) == c
    # a fifth glyph starts a second row: 33 px, no cut
    assert crop(planted(4)) == planted(4)
    # two sheets: untouched
    assert crop(planted(3, n=2)) == planted(3, n=2)
    lit = bytearray(d)
    lit[0x80 + 2047] = 1  # a lit texel in the part to cut
    for bad in (b"XXXX" + d[4:], bytes(lit), d[:0x4C] + b"\x01" + d[0x4D:], d[:0x880] + b"XXXX" + d[0x884:], d[:0x8A0] + b"XXXX" + d[0x8A4:], d[:0x52] + b"\x0c\x00" + d[0x54:]):
        try:
            crop(bad)
        except ValueError:
            continue
        raise AssertionError("accepted a bad font")
    print("crop-fonts selftest: ok")


def main(argv):
    if argv[1:] == ["--selftest"]:
        selftest()
        return 0
    if len(argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    for path in argv[1:]:
        try:
            with open(path, "rb") as f:
                d = crop(f.read())
        except (OSError, ValueError, struct.error) as e:
            print("%s: %s" % (path, e), file=sys.stderr)
            return 1
        with open(path, "wb") as f:
            f.write(d)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
