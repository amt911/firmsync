#!/usr/bin/env bash
# The single-writer rule (AGENTS.md § Console safety): only src/fsutil.c (fs_safe_write) may open
# files for writing, rename, remove or create directories; src/log.c may only append to the log.
# Fails, listing the offending lines, if any other source file does. Run by `make check-writers`
# and in CI.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

pattern='fopen\([^)]*"[wa+]|freopen\(|open\([^)]*O_(WRONLY|RDWR|CREAT)|rename\(|remove\(|unlink\(|rmdir\(|mkdir\(|truncate\(|FSFILE_(Write|SetSize)|FSUSER_(CreateFile|OpenFile|RenameFile|DeleteFile|CreateDirectory|DeleteDirectory|RenameDirectory)'

bad=0
while IFS= read -r hit; do
    file="${hit%%:*}"
    case "$file" in
        src/fsutil.c) ;; # the safe-write function and its helpers
        src/log.c)
            if ! grep -qE 'fopen\(FS_LOG_PATH, "a"\)' <<<"$hit"; then
                echo "not allowed in log.c (append to the log only): $hit"
                bad=1
            fi
            ;;
        *)
            echo "write outside fs_safe_write: $hit"
            bad=1
            ;;
    esac
done < <(grep -rnE "$pattern" src include --include='*.c' --include='*.h' | grep -v '^src/core/' || true)

# The pure core never touches files at all.
if grep -rnE 'fopen\(|rename\(|remove\(|mkdir\(' src/core include/core; then
    echo "src/core must not touch files"
    bad=1
fi

if [[ "$bad" -ne 0 ]]; then
    exit 1
fi
echo "check-writers: OK (only fsutil.c writes; log.c appends)"
