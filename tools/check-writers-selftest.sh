#!/usr/bin/env bash
# Sabotages tools/check-writers.sh: plants each forbidden construct into a scratch copy of the sources and requires the
# check to fail with the expected message (and to pass on the legitimate CTRNAND call). A ban never seen failing is not a ban.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
fails=0

fresh() { rm -rf "$work/t"; mkdir -p "$work/t/tests"; cp -r src include tools "$work/t/"; cp Makefile "$work/t/"; cp tests/host.mk "$work/t/tests/"; }
# plant FILE LINE... : appends the line to FILE of the scratch copy
plant() { printf '%s\n' "$2" >>"$work/t/$1"; }
run() { (cd "$work/t" && NM="${NM:-}" bash tools/check-writers.sh "$@" 2>&1); }
expect_fail() { # name expected-substring
    local out rc=0
    out="$(run)" || rc=$?
    if [[ $rc -eq 0 || "$out" != *"$2"* ]]; then
        echo "SELFTEST FAIL: $1 (rc=$rc, wanted '$2')"; echo "$out" | head -5; fails=$((fails + 1))
    else
        echo "ok (refused): $1"
    fi
}
expect_pass() {
    local out rc=0
    out="$(run)" || rc=$?
    if [[ $rc -ne 0 ]]; then echo "SELFTEST FAIL: $1 should pass"; echo "$out" | head -5; fails=$((fails + 1)); else echo "ok (accepted): $1"; fi
}

fresh; expect_pass "unmodified tree"

fresh; plant src/fsutil.c 'static void t(void){ FS_Archive a; FSUSER_OpenArchive(&a, ARCHIVE_NAND_CTR_FS, fsMakePath(PATH_EMPTY, "")); }'
expect_pass "the one legitimate CTRNAND open"

for id in ARCHIVE_NAND_RW ARCHIVE_NAND_RO ARCHIVE_NAND_RO_WRITE_ACCESS ARCHIVE_TWL_PHOTO ARCHIVE_TWL_SOUND ARCHIVE_NAND_W_FS \
          ARCHIVE_SDMC ARCHIVE_SAVEDATA ARCHIVE_SYSTEM_SAVEDATA ARCHIVE_FIRM; do
    fresh; plant src/fsutil.c "static void t(void){ FS_Archive a; FSUSER_OpenArchive(&a, $id, fsMakePath(PATH_EMPTY, \"\")); }"
    expect_fail "archive $id opened" "archive id other than ARCHIVE_NAND_CTR_FS"
done
fresh; plant src/fsutil.c 'static int t = ARCHIVE_NAND_RW; /* even named in a comment-like line */'
expect_fail "archive name in a plain declaration" "archive id other than ARCHIVE_NAND_CTR_FS"
fresh; plant src/app.c 'static int t = ARCHIVE_NAND_CTR_FS;'
expect_fail "CTRNAND archive named outside fsutil.c" "archive id other than ARCHIVE_NAND_CTR_FS"

fresh; plant src/fsutil.c 'static void t(void){ Handle h; FSUSER_OpenFileDirectly(&h, a, p, p, FS_OPEN_READ, 0); }'
expect_fail "FSUSER_OpenFileDirectly" "FSUSER_ call that FirmSync never makes"
for fn in FormatSaveData CreateSystemSaveData DeleteExtSaveData DeleteDirectory ControlArchive SetPriority; do
    fresh; plant src/fsutil.c "static void t(void){ FSUSER_$fn(0); }"
    expect_fail "FSUSER_$fn" "FSUSER_ call that FirmSync never makes"
done
fresh; plant src/app.c 'static void t(void){ FSUSER_OpenFile(0,0,0,0,0,0); }'
expect_fail "FSUSER_OpenFile outside fsutil.c" "FSUSER_ outside src/fsutil.c"
fresh; plant src/ui.c 'static void t(void){ FSUSER_GetArchiveResource(0, 0); }'
expect_fail "FSUSER_GetArchiveResource outside fsutil.c" "FSUSER_ outside src/fsutil.c"
fresh; plant src/ui.c 'static void t(void){ FSUSER_OpenDirectory(0, 0, 0); }'
expect_fail "FSUSER_OpenDirectory outside fsutil.c" "FSUSER_ outside src/fsutil.c"

