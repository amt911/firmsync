#!/bin/bash
# The kept-settings ("keep") scenarios, on fixtures (the Demo app's release check is a real request that answers HTTP 404;
# the sync is local either way):
#
#   tools/azahar/keep-scenarios.sh --3dsx FAKE.3dsx --out DIR [names...]
#
# FAKE.3dsx is a build with CFLAGS_EXTRA=-DFIRMSYNC_FAKE_LUMA_RELEASE (test build, make cia refuses it). Names: a b c-en c-es (default all)
#   a     only the SD copy differs from the last sync (record B = the saved copy): it is saved, "keep Demo: saved"
#   b     only the saved copy differs from B: it goes onto the SD, the old SD file stays as .bak
#   c-en  no B and the copies differ: the three-answer question is shown (screenshot); touch "Use saved": the SD gets the saved copy
#   c-es  the same in Spanish (screenshot of the labels)
# Every result is checked with sha256sum on OUT/sd. The emulator proves the flow and the screens, nothing about a console.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
THREEDSX=""; OUT=""
while [ $# -gt 0 ]; do case "$1" in --3dsx) THREEDSX="$2"; shift 2;; --out) OUT="$2"; shift 2;; *) break;; esac; done
[ -f "$THREEDSX" ] && [ -n "$OUT" ] || { sed -n 2,5p "$0" >&2; exit 1; }
NAMES="${*:-a b c-en c-es}"
OUT="$(realpath -m "$OUT")"; mkdir -p "$OUT"
REL=3ds/Demo/settings.ini
H() { sha256sum "$1" | cut -d' ' -f1; }
seed() {  # name language
  local d="$OUT/seed-$1"; rm -rf "$d"; mkdir -p "$d/3ds/firmsync/extras/Demo/3ds/Demo" "$d/3ds/Demo"
  cat > "$d/3ds/firmsync/config.ini" <<CONF
[general]
language = $2
include_prereleases = false
min_battery_percent = 20
dry_run = false

[luma]
enabled = false

[godmode9]
enabled = false
CONF
  cat > "$d/3ds/firmsync/apps.ini" <<CONF
[Demo]
repo = demo/demo
format = 3dsx
keep = $REL
CONF
  printf 'demo app\n' > "$d/3ds/Demo.3dsx"
  printf 'volume=3\ntheme=dark\n' > "$d/$REL.base"  # the copy both sides had at the last sync (a scratch name, removed below)
}
state() {  # seed-dir sha: the record B for the kept file
  printf '{"schema": 1, "kept": [{"path": "sdmc:/%s", "sha256": "%s"}]}\n' "$REL" "$2" > "$1/3ds/firmsync/state.json"
}
fail=0
for n in $NAMES; do
  lang=en; [ "$n" = c-es ] && lang=es
  seed "$n" $lang
  d="$OUT/seed-$n"; base="$d/$REL.base"
  S="$d/$REL"; E="$d/3ds/firmsync/extras/Demo/$REL"
  case "$n" in
  a) cp "$base" "$E"; printf 'volume=9\ntheme=dark\n' > "$S"; state "$d" "$(H "$base")";;
  b) cp "$base" "$S"; printf 'volume=1\ntheme=light\n' > "$E"; state "$d" "$(H "$base")";;
  c-en|c-es) printf 'volume=9\n' > "$S"; printf 'volume=1\n' > "$E";;
  *) echo "unknown scenario $n" >&2; exit 1;;
  esac
  cp "$S" "$OUT/before-$n-sd"; cp "$E" "$OUT/before-$n-extras"
  rm -f "$base"
  rc=0; "$HERE/run.sh" --3dsx "$THREEDSX" --seed "$d" --steps "$HERE/keep/$n.txt" --out "$OUT/out-$n" --timeout 300 || rc=$?
  r="$OUT/out-$n/sd"; S="$r/$REL"; E="$r/3ds/firmsync/extras/Demo/$REL"; ok=1
  chk() { if [ "$1" = "$2" ]; then echo "  ok   $3"; else echo "  FAIL $3 ($1 != $2)"; ok=0; fi; }
  [ "$rc" = 0 ] || { echo "  FAIL run rc=$rc"; ok=0; }
  case "$n" in
  a) chk "$(H "$E")" "$(H "$OUT/before-a-sd")" "extras copy equals the SD copy"
     chk "$(H "$S")" "$(H "$OUT/before-a-sd")" "SD copy untouched"
     grep -q "keep Demo: saved $REL" "$OUT/out-a/log.txt" && echo "  ok   log: saved" || { echo "  FAIL log: saved"; ok=0; };;
  b) chk "$(H "$S")" "$(H "$OUT/before-b-extras")" "SD copy equals the saved copy"
     [ -e "$S.bak" ] && chk "$(H "$S.bak")" "$(H "$OUT/before-b-sd")" "SD .bak holds the old SD file" || { echo "  FAIL no .bak"; ok=0; }
     grep -q "keep Demo: applied $REL" "$OUT/out-b/log.txt" && echo "  ok   log: applied" || { echo "  FAIL log: applied"; ok=0; };;
  c-*) chk "$(H "$S")" "$(H "$OUT/before-$n-extras")" "SD copy equals the saved copy"
     chk "$(H "$E")" "$(H "$OUT/before-$n-extras")" "saved copy untouched"
     grep -qE "the user chose the saved settings|el usuario eligió los ajustes guardados" "$OUT/out-$n/log.txt" && echo "  ok   log: chose the saved settings" || { echo "  FAIL log: choice"; ok=0; };;
  esac
  grep -q "keep Demo" "$OUT/out-$n/log.txt" || { echo "  FAIL no keep line in the log"; ok=0; }
  if [ "$ok" = 1 ]; then echo "$n PASS"; else echo "$n FAIL"; fail=1; fi
done
exit $fail
