#!/usr/bin/env bash
# Runs INSIDE the devkitARM container (as root): installs libctru 2.7.1-1, pinned by SHA-256.
# The pinned devkitpro/devkitarm image ships libctru 2.7.0; Luma3DS v13.5 asks homebrew to be built
# with libctru >= 2.7.1 (docs/RESEARCH.md, F). Fails closed: if the repository no longer serves this
# exact package, or its hash differs, the build stops and asks for a re-pin.
# Used by tools/dkp.sh (baked into a local image) and by CI.
set -euo pipefail

LIBCTRU_VERSION="2.7.1-1"
LIBCTRU_SHA256="cb47403414c9b1c4f6655d142d424f281b01694b10eb1265a435ef5ae51f9fb3"

if [[ "$(dkp-pacman -Q libctru 2>/dev/null)" == "libctru $LIBCTRU_VERSION" ]]; then
    exit 0
fi

cache="$(mktemp -d)"
trap 'rm -rf "$cache"' EXIT
pkg_name="libctru-$LIBCTRU_VERSION-any.pkg.tar.zst"
pkg="$cache/$pkg_name"

# DKP_PKG_CACHE (CI): a directory kept between runs. A package found there is used without asking
# pkg.devkitpro.org, after the same SHA-256 check as a fresh download; a fresh download is copied there.
if [[ -n "${DKP_PKG_CACHE:-}" && -f "$DKP_PKG_CACHE/$pkg_name" ]]; then
    cp "$DKP_PKG_CACHE/$pkg_name" "$pkg"
else
    dkp-pacman -Sy --noconfirm >/dev/null
    dkp-pacman -Sw --noconfirm --cachedir "$cache" libctru >/dev/null
fi

if [[ ! -f "$pkg" ]]; then
    echo "dkp-setup: the repository no longer serves libctru $LIBCTRU_VERSION" \
         "(it has: $(dkp-pacman -Si libctru | awk '/^Version/ {print $3}')). Re-pin LIBCTRU_VERSION" \
         "and LIBCTRU_SHA256 in tools/dkp-setup.sh." >&2
    exit 1
fi
if ! echo "$LIBCTRU_SHA256  $pkg" | sha256sum -c --quiet - >/dev/null 2>&1; then
    echo "dkp-setup: SHA-256 mismatch for $(basename "$pkg"): got $(sha256sum "$pkg" | cut -c1-64)," \
         "pinned $LIBCTRU_SHA256. Re-pin only after checking why it changed." >&2
    exit 1
fi

if [[ -n "${DKP_PKG_CACHE:-}" && ! -f "$DKP_PKG_CACHE/$pkg_name" ]]; then
    mkdir -p "$DKP_PKG_CACHE"
    cp "$pkg" "$DKP_PKG_CACHE/$pkg_name"
fi
dkp-pacman -U --noconfirm "$pkg" >/dev/null
dkp-pacman -Q libctru
