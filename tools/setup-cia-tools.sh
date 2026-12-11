#!/usr/bin/env bash
# Put makerom and bannertool (linux x86_64) in tools/bin/, every download pinned by SHA-256.
# Idempotent: does nothing when both binaries are there and makerom was built with the current
# tools/makerom-title-version.patch (its SHA-256 is kept next to the binary). `make cia` calls it.
# Runs on the host or inside the devkitARM container (needs curl, unzip, tar, sha256sum, make, cc).
#
# makerom is built from its source tag: the prebuilt ubuntu binary of v0.19.0 needs glibc 2.38 and
# the devkitARM container (Debian 12) has 2.36 (docs/FINDINGS.md). bannertool's prebuilt runs there.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bin="$root/tools/bin"

MAKEROM_URL="https://github.com/3DSGuy/Project_CTR/archive/refs/tags/makerom-v0.19.0.tar.gz"
MAKEROM_SHA256="446bd23919b7e9fa10540a784202d388a0b93ef4d7165f3990481edd2aa2f946"
BANNERTOOL_URL="https://github.com/diasurgical/bannertool/releases/download/1.2.0/bannertool.zip"
BANNERTOOL_SHA256="69768596f836acb3e3aeaa66e47c6ba560dde813c6dfcd33c8afc25fe29b7524"

patch_file="$root/tools/makerom-title-version.patch"
patch_sum="$(sha256sum "$patch_file" | cut -d' ' -f1)"
if [[ -x "$bin/makerom" && -x "$bin/bannertool" && "$(cat "$bin/makerom.patch-sha256" 2>/dev/null)" == "$patch_sum" ]]; then
    exit 0
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

fetch() { # url sha256 file
    local url="$1" sum="$2" file="$3"
    mkdir -p "$(dirname "$file")"
    curl -sSfL --retry 3 -o "$file" "$url"
    echo "$sum  $file" | sha256sum -c --quiet - || {
        echo "setup-cia-tools: checksum mismatch for $url" >&2
        exit 1
    }
}

fetch "$MAKEROM_URL" "$MAKEROM_SHA256" "$work/makerom/src.tar.gz"
tar -xzf "$work/makerom/src.tar.gz" -C "$work/makerom"
patch -p0 --forward --silent -d "$(echo "$work"/makerom/Project_CTR-*)" < "$patch_file" || {
    echo "setup-cia-tools: $patch_file does not apply to makerom" >&2
    exit 1
}
jobs="$(nproc 2>/dev/null || echo 2)"; (( jobs > 4 )) && jobs=4
# Clean environment: when `make cia` calls this, the devkitARM rules have exported CC, CFLAGS,
# LDFLAGS... for the ARM target, and makerom must be built for the host.
host_make() {
    env -i PATH="$PATH" HOME="${HOME:-/tmp}" make -s -j"$jobs" "$@" >"$work/build.log" 2>&1 || {
        tail -n 30 "$work/build.log" >&2
        echo "setup-cia-tools: building makerom failed" >&2
        exit 1
    }
}
host_make -C "$work"/makerom/Project_CTR-*/makerom deps
host_make -C "$work"/makerom/Project_CTR-*/makerom

fetch "$BANNERTOOL_URL" "$BANNERTOOL_SHA256" "$work/bannertool/bannertool.zip"
unzip -q "$work/bannertool/bannertool.zip" -d "$work/bannertool"

mkdir -p "$bin"
install -m 0755 "$work"/makerom/Project_CTR-*/makerom/bin/makerom "$bin/makerom"
install -m 0755 "$work/bannertool/linux-x86_64/bannertool" "$bin/bannertool"
echo "$patch_sum" > "$bin/makerom.patch-sha256"
echo "setup-cia-tools: makerom and bannertool installed in tools/bin/"