# log.c may append to log.txt and read both logs, nothing else
fresh; plant src/log.c 'static void t(void){
    FILE *f = fopen(FS_LOG_OLD_PATH, "r");
    (void)f; }'
expect_pass "log.c reads log.old.txt"
for mode in w a wb r+ ; do
    fresh; plant src/log.c "static void t(void){ FILE *f = fopen(FS_LOG_OLD_PATH, \"$mode\"); (void)f; }"
    expect_fail "log.c opens log.old.txt with \"$mode\"" "not allowed in log.c"
done
fresh; plant src/log.c 'static void t(void){ FILE *f = fopen(FS_LOG_PATH, "w"); (void)f; }'
expect_fail "log.c truncates log.txt" "not allowed in log.c"

# the log paths cannot be redefined to point somewhere else
fresh; plant src/app.c '#define FS_LOG_PATH "sdmc:/boot.firm"'
expect_fail "FS_LOG_PATH redefined in app.c" "log path redefined or changed"
fresh; plant src/log.c '#define FS_LOG_OLD_PATH "sdmc:/boot.firm"'
expect_fail "FS_LOG_OLD_PATH redefined in log.c" "log path redefined or changed"
fresh; plant include/log.h '#undef FS_LOG_PATH'
expect_fail "FS_LOG_PATH undefined in log.h" "log path redefined or changed"
fresh; plant include/fsutil.h '#define FS_LOG_PATH "sdmc:/x"'
expect_fail "FS_LOG_PATH defined in fsutil.h" "log path redefined or changed"
# the expected literals, and no command-line definition
fresh; sed -i 's#"sdmc:/3ds/firmsync/log.txt"#"sdmc:/boot.firm"#' "$work/t/include/log.h"
expect_fail "FS_LOG_PATH pointing at boot.firm in log.h" "log path redefined or changed"
fresh; sed -i 's#"sdmc:/3ds/firmsync/log.old.txt"#"sdmc:/boot.firm"#' "$work/t/include/fsutil.h"
expect_fail "FS_LOG_OLD_PATH pointing at boot.firm in fsutil.h" "log path redefined or changed"
fresh; printf 'CFLAGS += -DFS_LOG_PATH=\\"sdmc:/boot.firm\\"\n' >>"$work/t/Makefile"
expect_fail "FS_LOG_PATH set with -D in the Makefile" "log path defined on a compiler command line"
fresh; printf 'HOST_FLAGS += -DFS_LOG_OLD_PATH=x\n' >>"$work/t/tests/host.mk"
expect_fail "FS_LOG_OLD_PATH set with -D in host.mk" "log path defined on a compiler command line"
# FS_LOG_PATH with "a" and "r" is what log.c does: it passes, alone on its line
fresh; plant src/log.c 'static void t(void){
    FILE *f = fopen(FS_LOG_PATH, "a");
    (void)f; }'
expect_pass "log.c appends to log.txt"
fresh; plant src/log.c 'static void t(void){
    FILE *f = fopen(FS_LOG_PATH, "r");
    (void)f; }'
expect_pass "log.c reads log.txt"
# one call per line: a second open, or any other call, on the same line is refused
fresh; plant src/log.c 'static void t(void){
    FILE *f = fopen(FS_LOG_PATH, "a"); FILE *g = fopen("sdmc:/x", "w");
    (void)f; (void)g; }'
expect_fail "log.c: a second fopen on the log line" "not allowed in log.c"
fresh; plant src/log.c 'static void t(void){
    FILE *f = fopen(FS_LOG_PATH, "a"); remove("sdmc:/x");
    (void)f; }'
expect_fail "log.c: remove on the log line" "not allowed in log.c"

