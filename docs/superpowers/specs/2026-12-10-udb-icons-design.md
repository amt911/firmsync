# Universal-DB icons in the browser — design

Date: 2026-12-10. Roadmap item 4. Approach chosen by the user ("4A") among three the agent laid out.

## Intent

When the user searches Universal-DB from FirmSync, each result shows only text. The user wants to see each app's icon, as
Universal-Updater does, so they can recognise the app at a glance. The icons must look sharp: the user has already said the
app's graphics look too pixelated (roadmap item 6).

## What Universal-DB publishes (verified 2026-12-10)

- `https://db.universal-team.net/unistore/universal-db-info.json`: a small JSON with `revision` (6953 that day) and
  `sheetURL`, a list of two sprite sheets.
- The two sheets are in citro2d's own `.t3x` format, LZ11-compressed, RGBA8 (format 0), with no mipmaps:
  - `universal-db-0.t3x`: 1 303 189 bytes, a 1024×1024 texture, 400 sub-images;
  - `universal-db-1.t3x`: 167 429 bytes, a 512×512 texture, 65 sub-images.
- The app icons are at most 48×48 (most are 48×48; a few are 32×32 or 48 wide and shorter). Sheet 0's sub-image 0 is the
  400×214 top-screen background, which no app uses: `icon_index` starts at 1.
- `data/full.json`, which the browser already downloads, gives each entry a global `icon_index`:
  - sheet 0 holds indexes 0–399;
  - sheet 1 holds `icon_index − 400`, that is, past sheet 0's sub-image count.

  All 456 entries present in both files matched Universal-Updater's `.unistore` (`sheet_index`, `icon_index`). Eight
  `full.json` entries have no `icon_index`.
- `full.json` also gives each entry a `color` (`#rrggbb`).

## Goals

- **Each result row shows the app's icon**, at 24×24: exactly half size, so the 2:1 reduction stays clean.
- **The entry screen shows the icon at 48×48, 1:1.** This is the screen with Yes = add to `apps.ini` and install.
- **A placeholder when there is no icon:** a rounded tile in the entry's `color`, with the title's first letter in the
  bundled font. It is used when:
  - the entry has no `icon_index`;
  - the sheets are not downloaded yet, failed to download, or were refused;
  - there is not enough memory;
  - the index is out of range.

  The browser always works, with or without icons.
- **The sheets are downloaded only when Universal-DB changes them:**
  - When the browser opens (it already fetches `full.json`), FirmSync also fetches `universal-db-info.json` (about 1 KB).
  - The sheets are downloaded only when its `revision` differs from the one recorded with the sheets on the SD, or when a
    sheet is missing or invalid.
  - That is about 1.5 MB once per Universal-DB update, not per search.

## Constraints and safety

- **Where the sheets go:** `sdmc:/3ds/firmsync/udb/universal-db-<n>.t3x`, plus a small `sdmc:/3ds/firmsync/udb/sheets.json`
  with the revision and each sheet's SHA-256. Everything is written through `fs_safe_write`. Nothing else is written.
  - **Not in `state.json`:** its strict reader would make every older FirmSync refuse the file (FINDINGS: "A new optional
    key in state.json locks out older FirmSync versions").
- **Downloads are untrusted until validated:**
  - TLS verification is on, as always.
  - Only URLs under `https://db.universal-team.net/unistore/` are accepted, at most 4 sheets, each at most 4 MiB.
  - A sheet is checked by a pure, host-tested parser (`src/core/t3x.c`) before it is written or loaded:
    - the header size;
    - 1–1024 sub-images;
    - texture sides 8–1024 and a power of two;
    - a known format, and no mipmaps;
    - each sub-image at most 64×64 and inside the texture;
    - the compression header's type, and its output size equal to the texture's size.

    A sheet that fails a check is not used. The reason is logged, and the browser shows placeholders.
  - **The decompression itself is libctru's, and it is not safe on hostile input by itself.** Checked on 2026-12-10, in
    libctru v2.7.1 `libctru/source/util/decompress/decompress.c` as called by citro3d v1.7.1 `source/tex3ds.c:144`/`:189`:
    - **Bounded:** writes are capped at the output buffer's size (`len` is clipped to what is left), and reads stop at the
      end of the input (`buffer_get` on a memory buffer).
    - **Not checked:** an LZ11 back-reference may reach further back than the bytes already written. `iov_sub`
      (`:257-274`) has only an `assert`, so a crafted sheet can crash the app or copy memory from before the buffer into
      the texture.

    So `fs_t3x_check` walks the whole compressed stream itself before libctru ever sees it:
    - only LZ11 (type `0x11`) is accepted;
    - the size in the stream's header must equal the texture's size;
    - every back-reference must stay within the bytes produced so far;
    - the input must never be read past its end;
    - the output must be exactly the texture's size.

    The bytes that were checked are the bytes that are loaded (`C2D_SpriteSheetLoadFromMem`), never the file a second
    time.
- **Memory:** the textures take about 5 MB of linear memory (4 MB + 1 MB).
  - They are loaded only while the browser is open: `linearSpaceFree()` is checked first, and placeholders are used if
    there is not enough.
  - They are freed when the browser closes, after the GPU has finished the last frame (the `fs_ui_exit` lesson in
    `docs/FINDINGS.md`).
- **Network:** one more small request per browser open; the sheets only when the revision changes. The rate-limit rules
  are unchanged.
- **Language:** every new string exists in EN and ES.

## Approaches (the user chose A)

- **A — Universal-DB's own sprite sheets (chosen).** These are the same files Universal-Updater uses. There are two of
  them, citro2d loads them natively, the icons are crisp, and the only cost is one download per Universal-DB update.
- **B — each app's PNG from its `icon` URL.** This means one request per app, hosts of every kind, and a new PNG decoder
  to vendor. Rejected: more network, more attack surface.
- **C — a coloured tile with the initial, no downloads.** It is free but shows no real icon. Kept as A's placeholder.

## Non-goals

- Icons on the Apps page for apps that did not come from Universal-DB. That could be a follow-up.
- Animated icons, and the DS sheet (`.tdx`).
- Refreshing the sheets outside the browser.

## Left to the builder

- The exact position of the icon in the row and on the entry screen, within the "A · Noche" style.
- The layout of `sheets.json`.
- Retry behaviour after a failed sheet download. The default is to try again at the next browser open.
