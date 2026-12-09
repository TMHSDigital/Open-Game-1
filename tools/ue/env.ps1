# Single source of truth for engine and project paths.
#
# Other scripts dot-source this file (". $PSScriptRoot\env.ps1") so they share the same variables.
# Run it directly (pwsh tools/ue/env.ps1) to print the configuration and check that the engine exists.
#
# Overrides (no need to edit this file), as environment variables or as lines in the repo's
# gitignored .env file (the environment variable wins):
#   UE_ROOT         engine location (default E:\UE_5.8)
#   CS_PACKAGE_DIR  packaged build output (default E:\CombatSimulatorBuilds\Windows; must end in \Windows)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# The engine version the project needs (release.ps1 gate 4 checks it).
$RequiredUeVersion = '5.8'
$DefaultUeRoot     = 'E:\UE_5.8'
$DefaultPackageDir = 'E:\CombatSimulatorBuilds\Windows'

$RepoRoot    = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

# A machine setting by name: the environment variable if set, else that key's line in a .env file
# (default: the repo's), else nothing. Only the named key is read and nothing is printed.
function Get-LocalSetting([string]$Name, [string]$EnvFile = (Join-Path $RepoRoot '.env')) {
    $value = [Environment]::GetEnvironmentVariable($Name)
    if ($value) { return $value }
    if (Test-Path -LiteralPath $EnvFile) {
        foreach ($line in Get-Content -LiteralPath $EnvFile) {
            if ($line -match "^\s*$([regex]::Escape($Name))\s*=\s*(.*?)\s*$") {
                $value = $Matches[1].Trim('"', "'")
                if ($value) { return $value }
            }
        }
    }
    $null
}

$UeRoot      = Get-LocalSetting 'UE_ROOT'
if (-not $UeRoot) { $UeRoot = $DefaultUeRoot }
$ProjectName = 'CombatSimulator'
# The Unreal project lives in Game/, not at the repo root.
$GameDir     = Join-Path $RepoRoot 'Game'
$Proj        = Join-Path $GameDir "$ProjectName.uproject"