fresh; plant src/fsutil.c 'static void t(FS_ArchiveID id){ FS_Archive a; FSUSER_OpenArchive(&a, id, fsMakePath(PATH_EMPTY, "")); }'
expect_fail "archive id in a variable" "FSUSER_OpenArchive not in the form"
fresh; plant src/fsutil.c 'static void t(void){ FS_Archive a; FSUSER_OpenArchive(&a,
    ARCHIVE_NAND_CTR_FS, fsMakePath(PATH_EMPTY, "")); }'
expect_fail "OpenArchive split over two lines" "FSUSER_OpenArchive not in the form"
fresh; plant src/fsutil.c 'static void t(void){ FS_Archive a; FSUSER_OpenArchive(&a, (FS_ArchiveID)0x1234567D, fsMakePath(PATH_EMPTY, "")); }'
expect_fail "numeric NAND RW id" "raw archive id number"
fresh; plant src/fsutil.c 'static unsigned t = 0x567890AB;'
expect_fail "numeric CTRNAND id" "raw archive id number"
fresh; plant src/fsutil.c 'static const char *t = "fs:USER";'
expect_fail "raw FS service name" "raw archive id number or other FS service"
fresh; plant src/fsutil.c 'static void t(void){ FSPXI_OpenArchive(0,0,0); }'
expect_fail "FSPXI call" "raw archive id number or other FS service"
fresh; plant src/fsutil.c 'static int t = SYSTEM_MEDIATYPE_TWL_NAND;'
expect_fail "other system media" "system media other than SYSTEM_MEDIATYPE_CTR_NAND"
fresh; plant src/fsutil.c 'static int t = SYSTEM_MEDIATYPE_CTR_NAND;'
expect_pass "CTRNAND free-space media"

fresh; plant src/fsutil.c 'static int t = MEDIATYPE_NAND;'
expect_fail "AM media NAND still refused (the SYSTEM_ rule did not loosen it)" "media other than exactly MEDIATYPE_SD"

# every construct the script claims to ban, planted once
fresh; plant src/fsutil.c 'static void t(void){ FS_Archive a; FSUSER_OpenArchive(&a, ARCHIVE_NAND_CTR_FS, p); FSUSER_OpenArchive(&a, ARCHIVE_NAND_RW, p); }'
expect_fail "two OpenArchive calls on one line, the second bad" "archive id other than ARCHIVE_NAND_CTR_FS"
fresh; plant src/fsutil.c 'static void t(void){ FS_Archive a; FSUSER_OpenArchive(&a, ARCHIVE_NAND_CTR_FS, p); FSUSER_OpenArchive(&a, id, p); }'
expect_fail "two OpenArchive calls on one line, the second with a variable id" "FSUSER_OpenArchive not in the form"
fresh; plant src/fsutil.c 'static void t(void){ FS_Archive a; FSUSER_OpenArchive(&a, ARCHIVE_NAND_CTR_FS, p); FSUSER_OpenArchive(&a, ARCHIVE_NAND_CTR_FS, p); }'
expect_pass "two good OpenArchive calls on one line"
fresh; plant src/fsutil.c '#define OPEN_ANY FSUSER_OpenFile'
expect_fail "#define of an FSUSER_ name in fsutil.c" "not directly called"
fresh; plant src/fsutil.c 'static void t(void){ Result (*f)() = FSUSER_DeleteFile; (void)f; }'
expect_fail "function pointer to an FSUSER_ call" "not directly called"
fresh; plant src/fsutil.c 'static void t(void){ Result (*f)() = &FSFILE_Write; (void)f; }'
expect_fail "function pointer to FSFILE_Write" "not directly called"
fresh; plant src/app.c '#define FILE_OPEN FSUSER_OpenFile'
expect_fail "#define of an FSUSER_ name outside fsutil.c" "FSUSER_ outside src/fsutil.c"
fresh; plant src/app.c '#define W FSFILE_Write'
expect_fail "#define of FSFILE_Write outside fsutil.c" "FSFILE_/FSDIR_ name outside src/fsutil.c"
fresh; plant src/main.c 'static void t(void){ FSFILE_Close(h); }'
expect_fail "FSFILE_Close outside fsutil.c" "FSFILE_/FSDIR_ name outside src/fsutil.c"
fresh; plant src/ui.c 'static void t(void){ FSDIR_Read(h, &n, 1, e); }'
expect_fail "FSDIR_Read outside fsutil.c" "FSFILE_/FSDIR_ name outside src/fsutil.c"
fresh; plant src/net.c 'static void t(void){ Handle h; srvGetServiceHandle(&h, "fs:USER"); }'
expect_fail "srvGetServiceHandle" "raw service or IPC access"
fresh; plant src/fsutil.c 'static void t(void){ svcSendSyncRequest(h); }'
expect_fail "svcSendSyncRequest" "raw service or IPC access"
fresh; plant src/fsutil.c 'static void t(void){ u32 *c = getThreadCommandBuffer(); c[0] = IPC_MakeHeader(1, 0, 0); }'
expect_fail "IPC_MakeHeader and the command buffer" "raw service or IPC access"
for fn in FSREG_Register FSLDR_OpenArchive FSPXI_OpenArchive; do
    fresh; plant src/fsutil.c "static void t(void){ $fn(0); }"
    expect_fail "$fn" "raw archive id number or other FS service"
