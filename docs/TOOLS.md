# Tools

The outside tools this project uses, how to install them, the environment variable names they read, which routines use them (see [WORKFLOWS.md](WORKFLOWS.md)), and what they cannot do yet. Values never go in the repo: names only, real values live in `.env` or in your own MCP config (`.mcp.json` is gitignored; `.mcp.json.example` is the committed template). The template pins each server to an exact version or commit, so a session never runs code that nobody chose; move a pin on purpose, after looking at what changed. The install commands below pin the same versions.

Licensing note: the owner's tool repos below are CC-BY-NC-ND-4.0 (the Blender-Developer-Tools snippets and templates are MIT). Game code may copy from MIT snippets and templates only; everything else is used as a tool, not copied into the game.

## steam-mcp (0.10.0)

- **What:** MCP server over the Steam Web API and Steamworks partner endpoints: store and community lookups, publisher data, SDK reference.
- **Needs:** Node 22 or newer.
- **Install:** `claude mcp add steam -e STEAM_API_KEY=<your-key> -- cmd /c npx -y @tmhs/steam-mcp@0.10.0`
- **Env names:** `STEAM_API_KEY`; `STEAM_MCP_READ_ONLY` (set to `1` in `.mcp.json.example`).
- **Toolsets:** store, community, publisher, sdk, mutations.
- **Used by:** release (status checks), store readiness, promote (what is live).
- **Limits:**
  - Mutations are off by default, and writes are dry-run unless called with `confirm: true`.
  - No SteamPipe uploads yet, tracked in TMHSDigital/steam-mcp#60. Uploads go through `tools/steam/release.ps1`, run by Claude or the owner (decision 0014).
  - Never paste a key into a command that gets committed or logged.

## Steam-Cursor-Plugin (1.3.6)

- **What:** the owner's Steam skills and rules plugin.
- **Install:** Cursor only. Claude Code support is tracked in TMHSDigital/Steam-Cursor-Plugin#28.
- **Env names:** none of its own.
- **In this repo:** its skills were adapted into `.claude/skills/steam-build-automation`, `steam-steamcmd-helper`, `steam-store-readiness` and `steam-testing-sandbox`, with Combat Simulator specifics. Treat those copies as the working versions; re-copy from the plugin when #28 lands.
- **Limits:** the copies drift from upstream until the plugin supports Claude Code.

## screencast-mcp (0.54.0)

- **What:** Windows screen recording, contact sheets, clips, OCR secret detection (`find_text`), redaction and bug reports.
- **Needs:** Windows, Node 22 or newer, ffmpeg 8 or newer.
- **Install:** `claude mcp add screencast -- cmd /c npx -y @tmhs/screencast-mcp@0.54.0`
- **Env names:** `SCREENCAST_HOME`, `SCREENCAST_ALLOWED_DIRS`, `SCREENCAST_WHISPER_MODEL`, `FFMPEG_PATH`.
- **Used by:** session start and end (optional recording), milestone.
- **Limits:**
  - Never records without being asked, and neither does this project: recording is opt-in every session.
  - Raw recordings stay in `_scratch/recordings/` (gitignored). Only WebP stills and a link to the clip are committed.
  - Run `find_text` with `redact: true` and `redact_region` before any clip or image leaves the machine.

## Blender-Developer-Tools (0.159.0)

- **What:** the owner's Blender skills, snippets and templates, plus an optional live-session add-on.
- **Install:**
  - `/plugin marketplace add TMHSDigital/Blender-Developer-Tools@plugin-dist`
  - `/plugin install blender-developer-tools@blender-developer-tools`
  - Optional: `blender-live-session`.
- **Env names:** none. The Blender executable path is passed on the command line in the export skill.
- **Used by:** make a Blender asset (see the `blender-to-unreal-export` skill).
- **Limits:**
  - Targets Blender 4.5 and 5.2 LTS. Installed here: 4.4 and 5.1. Whether to move to 5.2 is OD-009.
  - Its `engine-export-presets` skill uses different axis and scale settings from the project preset; the project preset in `.claude/skills/blender-to-unreal-export/` wins.
  - The `blender` entry in `.mcp.json.example` is the Blender Lab live-session MCP; pin the commit you have reviewed.

## Unreal MCP

