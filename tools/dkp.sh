#!/usr/bin/env bash
# Run a command inside the pinned devkitARM container, with the repo mounted at /src.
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

# Version string baked into the binary: the git tag if there is one.
version="${VERSION:-$(git -C "$root" describe --tags --always --dirty 2>/dev/null || echo 0.0.0-dev)}"
version="${version#v}"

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
    "$IMAGE" "$@"
