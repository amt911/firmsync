#!/usr/bin/env bash
# The single-writer rule (AGENTS.md § Console safety): only src/fsutil.c (fs_safe_write and its
# helpers) may open files, rename, remove or create directories; src/log.c may only open the log,
# to append to it or to read its tail. Run by `make check-writers` and in CI.
#
# Two scans, because a text scan alone is easy to slip past (a mode in a variable, a nested call,
# a call split over lines):
#   1. Source text: any call of a file-opening or file-changing function outside the two files.
#   2. Symbols (`--objects DIR`, after a 3DS build): what each object file actually links against.
#      Only fsutil.o may reference these functions, and log.o only fopen and friends.
# Fails, listing the offenders, on any hit — and also when a scan itself cannot run.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

objects=""
nm="${NM:-arm-none-eabi-nm}"
if [[ "${1:-}" == "--objects" ]]; then
    objects="${2:?--objects needs a directory}"
fi

[[ -d src && -d include ]] || { echo "check-writers: src/ or include/ missing"; exit 2; }

# Functions that open, create, change or remove files, directories or archives.
open_fns='fopen|freopen|fdopen|open|openat|creat|tmpfile|mkstemp'
change_fns='rename|renameat|remove|unlink|unlinkat|rmdir|mkdir|mkdirat|truncate|ftruncate|symlink|link|chmod|utime|utimes'
ctr_fns='FSFILE_Write|FSFILE_SetSize|FSUSER_(CreateFile|OpenFile|OpenFileDirectly|RenameFile|DeleteFile|CreateDirectory|DeleteDirectory|DeleteDirectoryRecursively|RenameDirectory|ControlArchive|FormatSaveData|CreateSystemSaveData|DeleteSystemSaveData|DeleteExtSaveData|CreateExtSaveData)|archive_write_disk_[a-z_]+|archive_read_extract2?'
# The system installer (AM): everything that installs, deletes or re-initialises titles, tickets or databases. Reads
# (AM_GetTitleInfo...) are not listed. Only fsutil.c may call these; section 1b also pins the media to SD.
am_fns='AM_(Start[A-Za-z]*Install[A-Za-z]*|Finish[A-Za-z]*|Cancel[A-Za-z]*|Delete[A-Za-z]*|Install[A-Za-z]*|InitializeExternalTitleDatabase|InitializeExternalTitleDatabase2|CommitImportTitles|Import[A-Za-z]*|Export[A-Za-z]*|Reset[A-Za-z]*|DeleteAll[A-Za-z]*|SetTicket[A-Za-z]*|AddTicket[A-Za-z]*)'
ctr_fns="$ctr_fns|$am_fns"
all_fns="$open_fns|$change_fns|$ctr_fns"

bad=0

# --- 1. Source text ------------------------------------------------------------------------------
scan() { # pattern files... ; prints matches, fails only on grep errors
    local rc=0
    grep -nE "$@" || rc=$?
    [[ $rc -le 1 ]] || { echo "check-writers: grep failed ($rc)"; exit 2; }
}
mapfile -t files < <(find src include -type f \( -name '*.c' -o -name '*.h' -o -name '*.inc' -o -name '*.S' -o -name '*.cpp' \) | sort)
[[ ${#files[@]} -gt 0 ]] || { echo "check-writers: no sources found"; exit 2; }

while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    file="${hit%%:*}"
    case "$file" in
        src/fsutil.c) ;;
        src/log.c)
            # Only fopen(FS_LOG_PATH, "a") (append), fopen(FS_LOG_PATH, "r") and fopen(FS_LOG_OLD_PATH, "r") (tail), alone on the line.
            if ! grep -qE '^[^:]*:[0-9]+:[^(]*\bfopen\((FS_LOG_PATH, "[ar]"|FS_LOG_OLD_PATH, "r")\);' <<<"$hit" ||
                [[ $(grep -oE "\b($all_fns)\(" <<<"$hit" | wc -l) -ne 1 ]]; then
                echo "not allowed in log.c (open the log to append or read only): $hit"
                bad=1
            fi
            ;;
        *)
            echo "file write outside fs_safe_write: $hit"
            bad=1
            ;;
    esac
