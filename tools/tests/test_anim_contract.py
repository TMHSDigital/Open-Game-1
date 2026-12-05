"""The animation data contract: strikes.json (built by Art/Characters/Base/Strikes/build_strikes.py)
against the C++ that plays the clips, and the build script's own bookkeeping helpers.

The clip names and active windows are copied by hand into CSStrikeMove.cpp, and the guard and stance
clip paths into CSAnimInstance.h; nothing at run time compares them (issue #132). The build helpers
are taken from the script's source by name and run without Blender, as in test_strike_build.py.
"""
from __future__ import annotations

import ast
import json
import re
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
STRIKES = REPO / "Art" / "Characters" / "Base" / "Strikes"
SCRIPT = STRIKES / "build_strikes.py"
TABLE = json.loads((STRIKES / "strikes.json").read_text("utf-8"))
CHARACTER = REPO / "Game" / "Plugins" / "CSCharacter" / "Source" / "CSCharacter"
MOVES = (CHARACTER / "Private" / "CSStrikeMove.cpp").read_text("utf-8")
ANIM = (CHARACTER / "Public" / "CSAnimInstance.h").read_text("utf-8")

CLIP_PATH = re.compile(r'/Game/Characters/Base/Strikes/(A_\w+)\.(A_\w+)')
WITH_CLIP = re.compile(r'TEXT\("(A_\w+)"\),\s*([0-9.]+)f,\s*([0-9.]+)f\)')


def helpers(*names: str, **env) -> dict:
    tree = ast.parse(SCRIPT.read_text("utf-8"))
    picked = [n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name in names]
    assert {n.name for n in picked} == set(names), "helper missing from build_strikes.py"
    scope = dict(env)
    exec(compile(ast.Module(body=picked, type_ignores=[]), str(SCRIPT), "exec"), scope)
    return scope


def constants(*names: str) -> dict:
    """Module-level number assignments of build_strikes.py, by name."""
    tree = ast.parse(SCRIPT.read_text("utf-8"))
    found = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
            if node.targets[0].id in names:
                found[node.targets[0].id] = ast.literal_eval(node.value)
    assert set(found) == set(names), "constant missing from build_strikes.py"
    return found


def test_every_strike_row_names_a_built_clip_with_its_window():
    rows = WITH_CLIP.findall(MOVES)
    assert len(rows) == 7, "one WithClip row per ECSStrikeMove"
    for name, start, end in rows:
        assert name in TABLE, f"{name} is played but not built"
        active = TABLE[name]["active"]
        assert active, f"{name} has no active window in strikes.json"
        assert abs(float(start) - active["start"]) < 1e-4, f"{name} ActiveStart {start} != strikes.json {active['start']}"
        assert abs(float(end) - active["end"]) < 1e-4, f"{name} ActiveEnd {end} != strikes.json {active['end']}"
        assert active["end"] < TABLE[name]["seconds"], f"{name} lands after its clip ends"


def test_every_strike_clip_is_played():
    played = {name for name, _, _ in WITH_CLIP.findall(MOVES)}
    strikes = {name for name, entry in TABLE.items() if entry["active"]}
    assert strikes == played


def test_clip_paths_in_the_anim_instance_are_built_and_well_formed():
    paths = CLIP_PATH.findall(ANIM)
    assert {"A_Stance_Idle", "A_Block_High"} <= {package for package, _ in paths}
    for package, asset in paths:
        assert package == asset, f"{package}.{asset}: the object name must match the package"
        assert package in TABLE, f"{package} is played but not built"
        assert TABLE[package]["loop"], f"{package} is looped in a slot but not built as a loop"


def test_every_built_clip_has_its_fbx():
    for name in TABLE:
        assert (STRIKES / f"{name}.fbx").is_file(), f"{name}.fbx missing"


def test_shuffle_stride_is_the_planted_foot_speed():
    # Issue #129: the planted foot slides back the whole stride over the planted share of the cycle.
    c = constants("SHUFFLE_STRIDE", "SHUFFLE_FRAMES", "SHUFFLE_SWING", "FPS")
    stride = helpers("shuffle_stride_cm_s")["shuffle_stride_cm_s"]
    speed = stride(c["SHUFFLE_STRIDE"], c["FPS"], c["SHUFFLE_FRAMES"], c["SHUFFLE_SWING"])
    # shuffle_loop's planted foot goes from +stride/2 to -stride/2 in a straight line over the planted
    # share of the cycle: faster than the stride over the whole cycle, which is what was written.
    swing, cycle = c["SHUFFLE_SWING"], c["SHUFFLE_FRAMES"] / c["FPS"]
    assert abs(speed - c["SHUFFLE_STRIDE"] / ((1.0 - swing) * cycle)) < 1e-6
    assert speed > c["SHUFFLE_STRIDE"] / cycle + 1.0
    # Since decision 0031 the shuffles in the game are captured footwork: their stride is the boxer's,
    # measured when the loop is cut, and the formula above is only the keyframed fallback's.
    for clip in ("A_Stance_Shuffle", "A_Stance_ShuffleSide"):
        assert 20.0 < TABLE[clip]["stride_cm_s"] < 150.0, f"{clip}: a boxer's step, not {TABLE[clip]['stride_cm_s']} cm/s"


def test_captured_loops_have_a_stride_and_close():
    # Decision 0031: the locomotion and stance loops are full-body captures with a measured stride.
    for clip, low, high in (("A_Loco_Walk", 100, 180), ("A_Loco_Jog", 250, 400), ("A_Loco_Run", 350, 550),
                            ("A_Stance_Shuffle", 20, 150), ("A_Stance_ShuffleSide", 20, 150)):
        row = TABLE[clip]
        assert row["loop"] and row["active"] is None, f"{clip} is a loop"
        assert low < row["stride_cm_s"] < high, f"{clip}: stride {row['stride_cm_s']} cm/s"


def test_full_build_keeps_known_clips_it_did_not_build():
    # Issue #130: a --keyframed build makes no weapon swings and must not erase them.
    merge = helpers("merge_meta")["merge_meta"]
    previous = {"A_Strike_Jab": {"frames": 17}, "A_Strike_WeaponForehand": {"frames": 17}, "A_Retired": {"frames": 3}}
    built = {"A_Strike_Jab": {"frames": 20}}
    known = {"A_Strike_Jab", "A_Strike_WeaponForehand"}
    assert merge(previous, built, None, known) == {"A_Strike_Jab": {"frames": 20}, "A_Strike_WeaponForehand": {"frames": 17}}


def test_unknown_only_names_are_reported():
    unknown = helpers("unknown_clips")["unknown_clips"]
    assert unknown({"A_Strike_jab", "A_Strike_Cross"}, {"A_Strike_Jab", "A_Strike_Cross"}) == ["A_Strike_jab"]
    assert unknown(None, {"A_Strike_Jab"}) == []
