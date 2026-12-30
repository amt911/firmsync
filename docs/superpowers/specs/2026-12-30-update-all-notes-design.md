# Update all, and release notes — design (2026-12-30)

**Intent.** The user asked what else the app could have, and approved these two the same day ("me parece bien"): update every app without going one by
one, and read what changed before saying yes.

## 1. Update all (Apps page, L)

- With at least one app that has an update, L is "Update all". With none, L is "Install all missing apps", as today. Never both in one run: an app
  can be on the list and not installed on purpose.
- One question with the names. An app that installs a CIA still asks its own question. A failure that concerns one app goes on to the next; network,
  request limit, SD, memory, battery and HOME stop the run. A summary at the end, one log line per app.
- Left out: Luma3DS and GodMode9 (their own buttons), and apps with "Version unknown" (updated one by one, with X).

## 2. Release notes

- The question before an **update** of an app, Luma3DS or GodMode9 has a third button, "What's new" (X). It shows the text on the top screen, with
  scroll; B goes back to the same question, which arms again from zero.
- No extra request: the text is in the answer the check already got (`body`; GitLab `description`; Universal-DB `update_notes_md`).
- The author's language, not translated, and only the release that would be installed. With no text (mGBA 0.11.0) it says so.
- Not in: the "Update all" question (several apps), first installs, FirmSync's own update.

**Approaches.** (1) L changes with what there is to do, and notes open from the question: chosen. (2) One button that installs and updates: would install
apps the user left out. (3) A notes page of its own: more steps, and the text is needed when deciding.

**My calls.** At most 8 KiB of notes per app, kept in memory only, and only for what has an update; a longer text ends with a line that says so. Markdown is
reduced to plain text (headings, bold, code marks, links to their label, images and HTML out). Notes are untrusted text: shown, never followed or logged.

**Safety.** No new writer, no new destination, no new request. The yes/no guard does not change: opening the notes is never a yes.
