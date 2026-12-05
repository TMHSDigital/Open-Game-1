---
name: release
description: Steam releases for Combat Simulator through tools/steam/release.ps1. Claude runs dry-run, status and promote (and fills the promotion post from the devlogs); Claude also runs development-branch uploads, and records a promotion once the owner has set the build live on default and Steam shows it (decision 0024). Use when the user says release, ship a build, upload to Steam, promote to default, what is on Steam, or Steam setup status.
allowed-tools: Bash(pwsh tools/steam/release.ps1 dry-run:*) Bash(pwsh tools/steam/release.ps1 status:*) Bash(pwsh tools/steam/release.ps1 promote :*) Bash(pwsh tools/steam/test-release.ps1:*) PowerShell(pwsh tools/steam/release.ps1 dry-run:*) PowerShell(pwsh tools/steam/release.ps1 status:*) PowerShell(pwsh tools/steam/release.ps1 promote :*) Read Edit Grep Bash(git log:*)
---

# Release to Steam

Full reference: `docs/steam/BUILD-WORKFLOW.md`. History: `docs/steam/BUILDS.md`. Owner setup: `docs/steam/SETUP-CHECKLIST.md`.

## Rules

- Claude runs `dry-run`, `status`, `promote <ver>` and the test script `tools/steam/test-release.ps1`, the development-branch uploads in the next rule, and `promoted <ver>` once the owner has set that build live on default.
- Claude runs `dev`, `upload-only` and `preview` itself, always through `tools/steam/release.ps1` and never by calling steamcmd directly or skipping a gate (decision 0014). Claude never sets `default` live. Inside Claude Code, `promoted` (decision 0024) also checks with steamcmd that the build is live on the default branch and refuses with exit 40 otherwise, recording nothing. It runs its checks in this order, and the first failure stops it with nothing recorded:
  1. The version has a build in the ledger, and is not already recorded live on default (exit 1).
  2. On `main` (exit 11).
  3. `git fetch origin main` works, and local `main` is exactly `origin/main`, neither ahead nor behind (exit 13).
  4. No `[narrative]` marker is left in the drafts (exit 1).
  5. Inside Claude Code only: steamcmd shows the build live on default (exit 40).
  6. `og secrets` finds nothing in `_release/<ver>/` (exit 1). If steamcmd asks for a password or a Steam Guard code, stop and ask the owner to log in to steamcmd; never handle the credentials.
- Never pass the script's test-only switches (`-SkipGitGates`, `-CheckCommand`, `-LedgerPath`, `-RepoDir`, `-NoGitHub`, `-WorkDir`, `-BuildDir`). They exist for `tools/steam/test-release.ps1`; the script refuses them anywhere else and whenever they are aimed at this repo (exit 40), and likewise a steamcmd that is a `.ps1` script, whether from `-SteamCmd`, `STEAMCMD_PATH` or `.env`.
- Never set the `default` branch live, and never suggest a command that does.
- Never read `.env`, never print or write App IDs, Depot IDs or the build account name. The script prints only variable names.
- Never attach game files to a GitHub Release.

## Ship a development build

1. Run `pwsh tools/steam/release.ps1 status` and report open setup items. If checklist step 7 is still open (no build yet), the first upload is `upload-only`, not `dev`.
2. Run `pwsh tools/steam/release.ps1 dry-run`. It runs gates 4 to 10 for real, warns on gates 1 to 3 (branch, clean tree, pushed), packages a Shipping build, starts the staged game once to check it (gate 11, a small window that closes itself) and renders the VDFs. It does not bump the version.
3. On a gate failure, read the exit code (`10 + n` is gate n) and fix that gate: commit or push, rebuild and retest, read the start check's result in `_scratch/steam/start-check.txt` and the game's log for gate 11, clean the secret or asset finding (gate 7 scans every tracked file and the `-Notes` text with `og check --only secrets --tracked`; gate 8 is `og check --only assets --only decisions`), or tell the owner which env var names are missing.
4. When the dry run passes and the tree is committed and pushed, run it yourself; do not hand the command to the owner (the owner may still run it in their own terminal if they choose):

   ```powershell
   pwsh tools/steam/release.ps1 dev
   ```

   Do not add `-SkipPackage` here. `tools/ue/package.ps1` writes a stamp next to the package (`<package dir>.stamp.json`: the commit it was built from, whether the tree was dirty, the config), and `dev` and `upload-only` refuse `-SkipPackage` (exit 40, the bump undone) unless that stamp names a clean Shipping build of the very commit being released. `dev` commits the version bump first, so a package made before the run can never match: in practice `dev` always packages. `dry-run` and `preview` accept `-SkipPackage` and only warn about the stamp. For the very first build print `pwsh tools/steam/release.ps1 upload-only` and remind the owner of checklist step 7.

