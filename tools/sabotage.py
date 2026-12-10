#!/usr/bin/env python3
"""Sabotage table for the CTRNAND rules: removes ONE rule at a time from the source (an exact text replacement), runs
the named host test and requires it to FAIL; the file is restored afterwards. A rule whose removal no test notices is
not a rule (AGENTS.md: every safety check is seen failing once).

    python3 -I tools/sabotage.py            # all rows
    python3 -I tools/sabotage.py luma-exact # rows whose id contains the text

Prints a table (id, rule, mutation, failing test) and exits 1 if any mutation survived or did not apply."""
import re
import subprocess
import sys

# (id, rule, file, old text, new text, make test goal)
ROWS = [
    # --- path rules (core/ctrnand.c) ---
    ("path-base", "whitelist applies inside fs_cn_dest_check", "src/core/ctrnand.c",
     "    fs_path_result r = fs_path_check_ctrnand(path);\n    if (r != FS_PATH_OK) {\n        return r;\n    }\n    if (comp == FS_CN_LUMA) {",
     "    fs_path_result r = FS_PATH_OK;\n    if (r != FS_PATH_OK) {\n        return r;\n    }\n    if (comp == FS_CN_LUMA) {", "test-ctrnand"),
    ("luma-exact", "Luma's file is exactly /boot.firm", "src/core/ctrnand.c",
     "return strcmp(path, BOOT_FIRM) == 0 ? FS_PATH_OK : FS_PATH_NOT_CTRNAND_ALLOWED;", "return FS_PATH_OK;", "test-ctrnand"),
    ("gm9-prefix", "GodMode9 payload inside /rw/luma/", "src/core/ctrnand.c",
     "if (strncmp(path, LUMA_DIR, strlen(LUMA_DIR)) != 0 || !fs_path_has_suffix", "if (!fs_path_has_suffix", "test-ctrnand"),
    ("gm9-suffix", "GodMode9 payload ends in .firm", "src/core/ctrnand.c",
     " || !fs_path_has_suffix(path, \".firm\")) {", ") {", "test-ctrnand"),
    ("sibling-base", "siblings only of a whitelisted path", "src/core/ctrnand.c",
     "    if (fs_cn_dest_check(comp, path) != FS_PATH_OK) {\n        return false;\n    }\n    size_t len",
     "    if (comp > FS_CN_GM9 + 5) {\n        return false;\n    }\n    size_t len", "test-ctrnand"),
    ("sibling-cap", "siblings stay under the path cap", "src/core/ctrnand.c", "if (len >= FS_PATH_MAX || len >= n) {", "if (len >= n) {", "test-ctrnand"),
    ("sibling-room", "siblings fit the buffer", "src/core/ctrnand.c", "if (len >= FS_PATH_MAX || len >= n) {", "if (len >= FS_PATH_MAX || n == 0) {", "test-ctrnand"),
    ("config-dest", "whitelist at config load (CTRNAND dest rules)", "src/core/config.c",
     "if (k->type == T_CTRNAND && fs_cn_dest_check(cn_comp, path) != FS_PATH_OK) {", "if (false) {", "test-config"),
    # (config.c's own fs_path_check_ctrnand call is redundant with fs_cn_dest_check, which includes it: it only gives the
    # specific error text first, so removing it alone is an equivalent mutation and has no row.)
    # --- compare ---
    ("cmp-unreadable", "a failed read is never 'same' or 'missing'", "src/core/ctrnand.c",
     "    case FS_CN_READ_FAILED:\n        return FS_CN_UNREADABLE;\n", "    case FS_CN_READ_FAILED:\n        return FS_CN_MISSING;\n", "test-ctrnand"),
    # --- decision ---
    ("dec-disabled", "config switch off -> refused", "src/core/ctrnand.c", "if (!in->sync_enabled) {", "if (false) {", "test-ctrnand"),
    ("dec-no-sd", "no SD file -> refused", "src/core/ctrnand.c", "if (!in->sd.present) {\n        REFUSE", "if (false) {\n        REFUSE", "test-ctrnand"),
    ("dec-firm", "SD file not a valid FIRM (incl. boot9strap) -> refused", "src/core/ctrnand.c", "if (in->sd.firm != FS_FIRM_OK) {", "if (false) {", "test-ctrnand"),
    ("dec-recognised", "SD file not Luma / not GodMode9 -> refused", "src/core/ctrnand.c", "if (!in->sd.recognised) {", "if (false) {", "test-ctrnand"),
    ("dec-read-first", "read-only first: unreadable CTRNAND -> refused", "src/core/ctrnand.c", "if (in->ctr.read == FS_CN_READ_FAILED) {", "if (false) {", "test-ctrnand"),
    ("dec-noop", "same hash -> no-op", "src/core/ctrnand.c", "if (in->ctr.read == FS_CN_READ_OK && memcmp(in->ctr.hash, in->sd.hash, FS_SHA256_SIZE) == 0) {", "if (false) {", "test-ctrnand"),
    ("dec-luma-running", "Luma not detected -> refused", "src/core/ctrnand.c", "if (!in->luma_running) {", "if (false) {", "test-ctrnand"),
    ("dec-battery", "battery rule applied", "src/core/ctrnand.c", "if (b != FS_CN_R_NONE) {", "if (false) {", "test-ctrnand"),
    ("dec-space-unknown", "unknown free space -> refused", "src/core/ctrnand.c", "if (!in->free_known) {", "if (false) {", "test-ctrnand"),
    ("dec-space", "not enough free space -> refused", "src/core/ctrnand.c", "if (need == UINT64_MAX || in->free_bytes < need) {", "if (need == UINT64_MAX) {", "test-ctrnand"),
    ("dec-space-wrap", "free-space arithmetic cannot wrap", "src/core/ctrnand.c", "if (need == UINT64_MAX || in->free_bytes < need) {", "if (in->free_bytes < need) {", "test-ctrnand"),
    ("dec-space-old", "space counts the file being replaced (the .bak)", "src/core/ctrnand.c", "in->ctr.read == FS_CN_READ_OK ? in->ctr.size : 0", "0", "test-ctrnand"),
    ("dec-space-margin", "space keeps a margin", "src/core/ctrnand.c", "need = sat_add(need, FS_CN_SPACE_MARGIN);", "", "test-ctrnand"),
    ("dec-older", "running Luma older than the SD one -> needs force", "src/core/ctrnand.c", "if (fs_version_compare(&in->running, &in->sd.version) < 0) {", "if (false) {", "test-ctrnand"),
    ("dec-optout", "opt-out file -> needs force", "src/core/ctrnand.c", "if (in->optout) {", "if (false) {", "test-ctrnand"),
    ("dec-force-luma-only", "force rules are Luma's only", "src/core/ctrnand.c", "if (in->comp == FS_CN_LUMA) {\n        if (fs_version_compare", "if (true) {\n        if (fs_version_compare", "test-ctrnand"),
    # --- battery ---
    ("bat-percent", "battery below the minimum -> refused", "src/core/ctrnand.c", "return (b->percent >= min_percent || charger) ? FS_CN_R_NONE : FS_CN_R_BATTERY_LOW;", "return (b->percent >= min_percent || charger || true) ? FS_CN_R_NONE : FS_CN_R_BATTERY_LOW;", "test-ctrnand"),
    ("bat-charger", "the charger exempts", "src/core/ctrnand.c", "return (b->percent >= min_percent || charger) ?", "return (b->percent >= min_percent) ?", "test-ctrnand"),
    ("bat-charger-known", "an unknown charger state is no charger", "src/core/ctrnand.c", "bool charger = b->charging_known && b->charger;", "bool charger = b->charger;", "test-ctrnand"),
    ("bat-band", "MCU failed: PTM band >= 4", "src/core/ctrnand.c", "return (b->band >= 4 || charger) ? FS_CN_R_NONE : FS_CN_R_BATTERY_LOW;", "return FS_CN_R_NONE;", "test-ctrnand"),
    ("bat-unknown", "no reading at all -> refused", "src/core/ctrnand.c", "    return FS_CN_R_BATTERY_UNKNOWN;\n}", "    return FS_CN_R_NONE;\n}", "test-ctrnand"),
    ("bat-range", "out-of-range percent is not trusted", "src/core/ctrnand.c", "return p >= 0 && p <= 100;", "return p >= 0;", "test-ctrnand"),
    # --- write-time re-check ---
    ("re-planned", "a plan that was not offerable is never written", "src/core/ctrnand.c", "if (dp.action != FS_CN_OFFER && dp.action != FS_CN_NEEDS_FORCE) {", "if (false) {", "test-ctrnand"),
    ("re-sd", "SD file re-checked right before the write", "src/core/ctrnand.c", "if (planned->sd.present != now->sd.present || memcmp(planned->sd.hash, now->sd.hash, FS_SHA256_SIZE) != 0 ||\n        planned->sd.size != now->sd.size) {", "if (false) {", "test-ctrnand"),
    ("re-ctr-state", "CTRNAND file state re-checked right before the write", "src/core/ctrnand.c", "if (planned->ctr.read != now->ctr.read) {", "if (false) {", "test-ctrnand"),
    ("re-ctr-hash", "CTRNAND hash re-checked right before the write", "src/core/ctrnand.c", "(memcmp(planned->ctr.hash, now->ctr.hash, FS_SHA256_SIZE) != 0 || planned->ctr.size != now->ctr.size)) {", "false) {", "test-ctrnand"),
    ("re-ctr-size", "CTRNAND size re-checked right before the write", "src/core/ctrnand.c", " || planned->ctr.size != now->ctr.size)) {", ")) {", "test-ctrnand"),
    ("re-forced", "a needed force must be confirmed", "src/core/ctrnand.c", "if (dn.action == FS_CN_NEEDS_FORCE && forced && (dn.force_mask & ~dp.force_mask) == 0) {", "if (dn.action == FS_CN_NEEDS_FORCE && (forced || true) && (dn.force_mask & ~dp.force_mask) == 0) {", "test-ctrnand"),
    ("re-new-reason", "no new force reason slips in after the confirmation", "src/core/ctrnand.c", " && (dn.force_mask & ~dp.force_mask) == 0) {", ") {", "test-ctrnand"),
    ("re-now", "the decision is recomputed at write time", "src/core/ctrnand.c", "    fs_cn_decision dn = fs_cn_decide(now);\n    if (dn.action == FS_CN_OFFER) {", "    fs_cn_decision dn = dp;\n    if (dn.action == FS_CN_OFFER) {", "test-ctrnand"),
    # --- state ---
    ("state-whitelist", "state records only whitelisted CTRNAND paths", "src/core/state.c", "if (fs_path_check_ctrnand(path) != FS_PATH_OK) {\n        return false;\n    }\n    for (size_t i = 0; i < c->nfiles; i++) {", "for (size_t i = 0; i < c->nfiles; i++) {", "test-state"),
]


