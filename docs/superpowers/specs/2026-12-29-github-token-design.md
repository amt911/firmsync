# Optional GitHub token (approved by the user, 2026-12-29)

**Why.** Without an account GitHub allows 60 API requests an hour per IP address, shared by every console at home. A check of the
user's list costs 13, plus 1 at start-up. With a token the limit is 5000 an hour.

**What.**
- `sdmc:/3ds/firmsync/github-token.txt`, one line, made by the user. Absent or empty: as before. FirmSync only reads it, at start-up.
- `core/token.c`: 20-255 characters of `[A-Za-z0-9_]`, blanks and a BOM around it skipped; anything else is refused, so it cannot add
  a header. It goes only to `https://api.github.com/` (exact prefix).
- `net.c`: `Authorization: Bearer`. curl (8.4.0) sends a custom Authorization header to the first host only, so a redirect to another
  host drops it. Asset downloads never carry it.
- A 401: the token is left out until the next start, that request is made once more without it, and the user is told.
- It is never logged, shown, or written. The log names the file, not its content.

**Not in config.ini** because that file is rewritten by FirmSync (language, sound) with a `.bak`, and people share it when asking for help.

**Not done: a cache of downloaded apps.** Installing makes no API request (only checking does; choosing among several files asks
once), so a cache would not save any; it would only save a second download after a declined install.