5. Read the result: exit 0 means the ledger row is committed and pushed, the prerelease and deployment exist. Exit 30 or 31 means no ledger row, release or deployment was made; read `_scratch/steam/steamcmd.log` (share the relevant lines with the owner). Usually the version bump was undone too (the message says "undone"). But when steamcmd printed a BuildID before failing, the build may exist on Steam, so the `chore: release <ver>` commit was kept and pushed (the message says "kept and pushed"): the next `dev` takes the next version, and the owner should check that BuildID in Steamworks. Exit 30 mentioning a branch usually means the build uploaded but the `development` branch does not exist yet (setup checklist step 7). Exit 1 with "Upload done as BuildID N; do not re-run" means the upload worked but the ledger commit or push failed: commit and push `docs/steam/BUILDS.md` by hand, never re-run the upload.

## Promote a build to default

1. Pick the version (ask, or take the newest `development` row in `docs/steam/BUILDS.md`).
2. Run `pwsh tools/steam/release.ps1 promote <ver>`. It writes `_release/<ver>/` (gitignored): `post.bbcode`, `patch-notes.md`, `github-release.md`, `checklist.md`.
3. Fill the `[narrative]` marker in both `post.bbcode` and `github-release.md`:
   - Read the devlogs listed under "Sources" in `patch-notes.md` (these are the devlogs since the last default build) and the commit list.
   - Write 1 to 3 short paragraphs for players: what changed and why it matters. Plain words, no emojis, no em dashes, no IDs, no internal paths, nothing from Steamworks pages.
   - BBCode in `post.bbcode` (`[p]`, `[b]`, `[list][*]`), Markdown in `github-release.md`.
   - Also tidy the generated change lists (drop pure tooling commits if they mean nothing to players) and fill Known issues from the devlogs.
4. Show the owner the drafts and `checklist.md`. The owner sets the build live on `default` in Steamworks (and publishes the post once the store page is public). When the owner says it is live, run it yourself:

   ```powershell
   pwsh tools/steam/release.ps1 promoted <ver>
   ```

   It refuses while a `[narrative]` marker is left or when `og secrets` finds anything in `_release/<ver>/` (keep IDs, emails and Steamworks text out of the drafts), refuses (exit 40) unless steamcmd shows the build's BuildID live on the default branch, records `default_live_utc`, turns the prerelease into the Latest full release with `github-release.md` as its body, and records a `steam-default` deployment. Run it from `main`, in step with `origin/main`: on any other branch it exits 11, and when `git fetch origin main` fails, or local `main` has commits `origin/main` lacks (or is behind it), it exits 13, recording nothing in either case, so its push only ever carries its own ledger commit. On 13, read the message: fix the network or remote for a failed fetch, otherwise push the local commits through the normal route (or pull), then run it again. Exit 1 saying the ledger change was undone means the ledger commit or its push failed and nothing is recorded: fix the cause and run it again.

## Check what is on Steam

`pwsh tools/steam/release.ps1 status` shows the last ledger rows, a ledger-versus-Steam comparison with `MISMATCH` lines, and the open setup items. It asks steamcmd with the cached login and never waits at a password prompt, inside Claude Code as well. When steamcmd is missing, not logged in or prints no branches block, it prints `Steam state: unknown` with the reason instead of a comparison: ask the owner to log in to steamcmd. The password-protected `development` branch reads `?` (Steam does not show its build), which is not a mismatch; the default branch is always compared.
