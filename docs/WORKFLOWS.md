# Workflows

Each routine below is a numbered list. Every step names the skill, script and MCP tool it uses. Skills live in `.claude/skills/`; `og` means `uv run --project tools python -m og`. Tool setup is in [TOOLS.md](TOOLS.md). Every routine works without the Unreal editor and without MCP servers unless a step says otherwise.

## Start a session

Skill: `session`.

1. Ask for the goal in one line, and whether to record. Recording is opt-in every time.
2. If recording: screencast MCP `list_targets`, then `start_recording` (target `window:exe=UnrealEditor.exe` or `full`).
3. `og session start "<goal>"` (script `tools/og/session.py`). Add `--commit` to leave a `Session-Start:` marker commit that survives a lost state file. It saves state to `_scratch/session.json`, prints the path the devlog entry will have (`docs/devlog/<id>-<slug>.md`; `end` writes it from `docs/devlog/TEMPLATE.md`), and lists open items from `docs/steam/SETUP-CHECKLIST.md`. Nothing is written under `docs/` until `end`, so a session can be open during a release.
4. If recording: write the screencast session id into `_scratch/session.json`.
5. Work. Decisions go through the `decide` skill, assets through `asset-import`, builds through `ue-build-test`.
6. To end: if recording, screencast MCP `stop_recording`, `find_text` with `redact: true`, `redact_region`, `pipeline` (recipe `pr_demo`), `contact_sheet`.
7. `og session end --capture [--clip ...] [--contact-sheet ...] --co-author "..."`. It runs `tools/ue/capture.ps1` for the fixed cameras, converts stills to WebP under `docs/devlog/media/<id>/`, updates `docs/captures/INDEX.md`, runs `og secrets` on every new file and on the OCR text of the clip and contact sheet, uploads any clip to the `media-YYYY-MM` prerelease with `gh`, and commits only those files. A `--clip` or `--contact-sheet` without its `<file>.ocr.txt` (from screencast `find_text`) is refused unless the owner passes `--no-ocr-ok`. A session that changed what the game shows (`Game/Source/`, `Game/Plugins/` or `Game/Content/`, not docs or config) is refused without `--capture` or `--capture-dir`, so the site's latest shots and gallery keep up with the game (issue #97); the owner can waive it with `--captures-ok` when the change does not show on camera. A session that changed anything under `Game/` or `Art/` (not config or docs) must also have been checked in the game after its last such change: a play-test summary (`_scratch/playtest/*/summary.md`) or captures newer than the change, which the entry's "Checked in the game" section names; otherwise `end` refuses, and only the owner can pass `--unchecked-ok`, which the entry then records (issue #147).
8. Before step 7, bring the docs up to date and commit them (the owner's rule: every session). `og session end` refuses, writing nothing, when `README.md` does not name the newest decision, the newest Steam build and this session's devlog entry, or when code or tools changed this session and no doc did (README, `CLAUDE.md`, WORKFLOWS, TOOLS, `docs/steam/BUILD-WORKFLOW.md`, the systems map, a plugin README or a skill; `DOC_PATHS` in `tools/og/session.py`), or when a relative link in the docs `og docs check` reads is broken. The owner can waive it with `--docs-ok`.
9. Write the narrative paragraph at the `<!-- narrative -->` marker and commit it as `docs: session <id> narrative`.

## Import a third-party asset

Skill: `asset-import`. Policy: `docs/assets/ASSET-POLICY.md`.

1. Find the entry in the Free-Game-Dev-Assets data (the catalog JSON, or its MCP server). Note the `id`.
2. Confirm the license at the source. Refuse NC, ND, SA, GPL, LGPL, AGPL and blank licenses.
3. Download into `_scratch/` (gitignored).
4. Copy into a `ThirdParty/` path, with the license text if the license needs it carried.
5. `og assets add --from-catalog <id> --paths "<glob>"` writes the row in `assets/THIRD_PARTY.csv`.
6. `og assets credits` regenerates `CREDITS.md`.
7. `og assets check` must exit 0.
8. Commit assets, ledger and credits together; the `tools/hooks/pre-commit` hook runs the checks again.

## Make a Blender asset

Skills: `blender-to-unreal-export`, and `asset-import` for anything not made from scratch. Tools: Blender (4.4 or 5.1 installed), optional Blender MCP or Blender-Developer-Tools skills.

1. Model or clean up in Blender under `Art/` (Metric, unit scale 1.0; skeletal meshes are exported from a centimetre scene, unit scale 0.01, see the export skill). Blender-Developer-Tools skills help with cleanup, LODs and collision.
2. Apply transforms and use the project names: `SM_`, `SK_`, `A_`, `UCX_`, `SOCKET_`.
3. Check without writing: `blender -b <file>.blend --python-exit-code 1 --python .claude/skills/blender-to-unreal-export/export_unreal_fbx.py -- --out Art/Export/<name>.fbx --kind static --all --check-only`.
4. Export with the same command minus `--check-only`.
5. Import into the Content Browser by hand following the skill's steps (a Blender or Unreal MCP import is not wired up yet), then File, Save All.
6. Verify the size against the mannequin in a level; add a capture camera with the `capture` skill if the asset should show in the devlog.
7. Commit `.blend`, `.fbx` and `.uasset` files (tracked through Git LFS) and let the pre-commit hook scan them (or run `og secrets --staged` yourself before committing).

Weapons (decisions 0028, 0029) are scripted end to end instead:

1. `pwsh tools/blender/run.ps1 -Script Art/ThirdParty/MeleeWeaponsPack/export_weapons.py -- [--render DIR]` puts each weapon's pivot at its grip (the thinner end of its long axis, 7 cm in) with the head along +X, exports `SM_Weapon_<Name>.fbx` next to the pack's source and writes `weapons.json` (length, striking part). `--render` writes a top view of each to check the grip end.
2. `UnrealEditor-Cmd ... -run=pythonscript -script=Game/Content/Python/import_weapons.py` imports them to `/Game/ThirdParty/MeleeWeaponsPack/<Name>/` with a material instance of `M_Weapon` and one box collision (the Interchange importer does not read `UCX_` hulls). `FCSWeaponData::All` in `CSWeapon.cpp` lists them; a new weapon is a row there.
3. The weapon swings are built with the strikes: `extract_mocap.py` cuts `swing_fore` and `swing_back` from CMU take 02_08, and `build_strikes.py --render DIR --weapon <SM_Weapon_X.fbx>` previews them with a weapon in hand.

After adding, removing or renaming a C++ file, touch the module's `.Build.cs` (simplest, no git diff) or delete `Game/Intermediate/Build/Win64/x64/CombatSimulatorEditor/Development/Makefile.bin`, then run `tools/ue/build.ps1` (it only runs UnrealBuildTool and regenerates nothing). Run `pwsh tools/ue/genprojects.ps1` only when an IDE should see the file: it writes the IDE solution and does not make the command-line build see a new file. On this drive adding a file does not change its folder's time, so UnrealBuildTool thinks the target is up to date and leaves the file out.

## Tune character movement

Plugin: `Game/Plugins/CSCharacter/`. Tuning asset: `Game/Content/Characters/Base/DA_MovementTuning` (a `UCSMovementTuning` data asset). Tools: the Unreal editor; no MCP server is needed.

1. Open `L_MovementGym` in the editor and press Play. The gym is cooked into the Steam build too (decision 0013): in any build, F2 (gamepad D-pad right) switches between `L_Plane` and the gym when `bDevTools` is on. It has a 30 m sprint lane with 1 m markers, ramps at 15, 30, 44 and 50 degrees, stairs with 15, 25 and 40 cm steps, gaps from 50 to 300 cm, ledges from 1 m to 6 m, and movable physics boxes. `L_Plane` is the default map: a blank grid floor and one character.
2. Change values in the running game, in any build: press Escape (Tab in the editor, Start on a gamepad) for the pause screen and open the Tuning tab. It has a slider and a number box for every movement value, grouped as in the asset. A change applies at once and is kept on that machine in `<Saved>/Tuning/MovementTuning.json` (Steam build: `%LOCALAPPDATA%\CombatSimulator\Saved\Tuning`), so it is still there after a restart and in the next build. The game is paused while the screen is open: resume to feel the change. A value that breaks a rule between fields (walk above jog, for example) is refused and the status line says why. Each row has a Reset; Reset all goes back to the packaged values and removes the file. The tab exists only while `bDevTools` is on in the packaged asset, and so does the file: with it off the build runs exactly as packaged.
3. The feel overlay (F1) and the reload line say which values are in play: `tuning: packaged`, or `tuning: packaged + 3 changes`, with `(file from 0.1.3)` when the changes were saved by another build. A saved value the running build cannot take as it is (a field since removed or renamed, or a value outside a range since narrowed) is dropped or set to the nearest allowed value, and the line names it; the other saved changes stay in use. Check this line before judging a screenshot or clip.
4. To make changed values the packaged ones: press Copy values on the Tuning tab, paste the text into `_scratch/tuning-values.json`, and run `Game/Content/Python/apply_tuning_values.py` headless (`UnrealEditor-Cmd` with `-run=pythonscript -script=...`). It writes the values into `DA_MovementTuning` after the same checks the game runs, or writes nothing and says which value it refused. Commit the asset. The saved changes that now equal the packaged values stop counting as changes.
5. In the editor you can also edit `DA_MovementTuning` directly and save it; each field has a tooltip. Press F5 (gamepad D-pad left) in the running game, or type `cs.Tuning.Reload` in the console, to re-read the asset and the saved changes. Both need `bDevTools` on. The result shows on screen: green when accepted, red when a value was rejected. A rejected asset or file leaves the last good values in place; the message names the field. The console is compiled out of Shipping builds.
6. The ranges of the sliders, of the editor fields and of the validity check are one table (`CSTuningRanges.cpp` in the plugin). A new tuning field needs a row there; a test fails until it has one.
7. Use the dev keys to check the result. They work only while `bDevTools` is on in the applied tuning (it is on by default; turn it off for a build you do not want them in). Turning it off by reload stays off until the next play session.

| Key | Gamepad | Does |
|---|---|---|
| Escape, Tab | Start | Pause screen: Resume, Quit to desktop, and the tabs Run (start and end a run, its results, the setup of the next one, the run history), Settings (Look: mouse and stick sensitivity, invert Y, field of view; Display: reticle, camera shake, hit pause, show bruises; Audio: master volume; Controls: toggle block, toggle sprint; Game: pause when the window loses focus), Tuning (dev tools only) and Keys. Works with `bDevTools` off |
| F1 | View/Back | Feel overlay: horizontal speed, horizontal acceleration, vertical speed, grounded, floor slope angle, gait, camera view, body state, build and which tuning values are in play |
| F2 | D-pad right | Switch map: `L_Plane` to `L_MovementGym` and back (the game mode's `DevSwitchMaps` in `DefaultGame.ini`) |
| F5 | D-pad left | Reload `DA_MovementTuning` and the saved changes |
| R | D-pad down | Ragdoll the character, or recover it |
| P | D-pad up | Push the upper body (`DevPushSpeed`; raise it above the ragdoll threshold to knock the character down) |
| T | Tuning tab button | Throw a ball from the chest along the view (`DevBallMass` at `DevBallSpeed`). It strikes the body part it touches and never hits whoever threw it |
| Backspace | Tuning tab button | Reset: physics props back where the map placed them, a fresh dummy on its spot, balls removed, player back at the PlayerStart |
| V | R3 | Switch first and third person (works with `bDevTools` off) |

On the pause screen: the mouse works everywhere; with a keyboard or gamepad, the arrow keys, D-pad or left stick move between controls, Enter or the bottom face button presses one, Left and Right change a slider, Page Up and Page Down or the shoulder buttons change tab, and Escape, Tab, Start or the right face button resume (except while a key on the Keys tab waits for its new key: then the next key pressed is taken, and Escape or Start cancels). Settings are kept per machine in the user's `GameUserSettings.ini` and apply at once.

Play keys: WASD and mouse, Space jump (from a crouch it stands up and jumps), Left Shift sprint, Left Alt walk, Left Ctrl crouch toggle, left mouse jab and straight (right trigger; a hook while moving sideways near an opponent), F kick (right shoulder), right mouse held to block (left trigger), Q dodge (left face button), E to pick up a weapon in reach or draw or put away your own (top face button; held, it drops the weapon), G drop the weapon, B the weapon menu (decision 0030: the game keeps running; click a row or press its number, Shift and the number for the opponent's column; keyboard only). On a gamepad: bottom face button jump, L3 sprint, left shoulder walk, right face button crouch. The pause screen's Keys tab lists every binding from the mapping context, and the gameplay keys on it are buttons: select one, then press the new key or button (Escape or Start cancels). A key that another action already uses is refused with a message naming that action, and so is a stick direction (left stick up, for example) while that stick is Move or Look. Changes are saved in `Saved/SaveGames/EnhancedInputUserSettings.sav` (Enhanced Input user settings) and "Reset all keys" puts every key back. Look, the pause keys and the dev keys are fixed. Which keys are rebindable is set in `create_input_assets.py` (`REBINDABLE`, `MAPPING_NAMES`); the mapping names are what the save stores, so do not rename one. Falling off the plane (below 50 m under it, `RespawnKillZ`) respawns the character at the PlayerStart.

8. Things that hit the character. Both maps have a target dummy on a marked square: the same character with no controller, tinted, running on the same tuning and tuning changes as the player. A dummy set to fight back (a run's "Dummies do: Fight back", or `ACSTargetDummy::SetFightsBack`) gets an `ACSOpponentController` instead, see step 10. Anything that moves into a character hits it: the other body's mass times its own speed toward the character, over the character's mass, times `ContactImpulseScale`, is the size of the hit as a velocity change (at most `ContactImpulseMax`). Below `RagdollImpulseThreshold` it is a stagger, at or above it a ragdoll, exactly as for the P key. A body slower than `MinContactSpeed` does nothing, and only the other body's own motion counts, so walking into a resting box, standing on it or pushing it is not a hit. The same object cannot hit again within `ContactRepeatSeconds`. To be hit yourself, stand on the square in front of the ball launcher in the gym (at x 500, y -1500): it throws a ball every 2.5 s. The overlay (F1) shows the last hit on you and on the nearest dummy: body part, size, result. With the default ball (8 kg at 20 m/s) a hit is a stagger of about 160 cm/s; raise `DevBallMass` or `DevBallSpeed` on the Tuning tab to knock a character down. Combat moves should deliver their hits through `UCSPhysicsBodyComponent::ReceiveContact`, the same entry.
9. Gait speeds and the feet: the walk, jog, sprint and crouch clips get their blend position and play rate while the game runs, from the speed the character actually moves and each clip's stride (`UCSAnimInstance::ComputeLocomotion`), so changing a gait speed does not make the feet slide and needs no script rerun. The play rate is held between `LocomotionRateMin` and `LocomotionRateMax`; outside them the feet slide. `setup_animation.py` only needs a rerun when the clips themselves change. The other editor scripts in `Game/Content/Python/` are rerunnable: `import_base_character.py` (mesh, eyes socket, physics asset; never overwrites `DA_MovementTuning`), `create_input_assets.py` (input actions and `IMC_Character`), `create_movement_maps.py` (`L_Plane`, `L_MovementGym`, grid materials, the dummies and the ball launcher) and `create_capture_stage.py`.
10. The fight. The punch, the combat stance, the block, the dodge and stamina are tuned on the Tuning tab like movement (groups Punch, Combat, Defence and Stamina). The strikes (decision 0020) are rows of `UCSStrikeComponent::Moves` (`FCSStrikeMoveData`: jab, straight, left and right hook, kick, and the weapon forehand and backhand), each scaling the Punch values (times, reach, speed, weight) and with its stamina cost; edit them on the component or in `FCSStrikeMoveData::Defaults`. A kick simulates the right leg for its length (`UCSPhysicsBodyComponent::SetLimbSimulated`) and counts only on the body from the upper thigh up. Stamina (`UCSStaminaComponent`) is spent by strikes, dodges (`DodgeStaminaCost`) and blocked hits (`BlockStaminaCost` per cm/s the guard absorbed), comes back at `StaminaRegen` after `StaminaRegenDelay`; a strike without enough is tired (`TiredStrikeScale`), and at zero the guard drops until `GuardReturnShare` is back. A run can switch stamina off and scale its recovery. The punch goes for the nearest standing opponent in front of the aim (`PunchAssistRange`, `PunchAssistAngle`) and steps in toward where it stood when the punch began, leashed to 40 cm, so a dodge escapes it. The guard (`UCSGuardComponent`) is the high guard when the block is held standing and the body guard when held crouched (decision 0026); the heights split at `GuardSplitBone` (`spine_05`). A hit from within `BlockAngle` of the facing at the guard's own height loses `BlockAbsorb` and counts as Blocked, not landed; one at the other height lands, with a share of `BlockAbsorb` taken that falls from `BlockOffHeightAbsorb` at the split to `BlockOffHeightAbsorbFar` at `BlockOffHeightFalloff` cm. A punch thrown from the guard opens it. The dodge moves at `DodgeSpeed` for `DodgeSeconds`, with `DodgeCooldownSeconds` between, ends at an edge, and gives no immunity. A dummy that fights back runs a fixed pattern (`ACSOpponentController::Pattern`: a jab, a one-two, a right hook, a kick, a jab and a left hook), and kicks instead (`LowAttack`) at a crouched player, whom its punches would pass over: it closes in to `AttackDistance` (farther for a kick), winds up for the run's wind-up time times the move's (its tell), strikes, recovers, backs off and circles; it holds off while its stamina is short of the next attack, waits while the target is down, reels while staggered and stops when the run ends. To see it: pause screen, Run tab, set "Dummies do" to Fight back, start the run. To check a change to any of this, play the `fight`, `punch`, `moves` and `stamina` scenarios (see Play-test a build).
11. Run `pwsh tools/ue/test.ps1 -Filter CombatSimulator.CS` (every game and plugin test: movement, animation, camera, body, tuning, dev tools, maps, strikes, attacks, defence, damage, runs, settings, pause; without `-Filter` the capture and smoke tests run too). Add capture cameras for the gym with the `capture` skill; owner-view shots use the `view`, `commands` and `settleSeconds` fields described there.

## Play-test a build

The game plays itself through scripted scenarios on a recording. Nothing is sent from outside, so the result does not depend on window focus or guessed distances. Skill: `playtest`.

1. Build the editor (`pwsh tools/ue/build.ps1`), or package one (`tools/ue/package.ps1`) for `-Target Packaged`.
2. `pwsh tools/ue/playtest.ps1 [-Scenario punch,stance] [-Target Packaged]` (`-List` prints the scenario names; the `playtest` skill says what each shows). It exits 1 when the game did not play to the end and 2 when it did but one of the game's checks failed, or the game logged an error, an ensure or a warning of its own (`LogCombatSimulator`, `LogCS*`) that is not on the allowlist `tools/ue/playtest-log-allow.txt` (each accepted line there carries its reason; `-Scenario logcheck` plants an ensure, an error and a warning to show the check works). The game records itself, off screen, without sound and in game time (`-Visible` shows its window), so the machine can be used while it plays and nothing is heard; a busy machine makes the run take longer, not the video worse. `-Capture Screen` records the window from the desktop instead, the old way: then keep the desktop unlocked and the window uncovered.
3. The game (`UCSPlaytestRunner`, started with `-CSPlaytest=`) drives the player, frames the whole body with a review camera, writes the segment label on screen and logs timed events, then quits.
4. The script cuts a clip and an 8-frame contact sheet per segment into `_scratch/playtest/<time>-<scenario>/`, which is gitignored. It also writes `summary.md` with the game's numbers: punches landed, facing error, top speed, when a body went down and got up; a frame time table per segment (average, 95th percentile, worst and hitches of the slowest of game thread, render thread and GPU, with each one's 95th percentile), where a segment whose 95th percentile goes over `UCSPlaytestRunner::FrameBudgetMs` (33.3 ms) fails its check; and every error, ensure or game warning logged, with the allowed ones counted by reason.
5. Review `summary.md`, `overview.png` and the sheets. Sample the clips frame by frame for a single motion.

New scenarios go in `Game/Source/CombatSimulator/Playtest/CSPlaytestRunner.cpp` (a `Build...` function and its name in `ScenarioNames`), with their name added to `$Scenarios` in the script.

## Open a decision

Skill: `decide`. Tool: `gh`.

1. State the question so it stands alone for a public reader.
2. `og decisions new-open "<question>" --why "..." --blocks "..." --options "a; b; c"`. It appends the next `OD-NNN` row to `docs/OPEN-DECISIONS.md` and creates the `decision`-labelled Issue with `gh`.
3. Commit the table change, mentioning the OD number in the message.
4. Discuss options with the owner; record useful points as Issue comments. Do not decide for the owner.

## Close a decision

Skill: `decide`. Tool: `gh`.

1. Only after the owner states the decision.
2. `og decisions close OD-NNN --title "..." --decision "..."`. It writes `docs/decisions/NNNN-<slug>.md`, moves the row to Resolved and closes the Issue.
3. Open the new file and write Context, Consequences and Alternatives properly (the generated Consequences line is a placeholder).
4. `og decisions check` must exit 0 (`--offline` skips the Issue comparison).
5. Commit, naming the OD and ADR numbers so session devlogs list them.

## Release to dev

Skill: `release` (reference: `docs/steam/BUILD-WORKFLOW.md`). Script: `tools/steam/release.ps1`. Tools: steamcmd (only through the script, with the owner's cached login), `gh`, optional steam-mcp for checks.

1. `pwsh tools/steam/release.ps1 status` to see open setup items and the ledger.
2. `pwsh tools/steam/release.ps1 dry-run` runs gates 4 to 11 for real: UE 5.8.x, version not in the ledger, tests (`tools/ue/test.ps1` and the pytest suite), the repo checks through `og check` (secrets scan of every tracked file plus the `-Notes` text, asset ledger, decisions), Steam env var names, fresh staging. It also packages a Shipping build (`tools/ue/package.ps1`), checks that the packaged game starts (gate 11) and renders the VDFs from `steam/templates/`. Gates 1 to 3 (on main, clean tree, HEAD pushed) only warn in a dry run.
3. Fix whichever gate failed (exit code `10 + n` is gate n); the tree must be committed and pushed before a real run.
4. Play-test the packaged build the dry run made: `pwsh tools/ue/playtest.ps1 -Target Packaged` (skill `playtest`), and look at `summary.md` and the sheets. The game records itself, so the machine can be used meanwhile; a recording whose frames show anything but the game has valid numbers but nothing to look at, so say so rather than call it reviewed.
5. Claude runs `pwsh tools/steam/release.ps1 dev` (`upload-only` for a first build; `preview` runs the dry run and then a steamcmd preview, which uploads nothing, see `docs/steam/BUILD-WORKFLOW.md`). Since decision 0014 development uploads are Claude's job; the owner can still run the same command. Setting `default` live stays with the owner (see Promote).
6. On success the script commits a row to `docs/steam/BUILDS.md` (and, for `dev`, updates the README's "Build X.Y.Z is live on the private development branch" in the same commit), pushes it, then creates a `v<ver>` prerelease with `gh` and, for `dev` (which sets the build live), a `steam-development` deployment. If steamcmd printed an error or no BuildID, nothing is recorded.

## Promote

Skill: `release`. Script: `tools/steam/release.ps1 promote`. Tools: `gh`, owner in Steamworks.

1. `pwsh tools/steam/release.ps1 promote <ver>` writes `_release/<ver>/` (gitignored): `post.bbcode`, `patch-notes.md`, `github-release.md`, `checklist.md`.
2. Claude fills the `[narrative]` marker in `post.bbcode` and `github-release.md` from the devlogs listed in `patch-notes.md`: player-facing, no IDs, no internal paths.
3. The owner reads the drafts and `checklist.md`, sets the build live on `default` in Steamworks and publishes the post. No script sets `default` live.
4. Once the owner says the build is live, Claude runs `pwsh tools/steam/release.ps1 promoted <ver>` (decision 0024; the owner can run it too), from `main` (exit 11 on any other branch), and only when local `main` is exactly `origin/main` after a fetch (exit 13 otherwise), so its push carries only its own ledger commit. It refuses while a `[narrative]` marker is unfilled; then, inside Claude Code, it asks steamcmd which build is live on the default branch and refuses (exit 40, nothing recorded) unless it is this one. It scans the drafts for secrets, then records `default_live_utc`, makes the GitHub Release the Latest full release, and records a `steam-default` deployment. If the ledger commit or its push fails, the ledger change is undone and it can be run again.

## Cut a milestone

Skill: `milestone`. Tools: `git`, optionally screencast MCP.

1. Commit the tree and make sure the latest shots are in `docs/captures/INDEX.md` (run the `session` routine or the `capture` skill first).
2. `og milestone <N> <slug>` creates the annotated tag `m<N>-<slug>`, writes `docs/milestones/m<N>-<slug>.md` (each camera now versus the previous milestone), scans it with `og secrets`, and commits.
3. Add a two or three sentence summary at the top of the page and commit it separately. Never move the tag.
4. Push the tag only when the owner asks.

## Contribute a system to Game-Systems

Skill: Game-Systems `catalogue-sync` (run from `E:\Game-Systems`). Tools: `git`, `python scripts/catalogue.py`.

1. Build the system as a self-contained plugin under `Game/Plugins/CS<Name>/`: no game-actor assumptions, its own tests, a short README.
2. Commit it here. Uncommitted work is never catalogued.
3. In Game-Systems run `/catalogue-sync open-game-1` (the first time was `new E:/Open-Game-1`). It adds or updates entries in `catalogues/open-game-1.md` and never copies code.
4. `python scripts/catalogue.py build`, then `python scripts/catalogue.py check` must report 0 errors.
5. Commit in Game-Systems (no emojis, no em dashes, no Steam IDs). Push only when the owner says so.
6. Update the row in `docs/systems/README.md` here (Status `contributes` once catalogued).

## Hosted CI and the site

Three GitHub Actions workflows run on GitHub's runners. None of them builds Unreal or touches Steam: those need the local engine and the Steam login, so they stay with `tools/ue/` and `tools/steam/release.ps1`. The details of each job are in `docs/TOOLS.md` (GitHub Actions).

1. `checks` runs on every push to `main` and every pull request: lint, the Python tests on Linux and Windows, `og check --tracked` (secrets, asset licenses, decisions), the commit message and identity scan, `pip-audit`, `og docs check`, a site build, and the release script's tests. A red `checks` on `main` is fixed before the next session ends.
2. `pages` builds the site from `main` and deploys it when the README, `docs/`, `site/` or the `og` tooling change, then fetches the live home page until it matches the build and checks that the main pages answer 200 and a missing page 404. Run it by hand (`gh workflow run pages.yml --repo TMHSDigital/Open-Game-1`) after changing only the Pages settings.
3. `links` follows every external link in the README, `CREDITS.md`, `docs/` and the built site: on pushes that change them, every Monday, and by hand. A dead link is fixed at its source in `docs/` or the README, never in the built site.

To change what the site shows, edit `site/templates/` and `site/static/` (the stills of the game, the stylesheet, the social image) or the docs they read, run `uv run --project tools python -m og site build --out _site` and open `_site/index.html`. Stills on the site and in the README come from a play-test of the current build (`_scratch/playtest/`, skill `playtest`); a still of a retired model or motion is replaced, not kept.
