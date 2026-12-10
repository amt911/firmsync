#!/usr/bin/env python3
"""Writes the glyph whitelist for mkbcfnt: the code points the bundled UI font (lib/noto-sans) must have.

  tools/gen-font-chars.py [--root DIR] [-o FILE]   whitelist to FILE (default: stdout), one decimal code point per line
  tools/gen-font-chars.py --selftest               runs the generator over planted source trees and checks the output

The list is ASCII (U+0020..U+007E), Latin-1 (U+00A0..U+00FF), Latin Extended-A (U+0100..U+017F) and every non-ASCII
character that is inside a C string literal under src/ and include/ (comments are skipped). A literal's \\xHH and
\\uHHHH / \\UHHHHHHHH escapes count too: the bytes of \\x runs are read as UTF-8. So a new string with a new symbol
never silently misses its glyph. The output is sorted and has no duplicates: the same tree gives the same bytes.
A character the font itself lacks is not an error here: src/ui.c draws that string with the system font (docs/FINDINGS.md).
"""
import pathlib, re, sys, tempfile

BASE = list(range(0x20, 0x7F)) + list(range(0xA0, 0x180))
# Never drawn: the byte order mark src/core/ini.c and config.c compare against.
INVISIBLE = {0xFEFF}
ESC = re.compile(r'\\(?:x([0-9A-Fa-f]{2})|u([0-9A-Fa-f]{4})|U([0-9A-Fa-f]{8}))')


def literals(src):
    """The C string literals of `src` (text between the quotes, escapes not decoded); comments and char constants skipped."""
    out, i, n = [], 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif c == "'":
            i += 1
            while i < n and src[i] != "'" and src[i] != "\n":
                i += 2 if src[i] == "\\" else 1
            i += 1
        elif c == '"':
            j = i + 1
            while j < n and src[j] != '"' and src[j] != "\n":
                j += 2 if src[j] == "\\" else 1
            out.append(src[i + 1:j])
            i = j + 1
        else:
            i += 1
    return out


def chars_of(lit):
    """Non-ASCII code points of one literal: written as is, or by a \\x run (UTF-8 bytes), \\u or \\U escape."""
    found, pending, pos = set(), bytearray(), 0
    def flush():
        if pending:
            try:
                found.update(ord(ch) for ch in pending.decode("utf-8") if ord(ch) > 0x7F)
            except UnicodeDecodeError:
                pass
            pending.clear()
    for m in ESC.finditer(lit):
        if m.start() != pos:
            flush()
        if m.group(1):
            pending.append(int(m.group(1), 16))
        else:
            flush()
            cp = int(m.group(2) or m.group(3), 16)
            if 0x7F < cp <= 0x10FFFF:
                found.add(cp)
        pos = m.end()
    flush()
    plain = ESC.sub("", lit)
    found.update(ord(ch) for ch in plain if ord(ch) > 0x7F)
    return found


def whitelist(root):
    cps = set(BASE)
    for sub in ("src", "include"):
        for p in sorted((root / sub).rglob("*")):
            if p.suffix in (".c", ".h") and p.is_file():
                for lit in literals(p.read_text(encoding="utf-8")):
                    cps |= chars_of(lit)
    return sorted(cps - INVISIBLE)


def render(cps):
    return "".join("%d\n" % cp for cp in cps)


def selftest():
    def plant(files):
        d = pathlib.Path(tempfile.mkdtemp())
        for name, text in files.items():
            (d / name).parent.mkdir(parents=True, exist_ok=True)
            (d / name).write_text(text, encoding="utf-8")
        return d
    ok = True
    def expect(what, got, want):
        nonlocal ok
        if got != want:
            ok = False
            print("selftest FAILED: %s: got %r, want %r" % (what, got, want), file=sys.stderr)
    base = set(BASE)
    d = plant({"src/a.c": 'x("Instalación…"); /* "→" in a comment */ // "€"\nchar c = \'ñ\';\n',
               "include/b.h": 'y("a\\xE2\\x80\\x93b \\u2192 \\U0001F600 \\xE2 \\x41 \\xEF\\xBB\\xBF");\n',
               "src/notes.txt": '"€"'})
    got = set(whitelist(d))
    expect("literal chars (BOM left out)", got - base, {0x2026, 0x2013, 0x2192, 0x1F600})   # not é/ó (in base), not the comment, char constant or .txt
    expect("base kept", base <= got, True)
    expect("sorted, deterministic", render(whitelist(d)) == render(whitelist(d)) and whitelist(d) == sorted(set(whitelist(d))), True)
    expect("empty tree is the base", set(whitelist(plant({"src/x.c": "int x;\n"}))), base)
    expect("broken UTF-8 run adds nothing", chars_of("\\xE2\\x28"), set())
    expect("escaped quote does not end the literal", literals('a("q\\"é"); b("ñ");'), ['q\\"é', "ñ"])
    expect("ASCII line breaks and quotes in comments", literals('/* " */ z("→"); // "x\n'), ["→"])
    print("selftest ok" if ok else "selftest FAILED", file=sys.stderr)
    return 0 if ok else 1


def main(argv):
    if "--selftest" in argv:
        return selftest()
    root = pathlib.Path(__file__).resolve().parent.parent
    out = None
    if "--root" in argv:
        root = pathlib.Path(argv[argv.index("--root") + 1])
    if "-o" in argv:
        out = pathlib.Path(argv[argv.index("-o") + 1])
    text = render(whitelist(root))
    if out is None:
        sys.stdout.write(text)
    else:
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
