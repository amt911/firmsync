#!/usr/bin/env bash
# Run a command inside the pinned devkitARM container (plus the libctru pin of tools/dkp-setup.sh),
# with the repo mounted at /src.
#   tools/dkp.sh make          -> FirmSync.3dsx
#   tools/dkp.sh make cia      -> FirmSync.cia (fetches makerom/bannertool on first use)
# Engine: podman if present, else docker (override with CONTAINER_ENGINE=docker).
# The container gets its own memory ceiling (--memory): a systemd-run scope around
# rootless podman does not reach the container (see AGENTS.md, heavy jobs).
set -euo pipefail

# Keep in sync with .github/workflows/build.yml (container.image).
IMAGE="docker.io/devkitpro/devkitarm@sha256:15b79ce75822c289538d8153da5fa7aafe5e6adc32ad8a575a197beca0f0761b"

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
engine="${CONTAINER_ENGINE:-$(command -v podman || command -v docker || true)}"
if [[ -z "$engine" ]]; then
    echo "dkp.sh: needs podman or docker (or install devkitPro natively, see README)" >&2
    exit 1
fi

# Local image = pinned base + tools/dkp-setup.sh (libctru pin), built once and reused. Its tag
# hashes the base digest and the setup script, so changing either builds a new one.
setup="$root/tools/dkp-setup.sh"
tag="$( { echo "$IMAGE"; cat "$setup"; } | sha256sum | cut -c1-12)"
local_image="localhost/firmsync-dkp:$tag"
if ! "$engine" image inspect "$local_image" >/dev/null 2>&1; then
    ctx="$(mktemp -d)"
    trap 'rm -rf "$ctx"' EXIT
    cp "$setup" "$ctx/dkp-setup.sh"
    printf 'FROM %s\nCOPY dkp-setup.sh /tmp/dkp-setup.sh\nRUN bash /tmp/dkp-setup.sh && rm /tmp/dkp-setup.sh\n' \
        "$IMAGE" > "$ctx/Containerfile"
    echo "dkp.sh: building $local_image (once)" >&2
    "$engine" build --memory="${DKP_MEMORY:-4g}" -t "$local_image" -f "$ctx/Containerfile" "$ctx" >&2
    rm -rf "$ctx"
    trap - EXIT
fi

# Version string baked into the binary: the git tag if there is one.
version="${VERSION:-$(git -C "$root" describe --tags --always --dirty 2>/dev/null || echo 0.0.0-dev)}"
version="${version#[vV]}"

user_args=()
if [[ "$(basename "$engine")" == docker ]]; then
    user_args=(--user "$(id -u):$(id -g)")
fi

tty_args=()
[[ -t 0 && -t 1 ]] && tty_args=(-it)

exec "$engine" run --rm "${tty_args[@]}" "${user_args[@]}" \
    --memory="${DKP_MEMORY:-4g}" \
    -v "$root":/src:Z -w /src \
    -e VERSION="$version" \
    "$local_image" "$@"