done < <(scan "\b($all_fns)[[:space:]]*\(" "${files[@]}")

# --- 1a. The log paths log.c may open have one definition each, with the expected value ------------------------------------
# FS_LOG_PATH: include/log.h, FS_LOG_OLD_PATH: include/fsutil.h; a second #define, an #undef, another value, or a -D on a
# command line (Makefile, tests/host.mk) could point the log somewhere else.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    file="${hit%%:*}"
    body="${hit#*:*:}"
    name="$(grep -oE 'FS_LOG_(OLD_)?PATH' <<<"$body" | head -1)"
    if [[ "$name" == FS_LOG_PATH && "$file" == include/log.h ]] && grep -qE '^[[:space:]]*#[[:space:]]*define[[:space:]]+FS_LOG_PATH[[:space:]]+"sdmc:/3ds/firmsync/log\.txt"[[:space:]]*(/\*.*)?$' <<<"$body"; then
        continue
    fi
    if [[ "$name" == FS_LOG_OLD_PATH && "$file" == include/fsutil.h ]] && grep -qE '^[[:space:]]*#[[:space:]]*define[[:space:]]+FS_LOG_OLD_PATH[[:space:]]+"sdmc:/3ds/firmsync/log\.old\.txt"[[:space:]]*(/\*.*)?$' <<<"$body"; then
        continue
    fi
    echo "log path redefined or changed (FS_LOG_PATH = \"sdmc:/3ds/firmsync/log.txt\" only in include/log.h, FS_LOG_OLD_PATH = \"sdmc:/3ds/firmsync/log.old.txt\" only in include/fsutil.h): $hit"
    bad=1
done < <(grep -nHE '^[[:space:]]*#[[:space:]]*(define|undef)[[:space:]]+FS_LOG_(OLD_)?PATH\b' "${files[@]}" || true)
# A command-line definition would win over the header: none anywhere in the build files.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "log path defined on a compiler command line: $hit"
    bad=1
