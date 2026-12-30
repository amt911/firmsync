# FirmSync

A homebrew app for the Nintendo 3DS that keeps the console's custom firmware up to date, from the console itself.

> **Warning:** FirmSync writes to the SD card and, if you ask it to, to the console's **NAND**. It is used on the author's own
> consoles, but not every feature has been tried on real hardware: back up your NAND (see
> [Safety](#safety-before-writing-anything)) and always start with `dry_run = true`. GPLv3 software, with **no warranty at all**.

## What it does and what it does not

It does:

- Check the latest version of **Luma3DS** and **GodMode9** (GitHub) and show it to you; it **never downloads anything, nor writes to the NAND
  or to installed files, unless you press a button and confirm**. On start-up it only creates `config.ini` and `log.txt` in `sdmc:/3ds/firmsync/`.
- Install **Luma3DS** on the SD (`boot.firm`, `boot.3dsx`, `config/ssl/cacert.pem`) and **sync it with CTRNAND**
  (`nand:/boot.firm`), so that the console also boots without an SD card.
- Update **GodMode9**: its `.firm` payload and the `gm9/` folder, without touching your scripts or the files you have changed.
- Install and update other homebrew apps (`.3dsx` or `.cia`) from a list of yours (`apps.ini`), with a **Universal-DB** browser.
- Update itself.
- Verify everything: TLS with its own certificates, SHA-256 when the site gives it, the structure of the FIRM, and every written file is
  read back and its hash compared. Every file that is replaced leaves a `.bak` copy.

It does not:

- Install Luma3DS or a CFW from scratch (you need a 3DS with a Luma that boots), or write to the NAND itself anything other than Luma's
  `boot.firm` and the GodMode9 payload in `/rw/luma/payloads/`. Installing a CIA (an app, or FirmSync's own update) goes through the system
  installer, which adds its ticket to the NAND's `ticket.db`: back up your NAND first.
- Use the network before you press a button, with one exception: on start-up it asks GitHub for FirmSync's own latest version. After a
  button it queries the release APIs and downloads the release's files. It sends no personal data.
- Back up the NAND (GodMode9 does that, see Safety).
- Write outside the allowed paths: any such write is refused, whatever the configuration says.

## Install

Download one of these files from the [releases page](../../releases) (the release lists the SHA-256 of both):

- **`FirmSync.3dsx`**: copy it to `sdmc:/3ds/` (or to `sdmc:/3ds/firmsync/`) and open it from the Homebrew Launcher.
- **`FirmSync.cia`**: install it with FBI or another installer; it appears in the HOME menu.

## First start

1. Open FirmSync. It creates `sdmc:/3ds/firmsync/config.ini` with the default values, and `log.txt`.
2. The app is in English. Press **R** (or touch `EN | ES`) for Spanish; the choice is saved in `config.ini`.
3. Set **`dry_run = true`** in `config.ini` for the first try: everything is done except the last step of each write.
4. Press **A** to check versions. Nothing is installed yet.
5. **X** installs the new version of Luma3DS; **Y** syncs CTRNAND with the SD. Each action asks first.

## The buttons

| Button | What it does |
| --- | --- |
| **A** | Checks Luma3DS, GodMode9 and your apps. |
| **X** | Downloads and installs the checked version on the SD (Luma3DS), or the selected app. In the question before an update, **X** shows what's new: the author's notes for that version. |
| **Y** | Syncs CTRNAND with the SD (Luma and the GodMode9 payload). On the Apps page, searches Universal-DB if you have turned it on. |
| **L** | Installs GodMode9 on the SD. On the Apps page, updates every installed app that has an update; when none has, installs everything in `apps.ini` that is missing. Apps marked `Version unknown` are updated one by one, with **X**. |
| **R** | Changes the language, EN / ES. |
| **SELECT** | Shows the log (`log.txt`). |
| **B** | Back or cancel. On the Apps page, removes the selected app from the list (it stays installed). |

Every button can also be touched with the stylus.

## Menu sounds

They play when you move, accept, go back, and when something ends in an error. Turn them on and off with the note button (♪) in the
bottom bar: green, on; grey, off. The choice is saved in `config.ini` (`sound`).

The console can only play them if `sdmc:/3ds/dspfirm.cdc` exists, a file many homebrew apps also use. If you do not have it, create it
once: open the Rosalina menu (L + down + SELECT), enter *Miscellaneous options* and choose *Dump DSP firmware*. Without that file
FirmSync works just the same, silently, and says so in `log.txt`.

A FirmSync version older than the sounds does not know the `sound` key and refuses `config.ini`: if you go back to one, delete that line.

## `config.ini`

It is in `sdmc:/3ds/firmsync/config.ini`. Anything missing takes its default value. A badly written line is not ignored: the app says
the file, the line and what to correct, and does nothing until you fix it. Paths are validated on load and again before each
write.

```ini
[general]
language = en                 ; en | es
include_prereleases = false   ; true: accept GitHub prereleases
min_battery_percent = 20      ; 0-100: below it, no NAND writes (unless charging)
dry_run = false               ; true: rehearsal, see below
sound = true                  ; menu sounds (they need sdmc:/3ds/dspfirm.cdc)

[luma]
enabled = true
sd_path = sdmc:/boot.firm                   ; must end in .firm
ctrnand_sync = true                         ; sync with CTRNAND
ctrnand_path = /boot.firm                   ; can only be /boot.firm
update_boot3dsx = true
boot3dsx_path = sdmc:/boot.3dsx
update_cacert = true
cacert_path = sdmc:/config/ssl/cacert.pem

[godmode9]
enabled = true
sd_payload_path = sdmc:/luma/payloads/GodMode9.firm   ; must end in .firm
update_gm9_folder = true
gm9_folder_path = sdmc:/gm9
ctrnand_payload_sync = true
ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm  ; a .firm inside /rw/luma/

[apps]
universal_db_browser = false  ; true: turns the Universal-DB browser on
```

Notes:

- You can **rename** the payloads (for example `start_GodMode9.firm` or `x_GodMode9.firm`)
  and move `sd_path` or `gm9_folder_path`. FirmSync writes exactly where the file says, and nowhere else.
- These are refused: a path with `..`, a NAND path in an SD key (and the other way round), two keys that point to the same file, and a
  destination outside the allowed list (`/boot.firm` and `.firm` files inside `/rw/luma/`).
- On the NAND, FirmSync **never** writes outside that list, even if `config.ini` says otherwise.

## GitHub requests and token (optional)

FirmSync asks GitHub which versions exist. Without an account, GitHub allows **60 requests per hour** for your whole network, all your
consoles together. With a token from a free account it is **5,000 per hour**. The touch screen shows how many you have left.

| What you do | Requests |
|---|---|
| Open FirmSync (it looks for its own update) | 1 |
| Check with **A** | 1 for Luma3DS, 1 for GodMode9 and 1 for each GitHub app in `apps.ini` |
| Add a GitHub app from the browser, or choose between several files | 1 |
| Download and install | 0 |

Nothing breaks if you reach the limit: FirmSync says at what time it is renewed.

### Create the token

1. Sign in to GitHub and open <https://github.com/settings/personal-access-tokens/new> (or *Settings → Developer settings →
   Personal access tokens → Fine-grained tokens → Generate new token*).
2. **Token name**: anything, for example `FirmSync`. **Expiration**: a year at most.
3. **Repository access**: leave **Public repositories**. **Do not add any permission**: FirmSync only reads what is public.
4. Press **Generate token** and copy the text (it starts with `github_pat_`). GitHub shows it only that once.

### Put it on the console

1. On the PC, create a text file called `github-token.txt` that holds **only the token**, on one line, with no quotes or anything else.
   On Windows, make sure it is not called `github-token.txt.txt`.
2. Copy it to the SD, as `sdmc:/3ds/firmsync/github-token.txt`.
3. Open FirmSync (close it first if it was open) and press **A**: about 5,000 requests should be left, at the bottom.

You can use the same file on all your consoles; they share the 5,000. To stop using it, delete the file.

### If it does not work

| `log.txt` says | What to do |
|---|---|
| `GitHub: using the token of …` | It was read correctly |
| `… does not hold a token …` | There is something else in the file, or it is cut short: leave only the token |
| `GitHub does not accept the token …` | It has expired, was revoked or was copied wrongly: create another |
| Nothing about the token | The file is not in that folder or has another name |

With a token that does not work, FirmSync warns you and goes on without it, with the usual 60.

**Security:** the file is stored **unencrypted** on the SD, and anyone who has the card can read it. That is why it must have no permissions.
If you lose the SD, delete the token at <https://github.com/settings/personal-access-tokens>. Do not share it or upload it anywhere. FirmSync
sends it only to `api.github.com`, and never changes it or writes it to `log.txt`.

## `apps.ini`: your other apps

Copy [`docs/apps.ini`](docs/apps.ini) to `sdmc:/3ds/firmsync/apps.ini` and keep the apps you want. One `[Name]` section per
app, with `repo` (required), where its versions come from: `owner/name` or `https://github.com/owner/name`,
`https://codeberg.org/...`, `https://gitlab.com/...` or `https://db.universal-team.net/3ds/<name>`. Optional: `asset`, `path`,
`format = 3dsx | cia | zip | both`, `cia_asset`, `zip_asset`, `payload`, `only_cia`, `keep`, `enabled`. Any other address, `http://` or one
with a `?` is refused.

- On the **Apps** page (D-pad left/right, or touch the tab): **A** checks, **X** installs or updates the selected app
  (it asks first, showing the file, the path and the SHA-256).
- A **CIA** is validated before the system installer gets it: 64 MiB at most, ordinary applications only, its contents
  checked against its TMD. If that version is already installed, FirmSync asks again before removing and reinstalling it.
- **Extras** (optional): whatever you put in `sdmc:/3ds/firmsync/extras/<app name>/` is copied along with the app, mirroring the root
  of the SD (`extras/Anemone3DS/3ds/Anemone3DS/config.json` goes to `sdmc:/3ds/Anemone3DS/config.json`). Installing writes all of it, and
  what it replaces leaves a `.bak`; updating writes only what is missing, and if a different file is already there the new one goes next to it as
  `<file>.new`. Under `gm9/` nothing is ever replaced. `boot.firm`, `boot.3dsx`, `luma/config.ini`,
  `luma/payloads/` and `3ds/firmsync/` are never written. Limits per app: 64 files, 4 MiB each, 16 MiB in total.

- **Kept settings** (`keep = path, path/` in the app's section, paths from the root of the SD; a final `/` is a folder):
  FirmSync saves those files in `extras/<app>/` and puts them back, both ways, after each check and right after
  installing or updating the app (installed apps only, no network). If only one side changed, the new one wins; if both did, or
  there is no record, it asks once per app: **A** use the saved ones, **X** keep this console's, **B** later (writes
  nothing). Whatever is replaced is kept as `.bak`; deleting a file is not synced. Copy `extras/` and `apps.ini` to another
  console to take your settings with you. Test steps in [`docs/TESTING.md`](docs/TESTING.md).

- **Apps in a `.zip`** (`format = zip`, `zip_asset`, by default `*.zip`; a `.7z` works too): for releases that bring a CIA and files for the SD
  in one zip, such as Nimbus (`cias/nimbus.cia` and `3ds/nimbus/update/...`). The zip is downloaded to memory (16 MiB at most), its
  size is checked, and its SHA-256 when the site gives it, and **every** name is looked at before a single byte is extracted: a path with
  `..`, an absolute one, one with `\` or `:`, two entries with the same name, or a file that is also a folder make the whole zip refused. Only
  **one** `.cia` per zip is accepted (with more than one it is refused, never chosen). The CIA is extracted to `tmp/`, validated like any other
  and handed to the system installer; the other files go to the root of the SD with the same rules as the extras
  (480 files, 8 MiB each, 32 MiB in total; never `boot.firm`, `luma/config.ini`, `3ds/firmsync/`...). A file that
  FirmSync wrote and you have not touched is replaced, leaving a `.bak`; one you changed, or that was there before, stays, and the new one
  goes to `<file>.new`. Under `gm9/` nothing is ever replaced. `state.json` keeps the hash of each file written (up to 1024 across all
  the apps). `format = zip` does not accept `asset`, `path` or `cia_asset`, and `zip_asset` is not valid with another format.
- **Only the CIA of a zip** (`only_cia = true`, only with `format = zip`): the other files are not copied to the SD. It is meant for mGBA, which puts
  everything in a folder named after the version: without this, each version would leave another folder on the SD. It cannot be combined with `payload`. If the
  app was already installed with its files, they stay on the SD and FirmSync stops tracking them. Versions before v0.12.0 do not know this key and refuse the whole `apps.ini`.
- **Programs that Luma starts** (`payload = <file>.firm`, only with `format = zip`): for open_agb_firm (GBA games), whose
  release is a `.7z` with the `.firm` and its game database. The `.firm` goes to `sdmc:/luma/payloads/`, **on the SD only, never on
  CTRNAND**, and only if it is a valid FIRM; if a different one with that name was there, it is kept as `.bak`. The archive's loose texts
  (licences, readme) are not copied. To use it, hold **START** while the console boots: with more than one payload (GodMode9 and this one) Luma
  shows a menu; with only one, it starts it directly. GitHub does not give the SHA-256 of this release: the question warns that only the size is checked.
- **Several files that match** (for example `ftpd.cia` and `ftpd-classic.cia`): FirmSync **does not choose**. The app shows
  `Choose a file first…` and **X** opens a list on the bottom screen (touch or **A** marks, **START** or **OK** saves, **B**
  cancels). The first marked file becomes the section's `asset`, `cia_asset` or `zip_asset`; each other one is added as a
  section of its own (`[ftpd-classic]`), and `apps.ini` is saved with the safe write. **L** (update all, or install what is missing) skips
  those apps and leaves a line in the log. Two sections of the same repository (if one installs a CIA or a zip) must each name
  their exact file, without `*`; and if a CIA has the title ID of another section, it is not installed (it would replace that app).

### Universal-DB browser

Off by default: touch the `Universal-DB: off` switch on the Apps page (or set `universal_db_browser = true`). With it on,
**Y** opens the keyboard: type part of the name, the author or the identifier and the list appears (only 3DS apps with a `.3dsx` or a
`.cia`). **A** opens the app's details; **Yes (A)** adds the app to `apps.ini` and goes on to the install question. Removing an app from the
list does not uninstall it. The list (about 2.3 MB) is downloaded when you search and freed when you leave.

## The three write flows

### Luma3DS on the SD (X)

Downloads the Luma3DS release, validates each file (the whole FIRM, 3DSX, PEM) and asks once (twice if it is older than the
current one, the same version with a different file, or a tag it cannot understand). It writes `boot.3dsx`, `config/ssl/cacert.pem` and,
**last**, `boot.firm`, each with its `.bak`. An SD `boot.firm` that is not Luma is refused unless you force it. Identical
files are skipped.

### GodMode9 on the SD (L)

**L** downloads the GodMode9 release, checks the FIRM and its `.sha`, and asks once (listing what it will do).
It writes the `gm9/` files **first** and, **last**, the payload (`GodMode9.firm` at `sd_payload_path`, with its `.bak`). All of it
goes to the SD; **GodMode9 is never written to the NAND**, except for the copy of the payload to `/rw/luma/payloads/` in the CTRNAND step
(next section), which is a separate action of yours with its own confirmation.

The `gm9/` folder (`gm9_folder_path`) follows this policy, file by file, and FirmSync **never deletes anything**:

| The file on the SD | What FirmSync does |
| --- | --- |
| Does not exist | Copies it. |
| Exists and is identical to the new one | Skips it. |
| Exists and you have not touched it since FirmSync last installed it | Overwrites it with the new one (its `.bak` is kept). |
| Exists and you have changed it (or FirmSync has no earlier record) | Leaves it as it is and writes the new version next to it as `<file>.new`; it is listed as a conflict. |
| Is on the SD but no longer in the release | Leaves it. |

`GodMode9_dev.firm` and `ntrboot/` are not installed. To know what you have touched, FirmSync keeps the hashes of what it installed in
`sdmc:/3ds/firmsync/state.json`: if you delete that file, everything that differs is treated as a conflict (nothing is overwritten). With
`dry_run = true` it writes a `.tmp`, verifies it and deletes it; nothing is put in place (see `dry_run`).

### Sync with CTRNAND (Y) — writes to the NAND

Each check **compares, read-only,** CTRNAND's `/boot.firm` and GodMode9 payload with the SD's; the card says
whether they match. **Y** copies what differs, with one confirmation per file (two if it has to be forced). For each file: it writes
`<file>.tmp`, reads it back and compares the hash, rotates the `.bak` and puts it in place; if anything fails, it restores the previous one. You need a
NAND backup made with GodMode9 and an SD with a Luma that boots.

## `dry_run`: the rehearsal

With `dry_run = true` FirmSync does everything but the last step: it downloads, validates, and writes and verifies the `.tmp`, but it **does not
rename** or replace anything, and deletes it. It may leave empty folders (for example `config/ssl/`), never a file. On CTRNAND the
rehearsal writes a single temporary test file and deletes it. `log.txt` says what would have been done (`dry-run ...`). The changes to
`config.ini` and `apps.ini` that you make from the app are always saved.

## Safety before writing anything

1. **Back up the NAND with GodMode9** (`Scripts` or *NAND backup*) to a safe place, and **verify** that the backup was created.
2. Have **an SD with a Luma3DS that boots** (keep a separate copy of `boot.firm`): if the NAND breaks, the SD is your way out.
3. **Battery** above `min_battery_percent`, or the charger plugged in.
4. **Do not hold POWER or turn the console off while it is writing.** FirmSync blocks HOME and sleep during a write,
   but it cannot stop you from turning it off by hand.
5. Start with `dry_run = true` and look at `log.txt`.

## Recovering with `.bak`

Every replaced file leaves its previous copy next to it: `boot.firm.bak` (and `boot.firm.bak.old` if there already was a `.bak`).

- **SD:** copy the `.bak` over the original file with GodMode9 or from the PC (`boot.firm.bak` → `boot.firm`).
- **CTRNAND (`1:/`):** boot with the SD (Luma) and open GodMode9 (however you have it set up in Luma): go to `1:/`, copy `boot.firm.bak` or
  `rw/luma/payloads/GodMode9.firm.bak` over the file and confirm. If a `.tmp` was left behind, delete it.
- If the console does not boot even with an SD, restore the NAND backup with GodMode9.

## Log (`log.txt`)

`sdmc:/3ds/firmsync/log.txt`: one line with the time for each write, skip, conflict, refusal and error, with the path, the hashes
or the error code. It holds no passwords or personal data. When it reaches 256 KiB it becomes `log.old.txt` and a new one starts. See it in
the app with **SELECT**. If something fails, **save this file before asking for help**.

## Self-update

When you open it, FirmSync looks for its latest version published at `amt911/firmsync`. If there is a newer one it offers it at once; if you say
later (**B**), the **Update FirmSync** button stays on the Firmware page. It asks once (versions, file, size, destination and
SHA-256) and replaces the `.3dsx` it is running from (the previous one is kept as `FirmSync.3dsx.bak`) or installs its CIA over itself.
Then restart FirmSync. Only **published** versions (no drafts or prereleases), with the SHA-256 GitHub gives, are accepted, and
development builds (`0.0.0-dev`) never update. **Going back:** copy `FirmSync.3dsx.bak` over `FirmSync.3dsx`;
with the CIA, reinstall the previous one with FBI.

## Frequently asked questions

**Why does it say "Could not ..." and a number?** The number (`0x...`, `errno`, `curl`, `libarchive`) is the system's code; the
text says which file and what to do. It is in `log.txt` too.

**It tells me to check the date and time.** The secure connection fails if the console's clock is wrong: set it in System Settings.

**Does it work without Wi-Fi?** It opens and reads your SD, but checking and downloading need the network.

**Can I change where FirmSync updates itself from?** Only when building it (`make SELF_REPO=owner/name`); there is no key in `config.ini`.

**My `apps.ini` has an error.** The Apps page says so (line and key); Luma3DS and GodMode9 keep working.

**I want to build it or contribute.** See [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md) and [`AGENTS.md`](AGENTS.md). The state of each
milestone is in [`docs/ROADMAP.md`](docs/ROADMAP.md), and the console tests in [`docs/TESTING.md`](docs/TESTING.md).

## Licence

GPLv3 — see [`LICENSE`](LICENSE).