# UBT = UnrealBuildTool (compiles C++). UAT = AutomationTool (cooks and packages builds).
# [IO.Path]::Combine, not Join-Path: Join-Path throws when the drive does not exist, so loading this
# file on a machine without the default engine drive (a CI runner) would fail before any check.
$UBT       = [IO.Path]::Combine($UeRoot, 'Engine\Build\BatchFiles\Build.bat')
$UAT       = [IO.Path]::Combine($UeRoot, 'Engine\Build\BatchFiles\RunUAT.bat')
$Editor    = [IO.Path]::Combine($UeRoot, 'Engine\Binaries\Win64\UnrealEditor.exe')
# The -Cmd variant is a console build of the editor, used for headless tests and commandlets.
$EditorCmd = [IO.Path]::Combine($UeRoot, 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe')

$McpUrl      = 'http://127.0.0.1:8000/mcp'
# Packaged builds go outside the repo: they are large and never committed.
$PackageDir  = Get-LocalSetting 'CS_PACKAGE_DIR'
if (-not $PackageDir) { $PackageDir = $DefaultPackageDir }
$TestReports = Join-Path $GameDir 'Saved\TestReports'
$LogsDir     = Join-Path $GameDir 'Saved\Logs'

# "5.8.3-58210709" from the engine's Build.version, for capture metadata.
function Get-UeVersion {
    $buildVersion = [IO.Path]::Combine($UeRoot, 'Engine\Build\Build.version')
    if (-not (Test-Path -LiteralPath $buildVersion)) { return 'unknown' }
    $v = Get-Content -LiteralPath $buildVersion -Raw | ConvertFrom-Json
    "$($v.MajorVersion).$($v.MinorVersion).$($v.PatchVersion)-$($v.Changelist)"
}

# The package stamp (issue 121): which commit a package was built from, written by package.ps1 and
# read by release.ps1 before it reuses a package (-SkipPackage). It sits next to the package folder
# (<dir>.stamp.json), so staging never copies it and it is never uploaded.
function Get-PackageStampPath([string]$PackageDir) {
    [IO.Path]::GetFullPath($PackageDir).TrimEnd('\', '/') + '.stamp.json'
}

# The commit HEAD and whether the tree has uncommitted changes, taken before packaging starts.
function Get-SourceState([string]$RepoDir = $RepoRoot) {
    $commit = (& git -C $RepoDir rev-parse HEAD 2>$null | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $commit -notmatch '^[0-9a-f]{40}$') { $commit = '' }
    $dirty = [bool]((& git -C $RepoDir status --porcelain 2>$null | Out-String).Trim())
    [ordered]@{ commit = $commit; dirty = $dirty }
}

function Write-PackageStamp([string]$PackageDir, [string]$Config, $SourceState) {
    [ordered]@{
        commit = $SourceState.commit; dirty = $SourceState.dirty; config = $Config
        packaged_utc = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
    } | ConvertTo-Json | Set-Content -LiteralPath (Get-PackageStampPath $PackageDir) -Encoding utf8
}

# Why the package in $PackageDir is not a clean Shipping build of $Commit, or $null when it is.
function Test-PackageStamp([string]$PackageDir, [string]$Commit) {
    $path = Get-PackageStampPath $PackageDir
    if (-not (Test-Path -LiteralPath $path)) { return "the package has no stamp ($path), so its commit is unknown. Package it again." }
    try { $s = Get-Content -LiteralPath $path -Raw | ConvertFrom-Json } catch { return "the package stamp $path cannot be read." }
    $field = { param($n) if ($s -and $s.PSObject.Properties[$n]) { $s.$n } else { $null } }
    if ("$(& $field 'config')" -ne 'Shipping') { return "the package is a '$(& $field 'config')' build, not Shipping." }
    if ((& $field 'dirty') -ne $false) { return 'the package was built from a tree with uncommitted changes.' }
    $built = "$(& $field 'commit')"
    if ($built -ne $Commit) { return "the package was built from commit $(if ($built) { $built.Substring(0, [Math]::Min(10, $built.Length)) } else { '(unknown)' }), not from $($Commit.Substring(0, [Math]::Min(10, $Commit.Length))) (the commit being released)." }
    $null
}

# PNG width and height from the IHDR chunk (big-endian at bytes 16..23), without any image library.
function Get-PngSize([string]$Path) {
    $b = [IO.File]::ReadAllBytes($Path)
    $w = ([int]$b[16] -shl 24) -bor ([int]$b[17] -shl 16) -bor ([int]$b[18] -shl 8) -bor [int]$b[19]
    $h = ([int]$b[20] -shl 24) -bor ([int]$b[21] -shl 16) -bor ([int]$b[22] -shl 8) -bor [int]$b[23]
    , @($w, $h)
}

function Assert-PathExists {
    param([Parameter(Mandatory)][string]$Path, [Parameter(Mandatory)][string]$What)
    if (-not (Test-Path -LiteralPath $Path)) {
        throw "$What not found at '$Path'."
    }
}

function Assert-Engine {
    Assert-PathExists $UeRoot 'Unreal Engine root (set UE_ROOT or edit $DefaultUeRoot in tools/ue/env.ps1)'
    Assert-PathExists $UBT 'Build.bat'
    Assert-PathExists $Editor 'UnrealEditor.exe'
}

function Assert-Project {
    Assert-PathExists $Proj "$ProjectName.uproject"
}

# Runs a native program (exe or bat) and throws if it returns a non-zero exit code.
# PowerShell does not stop on native exit codes by itself, so every external call goes through here.
# -ToStdErr sends the command line and the program's output to stderr, so a script whose stdout is
# a result (package.ps1 prints the packaged dir) is not polluted by tool logs. (Write-Host is not
# enough: when pwsh runs a script as a child process, host output lands on its stdout.)
function Invoke-Native {
    param(
        [Parameter(Mandatory)][string]$FilePath,
        [string[]]$ArgumentList = @(),
        [switch]$ToStdErr
    )
    $line = ">> $FilePath $($ArgumentList -join ' ')"
    if ($ToStdErr) {
        [Console]::Error.WriteLine($line)
        & $FilePath @ArgumentList | ForEach-Object { [Console]::Error.WriteLine($_) }
    }
    else {
        Write-Host $line
        & $FilePath @ArgumentList
    }
    if ($LASTEXITCODE -ne 0) {
        throw "'$([IO.Path]::GetFileName($FilePath))' failed with exit code $LASTEXITCODE."
    }
}

# True when a process command line opens this checkout's .uproject. The full path is compared, with
# case, slash direction and doubled separators normalised, so an editor or test run in another
# checkout or worktree of the repo does not count (issue 137).
function Test-OpensProject([string]$CommandLine, [string]$ProjectPath = $Proj) {
    if (-not $CommandLine -or -not $ProjectPath) { return $false }
    $norm = { param($s) ($s -replace '[\\/]+', '\').ToLowerInvariant() }
    (& $norm $CommandLine).Contains((& $norm ([IO.Path]::GetFullPath($ProjectPath))))
}

# Returns UnrealEditor processes that have this project open. -Headless returns the console
# variant instead (UnrealEditor-Cmd.exe: test.ps1, commandlets), which locks the module DLLs just
# the same but has no window to close.
function Get-ProjectEditorProcess {
    param([switch]$Headless)
    $exe = if ($Headless) { 'UnrealEditor-Cmd.exe' } else { 'UnrealEditor.exe' }
    $all = Get-CimInstance Win32_Process -Filter "Name = '$exe'" -ErrorAction SilentlyContinue
    # The leading comma stops PowerShell unrolling an empty array to $null, which would
    # make callers' .Count throw under Set-StrictMode.
    , @($all | Where-Object { Test-OpensProject $_.CommandLine })
}

# Throws if a headless editor has this project open (it would make a build fail with "file in use").
function Assert-NoHeadlessEditor {
    if ((Get-ProjectEditorProcess -Headless).Count -gt 0) {
        throw "A headless editor (UnrealEditor-Cmd: tests or a commandlet) has $ProjectName open and locks the module DLLs. Wait for it to finish."
    }
}

# Throws if any module's source (Game/Source/<Module>/** or Game/Plugins/<Plugin>/Source/<Module>/**; .h, .cpp, .cs) is newer than its editor
# DLL, so tests never report results for old code. Returns the DLL files checked.
function Assert-BinariesFresh {
    $checked = @()
    # Game modules build into Game/Binaries; plugin modules into Game/Plugins/<Plugin>/Binaries.
    $sources = @(Get-ChildItem (Join-Path $GameDir 'Source') -Recurse -Filter '*.Build.cs' |
        ForEach-Object { [pscustomobject]@{ BuildCs = $_; BinDir = Join-Path $GameDir 'Binaries\Win64' } })
    $pluginsDir = Join-Path $GameDir 'Plugins'
    if (Test-Path -LiteralPath $pluginsDir) {
        foreach ($uplugin in Get-ChildItem $pluginsDir -Recurse -Filter '*.uplugin') {
            $sources += @(Get-ChildItem (Join-Path $uplugin.DirectoryName 'Source') -Recurse -Filter '*.Build.cs' -ErrorAction SilentlyContinue |
                ForEach-Object { [pscustomobject]@{ BuildCs = $_; BinDir = Join-Path $uplugin.DirectoryName 'Binaries\Win64' } })
        }
    }
    foreach ($src in $sources) {
        $buildCs = $src.BuildCs
        $module = $buildCs.Name -replace '\.Build\.cs$', ''
        $dll = Get-Item -LiteralPath (Join-Path $src.BinDir "UnrealEditor-$module.dll") -ErrorAction SilentlyContinue
        if (-not $dll) { throw "No UnrealEditor-$module.dll in $($src.BinDir). Run tools/ue/build.ps1 (or test.ps1 -Build)." }
        $newest = Get-ChildItem $buildCs.DirectoryName -Recurse -File -Include '*.h', '*.cpp', '*.cs' |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($newest -and $newest.LastWriteTime -gt $dll.LastWriteTime) {
            throw "Binaries older than source: $($newest.Name) ($($newest.LastWriteTime)) is newer than $($dll.Name) ($($dll.LastWriteTime)). Run tools/ue/build.ps1 (or test.ps1 -Build)."
        }
        $checked += $dll
    }
    , $checked
}

# When run directly (not dot-sourced), print the configuration and validate the engine.
if ($MyInvocation.InvocationName -ne '.') {
    Write-Host "UeRoot     : $UeRoot"
    Write-Host "RepoRoot   : $RepoRoot"
    Write-Host "Project    : $Proj"
    Write-Host "UBT        : $UBT"
    Write-Host "UAT        : $UAT"
    Write-Host "EditorCmd  : $EditorCmd"
    Write-Host "PackageDir : $PackageDir"
    try {
        Assert-Engine
        Write-Host 'Engine     : OK'
    }
    catch {
        Write-Error $_.Exception.Message -ErrorAction Continue
        exit 1
    }
    if (Test-Path -LiteralPath $Proj) { Write-Host 'Project    : OK' } else { Write-Host 'Project    : not created yet' }
}
