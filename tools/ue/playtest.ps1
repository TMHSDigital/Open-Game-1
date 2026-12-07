# Scripted play-test: the game plays itself through scenarios while this script records it, then
# cuts one clip and one contact sheet per segment and writes a summary with the game's own numbers.
#
# The game side is UCSPlaytestRunner (Game/Source/CombatSimulator/Playtest): started with
# -CSPlaytest=<scenarios> it drives the player (movement, punches, knockdowns), frames the whole
# body with a review camera, draws the segment's label on screen and writes timed events to a
# JSON-lines log, then quits. This script only launches, records and cuts; it sends no keys, so the
# result does not depend on window focus or on where the mouse is.
#
# Two ways to record (-Capture):
#   Engine (default)  the game records itself (FCSPlaytestRecorder, -CSPlaytestRecord): every frame
#                     it draws is read back from its own back buffer, on a fixed time step
#                     (-Deterministic -fps). Nothing is taken from the screen, so the game renders off
#                     screen (no window; -Visible shows one) and the machine can be used while it
#                     plays; it runs with -nosound, so nothing is heard and the video has no sound.
#                     The recording is in game time: a slow frame is still 1/fps of the video, so a
#                     busy machine makes the run longer, not the video wrong. Frame time cannot be
#                     measured this way.
#   Screen            the old way: the game window is kept in front and its rectangle recorded from
#                     the desktop (gdigrab), in real time and without sound. Needs the window
#                     uncovered for the whole run.
#
# Needs: ffmpeg on PATH; for -Target Editor, editor binaries built from the current source
# (tools/ue/build.ps1); for -Capture Screen, an unlocked desktop.
#
# Usage:
#   pwsh tools/ue/playtest.ps1                          # every scenario, editor binaries
#   pwsh tools/ue/playtest.ps1 -Scenario punch,stance   # some
#   pwsh tools/ue/playtest.ps1 -Target Packaged         # the last package (tools/ue/package.ps1)
#   pwsh tools/ue/playtest.ps1 -Visible                 # show the game window while it records itself
#   pwsh tools/ue/playtest.ps1 -Capture Screen          # record the screen instead
#   pwsh tools/ue/playtest.ps1 -List                    # the scenario names
#
# Output (default _scratch/playtest/<time>-<scenario>/, gitignored):
#   recording.mp4      the whole run
#   events.jsonl       the game's log
#   NN-<label>.mp4     one clip per segment
#   NN-<label>.png     its contact sheet (8 frames)
#   overview.png       24 frames of the whole run
#   summary.md         segments, times, the game's numbers, clip and sheet names
#
#   The summary also has each segment's frame time (the slowest of the game thread, the render
#   thread and the GPU: average, 95th percentile, worst, hitches over 33 ms; the game checks the 95th
#   percentile against UCSPlaytestRunner::FrameBudgetMs) and every error, ensure and game warning
#   the game logged (issue #145). Lines that are known and accepted are listed, with the reason, in
#   tools/ue/playtest-log-allow.txt; any other fails the run. A Shipping package logs nothing, so
#   -Target Packaged has no log check. -Scenario logcheck plants an ensure, an error and a warning to
#   show that the check works (it exits 2).
#
# Exit code: 0 when the game played to the end, every check passed and it logged nothing that is
# not allowed; 1 when it did not play to the end (the summary says how far it got); 2 when it did
# but a check failed or it logged an error, ensure or game warning that is not allowed (both
# listed in the summary).

