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
    # --- zip apps and the several-files picker (docs/superpowers/specs/2026-12-10-zip-apps-design.md) ---
    ("zip-slip", "every zip entry name must be a safe relative path (zip slip)", "src/core/zipapp.c",
     " || fs_path_check_relative(ni) != FS_PATH_OK) {", ") {", "test-zipapp"),
    ("zip-duplicate", "two entries of one name (case-insensitive) are refused", "src/core/zipapp.c",
     "            if (same_name(nj, ni)) {", "            if (same_name(nj, ni) && false) {", "test-zipapp"),
    ("zip-clash", "a file that is also a folder of another entry is refused", "src/core/zipapp.c",
     "            if (i != j && inside(nj, ni)) {", "            if (i != j && inside(nj, ni) && false) {", "test-zipapp"),
    ("zip-one-cia", "more than one .cia in a zip is refused (no silent pick)", "src/core/zipapp.c",
     "        if (cia >= 0) {\n            fs_zipapp_result r = refuse(out, FS_ZIPAPP_MANY_CIAS, NULL);", "        if (false) {\n            fs_zipapp_result r = refuse(out, FS_ZIPAPP_MANY_CIAS, NULL);", "test-zipapp"),
    ("zip-cia-cap", "the CIA of a zip is capped at FS_ZIPAPP_MAX_CIA", "src/core/zipapp.c",
     "if (cia >= 0 && entries[cia].size > FS_ZIPAPP_MAX_CIA) {", "if (false) {", "test-zipapp"),
    ("zip-file-count", "a zip has at most FS_EXTRAS_MAX_FILES files besides the CIA", "src/core/zipapp.c",
     "        if (nfiles == FS_EXTRAS_MAX_FILES) {", "        if (false) {", "test-zipapp"),
    ("zip-file-size", "a zip file is at most FS_EXTRAS_MAX_FILE_BYTES and all together FS_EXTRAS_MAX_BYTES", "src/core/zipapp.c",
     "if (entries[i].size > FS_EXTRAS_MAX_FILE_BYTES || total > FS_EXTRAS_MAX_BYTES) {", "if ((entries[i].size > FS_EXTRAS_MAX_FILE_BYTES || total > FS_EXTRAS_MAX_BYTES) && false) {", "test-zipapp"),
    ("zip-dest-plan", "a zip entry's destination is checked when the plan is made", "src/core/extras.c",
     "        fs_extras_dest_result dr = fs_extras_dest_check(cfg, st, it->dest);", "        fs_extras_dest_result dr = FS_EXTRAS_DEST_OK;\n        (void)fs_extras_dest_check(cfg, st, it->dest);", "test-extras"),
    ("zip-dest-apply", "the destination is checked again right before each write", "src/core/extras.c",
     "    *why = fs_extras_dest_check(cfg, st, it->dest);\n    if (*why == FS_EXTRAS_DEST_OK && it->action", "    *why = FS_EXTRAS_DEST_OK;\n    (void)fs_extras_dest_check(cfg, st, it->dest);\n    if (*why == FS_EXTRAS_DEST_OK && it->action", "test-extras_prewrite"),
    ("zip-sd-changed", "a file that changed since the plan is never written over", "src/core/extras.c",
     "    if (fs_extras_state_changed(it, dnow.exists, dnow.sha256, tnow.exists, tnow.sha256)) {\n        return FS_EXTRAS_PRE_CHANGED;", "    if (false) {\n        return FS_EXTRAS_PRE_CHANGED;", "test-extras_prewrite"),
    ("zip-prev-replace", "a file unchanged since FirmSync wrote it is replaced (with .bak), not left as .new", "src/core/extras.c",
     "            case FS_GM9_OVERWRITE:\n                it->action = FS_EXTRA_REPLACE;", "            case FS_GM9_OVERWRITE:\n                it->action = FS_EXTRA_NEW;", "test-zip_plan_policy"),
    ("zip-prev-user", "a file the user changed is never replaced", "src/core/extras.c",
     "            case FS_GM9_WRITE_NEW:\n                it->action = FS_EXTRA_NEW;", "            case FS_GM9_WRITE_NEW:\n                it->action = FS_EXTRA_REPLACE;", "test-zip_plan_policy"),
    ("title-owner", "a CIA whose title ID another section installed is refused", "src/core/apps.c",
     "            if (j != app) {\n                return (int)j;", "            if (j != app && false) {\n                return (int)j;", "test-zip_status"),
    ("pick-no-silent", "no screen to ask on: the app is skipped, never chosen for", "src/core/apps.c",
     "    return can_ask ? FS_PICK_ASK : FS_PICK_SKIP;", "    return can_ask ? FS_PICK_ASK : FS_PICK_ASK;", "test-zip_status"),
    ("pick-many-only", "only several matching files ask for a choice", "src/core/apps.c",
     "    if (r != FS_GH_MANY_ASSETS) {\n        return FS_PICK_NONE;", "    if (r != FS_GH_MANY_ASSETS && false) {\n        return FS_PICK_NONE;", "test-zip_status"),
    ("zip-key-asset", "format = zip with asset, path or cia_asset is an error", "src/core/config.c",
     "bool zip_ignored = is_zip && (strcmp(KEYS[k].key, \"asset\") == 0 || strcmp(KEYS[k].key, \"path\") == 0 || strcmp(KEYS[k].key, \"cia_asset\") == 0);", "bool zip_ignored = false;", "test-config"),
    ("zip-key-other-format", "zip_asset with a format that is not zip is an error", "src/core/config.c",
     "bool zip_key_ignored = !is_zip && strcmp(KEYS[k].key, \"zip_asset\") == 0;", "bool zip_key_ignored = false;", "test-config"),
    ("zip-key-suffix", "zip_asset must end in .zip", "src/core/config.c",
     "if ((k->rules & R_ZIP) && !fs_path_has_suffix(asset, \".zip\")) {", "if (false) {", "test-config"),
    ("same-repo-pinned", "two sections of one repo (one a CIA or zip) must each name their own exact file", "src/core/config.c",
     "if (px == NULL || py == NULL || strchr(px, '*') != NULL || strchr(py, '*') != NULL || strcmp(px, py) == 0) {", "if ((px == NULL || py == NULL || strchr(px, '*') != NULL || strchr(py, '*') != NULL || strcmp(px, py) == 0) && false) {", "test-config"),
    ("state-zip-cap", "state.json records at most FS_STATE_MAX_ZIPFILES zip files", "src/core/state.c",
     "        if (st->nzip == FS_STATE_MAX_ZIPFILES) {\n            return false;", "        if (false) {\n            return false;", "test-state_zip"),
    ("state-zip-fits", "a zip that would not fit state.json is refused before anything is written", "src/core/state.c",
     "    return st->nzip + fresh <= FS_STATE_MAX_ZIPFILES;", "    return st->nzip + fresh <= FS_STATE_MAX_ZIPFILES || true;", "test-state_zip"),
    ("state-cia-keeps-others", "installing one file of a repo keeps the records of its other files", "src/core/state.c",
     "bool stale = asset_pattern == NULL || st->cias[i].asset[0] == '\\0' || fs_glob_match(asset_pattern, st->cias[i].asset);", "bool stale = (asset_pattern == NULL || st->cias[i].asset[0] == '\\0' || fs_glob_match(asset_pattern, st->cias[i].asset)) || true;", "test-state_zip"),
    ("picks-valid-name", "a marked name must be a plain release file name of its kind", "src/core/appslist.c",
     "        if (!mark_ok(&marks[i])) {", "        if (!mark_ok(&marks[i]) && false) {", "test-appslist_picks"),
    ("picks-twice", "the same file marked twice is refused", "src/core/appslist.c",
     "            if (strcmp(marks[i].name, marks[j].name) == 0) {", "            if (false) {", "test-appslist_picks"),
    ("picks-must-load", "the rewritten apps.ini must load before it is returned", "src/core/appslist.c",
     "        out[used] = '\\0';\n    }\n    if (!loads(cfg, out, used, lang, err)) {\n        return false;\n    }",
     "        out[used] = '\\0';\n    }\n    if (!loads(cfg, out, used, lang, err) && false) {\n        return false;\n    }", "test-appslist_picks"),
    ("pick-confirm-needs-mark", "the picker confirms only with something marked", "src/core/pick.c",
     "&& fs_pick_marked(s) > 0) {", ") {", "test-pick"),
    ("pick-cancel-wins", "B cancels even when START is pressed in the same frame", "src/core/pick.c",
     "    if (down & FS_UI_KEY_B) {\n        return FS_PICK_EV_CANCEL; /* wins over everything else of the frame */\n    }\n", "", "test-pick"),
    ("extras-target-plan", "a .new target goes through the destination rules at plan time", "src/core/extras.c",
     "            fs_extras_dest_result tr = fs_extras_dest_check(cfg, st, it->target); /* the .new file is a write of its own */\n            if (tr != FS_EXTRAS_DEST_OK) {",
     "            fs_extras_dest_result tr = fs_extras_dest_check(cfg, st, it->target); /* the .new file is a write of its own */\n            if (tr != FS_EXTRAS_DEST_OK && false) {", "test-extras_prewrite"),
    ("extras-target-apply", "a .new target goes through the destination rules before the write", "src/core/extras.c",
     "    if (*why == FS_EXTRAS_DEST_OK && it->action == FS_EXTRA_NEW) {", "    if (*why == FS_EXTRAS_DEST_OK && it->action == FS_EXTRA_NEW && false) {", "test-extras_prewrite"),
    ("extras-app-path", "no extra lands on another app's install path", "src/core/extras.c",
     "&& fs_path_same(dest, cfg->apps[a].path)) {", "&& fs_path_same(dest, cfg->apps[a].path) && false) {", "test-extras_prewrite"),
    ("zip-state-unknown-key", "zip_files refuses an unknown key", "src/core/state.c",
     '            } else {\n                return fail(err, errlen, FS_TR(lang, "zip_files: unknown or repeated key: %s"',
     '            } else if (key[0] == \'x\') {\n                continue;\n            } else {\n                return fail(err, errlen, FS_TR(lang, "zip_files: unknown or repeated key: %s"', "test-state_zip"),
    ("zip-state-repeat-key", "zip_files refuses a repeated key", "src/core/state.c",
     'if (strcmp(key, "app") == 0 && !seen_app) {\n                seen_app = true;\n                app = v;\n            } else if (strcmp(key, "path")', 'if (strcmp(key, "app") == 0) {\n                seen_app = true;\n                app = v;\n            } else if (strcmp(key, "path")', "test-state_zip"),
    ("zip-state-path", "a recorded zip file must be a safe SD path", "src/core/state.c",
     " || fs_path_check_sd(path) != FS_PATH_OK) {\n        return false;\n    }\n    fs_zip_file_record_t *r",
     " || (fs_path_check_sd(path) != FS_PATH_OK && false)) {\n        return false;\n    }\n    fs_zip_file_record_t *r", "test-state_zip"),
    ("zip-state-prune", "records of a removed or renamed zip section are pruned", "src/core/state.c",
     "            named = cfg->apps[j].format == FS_APP_FMT_ZIP && same_file(st->zip[i].app, cfg->apps[j].name);",
     "            named = true || (cfg->apps[j].format == FS_APP_FMT_ZIP && same_file(st->zip[i].app, cfg->apps[j].name));", "test-state_zip"),
    ("cia-legacy-owner", "a CIA record without a file is read only when its repo has one CIA section", "src/core/state.c",
     "(r->asset[0] == '\\0' ? legacy_ok : fs_glob_match(asset_pattern, r->asset))", "(r->asset[0] == '\\0' ? (legacy_ok || true) : fs_glob_match(asset_pattern, r->asset))", "test-state_zip"),
    ("owner-legacy", "a CIA record without a file belongs to the repo's first CIA section", "src/core/apps.c",
     "        if (rec->asset[0] == '\\0' || fs_glob_match(pat, rec->asset)) {", "        if (rec->asset[0] != '\\0' && fs_glob_match(pat, rec->asset)) {", "test-zip_status"),
    ("extras-unreadable", "an unreadable destination or target stops the write", "src/core/extras.c",
     "        return FS_EXTRAS_PRE_UNREADABLE;\n    }\n    if (fs_extras_state_changed",
     "        (void)0;\n    }\n    if (fs_extras_state_changed", "test-extras_prewrite"),
    ("appslist-unique", "a title that names an existing section gets a free name", "src/core/appslist.c",
     "    if (!has_section(apps_text, len, out)) {\n        return true;\n    }\n    for (unsigned k = 2;",
     "    if (true || !has_section(apps_text, len, out)) {\n        return true;\n    }\n    for (unsigned k = 2;", "test-appslist"),
    ("appslist-eof-trim", "removing the last section keeps the comments after its keys", "src/core/appslist.c",
     "    if (found && to == len && run != (size_t)-1) {", "    if (found && to == len && run != (size_t)-1 && false) {", "test-appslist"),
    ("pick-fill", "the picker takes as many files as fit", "src/core/pick.c",
     "        if (set->n >= FS_PICK_MAX_ITEMS) {", "        if (set->n >= FS_PICK_MAX_ITEMS - 1) {", "test-pick"),
    ("zip-budget-cap", "no more bytes are inflated than the header (or the cap) allows", "src/core/zipapp.c",
     "    if ((uint64_t)n > b->limit - b->total) {", "    if ((uint64_t)n > b->limit - b->total && false) {", "test-zipapp"),
    ("zip-dest-owner", "a destination recorded for another section is refused", "src/core/zipapp.c",
     "    if (r == NULL || same_name(r->app, app)) {", "    if (r == NULL || ((void)app, true)) {", "test-zipapp"),
    # --- compare ---
    ("cmp-unreadable", "a failed read is never 'same' or 'missing'", "src/core/ctrnand.c",
     "    case FS_CN_READ_FAILED:\n        return FS_CN_UNREADABLE;\n", "    case FS_CN_READ_FAILED:\n        return FS_CN_MISSING;\n", "test-ctrnand"),
    # --- Y button (core/ctrnand.c fs_cn_sync_button) ---
    ("ybtn-differs", "Y lit (to explain) when CTRNAND differs and the copy is refused", "src/core/ctrnand.c",
     "return cmp == FS_CN_DIFFERS || cmp == FS_CN_MISSING || cmp == FS_CN_UNREADABLE;",
     "return cmp == FS_CN_MISSING || cmp == FS_CN_UNREADABLE;", "test-ctrnand"),
    ("ybtn-missing", "Y lit (to explain) when the CTRNAND file is missing and the copy is refused", "src/core/ctrnand.c",
     "return cmp == FS_CN_DIFFERS || cmp == FS_CN_MISSING || cmp == FS_CN_UNREADABLE;",
     "return cmp == FS_CN_DIFFERS || cmp == FS_CN_UNREADABLE;", "test-ctrnand"),
    ("ybtn-unreadable", "Y lit (to explain) when CTRNAND could not be read", "src/core/ctrnand.c",
     "return cmp == FS_CN_DIFFERS || cmp == FS_CN_MISSING || cmp == FS_CN_UNREADABLE;",
     "return cmp == FS_CN_DIFFERS || cmp == FS_CN_MISSING;", "test-ctrnand"),
    ("ybtn-not-same", "Y dark when CTRNAND is already the same / no SD file", "src/core/ctrnand.c",
     "return cmp == FS_CN_DIFFERS || cmp == FS_CN_MISSING || cmp == FS_CN_UNREADABLE;",
     "return cmp != FS_CN_SAME;", "test-ctrnand"),
    ("ybtn-any-checked", "an unchecked file (sync off) never lights Y", "src/core/ctrnand.c",
     "if (s[i].checked && fs_cn_sync_button(s[i].cmp)) {", "if (fs_cn_sync_button(s[i].cmp)) {", "test-ctrnand"),
    ("why-only-lit", "after a sync, only refused files that lit Y are explained", "src/core/ctrnand.c",
     "(only_refused && !(is_refused && fs_cn_sync_button(f->cmp)))", "(only_refused && !is_refused)", "test-ctrnand"),
    ("why-flag", "a refusal makes the notice an error (shown whole)", "src/core/ctrnand.c",
     "refused = refused || is_refused;", "refused = refused || false;", "test-ctrnand"),
    ("why-flag-full", "the error flag counts a refusal that did not fit", "src/core/ctrnand.c",
     "continue; /* full: the flag still counts the files that did not fit */", "return refused;", "test-ctrnand"),
    ("why-utf8", "a cut notice never ends inside a UTF-8 character", "src/core/ctrnand.c",
     "                len = lead - 1;\n                out[len] = '\\0';", "                len = lead - 1;", "test-ctrnand"),
    ("why-full", "nothing is appended after a cut notice", "src/core/ctrnand.c",
     "        full = true; /* cut:", "        full = false; /* cut:", "test-ctrnand"),
    ("clip-boundary", "the clipped notice is cut on a character boundary", "src/core/ctrnand_text.c",
     "if (i == len || ((unsigned char)text[i] & 0xC0) != 0x80) {", "if (true) {", "test-ctrnand_text"),
    ("clip-shows", "a notice that does not fit is clipped, not hidden", "src/core/ctrnand_text.c",
     "    if (best < 0) {\n        return 0;\n    }\n    memcpy(buf, text, cuts[best]);",
     "    if (best < 1000000) {\n        return 0;\n    }\n    memcpy(buf, text, cuts[best]);", "test-ctrnand_text"),
    ("clip-clamp", "the 1024-byte clamp never ends inside a character", "src/core/ctrnand_text.c",
     "            len--; /* the clamp never ends inside a character */", "            break;", "test-ctrnand_text"),
    ("clip-zero", "\"…\" alone is tried even after a stray continuation byte", "src/core/ctrnand_text.c",
     "    cuts[nc++] = 0; /* nothing kept", "    (void)0; /* nothing kept", "test-ctrnand_text"),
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
    ("dec-older", "running Luma older than the SD one -> needs force", "src/core/ctrnand.c", "if (cmp < 0) {", "if (false) {", "test-ctrnand"),
    ("dec-newer", "running Luma newer than the SD one -> needs force", "src/core/ctrnand.c", "} else if (cmp > 0) {", "} else if (false) {", "test-ctrnand"),
    ("dec-unknown-sd", "SD version not comparable -> needs force", "src/core/ctrnand.c", "if (!in->sd.version_known || !in->running_valid) {", "if (!in->running_valid) {", "test-ctrnand"),
    ("dec-unknown-run", "running version not comparable -> needs force", "src/core/ctrnand.c", "if (!in->sd.version_known || !in->running_valid) {", "if (!in->sd.version_known) {", "test-ctrnand"),
    ("dec-bad-dest", "destination re-checked by the decision", "src/core/ctrnand.c", "if (fs_cn_dest_check(in->comp, in->dest) != FS_PATH_OK) {\n        REFUSE", "if (false) {\n        REFUSE", "test-ctrnand"),
    ("dec-optout", "opt-out file -> needs force", "src/core/ctrnand.c", "if (in->optout) {", "if (false) {", "test-ctrnand"),
    ("dec-force-luma-only", "force rules are Luma's only", "src/core/ctrnand.c", "if (in->comp == FS_CN_LUMA) {\n        if (!in->sd.version_known", "if (true) {\n        if (!in->sd.version_known", "test-ctrnand"),
    # --- battery ---
    ("bat-percent", "battery below the minimum -> refused", "src/core/ctrnand.c", "return (b->percent >= min_percent || charger) ? FS_CN_R_NONE : FS_CN_R_BATTERY_LOW;", "return (b->percent >= min_percent || charger || true) ? FS_CN_R_NONE : FS_CN_R_BATTERY_LOW;", "test-ctrnand"),
    ("bat-band-floor", "PTM band counts by its lower bound against the minimum", "src/core/ctrnand.c", "(b->band >= 4 && band_floor(b->band) >= min_percent)", "(b->band >= 4 && band_floor(b->band) >= 0)", "test-ctrnand"),
    ("bat-band-bound", "PTM band above 5 is not trusted", "src/core/ctrnand.c", "if (b->band >= 0 && b->band <= 5) {", "if (b->band >= 0 && b->band <= 9) {", "test-ctrnand"),
    ("bat-band-low", "PTM band below 0 is not trusted", "src/core/ctrnand.c", "if (b->band >= 0 && b->band <= 5) {", "if (b->band <= 5) {", "test-ctrnand"),
    ("bat-sat", "free-space sum saturates instead of wrapping", "src/core/ctrnand.c", "return a > UINT64_MAX - b ? UINT64_MAX : a + b;", "return a + b;", "test-ctrnand"),
    ("bat-charger", "the charger exempts", "src/core/ctrnand.c", "return (b->percent >= min_percent || charger) ?", "return (b->percent >= min_percent) ?", "test-ctrnand"),
    ("bat-charger-known", "an unknown charger state is no charger", "src/core/ctrnand.c", "bool charger = b->charging_known && b->charger;", "bool charger = b->charger;", "test-ctrnand"),
    ("bat-band", "MCU failed: PTM band >= 4", "src/core/ctrnand.c", "((b->band >= 4 && band_floor(b->band) >= min_percent) || charger) ? FS_CN_R_NONE", "((band_floor(b->band) >= min_percent) || charger) ? FS_CN_R_NONE", "test-ctrnand"),
    ("bat-unknown", "no reading at all -> refused", "src/core/ctrnand.c", "    return FS_CN_R_BATTERY_UNKNOWN;\n}", "    return FS_CN_R_NONE;\n}", "test-ctrnand"),
    ("bat-range", "percent above 100 is not trusted", "src/core/ctrnand.c", "return p >= 0 && p <= 100;", "return p >= 0;", "test-ctrnand"),
    ("bat-range-low", "negative percent other than -1 is not trusted", "src/core/ctrnand.c", "return p >= 0 && p <= 100;", "return p <= 100;", "test-ctrnand"),
    # --- write-time re-check ---
    ("re-planned", "a plan that was not offerable is never written", "src/core/ctrnand.c", "if (dp.action != FS_CN_OFFER && dp.action != FS_CN_NEEDS_FORCE) {", "if (false) {", "test-ctrnand"),
    ("re-sd", "SD file re-checked right before the write", "src/core/ctrnand.c", "if (planned->sd.present != now->sd.present || memcmp(planned->sd.hash, now->sd.hash, FS_SHA256_SIZE) != 0 ||\n        planned->sd.size != now->sd.size) {", "if (false) {", "test-ctrnand"),
    ("re-sd-present", "re-check: SD file still present", "src/core/ctrnand.c", "if (planned->sd.present != now->sd.present || memcmp", "if (memcmp", "test-ctrnand"),
    ("re-sd-hash", "re-check: SD hash", "src/core/ctrnand.c", " || memcmp(planned->sd.hash, now->sd.hash, FS_SHA256_SIZE) != 0 ||\n        planned->sd.size", " ||\n        planned->sd.size", "test-ctrnand"),
    ("re-sd-size", "re-check: SD size", "src/core/ctrnand.c", " ||\n        planned->sd.size != now->sd.size) {", ") {", "test-ctrnand"),
    ("re-comp", "re-check: same component", "src/core/ctrnand.c", "if (planned->comp != now->comp || strcmp(planned->dest, now->dest) != 0) {", "if (strcmp(planned->dest, now->dest) != 0) {", "test-ctrnand"),
    ("re-dest", "re-check: same destination path", "src/core/ctrnand.c", "if (planned->comp != now->comp || strcmp(planned->dest, now->dest) != 0) {", "if (planned->comp != now->comp) {", "test-ctrnand"),
    # --- parent directory and read classification ---
    ("parent-base", "parent dir only for a whitelisted destination", "src/core/ctrnand.c", "    if (fs_cn_dest_check(comp, path) != FS_PATH_OK) {\n        return false;\n    }\n    const char *slash", "    if (comp > FS_CN_GM9 + 5) {\n        return false;\n    }\n    const char *slash", "test-ctrnand"),
    ("parent-root", "the root has no parent directory to create", "src/core/ctrnand.c", "if (len == 0 || len >= n) {", "if (len >= n) {", "test-ctrnand"),
    ("parent-room", "parent dir fits the buffer", "src/core/ctrnand.c", "if (len == 0 || len >= n) {", "if (len == 0 || n == 0) {", "test-ctrnand"),
    ("read-absent", "only 'not found' is absence", "src/core/ctrnand.c", "return open_result == FS_CN_RESULT_NOT_FOUND ? FS_CN_READ_ABSENT : FS_CN_READ_FAILED;", "return open_result == 0 || open_result >= 0xC0000000u ? FS_CN_READ_ABSENT : FS_CN_READ_FAILED;", "test-ctrnand"),
    ("read-hashed", "a file that opened but did not read through is a failure", "src/core/ctrnand.c", "return hashed_ok ? FS_CN_READ_OK : FS_CN_READ_FAILED;", "return (hashed_ok || true) ? FS_CN_READ_OK : FS_CN_READ_FAILED;", "test-ctrnand"),
    # --- NAND names are ASCII ---
    ("path-ascii", "CTRNAND paths are ASCII only", "src/core/paths.c", "if (*p >= 0x80) {", "if (false) {", "test-paths"),
    ("marker", "marker recogniser finds the text", "src/core/firm.c", "        if (memcmp(data + i, prefix, plen) == 0) {\n            return true;", "        if (false) {\n            return true;", "test-firm"),
    # --- config.c component mapping ---
    ("config-comp-luma", "config: Luma's key uses Luma's rule", "src/core/config.c", "fs_cn_comp cn_comp = (k->rules & R_BOOT_FIRM) ? FS_CN_LUMA : FS_CN_GM9;", "fs_cn_comp cn_comp = FS_CN_GM9;", "test-config"),
    ("config-comp-gm9", "config: the payload key uses GodMode9's rule", "src/core/config.c", "fs_cn_comp cn_comp = (k->rules & R_BOOT_FIRM) ? FS_CN_LUMA : FS_CN_GM9;", "fs_cn_comp cn_comp = FS_CN_LUMA;", "test-config"),
    ("wrap-nothing-dropped", "a long result is never cut silently", "src/core/ctrnand_text.c", "        if (k >= max_lines) {\n            return -1;\n        }\n        memcpy(lines[k], p, cut);", "        if (k >= max_lines) {\n            return k;\n        }\n        memcpy(lines[k], p, cut);", "test-ctrnand_text"),
    # --- the cards and the Y action (core/ui_view.c) ---
    ("view-note", "the card shows the CTRNAND line", "src/core/ui_view.c", "    } else if (on && has(c->ctrnand)) {", "    } else if (false) {", "test-ui_view"),
    ("view-err-first", "an error note wins over the CTRNAND line", "src/core/ui_view.c", "    if (on && c->status == FS_UV_ERROR) {\n        PUT(card->note, has(c->error)", "    if (false) {\n        PUT(card->note, has(c->error)", "test-ui_view"),
    ("view-sync-offered", "Y is enabled only when a file is offered", "src/core/ui_view.c", "m->action_enabled[FS_UI_ACT_SYNC_CTRNAND] = v->sync_offered;", "m->action_enabled[FS_UI_ACT_SYNC_CTRNAND] = true;", "test-ui_view"),
    ("view-sync-busy", "Y is off while an operation runs", "src/core/ui_view.c", "    if (m->page == 0 && !v->busy) {\n        m->action_enabled[FS_UI_ACT_SYNC_CTRNAND]", "    if (m->page == 0) {\n        m->action_enabled[FS_UI_ACT_SYNC_CTRNAND]", "test-ui_view"),
    ("post-mismatch-restore", "a mismatch after the swap with a replaced file means restore", "src/core/ctrnand.c", "return target_existed ? FS_CN_POST_RESTORE : FS_CN_POST_REMOVE_NEW;", "return target_existed ? FS_CN_POST_REMOVE_NEW : FS_CN_POST_REMOVE_NEW;", "test-ctrnand"),
    ("post-mismatch-remove", "a mismatch with nothing replaced removes the new file", "src/core/ctrnand.c", "return target_existed ? FS_CN_POST_RESTORE : FS_CN_POST_REMOVE_NEW;", "return target_existed ? FS_CN_POST_RESTORE : FS_CN_POST_RESTORE;", "test-ctrnand"),
    ("post-unknown", "a failed read-back never touches NAND", "src/core/ctrnand.c", "    if (!read_ok) {\n        return FS_CN_POST_UNKNOWN;\n    }\n    if (hash_equal) {", "    if (!read_ok && !hash_equal) {\n        return FS_CN_POST_UNKNOWN;\n    }\n    if (hash_equal) {", "test-ctrnand"),
    ("free-tmp-added", "the .tmp's room is added back to the free space", "src/core/ctrnand.c", "    return sat_add(free_bytes, tmp_size);", "    return free_bytes + (tmp_size - tmp_size);", "test-ctrnand"),
    ("hint-no-bak", "no .bak is named when none exists", "src/core/ctrnand_text.c", "    case FS_CN_HINT_BAD_AT_DEST_NO_BAK:\n        snprintf(out, cap,\n                 FS_TR(lang, \"nand:%s holds a file that does not match the SD file; there was no file before", "    case FS_CN_HINT_BAD_AT_DEST_NO_BAK:\n        snprintf(out, cap,\n                 FS_TR(lang, \"nand:%s.bak holds a file that does not match the SD file; there was no file before", "test-ctrnand_text"),
    ("hint-tmp", "a stranded swap names the .tmp too", "src/core/ctrnand_text.c", "the verified new one nand:%s.tmp. With GodMode9 rename 1:%s.bak (or 1:%s.tmp) to 1:%s.", "the verified new one is kept. With GodMode9 rename 1:%s.bak (or 1:%s.bak) to 1:%s.", "test-ctrnand_text"),
    ("txt-nobackup-line", "no .bak is promised when CTRNAND has no file", "src/core/ctrnand_text.c", "    } else if (!c->ctr_present) {", "    } else if (false) {", "test-ctrnand_text"),
    ("txt-dry-detail", "a dry run's note (a folder to create) is shown", "src/core/ctrnand_text.c", "if (r[i].outcome == FS_CN_O_DRY_OK && r[i].detail != NULL", "if (false && r[i].detail != NULL", "test-ctrnand_text"),
    ("txt-dry-line", "the confirmation says it is a dry run", "src/core/ctrnand_text.c", "    if (c->dry_run) {", "    if (false) {", "test-ctrnand_text"),
    ("plan-dest", "the plan writes the configured destination, not a default", "src/core/luma_install.c", 'snprintf(s->dest, sizeof(s->dest), "%s", fi->dest);', 'snprintf(s->dest, sizeof(s->dest), "%s", fs_luma_file_rel((fs_luma_file)f));', "test-luma_install"),
    ("logtail-skip", "the merged tail drops the oldest lines, not the newest", "src/core/logrot.c", "int skip = total > max ? total - max : 0;", "int skip = 0;", "test-logrot"),
    ("audit-spec", "EN and ES of a message take the same printf arguments", "src/zip_reader.c", "(libarchive %d: %s). La descarga", "(libarchive %d). La descarga", "audit-strings"),
    ("io-no-stale", "a reason without a system call prints no errno", "src/core/ioreason.c", 'snprintf(out, outlen, "%s", FS_TR(lang, "short read", "lectura incompleta"));', 'snprintf(out, outlen, "errno %d", f->err);', "test-ioreason"),
    ("audit-order", "a swapped %s/%d pair between EN and ES is flagged", "src/zip_reader.c", "entrada %zu (libarchive %d: %s)", "entrada %zu (libarchive %s: %d)", "audit-strings"),
    ("audit-pct", "a lost %% between EN and ES is flagged", "src/main.c", "batería %d %% por debajo del mínimo %d %%", "batería %d %% por debajo del mínimo %d %", "audit-strings"),
    ("map-dest", "the config's boot.3dsx path is what the plan input gets", "src/core/luma_install.c", "[FS_LUMA_FILE_3DSX] = {cfg->luma.boot3dsx_path,", "[FS_LUMA_FILE_3DSX] = {cfg->luma.cacert_path,", "test-luma_install"),
    ("logtail-wanted", "the old log is read only for the lines the current one left free", "src/core/logrot.c", "? max - n_cur : 0;", "? max : 0;", "test-logrot"),
    ("cn-map-dest", "the Luma CTRNAND destination comes from the config, not a constant", "src/core/ctrnand.c", "cfg->luma.sd_path, cfg->luma.ctrnand_path,", "cfg->luma.sd_path, cfg->luma.sd_path,", "test-ctrnand"),
    ("map-cacert-wanted", "cacert's wanted flag is update_cacert", "src/core/luma_install.c", "[FS_LUMA_FILE_CACERT] = {cfg->luma.cacert_path, cfg->luma.update_cacert}", "[FS_LUMA_FILE_CACERT] = {cfg->luma.cacert_path, cfg->luma.update_boot3dsx}", "test-luma_install"),
    ("map-firm-wanted", "boot.firm is wanted whatever the optional flags say", "src/core/luma_install.c", "[FS_LUMA_FILE_FIRM] = {cfg->luma.sd_path, true}", "[FS_LUMA_FILE_FIRM] = {cfg->luma.sd_path, cfg->luma.update_cacert}", "test-luma_install"),
    ("cn-map-gm9-sync", "the GodMode9 CTRNAND sync flag is its own key", "src/core/ctrnand.c", "cfg->gm9.ctrnand_payload_path, cfg->gm9.ctrnand_payload_sync}", "cfg->gm9.ctrnand_payload_path, cfg->luma.ctrnand_sync}", "test-ctrnand"),
    ("gm9-map-payload", "the GodMode9 payload destination is sd_payload_path", "src/core/gm9_install.c", 'cfg->gm9.sd_payload_path);', 'cfg->gm9.gm9_folder_path);', "test-gm9_install"),
    ("gm9-map-folder", "the gm9/ folder destination is gm9_folder_path", "src/core/gm9_install.c", '"%s", cfg->gm9.gm9_folder_path);', '"%s", cfg->gm9.sd_payload_path);', "test-gm9_install"),
    ("gm9-map-wanted", "update_gm9_folder switches the folder", "src/core/gm9_install.c", "in->folder_wanted = cfg->gm9.update_gm9_folder;", "in->folder_wanted = true;", "test-gm9_install"),
    ("msg-keep-end", "a shortened path keeps its end (the file name)", "src/core/msgfmt.c", "strcpy(out + head + 3, path + start);", "strcpy(out + head + 3, path + head);", "test-msgfmt"),
    ("msg-old-file", "the STOPPED text names the old file (bak), not the path", "src/core/msgfmt.c", "p, t, p, b);", "p, t, p, t);", "test-msgfmt"),
    ("msg-show-once", "a long error is shown once per message, not on every action", "src/core/msgfmt.c", "&& seq != shown_seq;", "&& (seq != shown_seq || seq == shown_seq);", "test-msgfmt"),
    ("audit-count", "an FS_TR call the parser cannot read fails the audit", "src/zip_reader.c", '"El zip no se puede abrir (libarchive %d: %s)."', 'es_text', "audit-strings"),
    ("audit-lone-pct", "a lone % in a message fails the audit", "src/zip_reader.c", "La descarga puede estar dañada", "La descarga 100 % dañada", "audit-strings"),
    ("msg-log-hint", "the STOPPED text points to log.txt for the full paths", "src/core/msgfmt.c", " Old file: %s. Full paths: log.txt.\"", " Old file: %s.\"", "test-msgfmt"),
    ("msg-log-full", "the STOPPED log line carries the full path first", "src/core/msgfmt.c", "ERROR: restoring %s failed;", "ERROR: restoring failed;", "test-msgfmt"),
    ("msg-stopped-raw", "a STOPPED text is shown as it is, not wrapped again", "src/core/msgfmt.c", 'strncmp(why, "STOPPED:", 8) == 0 ||', 'false ||', "test-msgfmt"),
    ("msg-same-form", "path and path.tmp are shown in one shortened form", "src/core/msgfmt.c", "strlen(path + bl) <= 8", "strlen(path + bl) <= 0", "test-msgfmt"),
    ("msg-utf8-head", "a shortened path is not cut inside a UTF-8 character", "src/core/msgfmt.c", "while (head > 0 && IS_CONT(path[head])) {", "while (0) {", "test-msgfmt"),
    ("msg-tiny-cap", "a tiny buffer gets just the dots", "src/core/msgfmt.c", "if (cap < 16) {", "if (cap < 1) {", "test-msgfmt"),
    ("audit-define-count", "the call count and the parsed pairs come from the same text", "tools/audit-strings.py", "calls += len(CALL.findall(text))", "calls += len(CALL.findall(text)) - 1", "audit-strings"),
    ("audit-space", "FS_TR followed by a space is still found", "tools/audit-strings.py", "CALL = re.compile(r'\\bFS_TR\\s*\\(')", "CALL = re.compile(r'\\bFS_TR\\(')", "audit-strings"),
    ("logline-utf8", "a cut log line is cut at a character boundary", "src/core/logrot.c", "while (cut > 0 && (((unsigned char)buf[cut]) & 0xC0u) == 0x80u) {", "while (0) {", "test-logrot"),
    ("msg-of-suffix", "only a short suffix keeps the shortened base", "src/core/msgfmt.c", "strlen(path + bl) <= 8", "strlen(path + bl) <= 800", "test-msgfmt"),
    ("msg-of-base", "a path that does not start with the base is shortened on its own", "src/core/msgfmt.c", "strncmp(path, base, bl) == 0 &&", "", "test-msgfmt"),
    # --- state ---
    ("state-replace", "state: the same path is replaced, not duplicated", "src/core/state.c", "if (strcmp(c->files[i].path, path) == 0) {\n            memcpy(c->files[i].sha256", "if (false) {\n            memcpy(c->files[i].sha256", "test-state"),
    # --- texts ---
    ("txt-force-fit", "a force reason that does not fit is never silently dropped", "src/core/ctrnand_text.c", "    return strcmp(joined, want) == 0 ? k : -1;", "    return (strcmp(joined, want) == 0 || k >= 0) ? k : -1;", "test-ctrnand_text"),
    ("txt-force-mask", "no empty or unknown force mask", "src/core/ctrnand_text.c", "if (mask == 0 || (mask & ~FS_CN_FORCE_ALL) != 0) {", "if (false) {", "test-ctrnand_text"),
    ("txt-force-unknown", "no force bit that does not exist", "src/core/ctrnand_text.c", "if (mask == 0 || (mask & ~FS_CN_FORCE_ALL) != 0) {", "if (mask == 0) {", "test-ctrnand_text"),
    ("txt-restore-loud", "a failed restore names the files and the way back", "src/core/ctrnand_text.c", "        } else if (o == FS_CN_O_FAILED_RESTORE_FAILED) {\n            char hint[420];", "        } else if (false) {\n            char hint[420];", "test-ctrnand_text"),
    ("txt-restored", "a restored failure says so", "src/core/ctrnand_text.c", "        if (o == FS_CN_O_FAILED_RESTORED) {", "        if (false) {", "test-ctrnand_text"),
    ("txt-written-count", "restored or failed files are not counted as written", "src/core/ctrnand_text.c", "if (r[i].outcome == FS_CN_O_WRITTEN || r[i].outcome == FS_CN_O_DRY_OK) {", "if (r[i].outcome != FS_CN_O_NOT_RUN) {", "test-ctrnand_text"),
    ("re-ctr-state", "CTRNAND file state re-checked right before the write", "src/core/ctrnand.c", "if (planned->ctr.read != now->ctr.read) {", "if (false) {", "test-ctrnand"),
    ("re-ctr-hash", "CTRNAND hash re-checked right before the write", "src/core/ctrnand.c", "(memcmp(planned->ctr.hash, now->ctr.hash, FS_SHA256_SIZE) != 0 || planned->ctr.size != now->ctr.size)) {", "false) {", "test-ctrnand"),
    ("re-ctr-size", "CTRNAND size re-checked right before the write", "src/core/ctrnand.c", " || planned->ctr.size != now->ctr.size)) {", ")) {", "test-ctrnand"),
    ("re-forced", "a needed force must be confirmed", "src/core/ctrnand.c", "if (dn.action == FS_CN_NEEDS_FORCE && forced && (dn.force_mask & ~dp.force_mask) == 0) {", "if (dn.action == FS_CN_NEEDS_FORCE && (forced || true) && (dn.force_mask & ~dp.force_mask) == 0) {", "test-ctrnand"),
    ("re-new-reason", "no new force reason slips in after the confirmation", "src/core/ctrnand.c", " && (dn.force_mask & ~dp.force_mask) == 0) {", ") {", "test-ctrnand"),
    ("re-now", "the decision is recomputed at write time", "src/core/ctrnand.c", "    fs_cn_decision dn = fs_cn_decide(now);\n    if (dn.action == FS_CN_OFFER) {", "    fs_cn_decision dn = dp;\n    if (dn.action == FS_CN_OFFER) {", "test-ctrnand"),
    # --- state ---
    ("state-whitelist", "state records only whitelisted CTRNAND paths", "src/core/state.c", "if (fs_path_check_ctrnand(path) != FS_PATH_OK) {\n        return false;\n    }\n    for (size_t i = 0; i < c->nfiles; i++) {", "for (size_t i = 0; i < c->nfiles; i++) {", "test-state"),
    # --- check progress (core/check_progress.c) ---
    ("cp-clamp", "bar permille is capped at 1000", "src/core/check_progress.c",
     "    if (done >= total)\n        return 1000;\n", "", "test-check_progress"),
    ("cp-total", "bar permille is 0 when total <= 0 (no division by zero)", "src/core/check_progress.c",
     "if (total <= 0 || done <= 0)", "if (done <= 0)", "test-check_progress"),
    ("cp-phases", "spinner phase is 0 when phases <= 0 (no modulo by zero)", "src/core/check_progress.c",
     "    if (phases <= 0)\n        return 0;\n", "", "test-check_progress"),
    ("cp-utf8", "a cut label never ends inside a UTF-8 character", "src/core/check_progress.c",
     "if (cut < len && ((unsigned char)full[cut] & 0xC0) == 0x80)", "if (false)", "test-check_progress"),
    # --- bundled UI font (src/core/ui_font.c) ---
    ("font-qmark", "'?' counts as a glyph the font has (mkbcfnt's alternate glyph is the '?' one)", "src/core/ui_font.c",
     "return cp == ' ' || cp == '?' || index != alter;", "return cp == ' ' || index != alter;", "test-ui_font"),
    ("font-missing", "a character the font lacks (the alternate glyph) still counts as missing", "src/core/ui_font.c",
     "return cp == ' ' || cp == '?' || index != alter;", "return cp == ' ' || cp == '?' || index != alter || index == alter;", "test-ui_font"),
]


def run(cmd):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")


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
