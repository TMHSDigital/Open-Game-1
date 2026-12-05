# Tests tools/steam/release.ps1 without Steam, GitHub or Unreal: a throwaway git repo with a bare
# "origin", a fake packaged build (with stale files from an older Development package), a fake UE
# root, fake check commands, tools/steam/fake-steamcmd.ps1, and a `gh` recorder placed first on
# PATH. Nothing here talks to the real GitHub or the real steamcmd.
#
# Usage: pwsh tools/steam/test-release.ps1

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$release = Join-Path $PSScriptRoot 'release.ps1'
$fakeSteamcmd = Join-Path $PSScriptRoot 'fake-steamcmd.ps1'
$realRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

$script:failures = 0
$script:passes = 0
function Check([string]$Name, [bool]$Condition, [string]$Detail = '') {
    if ($Condition) { $script:passes++; Write-Host "PASS $Name" }
    else {
        $script:failures++
        Write-Host "FAIL $Name"
        if ($Detail) { Write-Host ($Detail -split "`n" | Where-Object { $_.Trim() } | Select-Object -Last 25 | ForEach-Object { "     | $_" } | Out-String) }
    }
}

function Invoke-Git([string]$Dir) {
    # Remaining args are passed to git; output returned; throws on failure.
    $gitArgs = $args
    $out = & git -C $Dir @gitArgs 2>&1
    if ($LASTEXITCODE -ne 0) { throw "git $($gitArgs -join ' ') failed in ${Dir}: $out" }
    $out
}

$tmp = Join-Path ([IO.Path]::GetTempPath()) ('cs-release-test-' + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Force -Path $tmp | Out-Null

$ledgerHeader = @'
# Steam build ledger

| version | build_id | git_sha | uploaded_utc | development_live_utc | development_replaced_utc | default_live_utc | default_replaced_utc | notes |
|---|---|---|---|---|---|---|---|---|
'@

# --- Shared fixtures (created once) ------------------------------------------------------------

# Fake UE roots: one 5.8.3, one 5.7.4.
function New-FakeUe([string]$Name, [int]$Minor) {
    $root = Join-Path $tmp $Name
    New-Item -ItemType Directory -Force -Path (Join-Path $root 'Engine\Build') | Out-Null
    Set-Content (Join-Path $root 'Engine\Build\Build.version') (@{ MajorVersion = 5; MinorVersion = $Minor; PatchVersion = 3; Changelist = 1 } | ConvertTo-Json)
    $root
}
$ue58 = New-FakeUe 'ue58' 8
$ue57 = New-FakeUe 'ue57' 7

# Fake package archive. It mimics the real archive dir, which is not cleaned between configs:
# a stale Development exe and .pdb files sit next to the Shipping build, plus run output.
$build = Join-Path $tmp 'archive\Windows'
$bin = Join-Path $build 'CombatSimulator\Binaries\Win64'
New-Item -ItemType Directory -Force -Path $bin, (Join-Path $build 'CombatSimulator\Content\Paks'), (Join-Path $build 'CombatSimulator\Saved\Logs'), (Join-Path $build 'CombatSimulator\Saved\Crashes\UECC-1'), (Join-Path $build 'Engine\Saved\Config'), (Join-Path $build 'CombatSimulator\Intermediate') | Out-Null
Set-Content (Join-Path $build 'CombatSimulator.exe') 'launcher'
Set-Content (Join-Path $bin 'CombatSimulator-Win64-Shipping.exe') 'shipping'
Set-Content (Join-Path $bin 'CombatSimulator-Win64-Shipping.pdb') 'pdb'
Set-Content (Join-Path $bin 'CombatSimulator-Win64-Shipping.psym') 'psym'
Set-Content (Join-Path $bin 'CombatSimulator.exe') 'STALE development exe'
Set-Content (Join-Path $bin 'CombatSimulator.pdb') 'STALE development pdb'
Set-Content (Join-Path $bin 'CombatSimulator-Win64-DebugGame.exe') 'STALE debuggame exe'
Set-Content (Join-Path $bin 'tbb12.dll') 'dll'
Set-Content (Join-Path $build 'CombatSimulator\Content\Paks\CombatSimulator-Windows.pak') 'pak'
Set-Content (Join-Path $build 'CombatSimulator\Saved\Logs\CombatSimulator.log') 'log'
Set-Content (Join-Path $build 'CombatSimulator\Saved\Crashes\UECC-1\UEMinidump.dmp') 'dump'
Set-Content (Join-Path $build 'Engine\Saved\Config\Manifest.ini') 'saved'
Set-Content (Join-Path $build 'CombatSimulator\Intermediate\x.txt') 'intermediate'
Set-Content (Join-Path $build 'steam_appid.txt') '480'
Set-Content (Join-Path $build 'Manifest_NonUFSFiles_Win64.txt') 'manifest'
Set-Content (Join-Path $build 'crashreporter.sym') 'symbols'
Set-Content (Join-Path $build 'NOTICES.txt') 'notices'

# Fake check command: gates 6 (tests), 7 (secrets), 8 (assets), packaging, gate 11 (start) and the
# promoted draft scan run it with the check name. release.ps1 puts the real command in RELEASE_REAL_CHECK (JSON); with
# FAKE_CHECK_REAL=<name> the fake runs that real command instead of pretending.
$checkCmd = Join-Path $tmp 'fake-check.ps1'
Set-Content $checkCmd @'
param([string]$Name)
if ($env:FAKE_CHECK_FAIL -eq $Name) { Write-Output "fake $Name check failed"; exit 1 }
if ($Name -eq 'package') {
    # Stands in for tools/ue/package.ps1: the fixture archive is the package; the stamp is written
    # by the real env.ps1 code from the repo release.ps1 runs in (its current directory).
    . $env:FAKE_ENV_PS1
    Write-PackageStamp $env:CS_PACKAGE_DIR 'Shipping' (Get-SourceState (Get-Location).Path)
    Write-Output $env:CS_PACKAGE_DIR
    exit 0
}
if ($env:FAKE_CHECK_REAL -eq $Name) {
    $real = @($env:RELEASE_REAL_CHECK | ConvertFrom-Json)
    $exe = $real[0]; $rest = @($real | Select-Object -Skip 1)
    & $exe @rest
    exit $LASTEXITCODE
}
Write-Output "fake $Name check ok"
exit 0
'@

# gh recorder, first on PATH: one JSON line per call, with --input and --notes-file contents.
$shimDir = Join-Path $tmp 'shim'
New-Item -ItemType Directory -Force -Path $shimDir | Out-Null
Set-Content (Join-Path $shimDir 'gh.ps1') @'
$entry = [ordered]@{ args = @($args | ForEach-Object { "$_" }); input = ''; notes = '' }
$i = [array]::IndexOf($args, '--input')
if ($i -ge 0) { $entry.input = Get-Content -LiteralPath $args[$i + 1] -Raw }
$n = [array]::IndexOf($args, '--notes-file')
if ($n -ge 0) { $entry.notes = Get-Content -LiteralPath $args[$n + 1] -Raw }
Add-Content -LiteralPath $env:GH_RECORD -Value ($entry | ConvertTo-Json -Compress -Depth 5)
if ($env:GH_FAIL) { Write-Output 'gh: simulated failure'; exit 1 }
if (@($args | Where-Object { "$_" -match '/deployments$' }).Count -gt 0) { Write-Output '4242' }
exit 0
'@

# --- Per-scenario fixture: a git repo with a bare origin -------------------------------------
$script:fx = $null
function New-Fixture {
    $root = Join-Path $tmp ('fx-' + [guid]::NewGuid().ToString('N').Substring(0, 6))
    $remote = Join-Path $root 'origin.git'
    $repo = Join-Path $root 'repo'
    $work = Join-Path $root 'work'
    New-Item -ItemType Directory -Force -Path $repo | Out-Null
    & git init -q --bare -b main $remote
    Invoke-Git $repo init -q -b main | Out-Null
    Invoke-Git $repo config user.name 'Release Test' | Out-Null
    Invoke-Git $repo config user.email 'release-test@example.com' | Out-Null
    Invoke-Git $repo config commit.gpgsign false | Out-Null
    Invoke-Git $repo config core.hooksPath .no-hooks | Out-Null
    Invoke-Git $repo remote add origin $remote | Out-Null

    Copy-Item (Join-Path $realRoot '.gitignore') (Join-Path $repo '.gitignore')
    New-Item -ItemType Directory -Force -Path (Join-Path $repo 'Game\Config'), (Join-Path $repo 'docs\steam'), (Join-Path $repo 'docs\devlog'), (Join-Path $repo 'steam') | Out-Null
    Set-Content (Join-Path $repo 'Game\Config\DefaultGame.ini') "[/Script/EngineSettings.GeneralProjectSettings]`r`nProjectName=CombatSimulator`r`nProjectVersion=0.1.0`r`n"
    Set-Content (Join-Path $repo 'docs\steam\BUILDS.md') $ledgerHeader
    Set-Content (Join-Path $repo 'docs\steam\SETUP-CHECKLIST.md') "# Setup`r`n`r`n1. Create the app. *Done 2026-11-01.*`r`n2. Add the depot. *Pending.*`r`n3. Build account. *Blocked on owner.*`r`n"
    Set-Content (Join-Path $repo 'docs\devlog\2026-11-20-01-first.md') "# First devlog`r`n"
    Copy-Item (Join-Path $realRoot 'steam\templates') (Join-Path $repo 'steam\templates') -Recurse
    Invoke-Git $repo add -A | Out-Null
    Invoke-Git $repo commit -q -m 'initial' | Out-Null
    Set-Content (Join-Path $repo 'docs\devlog\2026-11-21-01-second.md') "# Second devlog`r`n"
    Invoke-Git $repo add -A | Out-Null
    Invoke-Git $repo commit -q -m 'feat: second change' | Out-Null
    Invoke-Git $repo push -q -u origin main | Out-Null

    $script:fx = [pscustomobject]@{
        Root = $root; Remote = $remote; Repo = $repo; Work = $work
        Ledger = Join-Path $repo 'docs\steam\BUILDS.md'
        Record = Join-Path $root 'gh-record.jsonl'
        FirstSha = (Invoke-Git $repo rev-list --max-parents=0 HEAD | Select-Object -First 1).Trim()
        Head = (Invoke-Git $repo rev-parse HEAD).Trim()
    }
    $script:fx
}

# Runs release.ps1 in a child pwsh with test env vars; restores the parent env afterwards.
function Invoke-Release([string[]]$Arguments, [hashtable]$EnvOverride = @{}, [switch]$NoDefaults, [string]$Script = $release) {
    $envVars = [ordered]@{
        STEAM_APPID = '1234560'; STEAM_DEPOT_WIN = '1234561'; STEAM_BUILD_ACCOUNT = 'fake_builder'  # og-secrets: allow (fake test IDs)
        STEAMCMD_PATH = $null; CLAUDECODE = $null; UE_ROOT = $ue58; RELEASE_TEST_MODE = '1'
        FAKE_STEAMCMD_MODE = 'ok'; FAKE_STEAMCMD_BUILDID = '98765'; FAKE_STEAMCMD_BRANCHES = $null
        FAKE_CHECK_FAIL = $null; FAKE_CHECK_REAL = $null; FAKE_STEAMCMD_INFO = $null; FAKE_STEAMCMD_LOG = $null
        GH_RECORD = $script:fx.Record; GH_FAIL = $null; PATH = "$shimDir;$env:PATH"
        FAKE_ENV_PS1 = (Join-Path $realRoot 'tools\ue\env.ps1'); CS_PACKAGE_DIR = $null
    }
    foreach ($k in $EnvOverride.Keys) { $envVars[$k] = $EnvOverride[$k] }
    $saved = @{}
    foreach ($k in $envVars.Keys) {
        $saved[$k] = [Environment]::GetEnvironmentVariable($k)
        [Environment]::SetEnvironmentVariable($k, $envVars[$k], 'Process')
    }
    $base = @()
    if (-not $NoDefaults) {
        $base = @('-RepoDir', $script:fx.Repo, '-WorkDir', $script:fx.Work, '-BuildDir', $build,
            '-SteamCmd', $fakeSteamcmd, '-CheckCommand', $checkCmd)
    }
    try {
        $out = & pwsh -NoProfile -File $Script @Arguments @base 2>&1
        [pscustomobject]@{ Code = $LASTEXITCODE; Output = ($out | Out-String) }
    }
    finally {
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k], 'Process') }
    }
}

