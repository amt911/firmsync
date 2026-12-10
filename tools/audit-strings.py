#!/usr/bin/env python3
"""Lists every FS_TR(lang, "en", "es") pair under src/ and include/ and flags the ones that break the message rules.

  tools/audit-strings.py            all error-like strings, with flags
  tools/audit-strings.py --all      every pair
  tools/audit-strings.py --check    exit 1 on a hard flag or when the pairs parsed differ in number from the FS_TR( calls
                                    found by a plain search (a call the parser cannot read is a failure, not a silence)
  tools/audit-strings.py --selftest runs the real check over planted source trees and requires the right exit codes

Hard flags: SPEC (EN and ES printf specifiers differ, compared in order, `%%` included), PCT (a lone `%` that is not `%%`),
ES? (a Spanish question or exclamation mark opened and not closed), COUNT (parsed pairs != FS_TR( calls, over the same text), WRAPPER (a #define other than FS_TR's own that contains FS_TR).
Soft flags: LONG (over 64 characters with each specifier counted as 12: does not fit the one-line message), NOWHAT (error-like,
no specifier and no mention of the log), SPACE (a double space: layout text does it on purpose).
Limit of the ES ? check: only a "?" that follows a letter, digit or ")" counts as a closing mark, so a "?" inside a list of
characters (such as "< > ? |") is ignored, and a Spanish question that is closed by such a "?" is not seen. It does not judge the wording: that is a human review (docs/superpowers/plans/2026-12-10-error-strings-audit.md).
"""
import re, sys, pathlib, tempfile, subprocess

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIT = r'"(?:[^"\\]|\\.)*"'
# a string may be literals and upper-case macros side by side ("..." FIRMSYNC_DIR "..."); the macro text carries no specifier
PART = r'(?:' + LIT + r'|[A-Z][A-Z0-9_]*)'
PAIR = re.compile(r'\bFS_TR\s*\(\s*[^,]+,\s*(' + PART + r'(?:\s*' + PART + r')*),\s*(' + PART + r'(?:\s*' + PART + r')*)\)', re.S)
CALL = re.compile(r'\bFS_TR\s*\(')
DEF = re.compile(r'^[ \t]*#[ \t]*define[ \t]+FS_TR\b')
DEFINE_WITH = re.compile(r'^[ \t]*#[ \t]*define\b')
ERRWORD = re.compile(r'could not|cannot|can\'t|error|failed|refus|not (a|an|valid|found|allowed|enough)|no se pudo|falló|rechaz|no es|no hay|inválid|demasiado', re.I)
# one printf conversion: %%, or flags (no space flag), width / *, precision, length, conversion
SPEC = re.compile(r'%(?:%|[-#0+]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|z|j|t|L)?[diouxXeEgGcsp])')


def join(lits):
    return "".join(bytes(l[1:-1], "utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8") for l in re.findall(LIT, lits))


def specs(t):
    """The conversions in order, `%%` included: printf takes its arguments in order, so a swapped pair is a bug."""
    return SPEC.findall(t)


def lone_percent(t):
    return "%" in SPEC.sub("", t)


def blank_definition(text):
    """Blanks the definition of FS_TR itself (and its continuation lines); every other line stays, so calls and pairs see the same text."""
    out, skipping = [], False
    for line in text.split("\n"):
        if skipping or DEF.match(line):
            skipping = line.rstrip().endswith("\\")
            out.append("")
        else:
            out.append(line)
    return "\n".join(out)


def sources(root):
    files = sorted(list((root / "src").rglob("*.c")) + list((root / "include").rglob("*.h")))
    return files


