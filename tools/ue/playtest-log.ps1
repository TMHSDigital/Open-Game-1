# The play-test's log check (issue #145), dot-sourced by tools/ue/playtest.ps1 and tested by
# tools/tests/test_playtest_log.py.

# The game's "log" events, one row per distinct line: Category, Verbosity, Text, Count, First (the
# segment it first came in), Allowed and Reason. AllowPath holds one regex a line, matched against
# "<Category> <Verbosity>: <Text>", each after a "# reason" comment line; blank lines are skipped.
function Get-PlaytestLogLines($Events, [string]$AllowPath) {
    $allow = [System.Collections.Generic.List[object]]::new()
    if (Test-Path -LiteralPath $AllowPath) {
        # The reason is the block of comment lines right above a pattern; a blank line ends a block.
        $comment = [System.Collections.Generic.List[string]]::new()
        $reason = ''
        foreach ($raw in Get-Content -LiteralPath $AllowPath) {
            $line = $raw.Trim()
            if (-not $line) { $comment.Clear(); $reason = ''; continue }
            if ($line.StartsWith('#')) { $comment.Add($line.TrimStart('#').Trim()); continue }
            if ($comment.Count) { $reason = $comment -join ' '; $comment.Clear() }
            if (-not $reason) { throw "${AllowPath}: '$line' has no '# reason' line above it" }
            $allow.Add([pscustomobject]@{ Pattern = [regex]::new($line); Reason = $reason })
        }
    }
    $rows = [ordered]@{}
    foreach ($e in @($Events | Where-Object { $_.event -eq 'log' -and $_.PSObject.Properties['data'] })) {
        $key = "$($e.data.category) $($e.data.verbosity): $($e.data.text)"
        if (-not $rows.Contains($key)) {
            $match = $allow | Where-Object { $_.Pattern.IsMatch($key) } | Select-Object -First 1
            $rows[$key] = [pscustomobject]@{
                Category  = $e.data.category
                Verbosity = $e.data.verbosity
                Text      = $e.data.text
                Count     = 0
                First     = if ($e.PSObject.Properties['label'] -and $e.label) { $e.label } else { '(between segments)' }
                Allowed   = [bool]$match
                Reason    = if ($match) { $match.Reason } else { '' }
            }
        }
        $rows[$key].Count++
    }
    return @($rows.Values)
}
