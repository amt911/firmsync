#!/bin/bash
# The Luma install scenarios of milestone 5, on fixtures (no network): builds the seed SDs and runs each one.
#
#   tools/azahar/luma-scenarios.sh --3dsx FAKE.3dsx --zip Luma3DSv13.5.zip --release release.json --out DIR [names...]
#
# FAKE.3dsx is a build with CFLAGS_EXTRA=-DFIRMSYNC_FAKE_LUMA_RELEASE. The zip and release.json are a real release (the
# GitHub API's answer and its asset); they are not kept in the repo. Names: A B C1 C2 D E P Q Q2 R (default all):
#   A  dry_run, English: confirmation, then "would install", nothing written
#   B  real install over an old boot.3dsx (.bak kept), English
#   C1 Spanish, the SD boot.firm is not Luma: refusal, answer No
#   C2 Spanish, the same, answer Yes: danger confirmation, install, old file kept as .bak
#   D  English, the release's tag is not a version (nightly-1): the second confirmation
#   E  English, a tmp/ file is changed after the unpack: the install refuses and writes nothing
#   Q  English, a config.ini error longer than the message line: it is shown in full, wrapped, on the log screen at start-up
#   Q2 Spanish, the same
#   R  English, log.txt over the cap at start: it rotates, and the log page (SELECT) still shows the old lines first
#   P  English, custom paths (a renamed Luma boot.firm (start_Luma.firm), folders that do not exist): the files land there and nowhere else
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
THREEDSX=""; ZIP=""; REL=""; OUT=""
while [ $# -gt 0 ]; do case "$1" in
  --3dsx) THREEDSX="$2"; shift 2;; --zip) ZIP="$2"; shift 2;; --release) REL="$2"; shift 2;; --out) OUT="$2"; shift 2;; *) break;; esac; done
[ -f "$THREEDSX" ] && [ -f "$ZIP" ] && [ -f "$REL" ] && [ -n "$OUT" ] || { sed -n 2,6p "$0" >&2; exit 1; }
NAMES="${*:-A B C1 C2 D E P Q Q2 R}"
OUT="$(realpath -m "$OUT")"; mkdir -p "$OUT"
seed() {  # name dry_run language
  local d="$OUT/seed-$1"; rm -rf "$d"; mkdir -p "$d/3ds/firmsync/fake-luma"
  cp "$REL" "$d/3ds/firmsync/fake-luma/release.json"; cp "$ZIP" "$d/3ds/firmsync/fake-luma/"
  cat > "$d/3ds/firmsync/config.ini" <<CONF
[general]
language = $3
include_prereleases = false
min_battery_percent = 20
dry_run = $2

[luma]
enabled = true
sd_path = sdmc:/boot.firm
ctrnand_sync = false
ctrnand_path = /boot.firm
update_boot3dsx = true
boot3dsx_path = sdmc:/boot.3dsx
update_cacert = true
cacert_path = sdmc:/config/ssl/cacert.pem

[godmode9]
enabled = false
sd_payload_path = sdmc:/luma/payloads/GodMode9.firm
update_gm9_folder = true
gm9_folder_path = sdmc:/gm9
ctrnand_payload_sync = false
ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm
CONF
}
for n in $NAMES; do
  case "$n" in
  A) seed A true en;;
  B) seed B false en; head -c 3000 /dev/urandom > "$OUT/seed-B/boot.3dsx";;
  C1) seed C1 false es; head -c 5000 /dev/urandom > "$OUT/seed-C1/boot.firm";;
  C2) seed C2 false es; head -c 5000 /dev/urandom > "$OUT/seed-C2/boot.firm";;
  D) seed D false en
     sed -i 's/"tag_name": *"[^"]*"/"tag_name": "nightly-1"/' "$OUT/seed-D/3ds/firmsync/fake-luma/release.json"
     unzip -p "$ZIP" boot.firm | python3 -c 'import sys; d=bytearray(sys.stdin.buffer.read()); d[-1]^=0xFF; sys.stdout.buffer.write(d)' > "$OUT/seed-D/boot.firm";;
  E) seed E false en; touch "$OUT/seed-E/3ds/firmsync/fake-luma/tamper-after-download";;
  P) seed P false en
     sed -i -e 's#^sd_path = .*#sd_path = sdmc:/backup/start_Luma.firm#' -e 's#^boot3dsx_path = .*#boot3dsx_path = sdmc:/launcher/boot.3dsx#' \
         -e 's#^cacert_path = .*#cacert_path = sdmc:/certs/ca.pem#' "$OUT/seed-P/3ds/firmsync/config.ini";;
  Q|Q2) seed $n false $([ "$n" = Q ] && echo en || echo es)
     sed -i 's#^sd_path = .*#sd_path = sdmc:/backup/boot.bin#' "$OUT/seed-$n/3ds/firmsync/config.ini";;
  R) seed R false en
     python3 -I -c 'import sys
for i in range(1, 6001): print("2026-12-01 10:00:00 seed history line %05d padding padding padding" % i)' > "$OUT/seed-R/3ds/firmsync/log.txt";;
  *) echo "unknown scenario $n" >&2; exit 1;;
  esac
  rc=0; "$HERE/run.sh" --3dsx "$THREEDSX" --seed "$OUT/seed-$n" --steps "$HERE/luma/$n.txt" --out "$OUT/out-$n" --timeout 300 || rc=$?
  echo "$n rc=$rc"
  if [ "$n" = P ]; then  # the files are at the configured paths and at no default one
    for f in backup/start_Luma.firm launcher/boot.3dsx certs/ca.pem; do [ -s "$OUT/out-P/sd/$f" ] || { echo "P: missing $f" >&2; rc=1; }; done
    for f in boot.firm boot.3dsx config/ssl/cacert.pem; do [ ! -e "$OUT/out-P/sd/$f" ] || { echo "P: unexpected $f" >&2; rc=1; }; done
    echo "P paths rc=$rc"
  fi
done
