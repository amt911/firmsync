# FirmSync's Universal-DB entry (prepared, NOT submitted)

`firmsync.json` is the draft of FirmSync's entry for [Universal-DB](https://db.universal-team.net) (Universal-Updater's
database). **Nobody has opened anything in their repository**: submitting it is the maintainer's decision.

## Before submitting (requirements, in this order)

1. **REQUIRED — a test on a real 3DS.** Universal-DB's rules demand tests on original hardware; an emulator such as Azahar is not enough.
   Do not submit it until you have tested FirmSync on your console (see [`docs/TESTING.md`](../TESTING.md)).
2. **You write the text of the PR or issue.** Their policy forbids using an LLM to write the descriptions of PRs and
   issues. It also forbids using an LLM to generate code or other assets *of Universal-DB itself*: this `firmsync.json` was
   written by an assistant, so **rewrite it by hand** (it is 7 lines) and do not copy the file as it is.
3. **Declare the use of an LLM as `"yes"`** (`llm_generation`). FirmSync has commits attributed to Claude, so `"minor"` is not
   valid: that category requires that no commit is attributed to an LLM. A wrong declaration can get the app removed.
4. Check that there is a published release with `FirmSync.3dsx` and `FirmSync.cia` (Universal-DB reads the downloads from GitHub Releases).

## What the entry holds

| Field | Value | Where it comes from |
| --- | --- | --- |
| `github` | `amt911/firmsync` | the repository; their script fills in the rest (title, author, description, licence, version, downloads) from the GitHub API |
| `systems` | `["3DS"]` | 3DS only |
| `categories` | `["utility"]` | a tool |
| `unique_ids` | `[1006871]` | `APP_UNIQUE_ID` 0xF5D17 in the `Makefile` (the CIA's unique ID) |
| `llm_generation` | `"yes"` | the LLM rule above |
| `icon` | `resources/icon.png` (48x48) | GitHub raw URL |
| `image` | `resources/banner.png` (256x128) | GitHub raw URL |

The `raw.githubusercontent.com/.../main/resources/...` URLs point to the repository's `main`, so they only work once those
files are in `main`.

## How to submit it (two ways)

- **An issue** requesting the app in `Universal-Team/db`, with the template they offer; it is the shortest way.
- **A pull request** that adds `source/apps/firmsync.json` (the file is named after the title, in lower case) with the JSON, after
  forking the repository. Follow their `CONTRIBUTING.md`.

Sources: `CONTRIBUTING.md` and `README.md` of `Universal-Team/db`; the exact quotes are in `docs/FACTS.md` § Universal-DB entry.

The `llm_generation` field and its values (`no`, `minor`, `yes`) were checked against current entries of `Universal-Team/db`
(`source/apps/universal-updater.json:14`, `3dbbs.json:9`); see `docs/FACTS.md`.