done
fresh; plant src/fsutil.c 'static void t(void){ Handle h; fsGetSessionHandle(); }'
expect_fail "fsGetSessionHandle" "raw archive id number or other FS service"
for fn in DeleteFile RenameFile CreateFile CreateDirectory DeleteDirectory RenameDirectory; do
    fresh; plant src/app.c "static void t(void){ FSUSER_$fn(a, p); }"
    expect_fail "FSUSER_$fn outside fsutil.c" "FSUSER_ outside src/fsutil.c"
done
fresh; plant src/fsutil.c 'static void t(void){ FSUSER_DeleteFile(a, p); FSUSER_FormatSaveData(1); }'
expect_fail "an allowed and a forbidden FSUSER_ call on one line" "FSUSER_ call that FirmSync never makes"

# Linked symbols: fake nm over fake object files.
fresh; mkdir -p "$work/t/objs"; : >"$work/t/objs/fsutil.o"; : >"$work/t/objs/app.o"; : >"$work/t/objs/log.o"
cat >"$work/t/fakenm.sh" <<'NMEOF'
#!/usr/bin/env bash
# usage: fakenm.sh -u FILE ; prints the undefined symbols listed in FILE.syms
cat "${2}.syms" 2>/dev/null || true
NMEOF
chmod +x "$work/t/fakenm.sh"
export NM="$work/t/fakenm.sh"
echo "U FSUSER_OpenArchive" >"$work/t/objs/fsutil.o.syms"
out="$(run --objects objs)" && echo "ok (accepted): fsutil.o links the allowed FSUSER_OpenArchive" || { echo "SELFTEST FAIL: allowed symbol refused"; echo "$out"; fails=$((fails + 1)); }
echo "U FSUSER_OpenFileDirectly" >"$work/t/objs/fsutil.o.syms"
out="$(run --objects objs)" && { echo "SELFTEST FAIL: fsutil.o linking FSUSER_OpenFileDirectly accepted"; fails=$((fails + 1)); } || { [[ "$out" == *"fsutil.o links against FS calls FirmSync never makes"* ]] && echo "ok (refused): fsutil.o links FSUSER_OpenFileDirectly" || { echo "SELFTEST FAIL: wrong message: $out"; fails=$((fails + 1)); }; }
echo "U FSUSER_OpenArchive" >"$work/t/objs/fsutil.o.syms"; echo "U FSUSER_OpenFile" >"$work/t/objs/app.o.syms"
out="$(run --objects objs)" && { echo "SELFTEST FAIL: app.o linking FSUSER_OpenFile accepted"; fails=$((fails + 1)); } || { [[ "$out" == *"app.o links against"* ]] && echo "ok (refused): app.o links an FSUSER_ symbol" || { echo "SELFTEST FAIL: wrong message: $out"; fails=$((fails + 1)); }; }
unset NM

if [[ $fails -ne 0 ]]; then echo "check-writers selftest: $fails FAILED"; exit 1; fi
echo "check-writers selftest: OK"
