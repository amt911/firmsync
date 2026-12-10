#!/bin/bash
# The CTRNAND UI scenarios of milestone 6 on a seeded SD (no network at all): the build is
# `make CFLAGS_EXTRA=-DFIRMSYNC_FAKE_CTRNAND_ENV` (test-only: fixed battery and running Luma, drawn as TEST BUILD, refused by
# make cia). The emulator is NOT a console: it shows the UI and whatever its own NAND emulation answers; it proves nothing
# about the real CTRNAND.
#
#   tools/azahar/ctrnand-scenarios.sh --3dsx FAKE.3dsx --firm boot.firm --out DIR [names...]      names: D R E (default D R)
#   D  dry run, English     R  real sync, Spanish
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
THREEDSX=""; FIRM=""; OUT=""
while [ $# -gt 0 ]; do case "$1" in
  --3dsx) THREEDSX="$2"; shift 2;; --firm) FIRM="$2"; shift 2;; --out) OUT="$2"; shift 2;; *) break;; esac; done
[ -f "$THREEDSX" ] && [ -f "$FIRM" ] && [ -n "$OUT" ] || { sed -n 2,8p "$0" >&2; exit 1; }
NAMES="${*:-D R}"
OUT="$(realpath -m "$OUT")"; mkdir -p "$OUT"
seed() {  # name dry_run language
  local d="$OUT/seed-$1"; rm -rf "$d"; mkdir -p "$d/3ds/firmsync"
  cp "$FIRM" "$d/boot.firm"
  cat > "$d/3ds/firmsync/config.ini" <<CONF
[general]
language = $3
include_prereleases = false
min_battery_percent = 20
dry_run = $2

[luma]
enabled = true
sd_path = sdmc:/boot.firm
ctrnand_sync = true
ctrnand_path = /boot.firm
update_boot3dsx = false
boot3dsx_path = sdmc:/boot.3dsx
update_cacert = false
cacert_path = sdmc:/config/ssl/cacert.pem

[godmode9]
enabled = false
sd_payload_path = sdmc:/luma/payloads/GodMode9.firm
update_gm9_folder = false
gm9_folder_path = sdmc:/gm9
ctrnand_payload_sync = false
ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm
CONF
}
for n in $NAMES; do
  case "$n" in
  D) seed D true en;;
  R) seed R false es;;
  E) seed E false en;;
  F) seed F true es;;
  *) echo "unknown scenario $n" >&2; exit 1;;
  esac
  rc=0; "$HERE/run.sh" --3dsx "$THREEDSX" --seed "$OUT/seed-$n" --steps "$HERE/ctrnand/$n.txt" --out "$OUT/out-$n" --timeout 240 || rc=$?
  echo "$n rc=$rc"
done
