#!/bin/bash
# Runs a .3dsx in Azahar (flatpak) under Xvfb with an ISOLATED config and data dir, drives it with a steps file
# (tools/azahar/drive.py) and leaves the evidence in --out. It never touches ~/.var/app/org.azahar_emu.Azahar.
#
#   tools/azahar/run.sh --3dsx FILE --out DIR [--seed DIR] [--steps FILE] [--renderer software|opengl] [--timeout S]
#
#   --3d N       the 3D slider at N %, the two eyes side by side (left eye first)
#   --seed DIR   copied over the emulated SD root first (sdmc:/): config.ini, fake-luma/ fixtures, files to be replaced ...
#   --steps FILE steps for drive.py; without it the run only waits for the program to write "DONE" (see README)
#   --renderer   opengl (default: 100 % speed, measured) or software (15 %); see README
#   --timeout S  overall limit for the whole run (default 900)
# Result in DIR: sd/ (the emulated SD after the run), log.txt (FirmSync's log), azahar.log, *.png, DONE or FAILED.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
if [ "${FS_AZ_INNER:-}" != 1 ]; then
    command -v xvfb-run >/dev/null || { echo "xvfb-run is needed" >&2; exit 1; }
    FS_AZ_INNER=1 exec env -u WAYLAND_DISPLAY xvfb-run -a -s "-screen 0 1280x960x24" "$0" "$@"
fi
THREEDSX=""; OUT=""; SEED=""; STEPS=""; RENDERER=opengl; TIMEOUT=900
while [ $# -gt 0 ]; do
    case "$1" in
    --3dsx) THREEDSX="$2"; shift 2;; --out) OUT="$2"; shift 2;; --seed) SEED="$2"; shift 2;; --3d) STEREO="$2"; shift 2;;
    --steps) STEPS="$2"; shift 2;; --renderer) RENDERER="$2"; shift 2;; --timeout) TIMEOUT="$2"; shift 2;;
    *) echo "unknown argument $1" >&2; exit 1;;
    esac
done
[ -f "$THREEDSX" ] && [ -n "$OUT" ] || { sed -n 2,12p "$0" >&2; exit 1; }
case "$RENDERER" in software) API=0;; opengl) API=x1;; *) echo "renderer: software or opengl" >&2; exit 1;; esac
OUT="$(realpath -m "$OUT")"
# rm -rf below only ever touches a folder under /tmp that is empty or is the leftover of an earlier run (it has DONE/FAILED)
case "$OUT" in /tmp/?*) ;; *) echo "run.sh: --out must be a folder under /tmp (got $OUT)" >&2; exit 1;; esac
if [ -e "$OUT" ] && { [ ! -d "$OUT" ] || { [ -n "$(ls -A "$OUT")" ] && [ ! -e "$OUT/DONE" ] && [ ! -e "$OUT/FAILED" ]; }; }; then
    echo "run.sh: $OUT exists and is not the output of an earlier run (no DONE or FAILED inside): not deleting it" >&2; exit 1
fi
rm -rf "$OUT"; mkdir -p "$OUT"
# Flatpak ignores --env=XDG_*; its per-app dirs follow $HOME, so a throwaway HOME isolates config and data completely.
# The flatpak installation itself is found through FLATPAK_USER_DIR, taken from the real home before it is replaced.
REAL_FLATPAK_DIR="${FLATPAK_USER_DIR:-${XDG_DATA_HOME:-$HOME/.local/share}/flatpak}"
H="$OUT/home"; APPDIR="$H/.var/app/org.azahar_emu.Azahar"; CFG="$APPDIR/config"; DATA="$APPDIR/data"; SDROOT="$DATA/azahar-emu/sdmc"
mkdir -p "$CFG/azahar-emu" "$SDROOT/3ds" "$OUT/tmp"
RENDER3D=""
[ -n "${STEREO:-}" ] && RENDER3D="$(printf '[Layout]\nrender_3d\\default=false\nrender_3d=1\nfactor_3d\\default=false\nfactor_3d=%s' "$STEREO")"
cat > "$CFG/azahar-emu/qt-config.ini" <<CONF
[Renderer]
graphics_api\default=false
graphics_api=@Variant(\0\0\0\x81\0\0\0\0\0\0\0\\$API)
use_vsync_new\default=false
use_vsync_new=false
$RENDER3D
[UI]
confirmClose\default=false
confirmClose=false
CONF
[ -n "$SEED" ] && cp -a "$SEED"/. "$SDROOT"/
cp "$THREEDSX" "$SDROOT/3ds/FirmSync.3dsx"
SDLOG="$SDROOT/3ds/firmsync/log.txt"
FP() { HOME="$H" FLATPAK_USER_DIR="$REAL_FLATPAK_DIR" flatpak "$@"; }
# Our own instance is found by its command line (it contains this run's private SD path), never by a diff of
# `flatpak ps`: another run (or the user's own Azahar) may be up at the same time and is left alone.
FP run --user --nosocket=wayland --env=QT_QPA_PLATFORM=xcb --filesystem="$OUT" org.azahar_emu.Azahar "$SDROOT/3ds/FirmSync.3dsx" > "$OUT/azahar.log" 2>&1 &
FPPID=$!
rc=0
export FS_SD_LOG="$SDLOG" FS_SD="$SDROOT"
if [ -n "$STEPS" ]; then
    timeout "$TIMEOUT" python3 "$HERE/drive.py" "$OUT" "$STEPS" || rc=$?
else
    end=$((SECONDS + TIMEOUT)); until grep -q "DONE" "$SDLOG" 2>/dev/null; do
        [ $SECONDS -ge $end ] && { echo "timeout waiting for DONE" > "$OUT/FAILED"; rc=2; break; }; sleep 1; done
fi
pkill -f "[a]zahar $SDROOT/3ds/FirmSync.3dsx" 2>/dev/null   # only the emulator started above
kill "$FPPID" 2>/dev/null; wait "$FPPID" 2>/dev/null
cp "$SDLOG" "$OUT/log.txt" 2>/dev/null
cp -a "$SDROOT" "$OUT/sd"
rm -rf "$H"
[ $rc -eq 0 ] && [ ! -e "$OUT/FAILED" ] && echo ok > "$OUT/DONE"
exit $rc