def audit(root, show_all=False, check=False, out=sys.stdout, err=sys.stderr):
    bad = 0
    rows = []
    calls = 0
    for f in sources(root):
        text = blank_definition(f.read_text())
        calls += len(CALL.findall(text))  # the same text the pairs come from, so a #define cannot cancel a bad call
        for i, line in enumerate(text.split("\n")):
            if DEFINE_WITH.match(line) and CALL.search(line):
                bad += 1  # a wrapper macro hides its strings from this audit
                print(f"WRAPPER: {f.relative_to(root)}:{i + 1}: a #define that contains FS_TR is never audited: {line.strip()[:100]}", file=err)
        for m in PAIR.finditer(text):
            en, es = join(m.group(1)), join(m.group(2))
            line = text.count("\n", 0, m.start()) + 1
            flags = []
            if specs(en) != specs(es):
                flags.append("SPEC")
            if lone_percent(en) or lone_percent(es):
                flags.append("PCT")
            shown = SPEC.sub(lambda mm: "%" if mm.group(0) == "%%" else "x" * 12, en)
            if len(shown) > 64:
                flags.append("LONG")
            if ERRWORD.search(en) and not specs(en) and "log" not in en.lower():
                flags.append("NOWHAT")
            if (es.count("¿") != len(re.findall(r"(?<=[\w\)])\?", es))) or (es.count("¡") != es.count("!")):
                flags.append("ES?")
            if "  " in en or "  " in es:
                flags.append("SPACE")
            if {"SPEC", "PCT", "ES?"} & set(flags):
                bad += 1
            rows.append((f.relative_to(root), line, flags, en, es))
    if len(rows) != calls:
        bad += 1
        print(f"COUNT: {calls} FS_TR( calls found by search, {len(rows)} pairs parsed: a call is not in the \"en\", \"es\" literal form", file=err)
    for p, line, flags, en, es in rows:
        if show_all or (ERRWORD.search(en) or flags):
            print(f"{p}:{line}\t{','.join(flags) or '-'}\t{en}\t{es}", file=out)
    print(f"# {len(rows)} pairs, {calls} calls, {bad} hard failures", file=err)
    return 1 if (check and bad) else 0


def selftest():
    """Plants small source trees and requires the exit code the real check gives on each."""
    cases = [
        ("clean file", 'x = FS_TR(l, "a %s: %d", "b %s: %d");\ny = FS_TR(l, "100 %%", "100 %%");\n', 0),
        ("swapped pair", 'x = FS_TR(l, "a %s: %d", "b %d: %s");\n', 1),
        ("missing specifier", 'x = FS_TR(l, "a %s %d", "b %s");\n', 1),
        ("lost %%", 'x = FS_TR(l, "%d %%", "%d %");\n', 1),
        ("lone % in both", 'x = FS_TR(l, "100 %", "100 %");\n', 1),
        ("unparsable FS_TR(", 'x = FS_TR(l, en_text, "b");\n', 1),
        ("length modifier and star", 'x = FS_TR(l, "%08lX %*d %.*s", "%08lX %*d %.*s");\n', 0),
        ("unclosed Spanish ?", 'x = FS_TR(l, "ok?", "¿ok");\n', 1),
        ("macro between literals", 'x = FS_TR(l, "in " DIR_X ", own %s", "en " DIR_X ", propio %s");\n', 0),
        ("a #define cannot cancel an unparsable call", '#define OTHER(x) (x)\nx = FS_TR(l, en_text, "b");\n', 1),
        ("FS_TR with a space before the paren", 'x = FS_TR (l, en_text, "b");\n', 1),
        ("FS_TR with a space, clean", 'x = FS_TR (l, "a %s", "b %s");\n', 0),
        ("a wrapper macro", '#define MY_TR(a, b) FS_TR(l, a, b)\nx = MY_TR("a", "b");\n', 1),
        ("a multi-line definition of FS_TR", '#define FS_TR(lang, en, es) \\\n    ((lang) ? (es) : (en))\nx = FS_TR(l, "a", "b");\n', 0),
        ("a definition is not a call", '#define FS_TR(lang, en, es) ((lang) ? (es) : (en))\nx = FS_TR(l, "a", "b");\n', 0),
    ]
    failed = 0
    for name, body, want in cases:
        for sub, ext in (("src/core", "c"), ("include", "h")):  # the search covers headers and nested folders too
            with tempfile.TemporaryDirectory() as d:
                root = pathlib.Path(d)
                (root / sub).mkdir(parents=True)
                (root / sub / f"t.{ext}").write_text(body)
                with open("/dev/null", "w") as sink:
                    got = audit(root, check=True, out=sink, err=sink)
                if got != want:
                    print(f"selftest: '{name}' in {sub}: exit {got}, wanted {want}", file=sys.stderr)
                    failed += 1
    return 1 if failed else 0


def main():
    if "--selftest" in sys.argv:
        sys.exit(selftest())
    sys.exit(audit(ROOT, show_all="--all" in sys.argv, check="--check" in sys.argv))


if __name__ == "__main__":
    main()
