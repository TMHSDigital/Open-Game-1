"""The play-test's log check: tools/ue/playtest-log.ps1 (issue #145)."""

import json
import os
import subprocess

import pytest
from conftest import PWSH, ROOT

LIB = ROOT / "tools" / "ue" / "playtest-log.ps1"

needs_pwsh = pytest.mark.skipif(PWSH is None, reason="needs pwsh")


def run_lines(tmp_path, events, allow_text=None):
    """Get-PlaytestLogLines over these events and allowlist text, as a list of dicts."""
    events_path = tmp_path / "events.jsonl"
    events_path.write_text("\n".join(json.dumps(e) for e in events) + "\n", encoding="utf-8")
    allow_path = tmp_path / "allow.txt"
    if allow_text is not None:
        allow_path.write_text(allow_text, encoding="utf-8")
    script = (
        f"Set-StrictMode -Version Latest; . '{LIB}'; "
        f"$ev = Get-Content -LiteralPath '{events_path}' | Where-Object {{ $_.Trim() }} | ForEach-Object {{ $_ | ConvertFrom-Json }}; "
        f"ConvertTo-Json -Depth 4 -InputObject @(Get-PlaytestLogLines -Events $ev -AllowPath '{allow_path}')"
    )
    out = subprocess.run([PWSH, "-NoProfile", "-Command", script], capture_output=True, text=True, env=os.environ)
    if out.returncode != 0:
        raise RuntimeError(out.stderr)
    return json.loads(out.stdout)


def log(label, category, verbosity, text):
    return {"event": "log", "label": label, "data": {"category": category, "verbosity": verbosity, "text": text}}


EVENTS = [
    {"event": "start", "label": "punch"},
    log("Punch 1", "LogOutputDevice", "Error", "Ensure condition failed: false"),
    log("Punch 2", "LogOutputDevice", "Error", "Ensure condition failed: false"),
    {"event": "log", "data": {"category": "LogCSCharacter", "verbosity": "Warning", "text": "no clip for hook_l"}},
    {"event": "end"},
]


@needs_pwsh
def test_counts_each_distinct_line_once(tmp_path):
    rows = run_lines(tmp_path, EVENTS)
    assert len(rows) == 2
    ensure = rows[0]
    assert ensure["Count"] == 2
    assert ensure["First"] == "Punch 1"
    assert ensure["Allowed"] is False
    assert rows[1]["First"] == "(between segments)"


@needs_pwsh
def test_an_allowed_line_carries_its_reason(tmp_path):
    allow = "# The hook clips come with the next strike rebuild\nLogCSCharacter Warning: no clip for hook_.\n"
    rows = run_lines(tmp_path, EVENTS, allow)
    by_cat = {r["Category"]: r for r in rows}
    assert by_cat["LogCSCharacter"]["Allowed"] is True
    assert by_cat["LogCSCharacter"]["Reason"] == "The hook clips come with the next strike rebuild"
    assert by_cat["LogOutputDevice"]["Allowed"] is False


@needs_pwsh
def test_a_reason_can_run_over_several_comment_lines(tmp_path):
    allow = ("# Header, not a reason.\n\n# The hook clips come\n# with the next rebuild.\n"
             "LogCSCharacter Warning: no clip\n")
    rows = run_lines(tmp_path, EVENTS, allow)
    by_cat = {r["Category"]: r for r in rows}
    assert by_cat["LogCSCharacter"]["Reason"] == "The hook clips come with the next rebuild."


@needs_pwsh
def test_a_pattern_without_a_reason_is_refused(tmp_path):
    with pytest.raises(RuntimeError, match="has no '# reason' line"):
        run_lines(tmp_path, EVENTS, "LogCSCharacter Warning: .*\n")


@needs_pwsh
def test_no_log_events_no_rows(tmp_path):
    assert run_lines(tmp_path, [{"event": "start"}, {"event": "end"}]) == []


def test_the_shipped_allowlist_gives_a_reason_for_every_pattern():
    reason = False
    for line in (ROOT / "tools" / "ue" / "playtest-log-allow.txt").read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line:
            continue
        if line.startswith("#"):
            reason = True
            continue
        assert reason, f"pattern without a reason: {line}"
