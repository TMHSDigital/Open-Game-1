# Steam build workflow

One script does every Steam release step: `tools/steam/release.ps1`. Git has one branch, `main`. "development" and "default" are **Steam** branches only.

- `development`: password-protected beta branch. `release dev` sets every new build live on it.
- `default`: the public branch. Only the owner changes it, by hand in Steamworks. No script ever sets it live.

Steam setup still to do is in [SETUP-CHECKLIST.md](SETUP-CHECKLIST.md). The upload history is in [BUILDS.md](BUILDS.md).

## Who runs what

| Mode | Command | Who |
|---|---|---|
| `dry-run` | `pwsh tools/steam/release.ps1 dry-run` | anyone, Claude included |
| `status` | `pwsh tools/steam/release.ps1 status` | anyone |
| `promote <ver>` | `pwsh tools/steam/release.ps1 promote 0.1.4` | anyone, Claude included |
| `preview` | `pwsh tools/steam/release.ps1 preview` | Claude or owner |
| `upload-only` | `pwsh tools/steam/release.ps1 upload-only` | Claude or owner |
| `dev` | `pwsh tools/steam/release.ps1 dev` | Claude or owner |
| `promoted <ver>` | `pwsh tools/steam/release.ps1 promoted 0.1.4` | Claude or the owner, after the owner set it live (decision 0024) |

Claude Code runs the development-branch steps (`dev`, `upload-only`, `preview`) since decision 0014, and records a promotion since decision 0024. Inside Claude Code, `promoted` asks steamcmd which BuildID is live on the default (public) branch, after its own checks (not already recorded, on `main`, local `main` exactly `origin/main` after a fetch, no unfilled `[narrative]` marker), and refuses (exit 40, nothing recorded) unless it is that version's. No mode can set `default` live, so the public branch stays with the owner. steamcmd uses the owner's cached login. Inside Claude Code (`CLAUDECODE` set) an upload passes `+@NoPromptForPassword 1`, so if Steam asks for a password or a Steam Guard code the upload fails and the owner logs in to steamcmd again; run from the owner's own terminal, steamcmd prompts instead.

## Modes

| Mode | What it does |
|---|---|
| `dev` | gates, version bump (local commit), package, stage, VDF, steamcmd, set live on `development`, ledger row (commit; the bump and the ledger are pushed together), `v<version>` GitHub prerelease, `steam-development` deployment |
| `upload-only` | the same, with SetLive blank and no deployment. Used for the first build, before the `development` branch exists |
| `dry-run` | gates, package, stage, start check (gate 11) and VDF; prints the steamcmd line. Does not bump the version. Git gates 1 to 3 only warn, so you can dry-run before committing |
| `preview` | like `dry-run`, then steamcmd with `"Preview" "1"`: Steam checks the build and writes logs and a manifest, nothing is uploaded |
| `status` | the ledger versus Steam's real branch state (steamcmd `app_info_print` with `+@NoPromptForPassword 1`), plus the open setup checklist items. If steamcmd fails or prints no branches block, it reports "Steam state: unknown" instead of a mismatch. steamcmd leaves the password-protected `development` branch out of `app_info_print` (or shows it without a build), so that row reads `?` with the reason, not MISMATCH: check the development build in the Steam client. The public branch is always compared. Last, a `Steam env vars:` line runs gate 9's check by name only: it says all set, names the missing variables, or says the IDs are malformed, and never prints a value |
| `promote <ver>` | drafts the promotion into the gitignored `_release/<ver>/`: `post.bbcode`, `patch-notes.md`, `github-release.md`, `checklist.md`. Changes nothing on Steam or in tracked files |
| `promoted <ver>` | after the owner set the build live on `default` and published the post: secret-scans every file in `_release/<ver>/` (a finding exits 1 with nothing recorded), then sets `default_live_utc` in the ledger, stamps the previous default build as replaced, turns the GitHub prerelease into a full release marked Latest with the published text, records a `steam-default` deployment. Run from `main` only (exit 11 otherwise, as gate 1): the ledger commit is pushed to `main`. If that commit or its push fails, the ledger change is undone and the run exits 1, so it can be run again |

Switches for every mode: `-SkipPackage` (reuse the last package in the package folder: `CS_PACKAGE_DIR`, default `E:\CombatSimulatorBuilds\Windows`; see the package stamp below), `-Notes "text"` (added to the build description, the ledger and the release notes; secret-scanned in gate 7, before any upload).