- **What:** Unreal Engine's experimental MCP server, running inside the editor.
- **Install:** enable the plugins ModelContextProtocol, ToolsetRegistry and AllToolsets in the project; it listens on loopback only, at `http://127.0.0.1:8000/mcp`. The `unreal` entry in `.mcp.json.example` points at it.
- **Starting it:** the project ships `bAutoStartServer=False` in `Game/Config/DefaultEditorPerProjectUserSettings.ini`, so opening the editor does not start the server for everyone. `pwsh tools/ue/editor.ps1` launches the editor with `-ModelContextProtocolStartServer` and waits for the endpoint. To have it start every time you open the editor yourself, turn on Editor Preferences, Plugins, Model Context Protocol, Auto Start Server: it is saved per user in `Game/Saved/Config/WindowsEditor/EditorPerProjectUserSettings.ini` (gitignored).
- **Env names:** none.
- **Used by:** capture, level setup and automation tests when the editor is open.
- **Limits:**
  - Experimental and editor-only. It is not part of shipped builds (OD-010 asks whether that stays true).
  - Every routine also has a plain script path (`tools/ue/*.ps1`) that works with the editor closed.
  - Check what its generated instructions write into `Game/Config/DefaultGame.ini` before committing it.

## Free-Game-Dev-Assets

- **What:** the owner's catalog of free, commercially usable game assets: links only, metadata is CC0. There is also an MCP server for it.
- **Data:** `https://tmhsdigital.github.io/Free-Game-Dev-Assets/data.json` (or `site/dist/data.json` in a local checkout).
- **Install:** none for the JSON; see its repo for the MCP server.
- **Env names:** none.
- **Used by:** import a third-party asset (the `asset-import` skill reads the entry, then `og assets add --from-catalog`).
- **Limits:**
  - A catalog entry is a reading of a license on its `verified` date. Confirm at the source before importing.
  - Aggregator entries (`per-item`, `varies`) need the license of the individual file.
  - This project refuses any NC, ND or SA license and GPL, LGPL and AGPL, even if the catalog lists the asset as free.

## Game-Systems

- **What:** the owner's private library of reusable game systems, catalogues of every game repo, and specs. It lives at `E:\Game-Systems` and is not public.
- **Install:** none; it is a sibling folder.
- **Commands:** `/catalogue-sync <repo>` or `/catalogue-sync new E:/Open-Game-1`, then `python scripts/catalogue.py build` and `python scripts/catalogue.py check`.
- **Used by:** before building any system (check `catalogues/views/INDEX.md` and `docs/specs/`), and contribute a system.
- **Limits:**
  - Private: no content, code or spec text from it is copied or quoted in committed files here. Its local folder and file names may be named (as above and in `CLAUDE.md`), and `docs/systems/README.md` lists slugs and entry names.
  - Reusable code here lives in self-contained plugins under `Game/Plugins/CS<Name>/` so it can be catalogued.
  - Text contributed there has no em dashes and no emojis.

## ffmpeg

- **What:** records the game window and cuts the scripted play-tests into clips and contact sheets (`tools/ue/playtest.ps1`). screencast-mcp needs it too.
- **Install:** `winget install Gyan.FFmpeg` (ffmpeg and ffprobe on `PATH`; version 8 or newer).
- **Env names:** none (`FFMPEG_PATH` is screencast-mcp's, not the script's).
- **Used by:** play-test a build (skill `playtest`).
- **Limits:** gdigrab records the screen area the window covers, so the desktop must be unlocked. The script keeps the game window on top while it records and cuts the recording at the game's last event, so nothing else on the screen is kept.

## gh (GitHub CLI)

- **What:** the GitHub command line, used for Issues, Releases and Actions runs.
- **Install:** `winget install GitHub.cli`, then `gh auth login`.
- **Env names:** `GH_TOKEN` (optional; `gh auth login` is enough locally).
- **Used by:** open and close a decision (`og decisions` creates and closes Issues), session end (monthly `media-YYYY-MM` prerelease for clips), release and promote (prereleases, deployments), checking the Pages workflow.
- **Limits:** needs network and a logged-in account; `og decisions check --offline` skips the Issue comparison for CI.

## Local scripts and the og CLI

Not external, but the other half of every routine:

