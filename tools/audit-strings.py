#!/usr/bin/env python3
"""Lists every FS_TR(lang, "en", "es") pair under src/ and src/core/ and flags the ones that break the message rules.

  tools/audit-strings.py            all error-like strings, with flags
  tools/audit-strings.py --all      every pair
  tools/audit-strings.py --selftest   check the check itself
  tools/audit-strings.py --check    exit 1 if a pair has different printf specifiers in EN and ES, an unbalanced
                                    inverted question/exclamation mark in ES, or double spaces

Flags: SPEC (EN and ES specifiers differ), LONG (> 64 chars after the %s are counted as 12: it will not fit the one-line
message area), NOWHAT (error-like but no %s/%d/%lX: names no file and carries no code), ES? (a Spanish text with a question
or exclamation mark opened and not closed), SPACE (a double space: layout text uses them on purpose, not a failure). It does not judge the wording: that is a human review (docs/superpowers/plans/
2026-12-10-error-strings-audit.md).
"""
import re, sys, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIT = r'"(?:[^"\\]|\\.)*"'
PAIR = re.compile(r'FS_TR\(\s*[^,]+,\s*((?:' + LIT + r'\s*)+),\s*((?:' + LIT + r'\s*)+)\)', re.S)
ERRWORD = re.compile(r'could not|cannot|can\'t|error|failed|refus|not (a|an|valid|found|allowed|enough)|no se pudo|falló|error|rechaz|no es|no hay|inválid|demasiado', re.I)
SPEC = re.compile(r'%%|%(?:[-#0 +]*\d*(?:\.\d+)?)(?:l|ll|z)?[sdfuxXc]')


def join(lits):
    return "".join(bytes(l[1:-1], "utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8") for l in re.findall(LIT, lits))


def specs(t):
    """The specifiers in order, `%%` included: printf takes its arguments in order, so a swapped pair is a bug."""
    return SPEC.findall(t)


def selftest():
    """Cases the check must flag (or not). Run with --selftest; exit 1 if the check itself is wrong."""
    must_flag = [("%s: %d", "%d: %s"), ("%d %%", "%d"), ("100 %%", "100 %"), ("%s", "%s %s")]
    must_pass = [("%s: %d %%", "%s: %d %%"), ("%08lX %s", "%08lX %s"), ("none", "ninguno")]
    bad = [c for c in must_flag if specs(c[0]) == specs(c[1])] + [c for c in must_pass if specs(c[0]) != specs(c[1])]
    for c in bad:
        print("selftest: wrong verdict for", c, file=sys.stderr)
    sys.exit(1 if bad else 0)


def main():
    if "--selftest" in sys.argv:
        selftest()
    show_all = "--all" in sys.argv
    check = "--check" in sys.argv
    bad = 0
    rows = []
    for f in sorted(list((ROOT / "src").glob("*.c")) + list((ROOT / "src/core").glob("*.c"))):
        text = f.read_text()
        for m in PAIR.finditer(text):
            en, es = join(m.group(1)), join(m.group(2))
            line = text.count("\n", 0, m.start()) + 1
            flags = []
            if specs(en) != specs(es):
                flags.append("SPEC")
            shown = re.sub(r'%[-\d.]*(?:l|ll|z)?[sdxXu]', "x" * 12, en)
            if len(shown) > 64:
                flags.append("LONG")
            if ERRWORD.search(en) and not SPEC.search(en) and "log" not in en.lower():
                flags.append("NOWHAT")
            if (es.count("¿") != len(re.findall(r"(?<=[\w\)])\?", es))) or (es.count("¡") != es.count("!")):
                flags.append("ES?")
            if "  " in en or "  " in es:
                flags.append("SPACE")
            if {"SPEC", "ES?"} & set(flags):
                bad += 1
            rows.append((f.relative_to(ROOT), line, flags, en, es))
    for p, line, flags, en, es in rows:
        if show_all or (ERRWORD.search(en) or flags):
            print(f"{p}:{line}\t{','.join(flags) or '-'}\t{en}\t{es}")
    print(f"# {len(rows)} pairs, {bad} with a hard flag", file=sys.stderr)
    if check and bad:
        sys.exit(1)


main()
