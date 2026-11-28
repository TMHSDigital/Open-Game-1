"""Strike clip builder (Art/Characters/Base/Strikes/build_strikes.py): its pure helpers.

The script imports bpy and runs at import, so the helpers are taken from its source by name and run
here without Blender.
"""
from __future__ import annotations

import ast
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SCRIPT = REPO / "Art" / "Characters" / "Base" / "Strikes" / "build_strikes.py"


def helpers(*names: str, **env) -> dict:
    tree = ast.parse(SCRIPT.read_text("utf-8"))
    picked = [n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name in names]
    assert {n.name for n in picked} == set(names), "helper missing from build_strikes.py"
    scope = dict(env)
    exec(compile(ast.Module(body=picked, type_ignores=[]), str(SCRIPT), "exec"), scope)
    return scope


def test_full_build_replaces_the_table():
    merge = helpers("merge_meta")["merge_meta"]
    assert merge({"A_Old": {"frames": 1}}, {"A_Strike_Jab": {"frames": 20}}, None) == {"A_Strike_Jab": {"frames": 20}}


WANTED = [("A_Strike_Jab", "jab"), ("A_Strike_Cross", "cross")]


def test_captured_strikes_need_the_segments():
    missing = helpers("missing_capture")["missing_capture"]
    problem = missing(WANTED, {}, False)
    assert "_scratch/cmu/segments.json is missing" in problem
    assert "A_Strike_Jab, A_Strike_Cross" in problem
    assert "--fetch" in problem and "--keyframed" in problem


def test_captured_strikes_need_every_cut():
    missing = helpers("missing_capture")["missing_capture"]
    assert "A_Strike_Cross (cross)" in missing(WANTED, {"jab": {}}, True)
    assert missing(WANTED, {"jab": {}, "cross": {}}, True) is None


def test_only_build_keeps_the_other_clips():
    merge = helpers("merge_meta")["merge_meta"]
    previous = {
        "A_Stance_Idle": {"frames": 60, "loop": True},
        "A_Strike_Jab": {"frames": 18, "active": {"start": 0.2, "end": 0.3}},
        "A_Stance_Shuffle": {"frames": 24, "stride_cm_s": 75.0},
    }
    merged = merge(previous, {"A_Strike_Jab": {"frames": 20, "active": {"start": 0.21, "end": 0.33}}}, {"A_Strike_Jab"})
    assert list(merged) == ["A_Stance_Idle", "A_Strike_Jab", "A_Stance_Shuffle"]
    assert merged["A_Strike_Jab"]["frames"] == 20
    assert merged["A_Stance_Shuffle"] == previous["A_Stance_Shuffle"]
    assert merged["A_Stance_Idle"] == previous["A_Stance_Idle"]