done < <(grep -nHE -- '-D[[:space:]]*FS_LOG' Makefile tests/host.mk tools/*.sh 2>/dev/null | grep -v '^tools/check-writers' || true)

# --- 1b. AM rules that hold in fsutil.c too ---------------------------------------------------------
# No grep -v anywhere here: a line that names MEDIATYPE_SD must not excuse another name on the same line.
# Media: exactly MEDIATYPE_SD. Never NAND, game card or any other name, in any source (comments included, on purpose).
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "media other than exactly MEDIATYPE_SD: $hit"
    bad=1
done < <(grep -nHoE '\bMEDIATYPE_[A-Za-z0-9_]*' "${files[@]}" | awk -F: '$3 != "MEDIATYPE_SD" {print}' || true)
# Never firmware, never tickets (FirmSync adds a ticket only as part of a CIA, and never deletes one).
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "forbidden AM call (firmware or ticket): $hit"
    bad=1
done < <(scan '\bAM_(InstallFirm[A-Za-z]*|Delete[A-Za-z]*Ticket[A-Za-z]*|DeleteAll[A-Za-z]*|DeletePending[A-Za-z]*|DeleteTemp[A-Za-z]*)[[:space:]]*\(' "${files[@]}")
# Raw AM access: the service name, or a session handle taken by hand, anywhere.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "raw AM access (service string or session handle): $hit"
    bad=1
done < <(scan '"am:|\bam(Net)?GetSessionHandle\b|\bsrvGetServiceHandle[A-Za-z]*[[:space:]]*\([^;]*"am|\bsrvGetServiceHandle[A-Za-z]*[[:space:]]*\([^;]*\bam' "${files[@]}")
# The AM calls that take a media take exactly `MEDIATYPE_SD,` as their first argument: no variable, cast or ternary.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    grep -qE '\bAM_(DeleteTitle|StartCiaInstall|GetTitleInfo|GetTitleCount|GetTitleList)[[:space:]]*\([[:space:]]*MEDIATYPE_SD[[:space:]]*,' <<<"$hit" && continue
    echo "AM call whose first argument is not exactly MEDIATYPE_SD: $hit"
    bad=1
done < <(scan '\bAM_(DeleteTitle|StartCiaInstall|GetTitleInfo|GetTitleCount|GetTitleList)[[:space:]]*\(' "${files[@]}")
# In fsutil.c every AM_ identifier is a direct call: no function pointer, alias or macro around it.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "AM_ identifier not directly called: $hit"
    bad=1
done < <(scan '(^|[^"A-Za-z0-9_])AM_[A-Za-z0-9_]+([[:space:]]*[^[:space:](A-Za-z0-9_]|[[:space:]]*$)' src/fsutil.c)

# --- 1c. CTRNAND (milestone 6): the only archive FirmSync ever opens is the CTRNAND root, only from fsutil.c -------------
# The whitelist of paths lives in core/ctrnand.c; this is the other half: no other archive, no other FS service, no
# FSUSER_ call outside a short list of what the NAND safe write needs. Comments count on purpose, like MEDIATYPE_ above.
fsuser_allowed='FSUSER_(OpenArchive|CloseArchive|OpenFile|DeleteFile|RenameFile|CreateFile|CreateDirectory|OpenDirectory|GetArchiveResource)'
# Every FSUSER_ identifier is one of the allowed calls (so never OpenFileDirectly, the save-data and format calls, ...).
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "FSUSER_ call that FirmSync never makes (only OpenArchive/CloseArchive/OpenFile/DeleteFile/RenameFile/CreateFile/CreateDirectory/OpenDirectory/GetArchiveResource): $hit"
    bad=1
done < <(grep -nHoE '\bFSUSER_[A-Za-z0-9_]+' "${files[@]}" | awk -F: '$3 !~ /^'"$fsuser_allowed"'$/ {print}' || true)
# FSUSER_ at all only in fsutil.c.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "FSUSER_ outside src/fsutil.c: $hit"
    bad=1
done < <(grep -nHoE '\bFSUSER_[A-Za-z0-9_]+' "${files[@]}" | awk -F: '$1 != "src/fsutil.c" {print}' || true)
# The one archive: ARCHIVE_NAND_CTR_FS, in fsutil.c only. libarchive's ARCHIVE_OK / ARCHIVE_EOF are zip_reader.c's. Any other
# ARCHIVE_* name (the other NAND archives, TWL, the FIRM partitions, SD, save data) is refused anywhere.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    file="${hit%%:*}"; name="${hit##*:}"
    case "$file:$name" in
        src/fsutil.c:ARCHIVE_NAND_CTR_FS | src/zip_reader.c:ARCHIVE_OK | src/zip_reader.c:ARCHIVE_EOF) ;;
        *) echo "archive id other than ARCHIVE_NAND_CTR_FS (in fsutil.c): $hit"; bad=1 ;;
    esac
done < <(grep -nHoE '\bARCHIVE_[A-Z0-9_]+' "${files[@]}" || true)
# The archive is opened in exactly this shape, on one line: FSUSER_OpenArchive(&var, ARCHIVE_NAND_CTR_FS, ...). Every call
# is checked on its own (grep -o gives one match per call): two calls on a line cannot hide a bad one behind a good one.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    call="${hit#*:*:}"
    grep -qE '^FSUSER_OpenArchive[[:space:]]*\([[:space:]]*&[A-Za-z_][A-Za-z0-9_]*[[:space:]]*,[[:space:]]*ARCHIVE_NAND_CTR_FS[[:space:]]*,' <<<"$call" && continue
    echo "FSUSER_OpenArchive not in the form (&var, ARCHIVE_NAND_CTR_FS, ...) on one line: $hit"
    bad=1
done < <(grep -nHoE '\bFSUSER_OpenArchive[[:space:]]*\([^;]*' "${files[@]}" || true)
# FS handles are called, never aliased: outside fsutil.c no FSFILE_/FSDIR_ name at all (a #define, a function pointer or an
# assignment would hide a call from the scans above); inside it each FSUSER_/FSFILE_/FSDIR_ name is directly followed by '('.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "FSFILE_/FSDIR_ name outside src/fsutil.c: $hit"
    bad=1
done < <(grep -nHoE '\b(FSFILE|FSDIR)_[A-Za-z0-9_]+' "${files[@]}" | awk -F: '$1 != "src/fsutil.c" && $1 != "include/fsutil.h" {print}' || true)
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "FSUSER_/FSFILE_/FSDIR_ name not directly called (a #define, alias or function pointer) in fsutil.c: $hit"
    bad=1
done < <(scan '(^|[^"A-Za-z0-9_])(FSUSER|FSFILE|FSDIR)_[A-Za-z0-9_]+([[:space:]]*[^[:space:](A-Za-z0-9_]|[[:space:]]*$)' src/fsutil.c)
# Raw IPC to the FS (or any) service: nothing in FirmSync talks to a service by hand.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "raw service or IPC access (srvGetServiceHandle, svcSendSyncRequest, IPC_MakeHeader, command buffer): $hit"
    bad=1
done < <(scan '\b(srvGetServiceHandle[A-Za-z]*|svcSendSyncRequest[A-Za-z]*|IPC_MakeHeader|getThreadCommandBuffer)\b' "${files[@]}")
# No raw archive ids as numbers (0x567890AB, 0x1234567D..., 0x2345678x, 0x3456789x), no other FS service or session handle.
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "raw archive id number or other FS service: $hit"
    bad=1
done < <(scan '0x(1234567|2345678|3456789|567890)[0-9A-Fa-f]*|"fs:|\bfsGetSessionHandle\b|\bFS(PXI|REG|LDR)_[A-Za-z0-9_]+' "${files[@]}")
# Only the CTRNAND free-space query is a media type here (SYSTEM_MEDIATYPE_ is the archive-resource kind, not AM's MEDIATYPE_).
while IFS= read -r hit; do
    [[ -z "$hit" ]] && continue
    echo "system media other than SYSTEM_MEDIATYPE_CTR_NAND: $hit"
    bad=1
done < <(grep -nHoE 'SYSTEM_MEDIATYPE_[A-Za-z0-9_]*' "${files[@]}" | awk -F: '$3 != "SYSTEM_MEDIATYPE_CTR_NAND" {print}' || true)

# --- 2. Linked symbols -----------------------------------------------------------------------------
if [[ -n "$objects" ]]; then
    command -v "$nm" >/dev/null || { echo "check-writers: $nm not found"; exit 2; }
    mapfile -t objs < <(find "$objects" -maxdepth 1 -name '*.o' | sort)
    [[ ${#objs[@]} -gt 0 ]] || { echo "check-writers: no object files in $objects"; exit 2; }
    for o in "${objs[@]}"; do
        base="$(basename "$o")"
        syms="$("$nm" -u "$o" | awk '{print $NF}')" || { echo "check-writers: $nm failed on $o"; exit 2; }
        hits="$(grep -xE "($all_fns|FSUSER_[A-Za-z0-9_]+|FSPXI_[A-Za-z0-9_]+|FSREG_[A-Za-z0-9_]+)" <<<"$syms" || true)"
        if [[ "$base" == fsutil.o ]]; then
            extra="$(grep -xE '(FSUSER|FSPXI|FSREG)_[A-Za-z0-9_]+' <<<"$syms" | grep -vxE "$fsuser_allowed" || true)"
            if [[ -n "$extra" ]]; then
                echo "fsutil.o links against FS calls FirmSync never makes: $(tr '\n' ' ' <<<"$extra")"
                bad=1
            fi
        fi
        case "$base" in
            fsutil.o) ;;
            log.o)
                extra="$(grep -vxE 'fopen' <<<"$hits" || true)"
                if [[ -n "$extra" ]]; then
                    echo "log.o links against: $(tr '\n' ' ' <<<"$extra")"
                    bad=1
                fi
                ;;
            *)
                if [[ -n "$hits" ]]; then
                    echo "$base links against: $(tr '\n' ' ' <<<"$hits")"
                    bad=1
                fi
                ;;
        esac
    done
fi

if [[ "$bad" -ne 0 ]]; then
    exit 1
fi
echo "check-writers: OK (only fsutil.c writes; log.c only opens the log${objects:+; symbols of ${#objs[@]} objects checked})"
