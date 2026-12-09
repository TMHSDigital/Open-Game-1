<div align="center">

# Combat Simulator

**A combat sandbox where the fight is physics. Built in public with Unreal Engine 5.8, for Steam.**

<img src="site/static/img/fight-kick-wide.webp" width="760" alt="A pale fighter's front kick lands on the orange opponent's midsection; the opponent flashes red and a yellow mark reads 339 stagger." />

<sub>A front kick in build 0.1.36, from a recorded play-test: the captured kick lands 339 cm/s into the opponent's midsection, a stagger.</sub>

<br /><br />

[![Website](https://img.shields.io/badge/Website-tmhsdigital.github.io%2FOpen--Game--1-c26a2a?style=for-the-badge)](https://tmhsdigital.github.io/Open-Game-1/)
[![Open decisions](https://img.shields.io/badge/Open_decisions-weigh_in-4f7fae?style=for-the-badge)](https://github.com/TMHSDigital/Open-Game-1/issues?q=is%3Aissue+is%3Aopen+label%3Adecision)

[![checks](https://github.com/TMHSDigital/Open-Game-1/actions/workflows/checks.yml/badge.svg)](https://github.com/TMHSDigital/Open-Game-1/actions/workflows/checks.yml)
[![pages](https://github.com/TMHSDigital/Open-Game-1/actions/workflows/pages.yml/badge.svg)](https://github.com/TMHSDigital/Open-Game-1/actions/workflows/pages.yml)
[![Unreal Engine 5.8](https://img.shields.io/badge/Unreal_Engine-5.8-313131?logo=unrealengine&logoColor=white)](Game/)
[![License: source-available](https://img.shields.io/badge/license-source--available-lightgrey)](#license)

[Status](#status) · [In the build](#in-the-build) · [Follow along](#follow-along) · [How it is built](#how-it-is-built) · [Open questions](#open-questions) · [Repository map](#repository-map) · [Setting up a clone](#setting-up-a-clone) · [License](#license)

</div>

A strike here is an authored jab, cross, hook or kick, and the body it lands on reacts through the physics engine: the hit is the momentum the strike carries, and it staggers or knocks a body down by the same rules as a thrown ball or a fall (decision 0025). Two realistic, unclothed figures on a grey grid plane fight it out: one is you, the other a dummy that stands still or fights back.

It is an early prototype, made by one developer, and every design decision, work session and Steam build is recorded in this repository as it happens. The art direction is realistic (decision 0021): the fighters are realistic human bodies, the jab, the cross, the rear hook, the kick and the weapon swings are motion-captured (the strikes full-body), and the lead hook is keyframed by script. There is no skin, hair or arena yet; walking, jogging and running are full-body motion capture too, while standing idle and crouching still use stand-in clips.

<table>
<tr>
<td width="33%"><img src="site/static/img/fight-weapon.webp" alt="Seen from behind, the pale fighter swings a rusty pipe into the orange opponent, which flashes red; its shoulder is bruised purple and an orange mark reads 534 knockdown." /></td>
<td width="33%"><img src="site/static/img/fight-straight.webp" alt="The pale fighter's motion-captured cross lands on the orange opponent's face; a yellow mark reads 171 stagger." /></td>
<td width="33%"><img src="site/static/img/fight-taken.webp" alt="The orange opponent's punch lands on the fighter, who flashes red; a red mark reads 80 stagger, and a stamina bar sits over the opponent's head." /></td>
</tr>
<tr>
<td><sub>A forehand with the rusty pipe, from the play-test of 2026-12-09: a knockdown, and the shoulder it struck is bruised.</sub></td>
<td><sub>The motion-captured cross to the head. The mark gives the size of the hit.</sub></td>
<td><sub>The opponent fights back: its punch lands, the struck body flashes, and its stamina bar is over its head.</sub></td>
</tr>
</table>

## Status

| | |
|---|---|
| **Phase** | Early prototype. Movement, a physics body that staggers and falls, simulation runs, five strikes (jab, straight, two hooks, a kick), a block and a dodge, stamina, an opponent that fights back, and six blunt weapons to swing. Realistic bodies (decision 0021), full-body motion-captured jab, cross, rear hook, walk, jog and run (decision 0031), motion-captured weapon swings, a weapon spawn menu. |
| **Engine** | Unreal Engine 5.8, C++ project in [`Game/`](Game/): a start plane, a movement gym and a capture stage |
| **Latest block** | [Decision 0031](docs/decisions/0031-strikes-and-locomotion-are-full-body-cmu-retargets.md): strikes and locomotion become full-body CMU retargets; [0030](docs/decisions/0030-a-weapon-spawn-menu-puts-any-weapon-in-the-player-s-hand.md): a weapon spawn menu |
| **Steam** | Build 0.1.36 is live on the private development branch; build 0.1.23 is live on the default branch (promoted 2026-11-29 UTC); the game is not publicly available yet ([setup checklist](docs/steam/SETUP-CHECKLIST.md), [build history](https://tmhsdigital.github.io/Open-Game-1/builds.html)) |
| **Latest devlog** | [Polish the README and Pages site, and add hosted CI](docs/devlog/2026-12-09-01-polish-the-readme-and-pages-site-and-add.md) |

## In the build

- Fighters stand in an orthodox guard (left hand and foot forward, hands at the face) when an opponent is near. They move in it with short shuffle steps (lead foot first, rear foot after), played backward when backing off, and step sideways to circle, at footwork speed (at most 200 cm/s close to an opponent). The guard holds through the footwork, and the high guard puts the forearms in front of the face.
- Strikes are authored clips. The jab, the cross and the rear (right) hook are full-body motion capture (a boxer from the CMU motion capture database, decisions 0023 and 0031): every bone, hips, legs and torso included, follows the capture, and only the fist is steered onto the target. The kick is a martial artist's captured front kick (CMU subject 144), its foot steered to the body at hip height. The weapon swings (below) are motion-captured too; only the lead hook is still keyframed, since the database has no usable lead hook. The jab steps in off the rear leg, the cross drives the rear leg and turns the hips about 50 degrees, the rear hook turns the body behind the arm, and the kick chambers the knee and drives the foot out while the standing foot stays planted. A punch thrown while walking is thrown with the upper body while the legs keep walking.
- A hit shows on the part it struck while the rest keeps its guard: a clean shot to the head snaps it back and rocks the body. Every hit is heard (a heavier sound for a bigger hit, a dull one on the guard), shakes the camera and freezes the world for an instant, longer for a bigger one.
- Six blunt one-handed weapons (decisions 0028 and 0029): a rusty pipe, a nail bat, a hammer, a crowbar, a tire iron and a police baton (CC0 models by 3dmodelscc0). Held in the right hand, the attack key swings a forehand, and pressed again a backhand: level swings cut from motion-captured swordplay (CMU) and played twice as fast. The whole weapon past the fist can hit, harder than a punch, and its hits stagger, knock down and bruise like any other; a guard takes them by its height. E puts the weapon away at the right hip (you fight bare-handed) and draws it again, or picks up a weapon lying in reach in front (dropping the one you carry); holding E, or G, drops it. A weapon never comes loose on its own, even on a knockdown. The Run tab gives you and the fighting dummies a weapon and lays weapons on the floor; the movement gym has all six beside the start. B opens the weapon menu (decision 0030) without pausing: click a weapon, or press its number, and it is in your hand at once; Shift and the number arms the opponent, and the last rows drop your weapon or take the opponent's away. A dropped weapon falls at your feet instead of being thrown out of your arm.
- Every hit that lands bruises the body part it struck: the part darkens toward red, then purple, as hits add up, and stays bruised until the reset (Settings, Show bruises, hides it).
- Every fighter is a realistic, athletic 180 cm human, generated with MakeHuman and fitted to the game's skeleton (decision 0022). It has no skin, eyes or hair yet. It walks, jogs and runs with full-body motion capture (decision 0031: one gait cycle each from the CMU database, in place, played faster or slower to match its speed; walk 140 cm/s). In the combat stance, the guard bounce, the forward and back shuffle and the side step are a boxer's captured footwork too. Standing idle, crouching and jumping still come from stand-in clips.
- You move with weight: walk, jog, a sprint that builds up, crouch and jump, in first or third person on one key. The upper body is simulated, so hits stagger it, big ones knock it down, and it gets back up on its own.
- The attack key throws a jab, and pressed again straight after, a straight: a one-two. A strike's recovery can be cut short by the next strike, so combinations flow, and a strike pressed while one is still under way is kept and thrown as soon as it can be, so a one-two pressed a little early still lands. Pressed while moving sideways near an opponent it throws a hook from that side. The kick key throws a front kick, slow and heavy, struck with the foot. Every strike goes for the nearest opponent in front of you and steps in when it is out of reach.
- Near an opponent you face it, and backing off is slower than going forward. Holding the block standing raises the high guard and crouched the body guard (decision 0026): each takes most of a hit from in front at its own height, split at the upper chest, and only some of one at the other height. The dodge is a quick step with no immunity: a punch misses because you are no longer where it was going.
- Strikes, dodges and hits taken on the guard cost stamina, shown as a bar under the middle of the screen and over a fighting opponent's head. It comes back after a short pause. Out of it, strikes are slower and weaker and the guard drops until some is back.
- A dummy set to fight back closes in, draws back slowly (its tell) and throws, in a fixed order, a jab, a one-two, a right hook, a kick and a jab with a left hook, then backs off and circles. Against a crouched target it kicks instead, and an armed dummy swings its weapon (a forehand for the jab, a backhand for the straight). It holds off when its own stamina is low and waits while you are down.
- The pause screen's Settings tab, grouped as Look, Display, Audio, Controls and Game: mouse and stick sensitivity, invert Y, field of view, a reticle (a dot at the middle of the screen that lights up when a strike would go for someone), camera shake strength, the hit pause (how long the world freezes on a landed hit, down to none), whether bruises show, master volume, hold or toggle for block and sprint (a toggled guard drops when the guard has to and stays down until pressed again; switching back to hold lets go of a guard or sprint a press had left on), and pausing when the window loses focus.
- Walking into a loose prop shoves it along by the same nudge whatever it weighs; it no longer throws a light box across the map.
- The pause screen's Run tab sets a run up: the map, how many dummies and where they stand, whether they fight back and how long their wind-up is, stamina on or off and how fast it recovers, ball launchers, a time limit and a knockdown goal. A run ends with its results: hits dealt and taken, strikes thrown and landed, by move, strikes taken on a guard, their strikes, dodges, and how often you ran out of stamina. Finished runs are kept on this machine (the last 200, in `Saved/Runs/History.jsonl`), and the Run tab shows the best run with the setup being edited and the most recent ones.

| Do | Keyboard and mouse | Gamepad |
|---|---|---|
| Move, look | WASD, mouse | Left stick, right stick |
| Jab, then straight (a one-two) | Left mouse | Right trigger |
| Hook | Left mouse while moving left or right near an opponent | Right trigger with the left stick sideways |
| Kick | F | RB / right shoulder |
| Swing (holding a weapon): forehand, then backhand | Left mouse | Right trigger |
| Pick up a weapon in reach, or draw or put away your own (tap) | E | Y / top face button |
| Drop the weapon | G, or hold E | Hold Y |
| Weapon menu: any weapon into your hand, or the opponent's (the game keeps running) | B | - |
| Block (hold): high guard standing, body guard crouched | Right mouse | Left trigger |
| Dodge | Q | X / left face button |
| Jump, sprint, walk, crouch | Space, Left Shift, Left Alt, Left Ctrl | A, L3, LB, B |
| First or third person | V | R3 |
| Pause screen (runs, settings, tuning, keys) | Escape or Tab | Start |

These are the default keys. The pause screen's Keys tab changes them, for the keyboard and mouse and for the gamepad: select a key, then press the new one. A key that is already in use is refused, and the change is kept for the next start. Look and the pause keys are fixed. The dev keys (overlay, ragdoll, push, throw, reset, map switch) and the tuning tab are listed in [`docs/WORKFLOWS.md`](docs/WORKFLOWS.md#tune-character-movement).

## Follow along

| Where | What you get |
|---|---|
| [Devlog site](https://tmhsdigital.github.io/Open-Game-1/) | One entry per work session: the goal, what changed, the decisions it touched, and screenshots |
| [Feed](https://tmhsdigital.github.io/Open-Game-1/feed.xml) | An Atom feed of the devlog entries, for any feed reader |
| [Gallery](https://tmhsdigital.github.io/Open-Game-1/gallery.html) | Each fixed camera with a slider to scrub through its shots over time |
| [Decisions](https://tmhsdigital.github.io/Open-Game-1/decisions.html) | What is settled, why, and what was rejected |
| [Open questions](https://github.com/TMHSDigital/Open-Game-1/issues?q=is%3Aissue+is%3Aopen+label%3Adecision) | GitHub Issues where anyone can comment before a decision is made |
| [Steam builds](https://tmhsdigital.github.io/Open-Game-1/builds.html) | Every upload, and when it went live on each Steam branch |

Watch the repository (Watch, Custom, Releases and Issues) to get notified when builds ship and new questions open.

## How it is built

Every piece of work follows the same loop, and every step leaves a public trace.

```mermaid
flowchart LR
    Q["Open question<br/>(GitHub Issue)"] --> S["Work session"]
    S --> C["Fixed-camera<br/>captures"]
    S --> D["Decision record<br/>docs/decisions/"]
    C --> L["Devlog entry"]
    D --> L
    L --> P["Devlog site<br/>(GitHub Pages)"]
    S --> R["Gated release"]
    R --> DEV["Steam: development"]
    DEV -->|"promoted by hand"| DEF["Steam: default"]
```

- Decisions are written down before they are acted on. Open questions live in [`docs/OPEN-DECISIONS.md`](docs/OPEN-DECISIONS.md) and as Issues. Settled ones become numbered records in [`docs/decisions/`](docs/decisions/), listing only the options that were actually weighed.
- A work session ends with a devlog entry, fixed-camera stills of the current build and, when recorded, a short clip. It cannot end until the docs are up to date: the README's status names the newest decision, build and devlog entry, and a session that changed code changed the docs too. Anything captured from the desktop is checked for secrets before it can be published.
- Changes to how the game plays are checked on a recording. The game plays itself through scripted scenarios (moving, the combat stance, punches, every strike, stamina, knockdowns, a fight) with a camera that frames the whole body, and logs what happened. A script records it and cuts a clip, a contact sheet and a summary for each segment, so a change is judged by watching it, not only by tests.
- Releases are gated: one local command checks the tree, runs the tests, scans for secrets, packages a Shipping build, uploads it to Steam's password-protected `development` branch and records it. Promotion to the public `default` branch is always done by hand in Steamworks.
- Nothing private gets in. A secrets scanner runs before every commit (through the commit hook, see [Setting up a clone](#setting-up-a-clone)), in CI and before every release; it opens archives to scan what is inside, and every commit's author and committer email must be a noreply address. Steam App and Depot IDs, keys, account names, unpublished release notes and Steamworks partner-page screenshots never enter the repository.
- Third-party assets are license-checked. Each one is recorded in a ledger with its source and license; anything non-commercial, no-derivatives, share-alike or GPL-family is refused, and [`CREDITS.md`](CREDITS.md) is generated from the ledger.

The details, step by step: [`docs/WORKFLOWS.md`](docs/WORKFLOWS.md). The tools behind them: [`docs/TOOLS.md`](docs/TOOLS.md).

### Tooling

| Tool | Used for |
|---|---|
| [Unreal Engine 5.8](https://www.unrealengine.com/) and Unreal MCP | The game, automation tests, fixed-camera captures |
| [Blender](https://www.blender.org/) with [Blender-Developer-Tools](https://github.com/TMHSDigital/Blender-Developer-Tools) | Models and the Blender to Unreal export pipeline |
| [screencast-mcp](https://github.com/TMHSDigital/screencast-mcp) | Session recordings, contact sheets, redaction, frame-by-frame review of play-tests |
| [ffmpeg](https://ffmpeg.org/) | Encoding and cutting the scripted play-tests, which the game records itself (`tools/ue/playtest.ps1`) |
| [steam-mcp](https://github.com/TMHSDigital/steam-mcp) and steamcmd | Steam branch and build checks, SteamPipe uploads |
| [Free-Game-Dev-Assets](https://github.com/TMHSDigital/Free-Game-Dev-Assets) | Finding free, commercially usable assets |
| `og` (in [`tools/og/`](tools/og/)) | Secrets scan, asset ledger, decisions, sessions, the devlog site |
| [Claude Code](https://claude.com/claude-code) | Pair-building, with project skills in [`.claude/skills/`](.claude/skills/) |

## Open questions

The game's design is being worked out in the open. A few of the open questions, each with an Issue for comments:

| | Question |
|---|---|
| [OD-003](https://github.com/TMHSDigital/Open-Game-1/issues/3) | Modding technology: content plugins, a scripting layer, or both |
| [OD-005](https://github.com/TMHSDigital/Open-Game-1/issues/5) | Multiplayer: none, local or online |
| [OD-007](https://github.com/TMHSDigital/Open-Game-1/issues/7) | Monetization and price |

[All open questions](docs/OPEN-DECISIONS.md)

## Repository map

```
Game/             Unreal Engine 5.8 project: C++ module CombatSimulator (runs, the opponent, hit feedback,
                  the pause screen and settings, the play-test runner); CSCharacter plugin (the character, its
                  physics body, strikes, guard, stamina, bruising and weapons); dev-only CSCapture module;
                  Content/Python/ scripts that generate the maps, input and other assets
Art/              Blender sources (the base character and strikes are built by script); Art/ThirdParty/ for
                  third-party sources (the weapon models, impact sounds)
assets/           THIRD_PARTY.csv, the third-party asset ledger that CREDITS.md is generated from
docs/decisions/   Numbered decision records
docs/devlog/      Session entries and their images
docs/captures/    Fixed-camera definitions and capture index
docs/steam/       Setup checklist, build history, release workflow
tools/og/         Python tooling: secrets, assets, decisions, sessions, site
tools/ue/         Build, test, package, capture and play-test scripts
tools/steam/      Gated Steam release script and its tests
tools/hooks/      Git hooks (secrets, asset and decision checks; Git LFS)
tools/tests/      Tests for the Python tooling
steam/templates/  SteamPipe build configs (no IDs)
site/             Devlog site templates
.github/          CI (checks, the Pages deploy and its live check, external links) and Dependabot
.claude/skills/   Project skills for Claude Code
```

## Setting up a clone

The project is developed on Windows. A fresh clone needs these steps once; the second one matters most, because without it commits are not scanned before they are made:

1. Install [Git LFS](https://git-lfs.com/) and run `git lfs install` (models, maps and Unreal assets are LFS files).
2. Enable the commit hooks: `git config core.hooksPath tools/hooks`. They run the secrets scan, the asset license check and the decisions check on every commit, scan the commit message for secrets, refuse a commit whose author or committer email is not a GitHub noreply address, and carry the Git LFS hooks.
3. Install [uv](https://docs.astral.sh/uv/) and PowerShell 7. Check the tooling with `uv run --project tools pytest tools/tests -q` and `pwsh tools/steam/test-release.ps1`.
4. To build the game: Unreal Engine 5.8 (set `UE_ROOT`, as an environment variable or in `.env`, if it is not in the default location, see [`docs/TOOLS.md`](docs/TOOLS.md)) and Blender for the character build.
5. Steam uploads read their IDs from a local `.env` (copy `.env.example`); that file is never committed.

## Contributing

This is a solo project built in public. Pull requests are not accepted for now ([OD-011](https://github.com/TMHSDigital/Open-Game-1/issues/11)), but comments on the open-question Issues are welcome and read.

## License

Source-available, all rights reserved. The source is public for viewing and learning only: viewing or forking it grants no license to use, copy, modify or distribute it. Third-party assets keep their own licenses (see [`CREDITS.md`](CREDITS.md)). Mod terms will be published separately ([OD-002](https://github.com/TMHSDigital/Open-Game-1/issues/2)). Full text in [LICENSE](LICENSE).
