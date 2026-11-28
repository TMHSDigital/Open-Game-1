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


def test_only_changed_clips_are_exported():
    changed = helpers("changed_clips")["changed_clips"]
    previous = {"A_Stance_Idle": {"keys_sha1": "aa"}, "A_Strike_Jab": {"keys_sha1": "bb"}}
    meta = {"A_Stance_Idle": {"keys_sha1": "aa"}, "A_Strike_Jab": {"keys_sha1": "cc"}, "A_Strike_Cross": {"keys_sha1": "dd"}}
    assert changed(previous, meta, lambda n: True) == ["A_Strike_Jab", "A_Strike_Cross"]
    assert changed(previous, meta, lambda n: n != "A_Stance_Idle") == list(meta), "a missing FBX is written"
    assert changed(previous, meta, lambda n: True, True) == list(meta), "--export-all writes every clip"
    assert changed({}, meta, lambda n: True) == list(meta), "a table without digests writes every clip"


def test_pose_text_ignores_float_noise():
    from types import SimpleNamespace as Bone
    pose_text = helpers("pose_text")["pose_text"]
    a = [Bone(name="hand_l", location=(1.0, -0.0, 2.000001), rotation_quaternion=(1.0, 0.0, 0.0, 0.0))]
    b = [Bone(name="hand_l", location=(1.0, 0.0, 2.0), rotation_quaternion=(1.0, 0.0, 0.0, -0.000001))]
    c = [Bone(name="hand_l", location=(1.0, 0.0, 2.1), rotation_quaternion=(1.0, 0.0, 0.0, 0.0))]
    assert pose_text(a) == pose_text(b)
    assert pose_text(a) != pose_text(c)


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
