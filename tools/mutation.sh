#!/usr/bin/env bash
# Mutation testing of src/core/ with universalmutator (tools/requirements-dev.txt).
#   tools/mutation.sh [src/core/file.c ...]     default: every src/core/*.c
# Gate: score >= 0.60, where score = (killed - timeouts) / valid mutants. A timeout is counted as
# NOT killed, so a starved machine cannot inflate the result (docs/FINDINGS.md). An empty run (no
# valid mutant analysed) is a failure, not a pass.
#
# Speed: each mutant runs only the tests of its own module and of the modules whose source
# includes its header (fewer, never more, tests: this can only lower the score). Mutants are split
# into chunks; every chunk works in its own throwaway copy of the repository, because
# universalmutator rewrites the source in place and leaves .um.* files behind.
# Run it inside the memory cgroup:
#   systemd-run --user --scope -p MemoryHigh=5G -p MemoryMax=6G -p MemorySwapMax=0 -- make mutation
# Env: MUTATION_JOBS (parallel chunks, default 8), MUTATION_CHUNK (mutants per chunk, default 40),
#      MUTATION_TIMEOUT (seconds per mutant, default 60), MUTATION_TEST_CMD (overrides the test
#      command; the sabotage check sets it to "true"), MUTATION_BASE (a git ref: mutate only the lines of
#      each file that differ from its merge base with HEAD, working tree included; a file with no such
#      line is left out). Whole files of src/core/ take hours now (docs/agents/test-build-speed.md); a
#      PR's verification uses MUTATION_BASE=origin/main.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
venv="$root/tools/.venv/bin"
jobs="${MUTATION_JOBS:-8}"
chunk="${MUTATION_CHUNK:-40}"
timeout="${MUTATION_TIMEOUT:-60}"
gate="0.60"

if [[ ! -x "$venv/mutate" || ! -x "$venv/analyze_mutants" ]]; then
    echo "mutation: run 'make venv' first" >&2
    exit 2
fi