The package stamp: `tools/ue/package.ps1` writes `<package dir>.stamp.json` next to the package folder (not inside it, so it is never staged or uploaded), holding the commit the package was built from, whether the tree had uncommitted changes, the config and the time. It deletes the old stamp first, so a failed packaging run leaves none. `dev` and `upload-only` refuse `-SkipPackage` (exit 40, and the version bump is undone) unless the stamp names a clean Shipping build of the commit being released, and refuse a package with no stamp or an unreadable one (#121). Both commit the version bump before packaging, so no earlier package can match: in practice they always package. `dry-run` and `preview` only warn.

`-Branch` is not a choice: the only accepted value is `development` (surrounding spaces are trimmed). `default` and `public` in any case, any other branch name, and anything that is not a plain lowercase name are refused with exit 40, because no script sets `default` live and the ledger only has `development` and `default` columns.

## Gates

Gates 1 to 10 run in this order on the tree as it is (before the version bump), and gate 11 runs on the staged package. The first failure stops the run with exit code `10 + n`:

| n | Gate | Exit |
|---|---|---|
| 1 | on `main` | 11 |
| 2 | clean tree: no tracked change and no untracked file that is not ignored. Ignored files (`_release/`, `_scratch/`, `.env`) do not count | 12 |
| 3 | HEAD pushed (contained in `origin/main` after a fetch) | 13 |
| 4 | Unreal Engine is 5.8.x (`Engine/Build/Build.version` under `UE_ROOT`) | 14 |
| 5 | the next version is not already in `BUILDS.md` | 15 |
| 6 | tests pass: `tools/ue/test.ps1` (Unreal automation) and the repo's pytest suite | 16 |
| 7 | secret scan is clean: `og check --only secrets --tracked` (the index content of every tracked file, LFS content verified against its pointer) plus the `-Notes` text | 17 |
| 8 | asset ledger and decisions are consistent: `og check --only assets --only decisions` | 18 |
| 9 | `STEAM_APPID`, `STEAM_DEPOT_WIN`, `STEAM_BUILD_ACCOUNT` are set and plausible (numeric, not 480, depot not equal to app). Only names are printed, never values | 19 |
| 10 | the staging folder `_scratch/steam/content` was deleted and recreated empty | 20 |
| 11 | after packaging and staging: the staged game starts. The script runs `CombatSimulator-Win64-Shipping.exe -CSSmokeTest=<file>` once in a small window. The game (`UCSStartupCheck`) waits for the player's character, checks that it has its mesh, physics asset, animation, tuning, mapping context and pause action, writes PASS or FAIL to the file and quits. A failure, a crash, a missing result or no result within 240 s stops the run before steamcmd, and the version bump is undone. Needs a desktop session | 21 |

Gates 6 to 8 run `uv run --locked`, as the hooks and CI do: a `tools/uv.lock` that lags `tools/pyproject.toml` stops the gate instead of being rewritten.

## Exit codes

| Code | Meaning |
|---|---|
| 0 | ok |
| 1 | any other error (bad arguments, packaging failed, a secret in the `_release/<ver>/` draft on `promoted`, a GitHub step failed after the upload, the version bump could not be committed, the ledger commit or push failed on `promoted`). If the ledger commit or push fails after a real upload, the message says "Upload done as BuildID N; do not re-run": commit and push `docs/steam/BUILDS.md` by hand |
| 11 to 21 | gate `code - 10` failed, including a gate whose check itself threw (a tool not on `PATH`, an unreadable file) (#115). 11 is also `promoted` run from a branch other than `main`. 13 is also `promoted` when it cannot fetch `origin main`, or when local `main` is ahead of or behind `origin/main`: its push carries only its own ledger commit, so it first needs `main` to be exactly `origin/main` (#120). Nothing is recorded |
| 30 | steamcmd error: non-zero exit, or any `ERROR!` line even when the exit code is 0. If steamcmd had already printed a BuildID, the build may exist on Steam, so the `chore: release <ver>` bump commit is kept and pushed (the message says so, or says to push it by hand if the push failed); otherwise the bump is undone |
| 31 | steamcmd printed no BuildID |
| 40 | refused: a `-Branch` other than `development` (including `default`, `Default`, ` default`, `public`), `-SkipPackage` on `dev` or `upload-only` with a package whose stamp is missing or does not name a clean Shipping build of the commit being released (the version bump is undone, #121), `promoted` inside Claude Code (`CLAUDECODE` set) for a build steamcmd does not show live on the default branch, or a test-only switch (`-SkipGitGates`, `-CheckCommand`, `-LedgerPath`, `-RepoDir`, `-NoGitHub`, `-WorkDir`, `-BuildDir`) outside `tools/steam/test-release.ps1`, or aimed at this repository even with `RELEASE_TEST_MODE` set (#116), or a steamcmd that is a `.ps1` script (from `-SteamCmd`, `STEAMCMD_PATH` or `.env`) outside it |

On 30 and 31 nothing is recorded: no ledger row, no release, no deployment (on 30 the bump commit may still be pushed, see above).

## Versions

`ProjectVersion` in `Game/Config/DefaultGame.ini` is `0.<milestone>.<build>`. `release dev` and `upload-only` bump the build number after the gates pass, commit `chore: release <version>` locally, then package, so the packaged game reports the version it was uploaded as. To start a new milestone, set `ProjectVersion` to `0.<milestone>.0` by hand and commit; the next release is `0.<milestone>.1`.

The bump commit stays local until steamcmd reports a BuildID. If the bump commit itself fails (a commit hook, for example), the bump is undone and the tree stays clean. If packaging, staging, the start check or steamcmd fails first, the script undoes the bump and nothing is pushed, so the next run uses the same version. If the build uploaded but could not be set live, the bump is kept and pushed, because that version now exists on Steam. The ledger only holds versions that reached Steam. Gate 3 requires local `main` to equal `origin/main`: pull first if it is behind.

## Staging and the VDFs

`tools/ue/package.ps1 -Config Shipping` archives into the package folder (`CS_PACKAGE_DIR`, default `E:\CombatSimulatorBuilds\Windows`), which UAT does not clean between configurations: it can still hold a Development exe, `.pdb` symbols, logs and `Saved/` from test runs. The release therefore copies the Shipping package into a freshly recreated `_scratch/steam/content` and skips:

- `*.pdb`, `*.sym`, `*.psym`, `*.debug`, `*.dmp`, `*.log`
- `steam_appid.txt`, `Manifest_*.txt`
- anything under a `Saved` or `Intermediate` folder
- non-Shipping project executables under `Binaries` (for example a stale `CombatSimulator.exe` from a Development package)

The per-run VDFs are rendered into `_scratch/steam/` from `steam/templates/app_build.vdf` and `steam/templates/depot_build.vdf`, with IDs from the environment and single backslashes. The depot VDF excludes most of the same patterns again (`*.pdb`, `*.sym`, `*.log`, `steam_appid.txt`, `Saved\*`, `Intermediate\*` and more); `*.psym`, which staging skips, is not yet among them (issue #118). The templates never hold real IDs.

## First build

Follow [SETUP-CHECKLIST.md](SETUP-CHECKLIST.md). In short: one steamcmd login with your own Steam account (decision 0010), `.env`, then `release.ps1 upload-only` (no branch exists yet to set live), then create the `development` branch in Steamworks. From then on, use `release.ps1 dev`.

If `dev` fails with exit 30 and mentions a branch, the build may have uploaded but could not be set live: check that the `development` branch exists (checklist step 7).

## Promoting to default

1. `pwsh tools/steam/release.ps1 promote <version>` (Claude can run this through the `release` skill, which also fills the `[narrative]` marker from the devlogs since the last default build).
2. Follow `_release/<version>/checklist.md`: set the build live on `default` in Steamworks, publish `post.bbcode` as a Steam event.
3. `pwsh tools/steam/release.ps1 promoted <version>` (Claude runs it once Steam shows the build live on default; the owner can run it in their own terminal), from `main` (exit 11 otherwise). It fetches `origin main` first and refuses (exit 13) while local `main` is ahead of or behind it, so its push carries only its own ledger commit. It refuses while a `[narrative]` marker is still unfilled, and when `og secrets` finds anything in `_release/<version>/` (the text it publishes).

## Reading the Environments page

Each Steam branch change is also recorded as a GitHub Deployment, so the repo's **Environments** page (repo home, right sidebar, or `/deployments`) shows one timeline per Steam branch:

- `steam-development`: one entry per `release dev`, pointing at the commit that was uploaded. The newest successful entry is what testers on the `development` branch are running.
- `steam-default`: one entry per `release promoted`. The newest is what the public `default` branch runs.

Each entry's commit links to the code; the matching `v<version>` release (prerelease for development-only builds, full release and Latest once promoted) holds the notes and the Steam BuildID. Releases never contain game files: builds ship only through Steam.

If the Environments page, the releases, `BUILDS.md` and Steam disagree, trust Steam, then run `release.ps1 status` to see which ledger row is off.

## Testing the script

`pwsh tools/steam/test-release.ps1` runs every mode against a throwaway git repo, a fake package with stale files, `tools/steam/fake-steamcmd.ps1` and a recording `gh` shim. It never calls the real GitHub or the real steamcmd.
