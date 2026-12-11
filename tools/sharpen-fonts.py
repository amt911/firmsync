#!/usr/bin/env python3
"""Raises the contrast of the glyph edges in baked UI fonts (romfs/fonts/*.bcfnt, made by mkbcfnt), in place.

  tools/sharpen-fonts.py FONT...     rewrites each font's glyph sheets; exits 1 on a font it cannot read
  tools/sharpen-fonts.py --selftest  checks the curve and the rewrite on a planted font

mkbcfnt renders each glyph with FreeType's grey anti-aliasing and stores it as 4-bit alpha (format 0xB). At 8-14 px many
1 px stems come out as a lit column plus a faint one beside it, which reads as blurred text on the 3DS screens
(docs/FINDINGS.md). Every alpha value goes through the curve below: the faint fringe (<= LO) becomes transparent, almost
full coverage (>= HI) becomes opaque, and what lies between is stretched over 0..15. The curve works on each value alone,
so the sheets' tile order does not matter. Only the sheet bytes change; the BCFNT headers are left as they are.
"""
import struct, sys

FINF = 0x14
FORMAT_A4 = 0xB
LO, HI = 3, 12


def curve(v):
    """4-bit alpha after the contrast stretch."""
    if v <= LO:
        return 0
    if v >= HI:
        return 15
    return (2 * (v - LO) * 15 + (HI - LO)) // (2 * (HI - LO))  # round half up of (v - LO) * 15 / (HI - LO)


LUT = bytes(curve(b & 0xF) | (curve(b >> 4) << 4) for b in range(256))


def sheets(d):
    """(offset, length) of the glyph sheet data of a BCFNT image."""
    if d[:4] != b"CFNT" or d[FINF:FINF + 4] != b"FINF":
        raise ValueError("not a BCFNT")
    tglp = struct.unpack_from("<I", d, FINF + 0x10)[0] - 8
    if d[tglp:tglp + 4] != b"TGLP":
        raise ValueError("bad TGLP at 0x%x" % tglp)
    size, n, fmt = struct.unpack_from("<IHH", d, tglp + 0x0C)
    off = struct.unpack_from("<I", d, tglp + 0x1C)[0]
    if fmt != FORMAT_A4:
        raise ValueError("sheet format 0x%x, only 4-bit alpha (0xB) is handled" % fmt)
    if off + size * n > len(d):
        raise ValueError("sheets run past the end of the file")
    return off, size * n


def sharpen(d):
    off, n = sheets(d)
    return d[:off] + d[off:off + n].translate(LUT) + d[off + n:]


def planted(sheet):
    """A minimal BCFNT image: FINF pointing at a TGLP with one sheet of the given bytes."""
    tglp = 0x40
    off = 0x60
    d = bytearray(off + len(sheet) + 4)
    d[0:4] = b"CFNT"
    d[FINF:FINF + 4] = b"FINF"
    struct.pack_into("<I", d, FINF + 0x10, tglp + 8)
    d[tglp:tglp + 4] = b"TGLP"
    struct.pack_into("<IHH", d, tglp + 0x0C, len(sheet), 1, FORMAT_A4)
    struct.pack_into("<I", d, tglp + 0x1C, off)
    d[off:off + len(sheet)] = sheet
    d[-4:] = b"TAIL"
    return bytes(d)


def selftest():
    # the curve, values written by hand
    want = [0, 0, 0, 0, 2, 3, 5, 7, 8, 10, 12, 13, 15, 15, 15, 15]
    got = [curve(v) for v in range(16)]
    assert got == want, got
    # both nibbles of a byte, the rest of the file untouched
    d = planted(bytes([0x00, 0xF0, 0x3C, 0x84, 0xFF]))
    s = sharpen(d)
    assert s[0x60:0x65] == bytes([0x00, 0xF0, 0x0F, 0x82, 0xFF]), s[0x60:0x65].hex()
    assert s[:0x60] == d[:0x60] and s[0x65:] == d[0x65:]
    # refusals: not a BCFNT, another sheet format, sheets past the end
    for bad in (b"XXXX" + d[4:], d[:0x40 + 0x12] + b"\x0c\x00" + d[0x40 + 0x14:], d[:0x62]):
        try:
            sharpen(bad)
        except ValueError:
            continue
        raise AssertionError("accepted a bad font")
    print("sharpen-fonts selftest: ok")


def main(argv):
    if argv[1:] == ["--selftest"]:
        selftest()
        return 0
    if len(argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    rc = 0
    for path in argv[1:]:
        try:
            with open(path, "rb") as f:
                d = f.read()
            s = sharpen(d)
        except (OSError, ValueError) as e:
            print("%s: %s" % (path, e), file=sys.stderr)
            rc = 1
            continue
        with open(path, "wb") as f:
            f.write(s)
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv))