- `uv run --project tools python -m og <check|secrets|assets|decisions|session|milestone|site|docs>`: deterministic parts (scans, ledgers, devlog, site build). `og docs check` checks that the README's status names the newest decision and Steam build (as "Build X.Y.Z is live on the private development branch", the sentence `release.ps1` rewrites on every upload) and that every relative link in `README.md`, `docs/WORKFLOWS.md`, `docs/TOOLS.md`, `docs/OPEN-DECISIONS.md` and `docs/systems/README.md` resolves (`DOCS` in `tools/og/docs.py`; CI runs it with `og site build` on every push to `main` and every pull request; `og session end` runs the same checks). `og site build [--out <dir>]` (default `_site`) builds the public site: a home page read from the README and docs/, the devlog, gallery, decisions and builds, a 404 page, a sitemap and robots.txt; a relative link to a repository file that is not a page of the site goes to that file on GitHub, and a link that resolves to nothing fails the build. `og check` runs the repo checks (secrets scan, asset licenses, decisions consistency); the pre-commit hook, CI and release gates 7 and 8 all call it, so the list lives in one place (`tools/og/__main__.py`). It needs to be told what the secrets scan covers, `--staged`, `--tracked` or file paths, and exits 2 without one; `--lfs-pointers-ok` (with `--tracked`, as CI runs it) accepts LFS pointers without their content, and `--only secrets|assets|decisions` (repeatable) runs a subset. `og secrets` reads `STEAM_APPID`, `STEAM_DEPOT_WIN` and `STEAM_BUILD_ACCOUNT` from the environment or `.env` and flags their values wherever they appear; inside a linked worktree, which has no `.env` of its own, it reads the main checkout's. Besides those values it has rules for private keys, tokens and passwords, including AI provider keys, Hugging Face (`hf_`) tokens, Slack tokens, Slack and Discord webhook URLs, Google API keys, Stripe live keys, npm tokens and a Steam key passed as `?key=` in a URL (the rule names are `ai-api-key`, `huggingface-token`, `slack-token`, `webhook-url`, `google-api-key`, `stripe-key`, `npm-token`, `steam-api-key`). Archives (zip, docx and the other zip-based formats, tar, gz, bz2, xz) are opened and their members scanned, nested ones too; a 7z, rar, cab or zstd archive, an encrypted member, or one past the size, member or nesting limits is reported as `unscannable-archive`, a finding, not a pass. `--identity` checks the author and committer email the next commit will publish, and `--commit-identity <rev>` (repeatable) those of an existing commit: each must be a noreply address (`@users.noreply.github.com`, or the noreply addresses of Claude and of merges made on github.com). The marker `og-secrets: allow` silences a line only in the test fixture files (`PRAGMA_PATHS`), matched by their path from the repository root; a relative path on the command line is taken from the working directory first. It also flags this machine's own account name (`USERNAME`, or `USER`) inside a home folder path (`home-path`: `C:\Users\<name>`, `/home/<name>`, `/Users/<name>`), in text and in binary assets alike: an FBX records the `.blend` it was exported from, and one saved in the temp folder named the account (session 2026-12-05-02); scripts keep working files under `_scratch/`. The `commit-msg` hook runs `og secrets "$1" --identity`: it scans the commit message and refuses a commit whose author or committer email is not a noreply address. CI does the same for every commit of a push or pull request (`--commit-identity`; on a new branch, every commit not already on another branch of the remote), audits the locked Python dependencies with `pip-audit` (from `tools/uv.lock`), checks out without keeping the token (`persist-credentials: false`) and gives every job a timeout. The tooling tests: `uv run --project tools pytest tools/tests -q`; add `-m "not slow"` to skip the headless Blender and 4K image tests (about half the time). Lint: `uv run --project tools ruff check .` (rules in `ruff.toml`) for all the Python, and `Invoke-ScriptAnalyzer -Path tools -Recurse -Settings tools/PSScriptAnalyzerSettings.psd1` for the PowerShell; CI runs both and fails on any finding. The devlog formats (an entry's front matter and the rows of `docs/captures/INDEX.md`) are written and read only through `tools/og/devlog.py` (`front_value`, `parse_front`, `format_index_row`, `parse_index`, `merge_index`), and the OCR sidecar names through `og.secrets.ocr_sidecars`, so a format change is made in one place. Less common flags: `og decisions sync-issues [--dry-run]` creates the missing Issue for each open row of `docs/OPEN-DECISIONS.md`, or links the row to an existing `OD-NNN` Issue; `og session start --replace` drops an open session and its unfinished entry (`start` refuses while one is open); `og session end --no-commit` and `og milestone --no-commit` write their files without committing (or tagging); `og assets add --catalog <path|URL>` reads another copy of the catalog. Every command finds its repository through `tools/og/repo.py` (`git rev-parse --show-toplevel`, then a check that the repository has `tools/og` and `docs/OPEN-DECISIONS.md`): run from anywhere else, it stops with exit code 2 instead of reading another folder. Templates are filled and slugs made by `tools/og/text.py` (`fill` in one pass, refusing a slot with no value; `slug`).
- `tools/blender/run.ps1`: runs a Blender Python script headless (`pwsh -NoProfile -File tools/blender/run.ps1 -Script <script.py> [-Blend <file.blend>] [-- <script args>]`). Factory settings, so no user add-ons, unless `-UserAddons` is given (needed by `Art/Characters/Base/build_human.py`, which uses the MPFB extension); an uncaught Python error gives a non-zero exit. Env name: `BLENDER_PATH` (default is the Blender 5.1 install; the tests read the same default from `tools/tests/conftest.py`, with the `needs_blender` marker). Used by the base character build and its tests.
- `Art/Characters/Base/Strikes/build_strikes.py` (run through `tools/blender/run.ps1` on `SK_BaseCharacter.blend`, `-- --install [--render DIR]`): keyframes the fighting stance, the high guard, the forward and side shuffle steps and the strikes by script on the character's own rig (decision 0025) and exports each clip through the export skill (`--kind anim --action`), with `strikes.json` (lengths and active windows; `--only A,B` rebuilds just those clips and leaves the other entries as they are). A clip is exported only when it changed: `strikes.json` keeps a digest of its keyed poses, the `.blend` and the export script (`keys_sha1`), and an unchanged clip keeps its FBX (`--export-all` writes them all). The jab, the cross and the rear hook are full-body retargets (`FULLBODY_CLIPS`, decision 0031): every body bone takes its captured turn (`FULLBODY_MAP`, the capture's T-pose lined up with the rig's rest per bone), the pelvis its captured travel scaled by leg length, the whole cut turned so the hips start and end at the stance's angle (boxers circle while they punch), and only the punching arm bent so the wrist reaches the strike's target. The walk, jog and run (`LOCO_CLIPS`: A_Loco_Walk, A_Loco_Jog, A_Loco_Run) are full-body loops the same way: `extract_mocap.py` cuts one gait cycle (`LOOPS`: takes 35_01, 35_17, 16_46) from one left step to the next, the builder takes the travel out evenly, squares the hips to the travel and spreads what is left between the last frame and the first over the cycle, so the loop closes; `strikes.json` gives each its stride speed on the rig. The stance loops (A_Stance_Idle, A_Stance_Shuffle, A_Stance_ShuffleSide) are captured the same way from stretches where the boxer holds the guard without punching (`GUARD_LOOPS`: a bounce, steps forward, steps to the right), turned so the hips sit at the stance's angle or the travel goes the clip's way. `CS_ANIM_MOCAP_GROUND=1` with `Game/Content/Python/setup_animation.py` puts the walk, jog and run in the ground blend space and rewrites every stride row of the ground and both stance tables from `strikes.json`, without the Quaternius pack. The two weapon swings are built from motion capture on the builder's own guard (`MOCAP_CLIPS`). All of them read `_scratch/cmu/segments.json`, which carries each cut's joint positions and every captured bone's rotation; without that file the build stops and names it (`--keyframed` builds them from the key poses instead). On a fresh clone, make it first with `uv run --project tools --with numpy python Art/Characters/Base/Strikes/extract_mocap.py --fetch`: `--fetch` downloads the CMU takes the cuts use (subject 14 boxing, subject 2 swordplay for the swings, `.asf`/`.amc` from mocap.cs.cmu.edu into `_scratch/cmu`, never committed), and the script cuts single strikes into the builder's frame; the builder adds their motion onto its own guard, limits the turn and travel per strike, steers the fist onto the strike's target and fades back to the guard (decision 0023). `Game/Content/Python/import_strikes.py` imports them onto the skeleton, skipping a clip whose AnimSequence already carries its `keys_sha1` (the `StrikeKeysSha1` metadata tag), so only changed clips rewrite their `.uasset`; `import_hit_sounds.py` imports the CC0 hit sounds into `/Game/ThirdParty/KenneyImpactSounds`. The game loads them by paths built in code, which the cooker cannot see, so that folder is in `DirectoriesToAlwaysCook` (`Game/Config/DefaultGame.ini`); the test `CombatSimulator.CS.Overhaul.HitSoundsExistAndAreCooked` fails if a sound moves out of it (issue #96). Any new asset the code loads only by path needs the same. The weapons do: `/Game/ThirdParty/MeleeWeaponsPack` is always cooked too, checked by `CombatSimulator.CS.Weapons.MeshesAreCooked`.
- `Art/ThirdParty/MeleeWeaponsPack/export_weapons.py` (run through `tools/blender/run.ps1`, `-- [--render DIR]`) and `Game/Content/Python/import_weapons.py`: the six weapons from the pack's FBX to `/Game/ThirdParty/MeleeWeaponsPack`, pivot at the grip, with `weapons.json` (see WORKFLOWS, Make a Blender asset). `build_strikes.py --weapon <SM_Weapon_X.fbx>` adds a weapon to the clip previews.
- `Game/Content/Python/character_skin.py` builds `M_BaseCharacterSkin` (the skin colour, darkened toward red and purple by the vertex colours bruising writes, decision 0027), puts it on `SK_BaseCharacter` and turns on the mesh's CPU access through `UCSMeshSetup` (CSCharacter editor module), so the skin weights stay readable in a packaged game. `import_base_character.py` runs it after every import; it also runs on its own.
- `Game/Content/Python/create_capture_stage.py` and `create_movement_maps.py` rebuild `L_CaptureStage`, `L_Plane` and `L_MovementGym` in place (run headless with `UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<script>`). What they share, the spawning, the emptying and saving of a map and the one sky and sun rig (`SKY_INTENSITY`), is in `Game/Content/Python/cs_editor.py`, so a lighting change reaches the capture stage and the play maps together.
- `tools/ue/*.ps1`: build, test, package, capture and play-test for the Unreal project (`playtest.ps1 [-Scenario punch,stance] [-Target Packaged]` writes clips, sheets and `summary.md` to `_scratch/playtest/`; the scenarios are `locomotion`, `stance`, `punch`, `knockdown`, `fight`, `moves`, `stamina`, `body`, `screens`, `motion`, `strikes` and `weapon`, plus `gym` on its own map, and `-List` prints them; `-Map` plays another map, `-NoClips` skips cutting the clips, and `-Width`, `-Height`, `-Fps` and `-TimeoutSeconds` set the recording). `test.ps1 -Build` builds first. Env names: `UE_ROOT` and `CS_PACKAGE_DIR` (see `.env.example`; each is read from the environment, then from `.env`; `pwsh tools/ue/env.ps1` prints what they resolve to). `env.ps1` holds what they share: paths, the required engine version (`$RequiredUeVersion`, checked by release gate 4) and `Get-PngSize`. `build.ps1` only runs UnrealBuildTool and regenerates nothing, so after adding, removing or renaming a C++ file the build can say "Target is up to date" and leave the file out: touch the module's `.Build.cs` (simplest, and it leaves no git diff), or delete the editor target's `Makefile.bin` (see WORKFLOWS, Make a Blender asset), then run `build.ps1`. `genprojects.ps1` only writes the IDE solution (`Game/CombatSimulator.sln`) and does not make the command-line build see a new file; run it only when an IDE should see the file. `apply_tuning_values.py` reads `_scratch/tuning-values.json`, or the file named by `CS_TUNING_VALUES`. `pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS.Perf` measures the per-character cost: 30 dummies standing, staggered and ragdolled, with the milliseconds per frame spent in physics body ticks in the test's notes (`UCSPhysicsBodyComponent::TickSecondsTotal`, left out of Shipping builds); compare it before and after a change to the body. `test.ps1` fails when any test fails, when none ran, and when the editor exits non-zero after writing a full report (a crash in shutdown).
- `tools/steam/release.ps1`: the gated Steam release. Env names: `STEAM_APPID`, `STEAM_DEPOT_WIN`, `STEAM_BUILD_ACCOUNT`, `STEAMCMD_PATH`. Claude Code runs uploads to the `development` branch (decision 0014) and records a promotion to `default` with `promoted <ver>` (decision 0024): after its own checks (not already recorded, on `main`, local `main` exactly `origin/main` after a fetch (exit 13), no unfilled `[narrative]` marker), inside Claude Code (`CLAUDECODE` set) that mode asks steamcmd which build is live on the default branch and refuses (exit 40) unless it is that version's. No mode sets `default` live; the owner does, in Steamworks. What each upload mode does (bump, run steamcmd, render the set-live branch, preview, record, set live, warn-only git gates) is one table, `$UploadModes` (`Get-UploadMode`), checked by `test-release.ps1`, and steamcmd is started in one place (`Get-SteamCmdLaunch`). An upload runs in three steps: `Invoke-UploadGates` (gates 1-10), `Invoke-UploadBuild` (package, stage, gate 11, VDFs, steamcmd) and `Save-UploadRecord` (ledger, commit, GitHub); `Invoke-Upload` holds the version bump and undoes it when the build step fails before Steam has a build. The open items of `docs/steam/SETUP-CHECKLIST.md` are read twice, by `release.ps1 status` (`Get-OpenChecklistItems`) and by `og session start`; both test suites (`tools/steam/test-release.ps1`, `tools/tests/test_session.py`) check them against the one fixture `tools/tests/fixtures/setup-checklist.md`, so the two copies of the rule cannot drift apart.
