#!/usr/bin/env python3
"""Checks the baked UI fonts (romfs/fonts/*.bcfnt, made by mkbcfnt) against the glyph list.

  tools/check-fonts.py LIST FONT...   LIST = build/font-chars.txt (decimal code points); exits 1 on a violation
  tools/check-fonts.py --selftest     runs the checks over planted fonts

src/ui.c draws a string with the bundled font only when every character has a real glyph (fs_ui_glyph_present). That
test rests on three facts, all checked here for every font:
  1. the alternate glyph (what the lookup returns for a missing character) is the glyph of '?' (U+003F);
  2. every code point of the list below U+0180 (ASCII, Latin-1, Latin Extended-A) is mapped, to a glyph that is not the
     alternate one (the '?' itself aside), so no string of the app falls back by accident (this was the bug: '?' did);
  3. a code point that was never baked (U+3042, Japanese) is not mapped, so it still falls back to the system font.
A code point of the list above U+0180 that the TTF lacks only warns: that string uses the system font, by design.
"""
import struct, sys

FINF = 0x14


def parse(d):
    """(alter glyph index, {code point: glyph index}) of a BCFNT image."""
    if d[:4] != b"CFNT" or d[FINF:FINF + 4] != b"FINF":
        raise ValueError("not a BCFNT")
    alter = struct.unpack_from("<H", d, FINF + 10)[0]
    cm = struct.unpack_from("<I", d, FINF + 0x18)[0] - 8
    m = {}
    while cm:
        if d[cm:cm + 4] != b"CMAP":
            raise ValueError("bad CMAP at 0x%x" % cm)
        b, e, meth, _, nxt = struct.unpack_from("<HHHHI", d, cm + 8)
        o = cm + 0x14
        if meth == 0:
            g = struct.unpack_from("<H", d, o)[0]
            for c in range(b, e + 1):
                m[c] = g + c - b
        elif meth == 1:
            for c in range(b, e + 1):
                m[c] = struct.unpack_from("<H", d, o + 2 * (c - b))[0]
        elif meth == 2:
            for i in range(struct.unpack_from("<H", d, o)[0]):
                c, g = struct.unpack_from("<HH", d, o + 2 + 4 * i)
                m[c] = g
        else:
            raise ValueError("unknown CMAP method %d" % meth)
        cm = nxt - 8 if nxt else 0
    return alter, m


def problems(d, chars):
    """(errors, warnings) for one font image against the code points `chars`."""
    alter, m = parse(d)
    err, warn = [], []
    if m.get(0x3F) != alter:
        err.append("alternate glyph %d is not the glyph of '?' (%s)" % (alter, m.get(0x3F)))
    for c in chars:
        if c == 0x20:
            continue
        if c == 0x3F:
            if m.get(c) is None:
                err.append("U+003F '?' is not baked")
        elif m.get(c, alter) == alter:
            (err if c < 0x180 else warn).append("U+%04X is not baked (the lookup gives the alternate glyph)" % c)
    if 0x3042 in m and 0x3042 not in chars:
        err.append("U+3042 is mapped though not in the list")
    return err, warn


def cmap_font(alter, mapping):
    """A minimal BCFNT image: FINF + one CMAP of method 2 (scan), for the selftest."""
    cm_off = FINF + 0x1C
    scan = struct.pack("<H", len(mapping)) + b"".join(struct.pack("<HH", c, g) for c, g in sorted(mapping.items()))
    cmap = b"CMAP" + struct.pack("<IHHHHI", 0x14 + len(scan), 0, 0xFFFF, 2, 0, 0) + scan
    finf = b"FINF" + struct.pack("<IBBHBBBBIII", 0x20, 1, 0x13, alter, 0, 0, 0, 1, 0, 0, cm_off + 8)
    return b"CFNT" + bytes(FINF - 4) + finf + cmap


def selftest():
    chars = [0x20, 0x3F, 0x41, 0xE9]
    good = {0x3F: 31, 0x41: 33, 0xE9: 34}
    assert parse(cmap_font(31, good)) == (31, good), "parser"
    assert problems(cmap_font(31, good), chars) == ([], []), "good font"
    e, _ = problems(cmap_font(31, {0x3F: 31, 0x41: 33}), chars)
    assert any("U+00E9" in x for x in e), "missing Latin-1 letter must fail"
    e, _ = problems(cmap_font(31, {0x41: 33, 0xE9: 34}), chars)
    assert any("'?' is not baked" in x for x in e), "missing '?' must fail"
    e, _ = problems(cmap_font(0, good), chars)
    assert any("alternate glyph" in x for x in e), "alternate glyph other than '?' must fail"
    e, _ = problems(cmap_font(31, {**good, 0x3042: 40}), chars)
    assert any("U+3042" in x for x in e), "mapped Japanese must fail"
    e, w = problems(cmap_font(31, good), chars + [0x2192])
    assert e == [] and len(w) == 1, "a symbol above U+0180 only warns"
    print("check-fonts selftest: ok")


def main(argv):
    if argv == ["--selftest"]:
        selftest()
        return 0
    if len(argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    chars = [int(x) for x in open(argv[0]).read().split()]
    bad = False
    for path in argv[1:]:
        with open(path, "rb") as f:
            err, warn = problems(f.read(), chars)
        for w in warn:
            print("%s: warning: %s" % (path, w), file=sys.stderr)
        for e in err:
            print("%s: error: %s" % (path, e), file=sys.stderr)
            bad = True
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