function Get-GhCalls {
    if (-not (Test-Path -LiteralPath $script:fx.Record)) { return , @() }
    , @(Get-Content -LiteralPath $script:fx.Record | Where-Object { $_ } | ForEach-Object { $_ | ConvertFrom-Json })
}

function Get-LedgerRows([string]$Path) {
    $rows = @()
    foreach ($line in Get-Content -LiteralPath $Path) {
        $c = @($line -split '\|' | ForEach-Object { $_.Trim() })
        if ($c.Count -ge 11 -and $c[1] -match '^\d+\.\d+\.\d+$') {
            $rows += [pscustomobject]@{ version = $c[1]; build_id = $c[2]; git_sha = $c[3]; uploaded_utc = $c[4]
                development_live_utc = $c[5]; development_replaced_utc = $c[6]; default_live_utc = $c[7]; default_replaced_utc = $c[8]; notes = $c[9] }
        }
    }
    , $rows
}

# The fixture archive's package stamp (tools/ue/package.ps1 writes the real one): $null removes it.
$stampPath = "$build.stamp.json"
function Set-Stamp([string]$Commit, [bool]$Dirty = $false, [string]$Config = 'Shipping') {
    if (-not $Commit) { Remove-Item -LiteralPath $stampPath -ErrorAction SilentlyContinue; return }
    [ordered]@{ commit = $Commit; dirty = $Dirty; config = $Config; packaged_utc = '2026-12-05T10:00:00Z' } | ConvertTo-Json | Set-Content -LiteralPath $stampPath
}

function New-TempLedger([string[]]$Rows) {
    $p = Join-Path $script:fx.Root ('ledger-' + [guid]::NewGuid().ToString('N').Substring(0, 6) + '.md')
    Set-Content -LiteralPath $p -Value ($ledgerHeader + "`r`n" + ($Rows -join "`r`n"))
    $p
}

