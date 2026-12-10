#!/usr/bin/env bash
# Checks the Makefile's VERSION and SELF_REPO handling (leading v/V, CIA parts, repository validation) without devkitPro:
# the 3ds rules it includes are replaced by empty stubs. Exit 1 on any wrong answer.
set -u
root="$(cd "$(dirname "$0")/.." && pwd)"
stub="$(mktemp -d)"
trap 'rm -rf "$stub"' EXIT
touch "$stub/3ds_rules" "$stub/base_rules" "$stub/base_tools"
fail=0

probe() { # probe VAR=value... -> "version|parts|version_bad|repo_bad"
    DEVKITARM="$stub" DEVKITPRO="$stub" make -s -C "$root" \
        --eval=$'.PHONY: zz\nzz: ; @echo "$(VERSION)|$(VERSION_PARTS)|$(fs_version_bad)|$(fs_repo_bad)"' zz "$@" 2>&1 | head -1
}
expect() { # expect <wanted> VAR=value...
    local want="$1"
    shift
    local got
    got="$(probe "$@")"
    if [[ "$got" != "$want" ]]; then
        echo "FAIL: $* -> '$got' (wanted '$want')" >&2
        fail=1
    fi
}
bad() { # bad <field 3 or 4 must be non-empty> VAR=value
    local col="$1"
    shift
    local got
    got="$(probe "$@")"
    if [[ -z "$(cut -d'|' -f"$col" <<<"$got")" ]]; then
        echo "FAIL: $* was accepted ('$got')" >&2
        fail=1
    fi
}

expect '1.2.3|1 2 3||' VERSION=1.2.3
expect '1.2.3|1 2 3||' VERSION=v1.2.3
expect '1.2.3|1 2 3||' VERSION=V1.2.3
expect '1.2.3-rc1|1 2 3||' VERSION=V1.2.3-rc1
expect '1.2.3-4-gabc1234-dirty|1 2 3||' VERSION=v1.2.3-4-gabc1234-dirty
expect '0.0.0-dev+abc1234|0 0 0||' VERSION=0.0.0-dev+abc1234
expect 'abc1234|0 0 0||' VERSION=abc1234
expect '1.2|0 0 0||' VERSION=1.2
expect 'v1.2.3|0 0 0||' VERSION=vv1.2.3 # only one leading v is stripped
bad 3 "VERSION=a'b"
bad 3 'VERSION=a"b'
bad 3 'VERSION=a\b'
bad 3 'VERSION=a b'
for r in amt911/firmsync a/b.c_d-e My-Org/Repo.js; do
    expect "$(probe SELF_REPO="$r" | cut -d'|' -f1-3)|" SELF_REPO="$r"
done
for r in a..b/c a/b..c a/..b a/b.. "a/b'c" "o'/x" "a b/c" a/b/c /a/b a/ a// a//b a/.. a/. ../a own_er/x 'a/b"c' 'a/b;c' '' x; do
    bad 4 SELF_REPO="$r"
done
exit "$fail"
