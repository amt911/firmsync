#!/bin/bash
# The GodMode9 install scenarios of milestone 7, on fixtures (no network): builds the seed SDs and runs each one.
#
#   tools/azahar/gm9-scenarios.sh --3dsx FAKE.3dsx --zip GodMode9-v2.2.3-....zip --release release.json --out DIR [names...]
#
# FAKE.3dsx is a build with CFLAGS_EXTRA=-DFIRMSYNC_FAKE_LUMA_RELEASE (it also serves GodMode9 from fake-gm9/). The zip and
# release.json are a real release (the GitHub API's answer and its asset); they are not kept in the repo. Names: A B C D E P P2 (default all):
#   A  dry_run, English, empty SD: confirmation, then "would write", nothing final on the SD
#   B  real install on an empty SD, English: payload and gm9/ written, state.json records the release hashes
#   C  Spanish, an older GodMode9 on the SD with the previous release's gm9/ recorded in state.json: one file edited by the user
#      (conflict: .new, edit untouched), one untouched (overwritten), one identical (skipped), the rest copied, a user's own
#      script kept; the state.json tag is the older one
#   D  Spanish, the SD payload is not GodMode9: refusal, answer No, nothing written
#   P  English, custom paths (a renamed payload start_GodMode9.firm, a gm9/ folder at sdmc:/tools/gm9): everything lands there
#      and nothing at the default paths; also run with the Spanish confirmation (P2)
#   E  English, gm9/scripts is a FILE on the SD: the install stops partway ("22 of 27 files written"), state.json records
#      the 22 files that were written, the payload (last) is untouched and nothing is deleted
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
THREEDSX=""; ZIP=""; REL=""; OUT=""
while [ $# -gt 0 ]; do case "$1" in
  --3dsx) THREEDSX="$2"; shift 2;; --zip) ZIP="$2"; shift 2;; --release) REL="$2"; shift 2;; --out) OUT="$2"; shift 2;; *) break;; esac; done
[ -f "$THREEDSX" ] && [ -f "$ZIP" ] && [ -f "$REL" ] && [ -n "$OUT" ] || { sed -n 2,5p "$0" >&2; exit 1; }
NAMES="${*:-A B C D E P P2}"
OUT="$(realpath -m "$OUT")"; mkdir -p "$OUT"
seed() {  # name dry_run language
  local d="$OUT/seed-$1"; rm -rf "$d"; mkdir -p "$d/3ds/firmsync/fake-gm9"
  cp "$REL" "$d/3ds/firmsync/fake-gm9/release.json"; cp "$ZIP" "$d/3ds/firmsync/fake-gm9/"
  cat > "$d/3ds/firmsync/config.ini" <<CONF
[general]
language = $3
include_prereleases = false
min_battery_percent = 20
dry_run = $2

[luma]
enabled = false
sd_path = sdmc:/boot.firm
ctrnand_sync = false
ctrnand_path = /boot.firm
update_boot3dsx = true
boot3dsx_path = sdmc:/boot.3dsx
update_cacert = true
cacert_path = sdmc:/config/ssl/cacert.pem

[godmode9]
enabled = true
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
  P|P2) seed $n false $([ "$n" = P ] && echo en || echo es)
     sed -i -e 's#^sd_payload_path = .*#sd_payload_path = sdmc:/luma/payloads/start_GodMode9.firm#' -e 's#^gm9_folder_path = .*#gm9_folder_path = sdmc:/tools/gm9/#' "$OUT/seed-$n/3ds/firmsync/config.ini";;
  B) seed B false en;;
  C) seed C false es
     python3 -I - "$OUT/seed-C" "$ZIP" <<'PY'
import hashlib, json, os, sys, zipfile
sd, zpath = sys.argv[1], sys.argv[2]
z = zipfile.ZipFile(zpath)
def put(rel, data):
    p = os.path.join(sd, rel); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "wb").write(data)
h = lambda b: hashlib.sha256(b).hexdigest()
old_nand, old_mega = b"an older NANDManager from the previous release\n", b"an older GM9Megascript from the previous release\n"
put("gm9/scripts/NANDManager.gm9", old_nand)                     # untouched since the previous release: overwritten
put("gm9/scripts/GM9Megascript.gm9", b"my own changes to the script\n")  # edited by the user: conflict
put("gm9/languages/en.trf", z.read("gm9/languages/en.trf"))      # identical to the new release: skipped
put("gm9/scripts/mine.gm9", b"a script of my own\n")             # not in the release: never touched
fw = z.read("GodMode9.firm")
assert b"GodMode9 v2.2.3" in fw
# The previous release: the same FIRM with the version text changed and the section hashes recomputed, because the app only
# calls an SD payload GodMode9 when it passes the full FIRM validation.
old = bytearray(fw.replace(b"GodMode9 v2.2.3", b"GodMode9 v2.2.2"))
for i in range(4):
    off, size = int.from_bytes(old[0x40 + 0x30 * i:0x44 + 0x30 * i], "little"), int.from_bytes(old[0x48 + 0x30 * i:0x4c + 0x30 * i], "little")
    if size:
        old[0x50 + 0x30 * i:0x70 + 0x30 * i] = hashlib.sha256(bytes(old[off:off + size])).digest()
put("luma/payloads/GodMode9.firm", bytes(old))
state = {"schema": 1, "luma": {"tag": "", "files": {}},
         "godmode9": {"tag": "v2.2.2", "files": {},
                      "gm9_release": {"scripts/NANDManager.gm9": h(old_nand), "scripts/GM9Megascript.gm9": h(old_mega)}},
         "apps": {}}
put("3ds/firmsync/state.json", json.dumps(state, indent=2).encode())
PY
     ;;
  D) seed D false es; mkdir -p "$OUT/seed-D/luma/payloads"; head -c 5000 /dev/urandom > "$OUT/seed-D/luma/payloads/GodMode9.firm";;
  E) seed E false en; mkdir -p "$OUT/seed-E/gm9"; echo "not a folder" > "$OUT/seed-E/gm9/scripts";;
  *) echo "unknown scenario $n" >&2; exit 1;;
  esac
  rc=0; "$HERE/run.sh" --3dsx "$THREEDSX" --seed "$OUT/seed-$n" --steps "$HERE/gm9/$n.txt" --out "$OUT/out-$n" --timeout 300 || rc=$?
  echo "$n rc=$rc"
  if [ "$n" = P ] || [ "$n" = P2 ]; then  # the files are at the configured paths and at no default one
    [ -s "$OUT/out-$n/sd/luma/payloads/start_GodMode9.firm" ] || { echo "$n: missing the renamed payload" >&2; rc=1; }
    [ -d "$OUT/out-$n/sd/tools/gm9/scripts" ] || { echo "$n: missing tools/gm9/scripts" >&2; rc=1; }
    [ ! -e "$OUT/out-$n/sd/luma/payloads/GodMode9.firm" ] && [ ! -e "$OUT/out-$n/sd/gm9" ] || { echo "$n: something at a default path" >&2; rc=1; }
    echo "$n paths rc=$rc"
  fi
done