param(
    [string[]]$Scenario = @('all'),
    [ValidateSet('Editor', 'Packaged')]
    [string]$Target = 'Editor',
    [string]$Map = '/Game/Maps/L_Plane',
    [string]$OutDir,
    [int]$Width = 1280,
    [int]$Height = 720,
    [int]$Fps = 30,
    [int]$TimeoutSeconds = 1800,
    [ValidateSet('Engine', 'Screen')]
    [string]$Capture = 'Engine',
    [switch]$Visible,
    [switch]$KeepFrames,
    [switch]$NoClips,
    [switch]$List
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\env.ps1"
. "$PSScriptRoot\playtest-log.ps1"

# -Scenario punch,stance arrives as a list; the game takes one comma-separated value.
$Scenario = ($Scenario | ForEach-Object { $_ -split ',' } | Where-Object { $_ }) -join ','
$Scenarios = @('locomotion', 'stance', 'punch', 'knockdown', 'fight', 'moves', 'stamina', 'body', 'screens', 'motion', 'strikes', 'weapon', 'weaponmenu')
# Scenarios on their own map, left out of 'all': gym plays on the movement gym.
$MapScenarios = @{ gym = '/Game/Maps/L_MovementGym' }
# Scenarios that check the play-test itself, left out of 'all'.
$SelfCheckScenarios = @('logcheck')
if (-not $PSBoundParameters.ContainsKey('Map') -and $MapScenarios.ContainsKey([string]$Scenario)) { $Map = $MapScenarios[[string]$Scenario] }
if ($List) {
    $Scenarios | ForEach-Object { $_ }
    $MapScenarios.Keys | ForEach-Object { "$_ (on $($MapScenarios[$_]))" }
    $SelfCheckScenarios | ForEach-Object { "$_ (checks the play-test; fails on purpose)" }
    exit 0
}

function Get-Slug([string]$Text) {
    $slug = ($Text.ToLowerInvariant() -replace '[^a-z0-9]+', '-').Trim('-')
    if ($slug.Length -gt 60) { $slug = $slug.Substring(0, 60).Trim('-') }
    return $slug
}

function Invoke-Ffmpeg([string[]]$FfArgs) {
    $out = & $Ffmpeg -hide_banner -loglevel error @FfArgs 2>&1
    if ($LASTEXITCODE -ne 0) { throw "ffmpeg failed: $($FfArgs -join ' ')`n$out" }
}

Add-Type -Namespace CSPlaytest -Name Win -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(System.IntPtr h);
[DllImport("user32.dll")] public static extern bool ShowWindow(System.IntPtr h, int c);
[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, System.UIntPtr extra);
[DllImport("user32.dll")] public static extern bool IsIconic(System.IntPtr h);
[DllImport("user32.dll")] public static extern bool SetWindowPos(System.IntPtr h, System.IntPtr after, int x, int y, int cx, int cy, uint flags);
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
[DllImport("user32.dll")] public static extern bool GetClientRect(System.IntPtr h, out RECT r);
[StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
[DllImport("user32.dll")] public static extern bool ClientToScreen(System.IntPtr h, ref POINT p);
'@

$Ffmpeg = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source
if (-not $Ffmpeg) { throw 'ffmpeg is not on PATH (winget install ffmpeg).' }

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (-not $OutDir) { $OutDir = Join-Path $RepoRoot "_scratch\playtest\$stamp-$(Get-Slug $Scenario)" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$EventsPath = Join-Path $OutDir 'events.jsonl'
$Recording = Join-Path $OutDir 'recording.mp4'
$FfLog = Join-Path $OutDir 'ffmpeg.log'
$EngineDir = Join-Path $OutDir 'engine'
$Engine = $Capture -eq 'Engine'

# ---------------------------------------------------------------- launch
$gameArgs = @('-windowed', "-ResX=$Width", "-ResY=$Height", "-CSPlaytest=$Scenario", "-CSPlaytestLog=`"$EventsPath`"", '-NoSplash')
if ($Engine) {
    # A fixed time step (every frame is 1/fps of the game; -Deterministic is -UseFixedTimeStep
    # -FixedSeed) and the game's own recording; no sound, no window unless asked for, and no dialog
    # waiting for a click. Sound in game time (-DeterministicAudio) came out about a quarter of its
    # length when tried, so it is left out (issue #146).
    $gameArgs += @('-Deterministic', "-fps=$Fps", '-nosound', "-CSPlaytestRecord=`"$EngineDir`"", '-unattended', '-NoLoadingScreen')
    if (-not $Visible) { $gameArgs += '-RenderOffScreen' }
}
if ($Target -eq 'Editor') {
    Assert-Engine
    Assert-Project
    Assert-BinariesFresh | Out-Null
    $exe = $Editor
    $gameArgs = @("`"$Proj`"", $Map, '-game') + $gameArgs
}
else {
    $exe = Join-Path $PackageDir "$ProjectName.exe"
    Assert-PathExists $exe 'the packaged game (tools/ue/package.ps1)'
    $gameArgs = @($Map) + $gameArgs
}
Write-Host "Starting $Target game: scenario '$Scenario', $(if ($Engine) { "recorded by the game$(if (-not $Visible) { ' off screen' })" } else { 'recorded from the screen' }) -> $OutDir"
$launched = Get-Date
$game = Start-Process -FilePath $exe -ArgumentList $gameArgs -PassThru

if ($Engine) {
    # No window to look for: the game is found by its first event. A package's exe is a stub that
    # starts the real game and exits at once, so the process to wait for is the newest one with the
    # project's name when the launched one has gone.
    $deadline = $launched.AddSeconds(300)
    while (-not (Test-Path -LiteralPath $EventsPath) -and (Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 500
        if ($game.HasExited -and -not (Get-Process -Name "$ProjectName*" -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -ge $launched })) {
            throw "The game exited (code $($game.ExitCode)) before starting the play-test."
        }
    }
    if (-not (Test-Path -LiteralPath $EventsPath)) { throw 'The play-test did not start in 300 s.' }
    $gameProc = if (-not $game.HasExited) { $game } else {
        Get-Process -Name "$ProjectName*" -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -ge $launched } |
            Sort-Object StartTime -Descending | Select-Object -First 1
    }
    if ($gameProc -and -not $gameProc.WaitForExit($TimeoutSeconds * 1000)) {
        Write-Warning "The game did not finish in $TimeoutSeconds s; stopping it."
        if (-not $gameProc.HasExited) { $gameProc.Kill() }
    }
}
else {
    # The game window: the first window of the process (or a child) with a title.
    $deadline = (Get-Date).AddSeconds(300)
    $window = $null
    while (-not $window -and (Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 500
        if ($game.HasExited) { throw "The game exited (code $($game.ExitCode)) before showing a window." }
        $window = Get-Process -ErrorAction SilentlyContinue |
            Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "$ProjectName*" -and ($_.Id -eq $game.Id -or $_.ProcessName -like "$ProjectName*") } |
            Select-Object -First 1
    }
    if (-not $window) { throw 'The game window did not appear in 300 s.' }
    $title = $window.MainWindowTitle
    $hwnd = $window.MainWindowHandle
    Write-Host "Window '$title'"

    # In front and not minimised: the recording takes what is on the screen in the window's rectangle.
    [CSPlaytest.Win]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero); [CSPlaytest.Win]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
    [CSPlaytest.Win]::ShowWindow($hwnd, 9) | Out-Null
    [CSPlaytest.Win]::SetForegroundWindow($hwnd) | Out-Null
    # Topmost while it records: anything that opens over it (a notification, another window) would
    # be recorded in its place. The window closes with the game, so nothing is left topmost.
    # SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE; HWND_TOPMOST is -1.
    [CSPlaytest.Win]::SetWindowPos($hwnd, [IntPtr](-1), 0, 0, 0, 0, 0x0013) | Out-Null

    # ---------------------------------------------------------------- record
    # The game's client area, taken from the screen: gdigrab's own window capture (title=) gets black
    # frames from a DirectX window, so the rectangle the window covers on the desktop is recorded.
    Start-Sleep -Milliseconds 800
    $rect = New-Object CSPlaytest.Win+RECT
    [CSPlaytest.Win]::GetClientRect($hwnd, [ref]$rect) | Out-Null
    $origin = New-Object CSPlaytest.Win+POINT
    [CSPlaytest.Win]::ClientToScreen($hwnd, [ref]$origin) | Out-Null
    $capW = ($rect.Right - $rect.Left) - (($rect.Right - $rect.Left) % 2)
    $capH = ($rect.Bottom - $rect.Top) - (($rect.Bottom - $rect.Top) % 2)
    if ($capW -le 0 -or $capH -le 0) { throw 'The game window has no client area to record (minimised?).' }
    Write-Host "Recording the client area: ${capW}x$capH at $($origin.X),$($origin.Y)"
    $psi = [System.Diagnostics.ProcessStartInfo]::new($Ffmpeg)
    foreach ($a in @('-hide_banner', '-y', '-f', 'gdigrab', '-framerate', "$Fps", '-draw_mouse', '0',
            '-offset_x', "$($origin.X)", '-offset_y', "$($origin.Y)", '-video_size', "${capW}x$capH", '-i', 'desktop',
            '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '22', '-pix_fmt', 'yuv420p', $Recording)) {
        $psi.ArgumentList.Add($a)
    }
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardError = $true
    $psi.UseShellExecute = $false
    $ff = [System.Diagnostics.Process]::Start($psi)
    $errTask = $ff.StandardError.ReadToEndAsync()

    # gdigrab stamps the first frame with the wall clock ("start: <unix seconds>"), which is what the
    # game's events are timed with. It is read from ffmpeg's log once recording has stopped.

    # ---------------------------------------------------------------- wait for the game
    # The process that owns the window: for a package the launched exe is a stub that starts the real
    # game and exits at once, so the launched process is not the one to wait for.
    $gameProc = [System.Diagnostics.Process]::GetProcessById($window.Id)
    if (-not $gameProc.WaitForExit($TimeoutSeconds * 1000)) {
        Write-Warning "The game did not finish in $TimeoutSeconds s; stopping it."
        if (-not $gameProc.HasExited) { $gameProc.Kill() }
    }
    Start-Sleep -Milliseconds 500
    if (-not $ff.HasExited) {
        $ff.StandardInput.Write('q')
        $ff.StandardInput.Flush()
        if (-not $ff.WaitForExit(15000)) { $ff.Kill() }
    }
    $ffErr = $errTask.Result
    Set-Content -LiteralPath $FfLog -Value $ffErr
    if (-not (Test-Path -LiteralPath $Recording)) { throw "No recording; see $FfLog" }
    $m = [regex]::Match($ffErr, 'start:\s*([0-9]+\.[0-9]+)')
    if (-not $m.Success) { throw "Could not read the recording's start time from $FfLog" }
    $videoStart = [double]$m.Groups[1].Value
}

# ---------------------------------------------------------------- read the events
if (-not (Test-Path -LiteralPath $EventsPath)) { throw "The game wrote no events ($EventsPath)." }
$events = Get-Content -LiteralPath $EventsPath | Where-Object { $_.Trim() } | ForEach-Object { $_ | ConvertFrom-Json }
$ended = [bool]($events | Where-Object { $_.event -eq 'end' })

# ---------------------------------------------------------------- the game's own recording
$recorded = $null
if ($Engine) {
    $recorded = $events | Where-Object { $_.event -eq 'recorded' } | Select-Object -Last 1
    $frames = Join-Path $EngineDir 'frames'
    if (-not (Test-Path -LiteralPath (Join-Path $frames '000000.jpg'))) {
        # The game says why in its events (a Shipping game keeps no log).
        $why = if (-not $recorded) { ': it never tried (no "recorded" event; did -CSPlaytestRecord reach it?)' }
        elseif ($recorded.PSObject.Properties['data'] -and $recorded.data.PSObject.Properties['problem']) { ": $($recorded.data.problem)" } else { '' }
        throw "The game recorded no frames ($frames)$why. -Capture Screen records the window from the desktop instead."
    }
    $rate = if ($recorded -and $recorded.PSObject.Properties['data']) { $recorded.data.fps } else { "$Fps" }
    Invoke-Ffmpeg @('-y', '-framerate', $rate, '-i', (Join-Path $frames '%06d.jpg'),
        '-vf', 'scale=trunc(iw/2)*2:trunc(ih/2)*2', '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '22', '-pix_fmt', 'yuv420p', $Recording)
    if (-not $KeepFrames) { Remove-Item -LiteralPath $frames -Recurse -Force }
}
# Seconds into the recording of an event: the game's own count when it recorded itself, otherwise
# the wall clock against the screen recording's start.
function Get-RecordingTime($Ev) {
    if ($Engine) { return [math]::Max(0, [double]$Ev.rec_s) }
    return [math]::Max(0, $Ev.utc_ms / 1000.0 - $videoStart)
}
$segments = [System.Collections.Generic.List[object]]::new()
foreach ($e in $events | Where-Object { $_.event -eq 'segment' }) {
    $result = $events | Where-Object { $_.event -eq 'result' -and $_.index -eq $e.index } | Select-Object -First 1
    $endEvent = if ($result) { $result } else { $events | Where-Object { $_.PSObject.Properties['rec_s'] -or -not $Engine } | Select-Object -Last 1 }
    $notes = [ordered]@{}
    if ($result -and $result.PSObject.Properties['data']) {
        foreach ($p in $result.data.PSObject.Properties) { $notes[$p.Name] = $p.Value }
    }
    $segments.Add([pscustomobject]@{
        Index  = [int]$e.index
        Label  = $e.label
        Camera = if ($e.PSObject.Properties['data']) { $e.data.camera } else { '' }
        Start  = Get-RecordingTime $e
        End    = Get-RecordingTime $endEvent
        Notes  = $notes
        Clip   = ''
        Sheet  = ''
    })
}

# ---------------------------------------------------------------- the recording ends with the game
# The recording runs on for a moment after the game quits and takes whatever was behind its window
# (a terminal, other apps). It is cut at the game's last event, so only the game is kept.
# The game's own recording ends with the game, so only the screen recording is cut.
$lastT = if ($Engine) { 0 } else { (($events | Select-Object -Last 1).utc_ms / 1000.0) - $videoStart }
if ($lastT -gt 1) {
    $trimmed = Join-Path $OutDir 'recording-trimmed.mp4'
    Invoke-Ffmpeg @('-y', '-i', $Recording, '-t', $lastT.ToString('0.###', [Globalization.CultureInfo]::InvariantCulture), '-c', 'copy', $trimmed)
    Move-Item -LiteralPath $trimmed -Destination $Recording -Force
}

# ---------------------------------------------------------------- clips and sheets
if (-not $NoClips) {
    foreach ($s in $segments) {
        $duration = [math]::Max(0.5, $s.End - $s.Start)
        $name = '{0:D2}-{1}' -f $s.Index, (Get-Slug $s.Label)
        $s.Clip = "$name.mp4"
        $s.Sheet = "$name.png"
        $ss = $s.Start.ToString('0.###', [Globalization.CultureInfo]::InvariantCulture)
        $t = $duration.ToString('0.###', [Globalization.CultureInfo]::InvariantCulture)
        $rate = (8.0 / $duration).ToString('0.####', [Globalization.CultureInfo]::InvariantCulture)
        Invoke-Ffmpeg @('-y', '-ss', $ss, '-i', $Recording, '-t', $t, '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '22', '-an', (Join-Path $OutDir $s.Clip))
        Invoke-Ffmpeg @('-y', '-ss', $ss, '-t', $t, '-i', $Recording, '-vf', "fps=$rate,scale=480:-2,tile=4x2", '-frames:v', '1', (Join-Path $OutDir $s.Sheet))
    }
    $total = [double](& (Join-Path (Split-Path $Ffmpeg) 'ffprobe.exe') -v error -show_entries format=duration -of csv=p=0 $Recording)
    $rate = (24.0 / [math]::Max(1.0, $total)).ToString('0.####', [Globalization.CultureInfo]::InvariantCulture)
    Invoke-Ffmpeg @('-y', '-i', $Recording, '-vf', "fps=$rate,scale=320:-2,tile=6x4", '-frames:v', '1', (Join-Path $OutDir 'overview.png'))
}

# ---------------------------------------------------------------- summary
$lines = [System.Collections.Generic.List[string]]::new()
$lines.Add("# Play-test $stamp")
$lines.Add('')
$lines.Add("Scenario ``$Scenario``, $Target build, map ``$Map``. $(if ($ended) { 'Played to the end.' } else { 'DID NOT FINISH: the game stopped early or timed out.' })")
$lines.Add('')
$how = if ($Engine) {
    $filled = if ($recorded -and $recorded.PSObject.Properties['data']) { " ($($recorded.data.frames) frames at $($recorded.data.fps) fps, $($recorded.data.filled) filled in)" } else { '' }
    "Recorded by the game in game time$filled, without sound."
} else { 'Recorded from the screen in real time, without sound.' }
$lines.Add("Recording: ``recording.mp4``. Overview: ``overview.png``. Times are seconds into the recording. $how")
$lines.Add('')
$lines.Add('| # | Segment | Camera | Time | Results | Clip | Sheet |')
$lines.Add('|---|---|---|---|---|---|---|')
foreach ($s in $segments) {
    $results = ($s.Notes.GetEnumerator() | Where-Object { $_.Key -notlike 'time: *' } | ForEach-Object { "$($_.Key): $($_.Value)" }) -join '; '
    $lines.Add(('| {0} | {1} | {2} | {3:0.0}-{4:0.0} | {5} | {6} | {7} |' -f $s.Index, $s.Label, $s.Camera, $s.Start, $s.End, $results, $s.Clip, $s.Sheet))
}
$missed = $segments | Where-Object { $_.Notes.Contains('punches') -and ($_.Notes['punches'] -match '^(\d+) of (\d+)') -and ([int]$Matches[1] -lt [int]$Matches[2]) }
if ($missed) {
    $lines.Add('')
    $lines.Add('Punches that missed:')
    foreach ($s in $missed) { $lines.Add("- $($s.Label): $($s.Notes['punches'])") }
}
# The game's own expectations (C.Check in UCSPlaytestRunner): notes named "check: ..." = ok or FAILED.
$checks = @($segments | ForEach-Object {
    $seg = $_
    $seg.Notes.GetEnumerator() | Where-Object { $_.Key -like 'check: *' } |
        ForEach-Object { [pscustomobject]@{ Segment = $seg.Label; Check = $_.Key.Substring(7); Ok = $_.Value -eq 'ok' } }
})
$failed = @($checks | Where-Object { -not $_.Ok })
$lines.Add('')
$lines.Add("Checks: $($checks.Count - $failed.Count) of $($checks.Count) passed.")
if ($failed) {
    $lines.Add('')
    $lines.Add('Checks that FAILED:')
    foreach ($c in $failed) { $lines.Add("- $($c.Segment): $($c.Check)") }
}
# Frame time per segment (UCSPlaytestRunner::NoteFrameTimes): notes named "time: ...".
$timed = @($segments | Where-Object { $_.Notes.Contains('time: frame p95 ms') })
if ($timed) {
    $lines.Add('')
    $lines.Add('Frame time in ms (the slowest of game thread, render thread and GPU each frame; hitches are frames over 33 ms):')
    $lines.Add('')
    $lines.Add('| # | Segment | Frames | Avg | p95 | Worst | Hitches | Game p95 | Render p95 | GPU p95 |')
    $lines.Add('|---|---|---|---|---|---|---|---|---|---|')
    foreach ($s in $timed) {
        $n = $s.Notes
        $lines.Add(('| {0} | {1} | {2} | {3} | {4} | {5} | {6} | {7} | {8} | {9} |' -f $s.Index, $s.Label, $n['time: frames'], $n['time: frame avg ms'],
            $n['time: frame p95 ms'], $n['time: frame worst ms'], $n['time: hitches'], $n['time: game p95 ms'], $n['time: render p95 ms'], $n['time: gpu p95 ms']))
    }
}

# Errors, ensures and game warnings the game logged (UCSPlaytestRunner "log" events, issue #145).
$logLines = Get-PlaytestLogLines -Events $events -AllowPath (Join-Path $PSScriptRoot 'playtest-log-allow.txt')
$notAllowed = @($logLines | Where-Object { -not $_.Allowed })
$lines.Add('')
if ($Target -eq 'Packaged') {
    $lines.Add('Log: not checked (a Shipping package logs nothing).')
} elseif (-not $logLines) {
    $lines.Add('Log: no errors, ensures or game warnings.')
} else {
    $lines.Add("Log: $(@($logLines).Count) distinct error, ensure or game warning line(s), $($notAllowed.Count) not allowed (tools/ue/playtest-log-allow.txt).")
    if ($notAllowed) {
        $lines.Add('')
        $lines.Add('| Count | Category | Level | First in | Text |')
        $lines.Add('|---|---|---|---|---|')
        foreach ($l in $notAllowed) {
            $text = ($l.Text -replace '\|', '\|')
            $lines.Add(('| {0} | {1} | {2} | {3} | {4} |' -f $l.Count, $l.Category, $l.Verbosity, $l.First, $text))
        }
    }
    $allowed = @($logLines | Where-Object { $_.Allowed } | Group-Object Reason)
    if ($allowed) {
        $lines.Add('')
        $lines.Add('Allowed:')
        foreach ($g in $allowed) { $lines.Add("- $(($g.Group | Measure-Object Count -Sum).Sum) line(s): $($g.Name)") }
    }
}
$summary = Join-Path $OutDir 'summary.md'
Set-Content -LiteralPath $summary -Value $lines -Encoding utf8

Write-Host "$($segments.Count) segment(s); checks $($checks.Count - $failed.Count) of $($checks.Count) passed; $($notAllowed.Count) log line(s) not allowed; summary: $summary"
foreach ($c in $failed) { Write-Host "CHECK FAILED: $($c.Segment): $($c.Check)" }
foreach ($l in $notAllowed) { Write-Host "LOG NOT ALLOWED ($($l.Count)x): $($l.Category) $($l.Verbosity): $($l.Text)" }
if (-not $ended) { exit 1 }
if ($failed -or $notAllowed) { exit 2 }
exit 0