def run(cmd):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def main():
    want = sys.argv[1] if len(sys.argv) > 1 else ""
    rows = [r for r in ROWS if want in r[0]]
    bad = 0
    print("%-20s %-4s %s" % ("id", "res", "rule  ->  failing test"))
    for rid, rule, path, old, new, goal in rows:
        with open(path, encoding="utf8") as f:
            src = f.read()
        if src.count(old) != 1:
            print("%-20s %-4s mutation text found %d times in %s" % (rid, "ERR", src.count(old), path))
            bad += 1
            continue
        try:
            with open(path, "w", encoding="utf8") as f:
                f.write(src.replace(old, new))
            r = run(["make", goal])
        finally:
            with open(path, "w", encoding="utf8") as f:
                f.write(src)
        failed = r.returncode != 0
        built = re.search(r"\.[ch]:\d+:\d+: error:", r.stdout) is None  # a compile error is not a test failing
        if failed and built:
            print("%-20s %-4s %s -> %s" % (rid, "OK", rule, goal))
        else:
            print("%-20s %-4s %s (%s)" % (rid, "FAIL", rule, "compile error" if not built else "mutation survived"))
            bad += 1
    # the tree must be back to green
    r = run(["make", "test"])
    print("restored tree: %s" % ("make test green" if r.returncode == 0 else "make test RED"))
    return 1 if bad or r.returncode != 0 else 0


if __name__ == "__main__":
    sys.exit(main())
