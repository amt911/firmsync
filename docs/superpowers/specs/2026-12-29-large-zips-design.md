# Large zip apps — design

User request (2026-12-29): Vapecord-ACNL-Plugin in `apps.ini`. Its `Vapecord.Public.zip` (v3.4.2) has 364 files, 17.5 MB, one file of
4.8 MB and one name with an accent (`Pavé Series.inv`): over the zip limits of 64 files, 4 MiB each, 16 MiB together. Raising them was
proposed and approved ("venga vale").

- **Limits of a zip app only:** 480 files, 8 MiB each, 32 MiB together (`FS_ZIPAPP_MAX_*`). The user's `extras/` and kept settings keep
  64 / 4 MiB / 16 MiB: nothing asked for more there. 480 stays under the 512 entries a zip may list, so the count check can be tested.
  The zip itself is still at most 16 MiB, in memory.
- **`state.json`** records up to 1024 zip files over all apps. FirmSync v0.9.1 and older refuse a file with more than 256.
- **Names:** ASCII plus U+00E0–U+00FE without U+00F7. FAT folds case; the capitals are refused, so two accepted names are never one
  file and none folds to an ASCII name (`boot.firm`, `luma/config.ini`). Extras and 7z stay ASCII only.
- **No destination rule changes:** never `boot.firm`, Luma's configuration, FirmSync's folder or CTRNAND; every write is `fs_safe_write`.
- **Checks stay quick:** an app with more than 64 recorded files is checked for the files being there, not for their hashes. A file the
  user changed is still found by an install, which reads every one before it writes.
- **On screen:** `Files: n of m…` during the install.