cd "$root"
if [[ $# -gt 0 ]]; then
    files=("$@")
else
    shopt -s nullglob
    files=(src/core/*.c)
fi
if [[ ${#files[@]} -eq 0 ]]; then
    echo "mutation: no source files to mutate — refusing to report a score" >&2
    exit 1
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# MUTATION_BASE: the changed lines of each file (new-file numbering), one per line, for mutate --lines.
if [[ -n "${MUTATION_BASE:-}" ]]; then
    base="$(git merge-base "$MUTATION_BASE" HEAD)" || { echo "mutation: no merge base with $MUTATION_BASE" >&2; exit 2; }
    mkdir -p "$work/lines"
    kept=()
    for f in "${files[@]}"; do
        git diff -U0 "$base" -- "$f" | awk '/^@@/ { split($3, a, ","); s = substr(a[1], 2); n = (a[2] == "" ? 1 : a[2]);
                                                     for (i = 0; i < n; i++) print s + i }' > "$work/lines/$(basename "$f" .c)"
        if [[ -s "$work/lines/$(basename "$f" .c)" ]]; then
            kept+=("$f")
        else
            echo "mutation: $f has no line changed since $MUTATION_BASE — left out"
        fi
    done
    if [[ ${#kept[@]} -eq 0 ]]; then
        echo "mutation: no line of these files changed since $MUTATION_BASE — refusing to report a score" >&2
        exit 1
    fi
    files=("${kept[@]}")
fi

compile_flags="-std=c99 -Wall -Wextra -Werror -Iinclude -Ilib/cJSON -Ilib/lzma-sdk -DZ7_PPMD_SUPPORT -DZ7_EXTRACT_ONLY"

# One snapshot of the tracked files, taken now: every chunk copies it, so editing the working tree
# while a run is going (it takes minutes) cannot leak into later chunks (docs/FINDINGS.md).
mkdir -p "$work/base"
git ls-files -z | tar --null -T - -cf - | tar -C "$work/base" -xf -

copy_repo() { # dest: the snapshot above
    mkdir -p "$1"
    cp -a "$work/base/." "$1/"
}

# Tests that exercise src/core/<name>.c: its own and those of every module whose source or header
# includes its header.
test_goals() {
    local name="$1" goals="" g
    [[ -f "tests/test_$name.c" ]] && goals="test-$name"
    for g in $(grep -l "#include \"core/$name.h\"" src/core/*.c include/core/*.h 2>/dev/null); do
        g="$(basename "${g%.*}")"
        if [[ "$g" != "$name" && -f "tests/test_$g.c" && " $goals " != *" test-$g "* ]]; then
            goals="$goals test-$g"
        fi
    done
    # A test file with no module of its own name (test_forges.c tests github.c) counts too.
    for g in $(grep -l "#include \"core/$name.h\"" tests/test_*.c 2>/dev/null); do
        g="$(basename "$g" .c)"
        g="${g#test_}"
        if [[ " $goals " != *" test-$g "* ]]; then
            goals="$goals test-$g"
        fi
    done
    echo "${goals# }"
}

# Phase 1: generate the valid mutants of each file (pruned by a real compile).
for f in "${files[@]}"; do
    name="$(basename "$f" .c)"
    goals="$(test_goals "$name")"
    if [[ -z "$goals" ]]; then
        echo "mutation: $f has no test file — cannot be scored" >&2
        exit 1
    fi
    cmd="${MUTATION_TEST_CMD:-make -s HOST_OPT=-O0 $goals}"
    echo "$cmd" > "$work/cmd-$name"
    copy_repo "$work/gen-$name"
    (
        cd "$work/gen-$name"
        if ! eval "$cmd" >/dev/null 2>&1; then
            echo "mutation: the unmutated tests for $f fail ($cmd)" >&2
            exit 1
        fi
        mkdir -p "$work/mutants-$name"
        lines_opt=()
        [[ -n "${MUTATION_BASE:-}" ]] && lines_opt=(--lines "$work/lines/$name")
        "$venv/mutate" "$f" c "${lines_opt[@]}" --mutantDir "$work/mutants-$name" \
            --cmd "cc $compile_flags -c $f -o /dev/null" >"$work/gen-$name.log" 2>&1
    )
    rm -rf "$work/gen-$name"
done

# Phase 2: analyse the mutants in chunks, in parallel, each chunk in its own copy.
run_chunk() { # name f index
    local name="$1" f="$2" i="$3" dir="$work/chunk-$1-$3"
    copy_repo "$dir/repo"
    (
        cd "$dir/repo"
        "$venv/analyze_mutants" "$f" "$(cat "$work/cmd-$name") >/dev/null 2>&1" \
            --mutantDir "$dir/mutants" --timeout "$timeout" >"$dir/run.log" 2>&1 || true
        cp killed.txt notkilled.txt "$dir/" 2>/dev/null || true
    )
    rm -rf "$dir/repo"
}

units=()
for f in "${files[@]}"; do
    name="$(basename "$f" .c)"
    i=0
    n=0
    while IFS= read -r m; do
        if (( n % chunk == 0 )); then
            i=$((i + 1))
            mkdir -p "$work/chunk-$name-$i/mutants"
            units+=("$name $f $i")
        fi
        mv "$m" "$work/chunk-$name-$i/mutants/"
        n=$((n + 1))
    done < <(find "$work/mutants-$name" -name '*.c' | sort -V)
    echo "$n" > "$work/valid-$name"
done

running=0
for u in "${units[@]}"; do
    # shellcheck disable=SC2086
    run_chunk $u &
    running=$((running + 1))
    if (( running >= jobs )); then
        wait -n
        running=$((running - 1))
    fi
done
wait

total_valid=0 total_killed=0 total_timeouts=0
printf '%-26s %6s %6s %8s %6s\n' file valid killed timeouts score
for f in "${files[@]}"; do
    name="$(basename "$f" .c)"
    valid="$(cat "$work/valid-$name")"
    killed=0 timeouts=0 analysed=0
    for d in "$work"/chunk-"$name"-*; do
        [[ -d "$d" ]] || continue
        k="$(wc -l < "$d/killed.txt" 2>/dev/null || echo 0)"
        s="$(wc -l < "$d/notkilled.txt" 2>/dev/null || echo 0)"
        t="$(grep -c 'HAD TO TERMINATE' "$d/run.log" 2>/dev/null || true)"
        killed=$((killed + k))
        analysed=$((analysed + k + s))
        timeouts=$((timeouts + ${t:-0}))
        [[ -s "$d/notkilled.txt" ]] && sed "s|^|    survived: |" "$d/notkilled.txt" >> "$work/survivors-$name"
    done
    if (( analysed != valid )); then
        echo "mutation: $f: $valid valid mutants but $analysed analysed — run incomplete" >&2
        exit 1
    fi
    score="$(awk -v k="$killed" -v t="$timeouts" -v v="$valid" 'BEGIN { if (v == 0) print "-"; else printf "%.2f", (k - t) / v }')"
    printf '%-26s %6d %6d %8d %6s\n' "$f" "$valid" "$killed" "$timeouts" "$score"
    [[ -s "$work/survivors-$name" ]] && sort -V "$work/survivors-$name"
    total_valid=$((total_valid + valid))
    total_killed=$((total_killed + killed))
    total_timeouts=$((total_timeouts + timeouts))
done

if (( total_valid == 0 )); then
    echo "mutation: no valid mutant was analysed — an empty run is a failure" >&2
    exit 1
fi
total="$(awk -v k="$total_killed" -v t="$total_timeouts" -v v="$total_valid" 'BEGIN { printf "%.4f", (k - t) / v }')"
echo "TOTAL: valid $total_valid, killed $total_killed, timeouts $total_timeouts, score $total (gate $gate)"
if awk -v s="$total" -v g="$gate" 'BEGIN { exit !(s < g) }'; then
    echo "mutation gate: FAILED" >&2
    exit 1
fi
echo "mutation gate: OK"