try {
    # --- Unit checks on pure functions (dot-sourced: functions only) ---------------------------
    . $release

    # --- tools/ue/env.ps1: machine paths come from the environment, then from .env (issue 45) ---
    $envScript = Join-Path $realRoot 'tools\ue\env.ps1'
    $envFile = Join-Path $tmp 'paths.env'
    Set-Content -LiteralPath $envFile -Value @('STEAM_APPID=1234560', 'CS_TEST_ONLY_PATH = "D:\Engines\UE_5.8"', 'CS_PACKAGE_DIR=')  # og-secrets: allow (fake test ID)
    $savedUe = $env:UE_ROOT
    try {
        $env:UE_ROOT = Join-Path $tmp 'FromEnvironment'  # the default engine drive may not exist here
        $fromFile = & pwsh -NoProfile -Command ". '$envScript'; Get-LocalSetting 'CS_TEST_ONLY_PATH' '$envFile'"
        $emptyKey = & pwsh -NoProfile -Command ". '$envScript'; [string](Get-LocalSetting 'CS_PACKAGE_DIR' '$envFile')"
        $env:UE_ROOT = Join-Path $tmp 'FromEnvironment'
        $fromEnv = & pwsh -NoProfile -Command ". '$envScript'; Get-LocalSetting 'UE_ROOT' '$envFile'"
    }
    finally { $env:UE_ROOT = $savedUe }
    Check 'env.ps1 reads a key from a .env file when the variable is not set' ("$fromFile" -eq 'D:\Engines\UE_5.8') "$fromFile"
    Check 'env.ps1: an empty .env value counts as not set' (-not "$emptyKey") "$emptyKey"
    Check 'env.ps1: the environment variable wins over .env' ("$fromEnv" -eq (Join-Path $tmp 'FromEnvironment')) "$fromEnv"
    # An editor counts as having this project open only for this checkout's .uproject (issue 137).
    $matcher = & pwsh -NoProfile -Command @"
. '$envScript'
`$p = 'D:\Work\Open-Game-1\Game\CombatSimulator.uproject'
@(
  (Test-OpensProject '"C:\UE\UnrealEditor.exe" "D:\Work\Open-Game-1\Game\CombatSimulator.uproject" -game' `$p),
  (Test-OpensProject 'UnrealEditor-Cmd.exe d:/work/open-game-1//game/combatsimulator.uproject -ExecCmds=x' `$p),
  (Test-OpensProject 'UnrealEditor-Cmd.exe "E:\.flights\Open-Game-1\wt\Game\CombatSimulator.uproject"' `$p),
  (Test-OpensProject '' `$p)
) -join ','
"@
    Check 'env.ps1: an editor opening this checkout''s uproject matches, any case or slash' ("$matcher" -match '^True,True,') "$matcher"
    Check 'env.ps1: an editor opening another checkout''s uproject, or no command line, does not' ("$matcher" -match ',False,False$') "$matcher"
    # The package stamp (issue 121): Test-PackageStamp accepts only a clean Shipping build of the commit.
    $sha40 = 'a' * 40; $other40 = 'b' * 40
    $stampChecks = foreach ($case in @(
            @{ Name = 'none' }, @{ Name = 'match'; Stamp = @{ commit = $sha40; dirty = $false; config = 'Shipping' } },
            @{ Name = 'other'; Stamp = @{ commit = $other40; dirty = $false; config = 'Shipping' } },
            @{ Name = 'dirty'; Stamp = @{ commit = $sha40; dirty = $true; config = 'Shipping' } },
            @{ Name = 'devcfg'; Stamp = @{ commit = $sha40; dirty = $false; config = 'Development' } },
            @{ Name = 'nofields'; Stamp = @{ note = 'x' } })) {
        $dir = Join-Path $tmp "stamp-$($case.Name)\Windows"
        if ($case.ContainsKey('Stamp')) { New-Item -ItemType Directory -Force -Path (Split-Path $dir) | Out-Null; $case.Stamp | ConvertTo-Json | Set-Content -LiteralPath "$dir.stamp.json" }
        $out = & pwsh -NoProfile -Command ". '$envScript'; `$p = Test-PackageStamp '$dir' '$sha40'; if (`$p) { `$p } else { 'OK' }"
        "$($case.Name)=$out"
    }
    $stampText = $stampChecks -join "`n"
    Check 'Package stamp: a clean Shipping build of the commit is accepted' ($stampText -match '(?m)^match=OK$') $stampText
    Check 'Package stamp: no stamp, another commit, a dirty tree, a Development build or a stamp without fields is refused' (@('none', 'other', 'dirty', 'devcfg', 'nofields' | Where-Object { $stampText -notmatch "(?m)^$_=(?!OK$)." }).Count -eq 0 -and $stampText -match 'none=.*no stamp' -and $stampText -match 'other=.*bbbbbbbbbb') $stampText
    Check 'Next version bumps the build number' ((Get-NextVersion '0.1.0') -eq '0.1.1')

    # Gate 11's start check on a real process (issue 39): no exe, and an exe that exits without a
    # result (a crash at start; where.exe stands in for the game).
    $startDir = Join-Path $tmp 'startcheck'
    $startResult = Join-Path $startDir 'result.txt'
    Check 'Start check: no Shipping exe is a problem' ((Invoke-StartCheck $startDir 'CombatSimulator' $startResult) -match 'no CombatSimulator-Win64-Shipping\.exe')
    $fakeGameDir = Join-Path $startDir 'CombatSimulator\Binaries\Win64'
    New-Item -ItemType Directory -Force -Path $fakeGameDir | Out-Null
    Copy-Item -LiteralPath (Join-Path $env:SystemRoot 'System32\where.exe') -Destination (Join-Path $fakeGameDir 'CombatSimulator-Win64-Shipping.exe')
    Set-Content -LiteralPath $startResult 'PASS'
    $crash = Invoke-StartCheck $startDir 'CombatSimulator' $startResult 30
    Check 'Start check: a game that exits without a result fails, even with a stale PASS file left over' ($crash -match 'without a start check result') $crash
    Check 'Next version keeps the milestone' ((Get-NextVersion '0.3.17') -eq '0.3.18')
    $threw = $false; try { Get-NextVersion '1.2' | Out-Null } catch { $threw = $true }
    Check 'Next version refuses a version not shaped 0.<milestone>.<build>' $threw
    Check 'IDs: missing App ID is a problem' ((Test-SteamIds '' '1234561').Count -gt 0)
    Check 'IDs: App ID 480 is refused' ((Test-SteamIds '480' '481').Count -gt 0)
    Check 'IDs: depot equal to app is refused' ((Test-SteamIds '1234560' '1234560').Count -gt 0)
    Check 'IDs: plausible IDs pass' ((Test-SteamIds '1234560' '1234561').Count -eq 0)
    # steamcmd writes a quote inside a value as \" (issue 117): an escaped quote and a brace in a
    # description must not shift the parser's depth.
    $info = Get-SteamBranchInfo @('"branches"', '{', '"public"', '{', '"description" "say \"hi {\" there"', '"buildid" "4321"', '}', '"development"', '{', '"buildid" "5678"', '}', '}')
    Check 'Branch parser: an escaped quote and a brace in a description do not hide a buildid' ($info.ContainsKey('public') -and $info['public'].BuildId -eq '4321' -and $info.ContainsKey('development') -and $info['development'].BuildId -eq '5678') ($info | ConvertTo-Json -Depth 3)
    Check 'BuildID parsed from steamcmd output' ((Get-BuildIdFromLog @('noise', 'Successfully finished AppID build (BuildID 4242).')) -eq '4242')
    Check 'No BuildID gives null' ($null -eq (Get-BuildIdFromLog @('noise only')))
    $cl = Join-Path $tmp 'checklist.md'
    Set-Content $cl "# S`r`n`r`n1. One. *Done 2026-11-01.*`r`n2. Two. *Pending.*`r`n3. Three. *Blocked until the first build.*`r`n4. Four. *Done (depot exists); verify the OS.*`r`nNot an item. *Pending.*"
    $open = @(Get-OpenChecklistItems $cl)
    Check 'Checklist: open items are those not marked Done' ($open.Count -eq 2 -and $open[0] -match 'Two' -and $open[1] -match 'Three')
    # The upload modes (one table, Get-UploadMode): what each one does.
    $dev = Get-UploadMode 'dev'; $only = Get-UploadMode 'upload-only'; $dry = Get-UploadMode 'dry-run'; $pre = Get-UploadMode 'preview'
    Check 'Modes: dev bumps, uploads, records and sets live' ($dev.Bump -and $dev.Steam -and $dev.Record -and $dev.SetLive -and $dev.RenderSetLive -and -not $dev.Preview -and -not $dev.GitWarnOnly)
    Check 'Modes: upload-only bumps, uploads and records, never sets live' ($only.Bump -and $only.Steam -and $only.Record -and -not $only.SetLive -and -not $only.RenderSetLive -and -not $only.GitWarnOnly)
    Check 'Modes: dry-run renders the set-live branch but never bumps, uploads or records' ($dry.RenderSetLive -and -not ($dry.Bump -or $dry.Steam -or $dry.Record -or $dry.SetLive) -and $dry.GitWarnOnly)
    Check 'Modes: preview runs a SteamPipe preview and records nothing' ($pre.Steam -and $pre.Preview -and -not ($pre.Bump -or $pre.Record -or $pre.SetLive -or $pre.RenderSetLive) -and $pre.GitWarnOnly)
    $refused = $false; try { Get-UploadMode 'status' | Out-Null } catch { $refused = $true }
    Check 'Modes: status is not an upload mode' $refused

    # The fixture tools/tests/test_session.py also reads: the Python copy of the rule (og session) must agree.
    $fixtures = Join-Path $realRoot 'tools/tests/fixtures'
    $shared = @(Get-OpenChecklistItems (Join-Path $fixtures 'setup-checklist.md'))
    $expected = @(Get-Content -Raw (Join-Path $fixtures 'setup-checklist.open.json') | ConvertFrom-Json)
    Check 'Checklist: the shared fixture gives the same open items as og session' (($shared -join "`n") -ceq ($expected -join "`n")) ($shared -join "`n")

    $stage = Join-Path $tmp 'unit-stage'
    New-Item -ItemType Directory -Force -Path $stage | Out-Null
    Copy-PackageToStaging -From $build -To $stage -Project 'CombatSimulator' | Out-Null
    $staged = @(Get-ChildItem -LiteralPath $stage -Recurse -File | ForEach-Object { [IO.Path]::GetRelativePath($stage, $_.FullName) })
    Check 'Staging keeps the launcher, Shipping exe, pak and dlls' (($staged -contains 'CombatSimulator.exe') -and ($staged -contains 'CombatSimulator\Binaries\Win64\CombatSimulator-Win64-Shipping.exe') -and ($staged -contains 'CombatSimulator\Content\Paks\CombatSimulator-Windows.pak') -and ($staged -contains 'CombatSimulator\Binaries\Win64\tbb12.dll')) ($staged -join "`n")
    $leaked = @($staged | Where-Object { $_ -match '\.(pdb|log|sym|psym|dmp)$' -or $_ -match '(^|\\)(Saved|Intermediate)\\' -or $_ -match 'steam_appid\.txt$' -or $_ -match '^Manifest_' -or $_ -eq 'CombatSimulator\Binaries\Win64\CombatSimulator.exe' -or $_ -match 'DebugGame' })
    Check 'Stale archive files (Development exe, pdb, logs, Saved, Intermediate, steam_appid.txt, symbols) never reach staging' ($leaked.Count -eq 0) ($leaked -join "`n")
    $noShip = Join-Path $tmp 'noship'
    New-Item -ItemType Directory -Force -Path (Join-Path $noShip 'CombatSimulator\Binaries\Win64') | Out-Null
    Set-Content (Join-Path $noShip 'CombatSimulator.exe') 'x'
    Set-Content (Join-Path $noShip 'CombatSimulator\Binaries\Win64\CombatSimulator.exe') 'dev'
    $threw = $false; try { Copy-PackageToStaging -From $noShip -To (Join-Path $tmp 'unit-stage2') -Project 'CombatSimulator' | Out-Null } catch { $threw = $true }
    Check 'Staging refuses an archive with no Shipping exe' $threw

    # --- Gates: each fails with its own exit code ------------------------------------------------
    New-Fixture | Out-Null
    Invoke-Git $fx.Repo checkout -q -b feature | Out-Null
    $r = Invoke-Release @('dev', '-NoGitHub')
    Check 'Gate 1: not on main exits 11' ($r.Code -eq 11) $r.Output
    Invoke-Git $fx.Repo checkout -q main | Out-Null

    Add-Content (Join-Path $fx.Repo 'docs\devlog\2026-11-20-01-first.md') 'edit'
    $r = Invoke-Release @('dev', '-NoGitHub')
    Check 'Gate 2: tracked change exits 12' ($r.Code -eq 12) $r.Output
    Invoke-Git $fx.Repo checkout -q -- . | Out-Null

    Set-Content (Join-Path $fx.Repo 'new-untracked.txt') 'x'
    $r = Invoke-Release @('dev', '-NoGitHub')
    Check 'Gate 2: untracked, not ignored file exits 12' ($r.Code -eq 12) $r.Output
    Remove-Item (Join-Path $fx.Repo 'new-untracked.txt')

    Invoke-Git $fx.Repo commit -q --allow-empty -m 'local only' | Out-Null
    $r = Invoke-Release @('dev', '-NoGitHub')
    Check 'Gate 3: HEAD not pushed exits 13' ($r.Code -eq 13) $r.Output
    Invoke-Git $fx.Repo push -q origin main | Out-Null

    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates') @{ UE_ROOT = $ue57 }
    Check 'Gate 4: wrong UE version exits 14' ($r.Code -eq 14) $r.Output
    # A check that throws is still its gate failing (issue 115): a Build.version that is not JSON.
    $ueBad = Join-Path $tmp 'uebad'
    New-Item -ItemType Directory -Force -Path (Join-Path $ueBad 'Engine\Build') | Out-Null
    Set-Content (Join-Path $ueBad 'Engine\Build\Build.version') 'not json {'
    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates') @{ UE_ROOT = $ueBad }
    Check 'Gate 4: a check that throws (unreadable Build.version) exits 14, not 1' ($r.Code -eq 14 -and $r.Output -match 'Gate 4 failed') $r.Output

    $usedLedger = New-TempLedger @("| 0.1.1 | 11111 | $($fx.FirstSha) | 2026-11-20T10:00:00Z | | | | | |")
    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates', '-LedgerPath', $usedLedger)
    Check 'Gate 5: version already in ledger exits 15' ($r.Code -eq 15) $r.Output

    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates') @{ FAKE_CHECK_FAIL = 'tests' }
    Check 'Gate 6: tests failed exits 16' ($r.Code -eq 16) $r.Output
    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates') @{ FAKE_CHECK_FAIL = 'secrets' }
    Check 'Gate 7: secrets found exits 17' ($r.Code -eq 17) $r.Output
    # Gate 7 for real: og secrets --tracked over the fixture repo, and -Notes, before any upload.
    $r = Invoke-Release @('dry-run') @{ FAKE_CHECK_REAL = 'secrets' }
    Check 'Gate 7 (real og secrets --tracked): clean fixture passes' ($r.Code -eq 0 -and $r.Output -match 'gate 7 ok' -and $r.Output -match '--tracked') $r.Output
    $planted = 'STEAM_APPID=' + '7654321'  # og-secrets: allow (fake test ID)
    Set-Content (Join-Path $fx.Repo 'docs\leak.md') "config: $planted"
    Invoke-Git $fx.Repo add -A | Out-Null
    Invoke-Git $fx.Repo commit -q -m 'docs: planted fixture' | Out-Null
    $r = Invoke-Release @('dry-run') @{ FAKE_CHECK_REAL = 'secrets' }
    Check 'Gate 7 (real og secrets --tracked): planted tracked secret exits 17' ($r.Code -eq 17 -and $r.Output -match 'docs/leak\.md' -and $r.Output -notmatch '7654321') $r.Output
    Invoke-Git $fx.Repo rm -q 'docs/leak.md' | Out-Null
    Invoke-Git $fx.Repo commit -q -m 'docs: drop planted fixture' | Out-Null
    $steamLog = Join-Path $fx.Root 'steamcmd-args.log'
    $before = Get-Content -LiteralPath $fx.Ledger -Raw
    $r = Invoke-Release @('dev', '-SkipGitGates', '-Notes', "see $planted") @{ FAKE_CHECK_REAL = 'secrets'; FAKE_STEAMCMD_LOG = $steamLog }
    Check 'Gate 7: a secret in -Notes exits 17 before any upload' ($r.Code -eq 17 -and -not (Test-Path -LiteralPath $steamLog) -and $r.Output -notmatch '7654321') $r.Output
    Check 'Gate 7: -Notes finding records nothing' ((Get-Content -LiteralPath $fx.Ledger -Raw) -eq $before -and (Get-GhCalls).Count -eq 0)

    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates') @{ FAKE_CHECK_FAIL = 'assets' }
    Check 'Gate 8: asset check failed exits 18' ($r.Code -eq 18) $r.Output

    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates') @{ STEAM_APPID = $null }
    Check 'Gate 9: missing env var exits 19 and names it' ($r.Code -eq 19 -and $r.Output -match 'STEAM_APPID') $r.Output
    Check 'Gate 9: no values printed' ($r.Output -notmatch '1234561' -and $r.Output -notmatch 'fake_builder') $r.Output
    $r = Invoke-Release @('dry-run') @{ STEAM_APPID = $null; STEAM_DEPOT_WIN = $null; STEAM_BUILD_ACCOUNT = $null }
    Check 'Gate 9: dry-run also stops, naming every missing var' ($r.Code -eq 19 -and $r.Output -match 'STEAM_APPID' -and $r.Output -match 'STEAM_DEPOT_WIN' -and $r.Output -match 'STEAM_BUILD_ACCOUNT') $r.Output

    $stagingDir = Join-Path $fx.Work 'content'
    New-Item -ItemType Directory -Force -Path $stagingDir | Out-Null
    $lockPath = Join-Path $stagingDir 'locked.bin'
    Set-Content $lockPath 'held open'
    $lock = [IO.File]::Open($lockPath, 'Open', 'Read', 'None')
    try { $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates') }
    finally { $lock.Dispose() }
    Check 'Gate 10: staging not fresh exits 20' ($r.Code -eq 20) $r.Output

    # --- Review Focus 4: ignored-only dirt passes; full bump, commit, push path -----------------
    New-Fixture | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $fx.Repo '_release\x'), (Join-Path $fx.Repo '_scratch') | Out-Null
    Set-Content (Join-Path $fx.Repo '_release\x\post.bbcode') 'draft'
    Set-Content (Join-Path $fx.Repo '_scratch\note.txt') 'scratch'
    Set-Content (Join-Path $fx.Repo '.env') 'UNRELATED_SETTING=1'
    # A README whose status names the development build, as the real one does, right after that
    # build was promoted: the same build on both branches.
    Set-Content (Join-Path $fx.Repo 'README.md') "| **Steam** | Build 0.1.0 is live on the private development branch and on the default branch (promoted 2026-11-28) |"
    Invoke-Git $fx.Repo add README.md | Out-Null
    Invoke-Git $fx.Repo commit -q -m 'docs: readme' | Out-Null
    Invoke-Git $fx.Repo push -q origin HEAD:main | Out-Null
    $r = Invoke-Release @('dev', '-NoGitHub')
    Check 'Review Focus 4: ignored-only dirty tree (_release/x, .env) passes the clean-tree gate' ($r.Code -eq 0) $r.Output
    $remoteReadme = (Invoke-Git $fx.Remote show 'main:README.md') -join "`n"
    Check 'dev names the new build in the README, in the ledger commit' ($remoteReadme -match 'Build 0\.1\.1 is live on the private development branch') $remoteReadme
    Check 'dev keeps the promoted build on the default branch in the README, not the new one' ($remoteReadme -match 'Build 0\.1\.1 is live on the private development branch; build 0\.1\.0 is live on the default branch \(promoted 2026-11-28\)' -and $remoteReadme -notmatch '0\.1\.1 is live on the private development branch and on the default') $remoteReadme
    $steamLog = Get-Content -LiteralPath (Join-Path $fx.Work 'steamcmd.log') -Raw
    $leak = '1234560|1234561|fake_builder|55555555'  # og-secrets: allow (fake test IDs)
    Check 'steamcmd output on the console is masked (no IDs, account name or SteamID)' ($r.Output -notmatch $leak -and $r.Output -match '<STEAM_APPID>' -and $r.Output -match "Logging in user '<STEAM_BUILD_ACCOUNT>'") $r.Output
    Check 'steamcmd.log is masked the same way' ($steamLog -notmatch $leak -and $steamLog -match '<STEAM_DEPOT_WIN>' -and $steamLog -match '\[U:1:\*\*\*\*\]') $steamLog
    $remoteIni = (Invoke-Git $fx.Remote show 'main:Game/Config/DefaultGame.ini') -join "`n"
    Check 'dev bumps ProjectVersion to 0.1.1, commits and pushes it' ($remoteIni -match 'ProjectVersion=0\.1\.1')
    $remoteLedger = (Invoke-Git $fx.Remote show 'main:docs/steam/BUILDS.md') -join "`n"
    Check 'dev commits and pushes the ledger row' ($remoteLedger -match '\| 0\.1\.1 \| 98765 \|')
    $bumpSha = (Invoke-Git $fx.Remote log -1 --format=%H 'main~1').Trim()
    Check 'ledger git_sha is the bump commit' ($remoteLedger -match [regex]::Escape($bumpSha))
    $stampNow = if (Test-Path -LiteralPath $stampPath) { Get-Content -LiteralPath $stampPath -Raw } else { '' }
    Check 'dev packages after the bump, and the package stamp names the bump commit (issue 121)' ($stampNow -match [regex]::Escape($bumpSha)) $stampNow
    Check 'tree is clean after a dev run' (-not (Invoke-Git $fx.Repo status --porcelain))

    # --- Ledger commit or push fails after a real upload ---------------------------------------
    New-Fixture | Out-Null
    $hook = Join-Path $fx.Remote 'hooks\pre-receive'
    [IO.File]::WriteAllText($hook, "#!/bin/sh`nwhile read old new ref; do`n  if git log -1 --format=%s `"`$new`" | grep -q '^docs: record Steam build'; then echo 'ledger push rejected'; exit 1; fi`ndone`nexit 0`n")
    $r = Invoke-Release @('dev')
    Check 'Ledger push failure after upload exits 1 and says not to re-run' ($r.Code -eq 1 -and $r.Output -match 'BuildID 98765' -and $r.Output -match 'do not re-run' -and $r.Output -match 'BUILDS\.md') $r.Output
    Check 'Ledger push failure: no GitHub release or deployment' ((Get-GhCalls).Count -eq 0)

    # --- Review Focus 3: steamcmd lies with exit 0 -----------------------------------------------
    New-Fixture | Out-Null
    $before = Get-Content -LiteralPath $fx.Ledger -Raw
    $r = Invoke-Release @('dev', '-SkipGitGates') @{ FAKE_STEAMCMD_MODE = 'error-exit0' }
    Check 'Review Focus 3: ERROR! with exit 0 gives exit 30' ($r.Code -eq 30) $r.Output
    Check 'Review Focus 3: error-exit0 leaves the ledger unchanged' ((Get-Content -LiteralPath $fx.Ledger -Raw) -eq $before)
    Check 'Review Focus 3: error-exit0 makes no gh calls' ((Get-GhCalls).Count -eq 0)
    $r = Invoke-Release @('dev', '-SkipGitGates') @{ FAKE_STEAMCMD_MODE = 'no-buildid' }
    Check 'Review Focus 3: no BuildID gives exit 31' ($r.Code -eq 31) $r.Output
    Check 'Review Focus 3: no-buildid leaves the ledger unchanged' ((Get-Content -LiteralPath $fx.Ledger -Raw) -eq $before)
    Check 'Review Focus 3: no-buildid makes no gh calls' ((Get-GhCalls).Count -eq 0)
    $r = Invoke-Release @('dev', '-SkipGitGates') @{ FAKE_STEAMCMD_MODE = 'bad-branch' }
    Check 'bad-branch gives exit 30 and points at the missing development branch' ($r.Code -eq 30 -and $r.Output -match 'development' -and $r.Output -match 'SETUP-CHECKLIST') $r.Output
    Check 'bad-branch leaves the ledger unchanged and makes no gh calls' ((Get-Content -LiteralPath $fx.Ledger -Raw) -eq $before -and (Get-GhCalls).Count -eq 0)

    # --- Rendered VDF and staging from a dry run --------------------------------------------------
    New-Fixture | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $fx.Work 'content') | Out-Null
    Set-Content (Join-Path $fx.Work 'content\left-over-from-last-run.txt') 'old'
    $iniBefore = Get-Content (Join-Path $fx.Repo 'Game\Config\DefaultGame.ini') -Raw
    $r = Invoke-Release @('dry-run')
    Check 'dry-run exits 0' ($r.Code -eq 0) $r.Output
    $appVdf = Join-Path $fx.Work 'app_build_run.vdf'
    $depotVdf = Join-Path $fx.Work 'depot_build_run.vdf'
    $appText = if (Test-Path $appVdf) { Get-Content $appVdf -Raw } else { '' }
    $depotText = if (Test-Path $depotVdf) { Get-Content $depotVdf -Raw } else { '' }
    Check 'VDF: no {{ placeholders left' ($appText -and $depotText -and $appText -notmatch '\{\{' -and $depotText -notmatch '\{\{')
    Check 'VDF: single backslashes only' ($appText -notmatch '\\\\' -and $depotText -notmatch '\\\\' -and $appText -match [regex]::Escape('"ContentRoot" "' + (Join-Path $fx.Work 'content') + '\"')) $appText
    $excl = '*.pdb', '*.sym', '*.psym', '*.log', 'steam_appid.txt', 'Saved\*', 'Intermediate\*'
    Check 'VDF: depot excludes *.pdb, *.sym, *.psym, *.log, steam_appid.txt, Saved\*, Intermediate\*' (@($excl | Where-Object { $depotText -notmatch [regex]::Escape("`"FileExclusion`" `"$_`"") }).Count -eq 0) $depotText
    Check 'VDF: IDs come from env, SetLive development, Preview 0' ($appText -match '"AppID" "1234560"' -and $depotText -match '"DepotID" "1234561"' -and $appText -match '"SetLive" "development"' -and $appText -match '"Preview" "0"') $appText  # og-secrets: allow (fake test IDs)
    Check 'dry-run prints the steamcmd line without the account name' ($r.Output -match '\+run_app_build' -and $r.Output -notmatch 'fake_builder') $r.Output

    # The repo's .env wins over a conflicting inherited environment variable (another project's App ID).
    Set-Content (Join-Path $fx.Repo '.env') "STEAM_APPID=7777770`nSTEAM_DEPOT_WIN=7777771"  # og-secrets: allow (fake test IDs)
    $r = Invoke-Release @('dry-run')
    $appText = if (Test-Path $appVdf) { Get-Content $appVdf -Raw } else { '' }
    $depotText = if (Test-Path $depotVdf) { Get-Content $depotVdf -Raw } else { '' }
    Check '.env overrides a conflicting inherited STEAM_APPID / STEAM_DEPOT_WIN' ($r.Code -eq 0 -and $appText -match '"AppID" "7777770"' -and $depotText -match '"DepotID" "7777771"') $appText  # og-secrets: allow (fake test IDs)
    Check '.env override warns by variable name, never value' ($r.Output -match 'STEAM_APPID' -and $r.Output -match 'overrides' -and $r.Output -notmatch '1234560|7777770') $r.Output  # og-secrets: allow (fake test IDs)
    Remove-Item (Join-Path $fx.Repo '.env')
    Check 'dry-run does not bump the version' ((Get-Content (Join-Path $fx.Repo 'Game\Config\DefaultGame.ini') -Raw) -eq $iniBefore)
    $staged = @(Get-ChildItem -LiteralPath (Join-Path $fx.Work 'content') -Recurse -File | ForEach-Object { [IO.Path]::GetRelativePath((Join-Path $fx.Work 'content'), $_.FullName) })
    Check 'Staging was recreated (left-over file gone)' ($staged -notcontains 'left-over-from-last-run.txt') ($staged -join "`n")
    Check 'Staging has the Shipping build and no stale Development exe or pdb' (($staged -contains 'CombatSimulator\Binaries\Win64\CombatSimulator-Win64-Shipping.exe') -and ($staged -notcontains 'CombatSimulator\Binaries\Win64\CombatSimulator.exe') -and -not ($staged -match '\.pdb$')) ($staged -join "`n")

    $r = Invoke-Release @('preview')
    $appText = Get-Content $appVdf -Raw
    Check 'preview: steamcmd runs with Preview 1 and no SetLive' ($r.Code -eq 0 -and $appText -match '"Preview" "1"' -and $appText -match '"SetLive" ""') $r.Output
    Check 'preview: no ledger row, no gh calls' ((Get-LedgerRows $fx.Ledger).Count -eq 0 -and (Get-GhCalls).Count -eq 0)

    # --- Refusals ---------------------------------------------------------------------------------
    foreach ($b in 'default', ' default', 'Default', 'PUBLIC', 'qa', 'dev elopment', 'development;x') {
        $r = Invoke-Release @('dev', '-SkipGitGates', '-Branch', $b)
        Check "-Branch '$b' exits 40" ($r.Code -eq 40) $r.Output
    }
    $r = Invoke-Release @('dry-run', '-Branch', ' development ')
    Check "-Branch ' development ' is trimmed and accepted" ($r.Code -eq 0 -and (Get-Content (Join-Path $fx.Work 'app_build_run.vdf') -Raw) -match '"SetLive" "development"') $r.Output
    # --- Failed uploads leave no half-done state (issue 25) -------------------------------------
    New-Fixture | Out-Null
    $ini = Join-Path $fx.Repo 'Game\Config\DefaultGame.ini'
    $r = Invoke-Release @('dev', '-NoGitHub') @{ FAKE_STEAMCMD_MODE = 'error-exit0' }
    $headNow = ((Invoke-Git $fx.Repo rev-parse HEAD) | Out-String).Trim()
    $remoteNow = ((Invoke-Git $fx.Remote rev-parse main) | Out-String).Trim()
    $dirtyNow = @(Invoke-Git $fx.Repo status --porcelain | Where-Object { $_ })
    Check 'a steamcmd error undoes the version bump: HEAD, origin and the ini are as before' ($r.Code -eq 30 -and $headNow -eq $fx.Head -and $remoteNow -eq $fx.Head -and $dirtyNow.Count -eq 0 -and (Get-Content $ini -Raw) -match 'ProjectVersion=0\.1\.0' -and $r.Output -match 'undone') $r.Output
    # Gate 11 (issue 39): a staged game that fails its start check stops before steamcmd, undoes
    # the bump and records nothing.
    $ledgerBefore = Get-Content -LiteralPath $fx.Ledger -Raw
    $startSteamLog = Join-Path $fx.Root 'steamcmd-args-start.log'
    $r = Invoke-Release @('dev', '-NoGitHub') @{ FAKE_CHECK_FAIL = 'start'; FAKE_STEAMCMD_LOG = $startSteamLog }
    $headNow = ((Invoke-Git $fx.Repo rev-parse HEAD) | Out-String).Trim()
    Check 'Gate 11: a failed start check exits 21 before steamcmd runs' ($r.Code -eq 21 -and -not (Test-Path -LiteralPath $startSteamLog) -and $r.Output -match 'packaged game starts') $r.Output
    Check 'Gate 11: the version bump is undone and nothing is recorded' ($headNow -eq $fx.Head -and (Get-Content $ini -Raw) -match 'ProjectVersion=0\.1\.0' -and (Get-Content -LiteralPath $fx.Ledger -Raw) -eq $ledgerBefore -and $r.Output -match 'undone') $r.Output
    $r = Invoke-Release @('dry-run')
    Check 'Gate 11: dry-run starts the staged Shipping exe with -CSSmokeTest' ($r.Code -eq 0 -and $r.Output -match 'gate 11 ok' -and $r.Output -match 'content\\CombatSimulator\\Binaries\\Win64\\CombatSimulator-Win64-Shipping\.exe -CSSmokeTest=') $r.Output
    $r = Invoke-Release @('dev', '-NoGitHub')
    Check 'the next run after a failed upload reuses the same version (no gap)' ($r.Code -eq 0 -and (Get-Content $fx.Ledger -Raw) -match '\| 0\.1\.1 \| 98765 \|') $r.Output

    New-Fixture | Out-Null
    $r = Invoke-Release @('dev', '-NoGitHub') @{ FAKE_STEAMCMD_MODE = 'bad-branch' }
    $remoteIni = (Invoke-Git $fx.Remote show 'main:Game/Config/DefaultGame.ini') -join "`n"
    Check 'an upload that could not be set live keeps and pushes the version bump' ($r.Code -eq 30 -and $remoteIni -match 'ProjectVersion=0\.1\.1' -and $r.Output -match 'kept and pushed') $r.Output

    New-Fixture | Out-Null
    $other = Join-Path $fx.Root 'other'
    & git clone -q $fx.Remote $other 2>&1 | Out-Null
    Invoke-Git $other config user.name 'Release Test' | Out-Null
    Invoke-Git $other config user.email 'release-test@example.com' | Out-Null
    Invoke-Git $other config commit.gpgsign false | Out-Null
    Set-Content (Join-Path $other 'docs\devlog\2026-11-22-01-third.md') "# Third devlog`r`n"
    Invoke-Git $other add -A | Out-Null
    Invoke-Git $other commit -q -m 'docs: third' | Out-Null
    Invoke-Git $other push -q origin main | Out-Null
    $r = Invoke-Release @('dev', '-NoGitHub')
    $headNow = ((Invoke-Git $fx.Repo rev-parse HEAD) | Out-String).Trim()
    Check 'Gate 3: local main behind origin exits 13 before any bump' ($r.Code -eq 13 -and $r.Output -match 'Pull first' -and $headNow -eq $fx.Head) $r.Output

    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates') @{ CLAUDECODE = '1'; FAKE_STEAMCMD_LOG = (Join-Path $fx.Root 'steamcmd-args.log') }
    Check 'inside Claude Code the upload login never prompts for a password' ($r.Code -eq 0 -and (Get-Content (Join-Path $fx.Root 'steamcmd-args.log') -Raw) -match '\+@NoPromptForPassword 1 \+login') $r.Output
    New-Fixture | Out-Null

    # Decision 0014 (now 0024): Claude Code runs the development-branch steps; see the promoted section.
    $r = Invoke-Release @('preview') @{ CLAUDECODE = '1' }
    Check "CLAUDECODE=1 allows 'preview' (development steps are Claude's, decision 0014)" ($r.Code -eq 0 -and $r.Output -notmatch 'own terminal') $r.Output
    $r = Invoke-Release @('dev', '-SkipGitGates', '-Branch', 'default') @{ CLAUDECODE = '1' }
    Check "CLAUDECODE=1 still cannot target 'default' (40)" ($r.Code -eq 40) $r.Output
    $r = Invoke-Release @('dev', '-SkipGitGates') @{ RELEASE_TEST_MODE = $null }
    Check 'test-only switches are refused outside the test harness (exit 40)' ($r.Code -eq 40 -and $r.Output -match 'test-only') $r.Output
    $r = Invoke-Release @('dev', '-CheckCommand', $checkCmd, '-SteamCmd', (Join-Path $tmp 'steamcmd.exe')) -NoDefaults
    Check 'test-only switches are refused with a steamcmd that is not the fake (exit 40)' ($r.Code -eq 40 -and $r.Output -match 'test-only') $r.Output
    # Issue 116. 'promote 9.9.9' fails fast on its own (exit 1, no build), so a guard that does not
    # fire cannot run anything against the real repo here.
    foreach ($sw in 'WorkDir', 'BuildDir') {
        $r = Invoke-Release @('promote', '9.9.9', "-$sw", (Join-Path $tmp 'elsewhere')) @{ RELEASE_TEST_MODE = $null } -NoDefaults
        Check "-$sw is refused outside the test harness (exit 40)" ($r.Code -eq 40 -and $r.Output -match "test-only switch\(es\) -$sw") $r.Output
    }
    $r = Invoke-Release @('promote', '9.9.9', '-SkipGitGates') -NoDefaults
    Check 'test-only switches aimed at this repo are refused even with RELEASE_TEST_MODE set (exit 40)' ($r.Code -eq 40 -and $r.Output -match 'aimed at this repo') $r.Output
    $r = Invoke-Release @('promote', '9.9.9', '-LedgerPath', (Join-Path $tmp 'x.md'), '-RepoDir', $realRoot) -NoDefaults
    Check '-RepoDir naming this repo is refused too (exit 40)' ($r.Code -eq 40) $r.Output
    $r = Invoke-Release @('promoted', '0.0.1', '-SkipGitGates') @{ CLAUDECODE = '1' }
    Check "CLAUDECODE=1 'promoted' of a version not in the ledger records nothing" ($r.Code -ne 0) $r.Output
    Check 'Refusals made no ledger row and no gh calls' ((Get-LedgerRows $fx.Ledger).Count -eq 0 -and (Get-GhCalls).Count -eq 0)

    # --- ok: ledger row, previous development build replaced, release then deployment ------------
    New-Fixture | Out-Null
    $okLedger = New-TempLedger @(
        "| 0.0.8 | 11100 | $($fx.FirstSha) | 2026-11-01T10:00:00Z | 2026-11-01T10:00:00Z | 2026-11-02T10:00:00Z | 2026-11-03T10:00:00Z | | first |",
        "| 0.0.9 | 11111 | $($fx.FirstSha) | 2026-11-02T10:00:00Z | 2026-11-02T10:00:00Z | | | | second |")
    $r = Invoke-Release @('dev', '-SkipGitGates', '-LedgerPath', $okLedger, '-Notes', 'test run')
    Check 'ok: dev exits 0' ($r.Code -eq 0) $r.Output
    $rows = Get-LedgerRows $okLedger
    $new = @($rows | Where-Object version -eq '0.1.1')
    $prev = @($rows | Where-Object version -eq '0.0.9')
    Check 'ok: ledger row appended with BuildID, git SHA and development_live_utc' ($new.Count -eq 1 -and $new[0].build_id -eq '98765' -and $new[0].git_sha -eq $fx.Head -and $new[0].development_live_utc -match '^\d{4}-\d\d-\d\dT' -and -not $new[0].development_replaced_utc -and $new[0].notes -eq 'test run') (Get-Content $okLedger -Raw)
    Check "ok: previous development build's development_replaced_utc stamped" ($prev.Count -eq 1 -and $prev[0].development_replaced_utc -match '^\d{4}-\d\d-\d\dT')
    Check 'ok: the older row is untouched' ((@($rows | Where-Object version -eq '0.0.8')[0].development_replaced_utc) -eq '2026-11-02T10:00:00Z')
    $calls = Get-GhCalls
    $rel = if ($calls.Count -ge 1) { @($calls[0].args) } else { @() }
    Check 'ok: first gh call is release create v0.1.1 --prerelease' ($rel.Count -gt 3 -and $rel[0] -eq 'release' -and $rel[1] -eq 'create' -and $rel[2] -eq 'v0.1.1' -and $rel -contains '--prerelease') ($rel -join ' ')
    $notesIdx = [array]::IndexOf($rel, '--notes-file')
    $positional = @(for ($i = 3; $i -lt $rel.Count; $i++) { if ($rel[$i] -like '--*') { if ($rel[$i] -notmatch '=' -and $rel[$i] -notin '--prerelease', '--latest') { $i++ } } else { $rel[$i] } })
    Check 'ok: release has no binary assets' ($positional.Count -eq 0 -and -not ($rel -match '\.(exe|zip|pak|7z|ucas|utoc)$')) ($rel -join ' ')
    Check 'ok: release notes carry the BuildID' ($notesIdx -ge 0 -and $calls[0].notes -match '98765')
    $dep = if ($calls.Count -ge 2) { $calls[1] } else { $null }
    Check 'ok: then gh api repos/:owner/:repo/deployments for steam-development' ($null -ne $dep -and $dep.args[0] -eq 'api' -and ($dep.args -contains 'repos/:owner/:repo/deployments') -and ($dep.input | ConvertFrom-Json).environment -eq 'steam-development' -and ($dep.input | ConvertFrom-Json).ref -eq $fx.Head) ($calls | ConvertTo-Json -Depth 5)
    $st = if ($calls.Count -ge 3) { $calls[2] } else { $null }
    Check 'ok: then a success deployment status' ($null -ne $st -and ($st.args -contains 'repos/:owner/:repo/deployments/4242/statuses') -and ($st.input | ConvertFrom-Json).state -eq 'success') ($calls | ConvertTo-Json -Depth 5)
    Check 'ok: exactly three gh calls' ($calls.Count -eq 3)

    # --- upload-only: row with empty live columns, no deployment ---------------------------------
    New-Fixture | Out-Null
    $upLedger = New-TempLedger @("| 0.0.9 | 11111 | $($fx.FirstSha) | 2026-11-02T10:00:00Z | 2026-11-02T10:00:00Z | | | | |")
    $r = Invoke-Release @('upload-only', '-SkipGitGates', '-LedgerPath', $upLedger)
    Check 'upload-only exits 0' ($r.Code -eq 0) $r.Output
    $rows = Get-LedgerRows $upLedger
    $new = @($rows | Where-Object version -eq '0.1.1')
    Check 'upload-only: ledger row with empty live columns' ($new.Count -eq 1 -and $new[0].build_id -eq '98765' -and -not $new[0].development_live_utc -and -not $new[0].default_live_utc) (Get-Content $upLedger -Raw)
    Check 'upload-only: previous development build not marked replaced' (-not @($rows | Where-Object version -eq '0.0.9')[0].development_replaced_utc)
    $calls = Get-GhCalls
    Check 'upload-only: release created, no deployment call' ($calls.Count -eq 1 -and $calls[0].args[1] -eq 'create' -and -not (@($calls | ForEach-Object { $_.args }) -match 'deployments')) ($calls | ConvertTo-Json -Depth 5)
    Check 'upload-only: VDF SetLive is blank' ((Get-Content (Join-Path $fx.Work 'app_build_run.vdf') -Raw) -match '"SetLive" ""')

    # --- promote: drafts only, no tracked change --------------------------------------------------
    New-Fixture | Out-Null
    Set-Content (Join-Path $fx.Repo 'docs\devlog\2026-11-22-01-third.md') "# Third devlog`r`n"
    Invoke-Git $fx.Repo add -A | Out-Null
    Invoke-Git $fx.Repo commit -q -m 'feat: third change' | Out-Null
    $headSha = (Invoke-Git $fx.Repo rev-parse HEAD).Trim()
    $secondSha = (Invoke-Git $fx.Repo rev-parse HEAD~1).Trim()
    $rows = @(
        "| 0.0.9 | 11111 | $secondSha | 2026-11-02T10:00:00Z | 2026-11-02T10:00:00Z | 2026-11-03T10:00:00Z | 2026-11-02T12:00:00Z | | |",
        "| 0.1.1 | 98765 | $headSha | 2026-11-03T10:00:00Z | 2026-11-03T10:00:00Z | | | | |")
    Set-Content -LiteralPath $fx.Ledger -Value ($ledgerHeader + "`r`n" + ($rows -join "`r`n"))
    Invoke-Git $fx.Repo commit -q -am 'docs: ledger' | Out-Null
    $statusBefore = Invoke-Git $fx.Repo status --porcelain
    $r = Invoke-Release @('promote', '0.1.1')
    Check 'promote exits 0' ($r.Code -eq 0) $r.Output
    $draft = Join-Path $fx.Repo '_release\0.1.1'
    $names = 'post.bbcode', 'patch-notes.md', 'github-release.md', 'checklist.md'
    Check 'promote writes _release/<ver>/{post.bbcode,patch-notes.md,github-release.md,checklist.md}' (@($names | Where-Object { -not (Test-Path (Join-Path $draft $_)) }).Count -eq 0)
    $post = if (Test-Path (Join-Path $draft 'post.bbcode')) { Get-Content (Join-Path $draft 'post.bbcode') -Raw } else { '' }
    Check 'promote: post.bbcode has the [narrative] marker' ($post -match '\[narrative\]')
    $notes = if (Test-Path (Join-Path $draft 'patch-notes.md')) { Get-Content (Join-Path $draft 'patch-notes.md') -Raw } else { '' }
    Check 'promote: patch notes list commits and devlogs since the last default build' ($notes -match 'third change' -and $notes -notmatch 'second change' -and $notes -match '2026-11-22-01-third\.md') $notes
    $checklist = if (Test-Path (Join-Path $draft 'checklist.md')) { Get-Content (Join-Path $draft 'checklist.md') -Raw } else { '' }
    Check 'promote: checklist says set live on default, publish post, then run promoted' ($checklist -match 'default' -and $checklist -match 'post\.bbcode' -and $checklist -match 'release\.ps1 promoted 0\.1\.1') $checklist
    Check 'promote: checklist does not keep promoted to the owner''s terminal (decision 0024)' ($checklist -notmatch 'your own terminal' -and $checklist -match 'decision 0024') $checklist
    Check 'promote changes no tracked file' (-not (Invoke-Git $fx.Repo status --porcelain) -and -not $statusBefore)
    Check 'promote makes no gh calls' ((Get-GhCalls).Count -eq 0)

    # --- promoted --------------------------------------------------------------------------------
    $ledgerBefore = Get-Content -LiteralPath $fx.Ledger -Raw
    $r = Invoke-Release @('promoted', '0.1.1', '-SkipGitGates')
    Check 'promoted refuses while the [narrative] marker is unfilled, changing nothing' ($r.Code -eq 1 -and (Get-Content -LiteralPath $fx.Ledger -Raw) -eq $ledgerBefore -and (Get-GhCalls).Count -eq 0) $r.Output
    foreach ($f in 'post.bbcode', 'github-release.md') {
        $p = Join-Path $draft $f
        Set-Content -LiteralPath $p -Value ((Get-Content -LiteralPath $p -Raw).Replace('[narrative]', 'This build adds the third change.')) -NoNewline
    }
    $patchPath = Join-Path $draft 'patch-notes.md'
    $patchClean = Get-Content -LiteralPath $patchPath -Raw
    Add-Content -LiteralPath $patchPath -Value ('Contact: ' + 'tok ' + 'ghp_' + ('b' * 36))
    $r = Invoke-Release @('promoted', '0.1.1', '-SkipGitGates') @{ FAKE_CHECK_REAL = 'secrets' }
    Check 'promoted: a secret in _release/<ver>/ exits 1 and records nothing' ($r.Code -eq 1 -and (Get-Content -LiteralPath $fx.Ledger -Raw) -eq $ledgerBefore -and (Get-GhCalls).Count -eq 0 -and $r.Output -match 'patch-notes\.md') $r.Output
    Set-Content -LiteralPath $patchPath -Value $patchClean -NoNewline
    # Decision 0024: inside Claude Code, only once Steam shows the build live on default.
    $r = Invoke-Release @('promoted', '0.1.1', '-SkipGitGates') @{ FAKE_CHECK_REAL = 'secrets'; CLAUDECODE = '1'; FAKE_STEAMCMD_BRANCHES = 'public=11111,development=98765' }
    Check 'promoted in Claude Code: another build live on default is refused (40), nothing recorded' ($r.Code -eq 40 -and $r.Output -match 'not BuildID 98765' -and (Get-Content -LiteralPath $fx.Ledger -Raw) -eq $ledgerBefore -and (Get-GhCalls).Count -eq 0) $r.Output
    $r = Invoke-Release @('promoted', '0.1.1', '-SkipGitGates') @{ FAKE_CHECK_REAL = 'secrets'; CLAUDECODE = '1'; FAKE_STEAMCMD_INFO = 'nobranches' }
    Check 'promoted in Claude Code: Steam unable to say is refused (40), nothing recorded' ($r.Code -eq 40 -and (Get-Content -LiteralPath $fx.Ledger -Raw) -eq $ledgerBefore -and (Get-GhCalls).Count -eq 0) $r.Output
    $r = Invoke-Release @('promoted', '0.1.1', '-SkipGitGates') @{ FAKE_CHECK_REAL = 'secrets'; CLAUDECODE = '1'; FAKE_STEAMCMD_BRANCHES = 'public=98765,development=98765' }
    Check 'promoted exits 0 (in Claude Code, Steam shows it live on default)' ($r.Code -eq 0 -and $r.Output -match 'Steam shows BuildID 98765 live') $r.Output
    $rows = Get-LedgerRows $fx.Ledger
    $cur = @($rows | Where-Object version -eq '0.1.1')
    $old = @($rows | Where-Object version -eq '0.0.9')
    Check 'promoted: default_live_utc set' ($cur.Count -eq 1 -and $cur[0].default_live_utc -match '^\d{4}-\d\d-\d\dT') (Get-Content $fx.Ledger -Raw)
    Check "promoted: previous default's default_replaced_utc stamped" ($old.Count -eq 1 -and $old[0].default_replaced_utc -match '^\d{4}-\d\d-\d\dT')
    $calls = Get-GhCalls
    $edit = if ($calls.Count -ge 1) { @($calls[0].args) } else { @() }
    Check 'promoted: the clean draft passed the real secret scan' ($r.Output -match 'og secrets')
    Check 'promoted: release edited to not prerelease and --latest' ($edit.Count -gt 2 -and $edit[0] -eq 'release' -and $edit[1] -eq 'edit' -and $edit[2] -eq 'v0.1.1' -and $edit -contains '--prerelease=false' -and $edit -contains '--latest') ($edit -join ' ')
    Check 'promoted: release body is the published text' ($calls.Count -ge 1 -and $calls[0].notes -match 'third change')
    $dep = if ($calls.Count -ge 2) { $calls[1] } else { $null }
    Check 'promoted: steam-default deployment recorded' ($null -ne $dep -and ($dep.input | ConvertFrom-Json).environment -eq 'steam-default' -and ($dep.input | ConvertFrom-Json).ref -eq $headSha) ($calls | ConvertTo-Json -Depth 5)
    $st = if ($calls.Count -ge 3) { $calls[2] } else { $null }
    Check 'promoted: success deployment status' ($null -ne $st -and ($st.input | ConvertFrom-Json).state -eq 'success')

    # --- status: ledger versus Steam, and open setup items ----------------------------------------
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'public=11111,development=98765' }
    Check 'status: reports a mismatch when the ledger disagrees with Steam' ($r.Code -eq 0 -and $r.Output -match 'MISMATCH' -and $r.Output -match 'default') $r.Output
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'public=98765,development=98765' }
    Check 'status: no mismatch when they agree' ($r.Code -eq 0 -and $r.Output -notmatch 'MISMATCH') $r.Output
    Check 'status: lists open SETUP-CHECKLIST items only' ($r.Output -match 'Add the depot' -and $r.Output -match 'Build account' -and $r.Output -notmatch 'Create the app') $r.Output
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'public=98765,development=11111' }
    Check 'status: a development build that differs is still a mismatch' ($r.Code -eq 0 -and $r.Output -match 'MISMATCH on development') $r.Output
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'public=98765,development=pwd' }
    Check 'status: a password-protected branch with no build shown is not a mismatch' ($r.Code -eq 0 -and $r.Output -notmatch 'MISMATCH' -and $r.Output -match 'password-protected') $r.Output
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'public=98765' }
    Check 'status: a branch Steam leaves out is reported as such, not a mismatch' ($r.Code -eq 0 -and $r.Output -notmatch 'MISMATCH' -and $r.Output -match 'does not report this branch') $r.Output
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'public=98765+nested,development=98765+nested' }
    Check 'status: a nested block ahead of the buildid is read' ($r.Code -eq 0 -and $r.Output -notmatch 'MISMATCH' -and $r.Output -notmatch '\?  \(') $r.Output
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'public=98765+quote,development=98765+quote' }
    Check 'status: an escaped quote and a brace in a branch description are read (issue 117)' ($r.Code -eq 0 -and $r.Output -notmatch 'MISMATCH' -and $r.Output -notmatch '\?  \(') $r.Output
    Check 'status: says the Steam env vars are all set' ($r.Output -match 'Steam env vars: all set') $r.Output
    $r = Invoke-Release @('status') @{ STEAM_DEPOT_WIN = $null; FAKE_STEAMCMD_BRANCHES = 'public=98765,development=98765' }
    Check 'status: names each missing Steam env var, never a value (issue 119)' ($r.Code -eq 0 -and $r.Output -match 'Steam env vars: missing STEAM_DEPOT_WIN\.' -and $r.Output -notmatch '1234560|fake_builder') $r.Output  # og-secrets: allow (fake test IDs)
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'development=98765' }
    Check 'status: the public branch missing is still a mismatch' ($r.Code -eq 0 -and $r.Output -match 'MISMATCH on default') $r.Output
    $statusLog = Join-Path $fx.Root 'status-args.log'
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_BRANCHES = 'public=98765,development=98765'; FAKE_STEAMCMD_LOG = $statusLog }
    Check 'status: steamcmd never prompts for a password' ((Test-Path -LiteralPath $statusLog) -and (Get-Content -LiteralPath $statusLog -Raw) -match '\+@NoPromptForPassword 1') $r.Output
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_INFO = 'fail' }
    Check 'status: steamcmd failing is "Steam state: unknown", not MISMATCH' ($r.Code -eq 0 -and $r.Output -match 'Steam state: unknown' -and $r.Output -notmatch 'MISMATCH') $r.Output
    $r = Invoke-Release @('status') @{ FAKE_STEAMCMD_INFO = 'nobranches' }
    Check 'status: no branches block is "Steam state: unknown", not MISMATCH' ($r.Code -eq 0 -and $r.Output -match 'Steam state: unknown' -and $r.Output -notmatch 'MISMATCH') $r.Output
    $r = Invoke-Release @('status') @{ STEAM_BUILD_ACCOUNT = $null }
    Check 'status without Steam access still shows the ledger and checklist' ($r.Code -eq 0 -and $r.Output -match 'Add the depot' -and $r.Output -match '0\.1\.1') $r.Output

    # A fixture whose ledger, committed and pushed, holds build 0.1.1 (BuildID 98765), live on
    # development and not yet on default.
    function New-RecordedFixture {
        New-Fixture | Out-Null
        $row = "| 0.1.1 | 98765 | $($fx.Head) | 2026-11-03T10:00:00Z | 2026-11-03T10:00:00Z | | | | |"
        Set-Content -LiteralPath $fx.Ledger -Value ($ledgerHeader + "`r`n" + $row)
        Invoke-Git $fx.Repo commit -q -am 'docs: ledger' | Out-Null
        Invoke-Git $fx.Repo push -q origin HEAD:main | Out-Null
    }
    function Get-RemoteMain { ((Invoke-Git $fx.Remote rev-parse main) | Out-String).Trim() }
    function Get-DefaultLive { $rows = Get-LedgerRows $fx.Ledger; [string](@($rows | Where-Object version -eq '0.1.1')[0].default_live_utc) }

    # --- A script standing in for steamcmd is refused outside the test harness -------------------
    # Inside Claude Code, promoted records only what steamcmd shows live on default (decision 0024),
    # so the fake must not be able to answer for Steam there. release.ps1 runs from a copy inside the
    # fixture repo, so no test-only switch is involved.
    New-RecordedFixture
    New-Item -ItemType Directory -Force -Path (Join-Path $fx.Repo 'tools\steam'), (Join-Path $fx.Repo 'tools\ue') | Out-Null
    Copy-Item -LiteralPath $release, $fakeSteamcmd -Destination (Join-Path $fx.Repo 'tools\steam')
    Copy-Item -LiteralPath (Join-Path $realRoot 'tools\ue\env.ps1') -Destination (Join-Path $fx.Repo 'tools\ue')
    Invoke-Git $fx.Repo add -A | Out-Null
    Invoke-Git $fx.Repo commit -q -m 'chore: tools' | Out-Null
    Invoke-Git $fx.Repo push -q origin HEAD:main | Out-Null
    $fxRelease = Join-Path $fx.Repo 'tools\steam\release.ps1'
    $fxFake = Join-Path $fx.Repo 'tools\steam\fake-steamcmd.ps1'
    $remoteBefore = Get-RemoteMain
    $outside = @{ CLAUDECODE = '1'; RELEASE_TEST_MODE = $null; FAKE_STEAMCMD_BRANCHES = 'public=98765' }
    $r = Invoke-Release @('promoted', '0.1.1', '-SteamCmd', $fxFake) $outside -NoDefaults -Script $fxRelease
    Check 'outside the test harness, -SteamCmd <script> is refused (40) and promoted records nothing' ($r.Code -eq 40 -and -not (Get-DefaultLive) -and (Get-RemoteMain) -eq $remoteBefore -and (Get-GhCalls).Count -eq 0) $r.Output
    $r = Invoke-Release @('promoted', '0.1.1') ($outside + @{ STEAMCMD_PATH = $fxFake }) -NoDefaults -Script $fxRelease
    Check 'outside the test harness, STEAMCMD_PATH=<script> is refused (40) and promoted records nothing' ($r.Code -eq 40 -and -not (Get-DefaultLive) -and (Get-RemoteMain) -eq $remoteBefore -and (Get-GhCalls).Count -eq 0) $r.Output

    # --- promoted records from main only -----------------------------------------------------------
    # The ledger commit is pushed as HEAD:main, so from another branch it would publish that branch.
    New-RecordedFixture
    Invoke-Git $fx.Repo checkout -q -b feature | Out-Null
    Set-Content (Join-Path $fx.Repo 'docs\devlog\2026-11-23-01-wip.md') "# Not for main yet`r`n"
    Invoke-Git $fx.Repo add -A | Out-Null
    Invoke-Git $fx.Repo commit -q -m 'wip: not for main yet' | Out-Null
    $remoteBefore = Get-RemoteMain
    $r = Invoke-Release @('promoted', '0.1.1', '-NoGitHub')
    Check 'promoted on another branch exits 11, records nothing and pushes nothing to main' ($r.Code -eq 11 -and -not (Get-DefaultLive) -and (Get-RemoteMain) -eq $remoteBefore) $r.Output

    # --- promoted: a ledger commit that cannot be pushed is undone --------------------------------
    New-RecordedFixture
    $hook = Join-Path $fx.Remote 'hooks\pre-receive'
    [IO.File]::WriteAllText($hook, "#!/bin/sh`nwhile read old new ref; do`n  if git log -1 --format=%s `"`$new`" | grep -q '^docs: record Steam build'; then echo 'ledger push rejected'; exit 1; fi`ndone`nexit 0`n")
    $headBefore = ((Invoke-Git $fx.Repo rev-parse HEAD) | Out-String).Trim()
    $r = Invoke-Release @('promoted', '0.1.1')
    $headNow = ((Invoke-Git $fx.Repo rev-parse HEAD) | Out-String).Trim()
    $dirtyNow = @(Invoke-Git $fx.Repo status --porcelain | Where-Object { $_ })
    Check 'promoted: a rejected ledger push exits 1 and leaves HEAD, the tree and the ledger as before' ($r.Code -eq 1 -and $headNow -eq $headBefore -and $dirtyNow.Count -eq 0 -and -not (Get-DefaultLive) -and $r.Output -match 'undone') $r.Output
    Check 'promoted: a rejected ledger push makes no gh calls' ((Get-GhCalls).Count -eq 0)
    Remove-Item -LiteralPath $hook
    $r = Invoke-Release @('promoted', '0.1.1', '-NoGitHub')
    $remoteLedger = (Invoke-Git $fx.Remote show 'main:docs/steam/BUILDS.md') -join "`n"
    Check 'promoted: the same promotion is recorded once the push works' ($r.Code -eq 0 -and (Get-DefaultLive) -and $remoteLedger -match '\| 0\.1\.1 \| 98765 \|(?:[^|]*\|){4} \d{4}-\d\d-\d\dT') ($r.Output + "`n" + $remoteLedger)

    # --- A version bump that cannot be committed is undone ----------------------------------------
    New-Fixture | Out-Null
    $failHooks = Join-Path $fx.Root 'hooks-fail'
    New-Item -ItemType Directory -Force -Path $failHooks | Out-Null
    [IO.File]::WriteAllText((Join-Path $failHooks 'pre-commit'), "#!/bin/sh`necho 'pre-commit says no'`nexit 1`n")
    Invoke-Git $fx.Repo config core.hooksPath $failHooks.Replace('\', '/') | Out-Null
    $bumpLog = Join-Path $fx.Root 'steamcmd-args-bump.log'
    $r = Invoke-Release @('dev', '-NoGitHub') @{ FAKE_STEAMCMD_LOG = $bumpLog }
    $headNow = ((Invoke-Git $fx.Repo rev-parse HEAD) | Out-String).Trim()
    $dirtyNow = @(Invoke-Git $fx.Repo status --porcelain | Where-Object { $_ })
    Check 'a bump commit that fails stops before steamcmd and leaves the tree clean at the old version' ($r.Code -eq 1 -and $r.Output -match 'pre-commit says no' -and -not (Test-Path -LiteralPath $bumpLog) -and $headNow -eq $fx.Head -and $dirtyNow.Count -eq 0 -and (Get-Content (Join-Path $fx.Repo 'Game\Config\DefaultGame.ini') -Raw) -match 'ProjectVersion=0\.1\.0') ($r.Output + "`n" + ($dirtyNow -join "`n"))

    # --- The gates run uv with --locked, as the hooks and CI do -----------------------------------
    # Without it, a uv.lock that lags pyproject.toml is silently rewritten during the gates.
    New-Fixture | Out-Null
    $r = Invoke-Release @('dry-run')
    $uvLines = @($r.Output -split "`r?`n" | Where-Object { $_ -match '^>> uv run' })
    Check 'gates 7 and 8 run uv with --locked' ($r.Code -eq 0 -and $uvLines.Count -ge 2 -and @($uvLines | Where-Object { $_ -notmatch '^>> uv run --locked ' }).Count -eq 0) ($uvLines -join "`n")

    # --- Paths with no test before: -Notes in the VDF, a GitHub failure, promoted twice ----------
    $r = Invoke-Release @('dry-run', '-Notes', 'x" "SetLive" "default" } {')
    $appText = (@(Get-Content (Join-Path $fx.Work 'app_build_run.vdf')) -notmatch '^\s*//') -join "`n"  # the template's comments name "default"
    Check '-Notes cannot add a key to the app VDF: one SetLive, development' ($r.Code -eq 0 -and [regex]::Matches($appText, '"SetLive"').Count -eq 1 -and $appText -match '"SetLive" "development"' -and $appText -notmatch '"default"' -and $appText -match '"Desc" "[^"\r\n]*x SetLive default[^"\r\n]*"') $appText

    $r = Invoke-Release @('dry-run', '-Notes', "line one`nline two`ttabbed")
    $appText = (@(Get-Content (Join-Path $fx.Work 'app_build_run.vdf')) -notmatch '^\s*//') -join "`n"
    Check '-Notes line breaks and tabs become spaces in the VDF Desc (issue 118)' ($r.Code -eq 0 -and $appText -match '"Desc" "[^"\r\n]*line one line two tabbed"') $appText

    $r = Invoke-Release @('dev') @{ GH_FAIL = '1' }
    $remoteLedger = (Invoke-Git $fx.Remote show 'main:docs/steam/BUILDS.md') -join "`n"
    Check 'a GitHub failure after the upload exits 1, keeps the pushed ledger row and says not to re-run' ($r.Code -eq 1 -and $r.Output -match 'do not re-run the upload' -and $remoteLedger -match '\| 0\.1\.1 \| 98765 \|') $r.Output

    New-RecordedFixture
    $ownerLog = Join-Path $fx.Root 'steamcmd-args-owner.log'
    $r = Invoke-Release @('promoted', '0.1.1', '-NoGitHub') @{ FAKE_STEAMCMD_LOG = $ownerLog }
    Check 'promoted outside Claude Code records without asking steamcmd (the owner path)' ($r.Code -eq 0 -and (Get-DefaultLive) -and -not (Test-Path -LiteralPath $ownerLog)) $r.Output
    $liveBefore = Get-DefaultLive
    $r = Invoke-Release @('promoted', '0.1.1', '-NoGitHub')
    Check 'promoted a second time exits 1 and changes nothing' ($r.Code -eq 1 -and $r.Output -match 'already recorded' -and (Get-DefaultLive) -eq $liveBefore) $r.Output

    # --- promoted pushes only its own ledger commit (issue 120) ------------------------------------
    New-RecordedFixture
    Invoke-Git $fx.Repo commit -q --allow-empty -m 'wip: local only, never pushed' | Out-Null
    $remoteBefore = Get-RemoteMain
    $r = Invoke-Release @('promoted', '0.1.1', '-NoGitHub')
    Check 'promoted with local commits origin/main lacks exits 13, records and pushes nothing' ($r.Code -eq 13 -and $r.Output -match 'origin/main does not' -and -not (Get-DefaultLive) -and (Get-RemoteMain) -eq $remoteBefore) $r.Output
    Invoke-Git $fx.Repo reset -q --hard 'HEAD~1' | Out-Null

    $other = Join-Path $fx.Root 'other'
    & git clone -q $fx.Remote $other 2>&1 | Out-Null
    Invoke-Git $other config user.name 'Release Test' | Out-Null
    Invoke-Git $other config user.email 'release-test@example.com' | Out-Null
    Invoke-Git $other commit -q --allow-empty -m 'docs: someone else' | Out-Null
    Invoke-Git $other push -q origin main | Out-Null
    $remoteBefore = Get-RemoteMain
    $r = Invoke-Release @('promoted', '0.1.1', '-NoGitHub')
    Check 'promoted behind origin/main exits 13 (pull first) and records nothing' ($r.Code -eq 13 -and $r.Output -match 'Pull first' -and -not (Get-DefaultLive) -and (Get-RemoteMain) -eq $remoteBefore) $r.Output
    Invoke-Git $fx.Repo pull -q --ff-only origin main | Out-Null
    $r = Invoke-Release @('promoted', '0.1.1', '-NoGitHub')
    $pushed = @(Invoke-Git $fx.Remote rev-list "$remoteBefore..main" | Where-Object { $_ })
    $subject = ((Invoke-Git $fx.Remote log -1 --format=%s main) | Out-String).Trim()
    Check 'promoted in step with origin/main pushes exactly one commit, its ledger row' ($r.Code -eq 0 -and $pushed.Count -eq 1 -and $subject -eq 'docs: record Steam build 0.1.1 live on default') ($r.Output + "`n" + $subject)

    # --- -SkipPackage reuses a package only when its stamp names the released commit (issue 121) ----
    New-Fixture | Out-Null
    $ini = Join-Path $fx.Repo 'Game\Config\DefaultGame.ini'
    $skipLog = Join-Path $fx.Root 'steamcmd-args-skip.log'
    Set-Stamp $null
    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipPackage') @{ FAKE_STEAMCMD_LOG = $skipLog }
    $headNow = ((Invoke-Git $fx.Repo rev-parse HEAD) | Out-String).Trim()
    Check 'dev -SkipPackage with no package stamp exits 40 before steamcmd and undoes the bump' ($r.Code -eq 40 -and $r.Output -match 'no stamp' -and -not (Test-Path -LiteralPath $skipLog) -and $headNow -eq $fx.Head -and (Get-Content $ini -Raw) -match 'ProjectVersion=0\.1\.0' -and (Get-LedgerRows $fx.Ledger).Count -eq 0) $r.Output
    Set-Stamp $fx.Head
    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipPackage') @{ FAKE_STEAMCMD_LOG = $skipLog }
    $headNow = ((Invoke-Git $fx.Repo rev-parse HEAD) | Out-String).Trim()
    Check 'dev -SkipPackage with a package built before the bump exits 40 and records nothing' ($r.Code -eq 40 -and $r.Output -match 'not from' -and -not (Test-Path -LiteralPath $skipLog) -and $headNow -eq $fx.Head -and (Get-LedgerRows $fx.Ledger).Count -eq 0) $r.Output
    Set-Stamp $fx.Head -Dirty $true
    $r = Invoke-Release @('upload-only', '-NoGitHub', '-SkipGitGates', '-SkipPackage') @{ FAKE_STEAMCMD_LOG = $skipLog }
    Check 'upload-only -SkipPackage with a package built from a dirty tree exits 40' ($r.Code -eq 40 -and $r.Output -match 'uncommitted' -and -not (Test-Path -LiteralPath $skipLog)) $r.Output
    Invoke-Git $fx.Repo checkout -q -- . | Out-Null
    Set-Stamp $fx.Head
    $r = Invoke-Release @('dev', '-NoGitHub', '-SkipGitGates', '-SkipPackage')
    Check 'dev -SkipPackage with a clean Shipping stamp of the released commit uploads (no bump commit here)' ($r.Code -eq 0 -and (Get-Content $fx.Ledger -Raw) -match '\| 0\.1\.1 \| 98765 \|') $r.Output
    Set-Stamp $null
    $r = Invoke-Release @('dry-run', '-SkipPackage')
    Check 'dry-run -SkipPackage without a stamp only warns' ($r.Code -eq 0 -and $r.Output -match '-SkipPackage: .*no stamp') $r.Output
}
finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Host ''
if ($script:failures) { Write-Host "$($script:failures) release test(s) failed, $($script:passes) passed."; exit 1 }
Write-Host "All $($script:passes) release tests passed."
