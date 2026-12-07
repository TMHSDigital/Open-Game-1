---
name: session
description: Start and end a Combat Simulator work session with a devlog entry. Use when the user says "start a session", "end the session", "wrap up", or asks for a devlog entry. Optionally records the editor with the screencast MCP; works fine without recording or the editor.
allowed-tools: Bash(uv run --project tools python -m og session:*) Bash(pwsh tools/ue/capture.ps1:*) Bash(git:*) Read Edit Grep
---

# Session routine

A session is one goal, one devlog entry at `docs/devlog/<id>-<slug>.md` (`id` is `YYYY-MM-DD-NN`), and optionally one screen recording. State lives in `_scratch/session.json` (gitignored).

Rules:
- Never record without asking the user first. Recording is always opt-in, every session.
- The routine works without recording and without the Unreal editor: skip the steps marked "recording" or "captures" and the entry is still written from the git history.
- Raw recordings never go in git. Only the WebP stills and the clip link are committed; the clip goes to the monthly `media-YYYY-MM` GitHub release (a prerelease that is not a game build) via `og session end --clip`.

## Start

1. Ask for the goal in one line. Ask whether to record this session (yes or no).
2. If yes: screencast `start_recording` with target `window:exe=UnrealEditor.exe` (or `full` if the editor is not the subject). Note the returned session id.
3. Run `uv run --project tools python -m og session start "<goal>"`. Add `--commit` to also create an empty `chore: session <id> start` commit carrying a `Session-Start: <id>` trailer; this lets `end` recover the start point if the state file is lost (for example after a restart). The goal goes into a `Session-Goal:` trailer on the same commit. `start` writes nothing under `docs/`: the entry is written by `end`, so an open session leaves the tree clean and a release can run during it. If a session is still open, `start` refuses and names it: end it with `og session end`, or, only when the user says to drop it, pass `--replace`.
4. It prints the id, then every open item from `docs/steam/SETUP-CHECKLIST.md` (if that file exists). Mention open items to the user.
5. If recording, write the screencast session id into `_scratch/session.json` as `screencast_session`.

## Update the docs (every session, before End)

The owner's rule: the docs are brought up to date every session, not only when asked. Before ending:

- `README.md` status table: the newest decision under "Latest block", the newest build from `docs/steam/BUILDS.md` under "Steam" ("Build X.Y.Z is live ..."), and this session's entry under "Latest devlog" (`docs/devlog/<id>-<slug>.md`, the path `start` printed; `end` writes the file). Update "In the build" and the controls when the game changed.
- `docs/WORKFLOWS.md` for any routine, key or step that changed; `docs/TOOLS.md` for any tool or script; `docs/systems/README.md` for any system added or changed; the plugin README for plugin changes; a skill when its routine changed (the `playtest` scenarios, for example).
- Commit the docs before `end`.

`og session end` checks this and refuses to end, writing nothing, when the README misses the newest decision, the newest build or this session's entry, or when code or tools changed this session and no doc did. Only the owner can waive it (`--docs-ok`).

## End

Skip steps 1 to 4 if there is no recording.

1. screencast `stop_recording`.
2. screencast `find_text` with `redact: true` over the recording, then `redact_region` on every hit (tokens, App or Depot IDs next to "Steam", confidentiality banners, Steamworks partner pages, emails).
3. screencast `pipeline` with recipe `pr_demo` to produce a clip of 90 seconds or less. Run screencast `find_text` over the finished clip and save all the text it found as `<clip>.ocr.txt` next to the clip (for `demo.mp4`: `demo.mp4.ocr.txt`).
4. screencast `contact_sheet` of the clip. Save its OCR text (screencast `find_text` on the sheet) next to it as `<sheet>.ocr.txt` (for `sheet.png`: `sheet.png.ocr.txt`).
   `og session end` refuses a `--clip` or `--contact-sheet` that has no `.ocr.txt` next to it, scans that text like any other text, and refuses to publish anything whose text contains a secret. Only if the owner has looked at the media and says so, add `--no-ocr-ok`: `end` then prints that it published without an OCR check. Unreal capture stills are game renders and need no OCR text.
5. Capture stills: `pwsh tools/ue/capture.ps1 -Cameras all -OutDir _scratch/capture` (or let `og session end --capture` run it). A session that changed `Game/Source/`, `Game/Plugins/` or `Game/Content/` must: `end` refuses without `--capture` or `--capture-dir`, because the site's latest shots and gallery come only from these (issue #97). Only the owner can waive it (`--captures-ok`), for a change that does not show on camera. Look at every still before publishing it.
   A session that changed anything under `Game/` or `Art/` (not config or docs) also needs a check in the game after its last such change (issue #147): a play-test (`pwsh tools/ue/playtest.ps1`, skill `playtest`) or captures newer than the change. `end` refuses otherwise and names the file; the entry's "Checked in the game" section links the play-test (its checks and log line) or the captures. Only the owner can pass `--unchecked-ok`, and the entry then says the change was not checked in the game. `--captures-ok` does not waive this.
6. Run:
   `uv run --project tools python -m og session end --capture --clip <clip.mp4> --contact-sheet <sheet.png> --co-author "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"`
   Leave out `--capture`, `--clip`, `--contact-sheet` when you do not have them (use `--capture-dir <dir>` for stills already rendered). `end` fills Changes and Decisions touched from `git log`, converts stills to `docs/devlog/media/<id>/*.webp`, updates `docs/captures/INDEX.md` (with the commit recorded in `capture.json`), scans every new image and text file and the clip's OCR text, uploads the clip, and commits `docs: session <id> devlog` with only its own files (anything else you had staged stays staged).
   If it exits non-zero it found a secret or a missing `.ocr.txt`: nothing was committed or uploaded. Fix the source (re-redact, re-capture), then run it again. Never use `--no-verify`.
7. Open the new entry and replace the `<!-- narrative -->` marker with a short paragraph: what was done, what was decided, what comes next. Plain prose, no emojis.
8. Amend nothing. Commit the narrative as a new commit: `docs: session <id> narrative`, ending with the `Co-Authored-By` trailer.

If `end` printed a WARNING that it fell back to `HEAD~1`, keep the warning line in the entry and tell the user the Changes list may be incomplete.
