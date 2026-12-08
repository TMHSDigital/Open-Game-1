"""The strike clip checks' math: Art/Characters/Base/Strikes/clip_checks.py (issue #143)."""

import math
import sys

import pytest
from conftest import ROOT

sys.path.insert(0, str(ROOT / "Art" / "Characters" / "Base" / "Strikes"))
import clip_checks as cc


def quat(axis, deg):
    """(w, x, y, z) for a turn of deg about a unit axis."""
    h = math.radians(deg) / 2
    return (math.cos(h), *(c * math.sin(h) for c in axis))


def mul(a, b):
    w1, x1, y1, z1 = a
    w2, x2, y2, z2 = b
    return (w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2, w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2,
            w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2, w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2)


def test_the_joint_table_is_read_from_the_import_script():
    rules = cc.joint_rules()
    assert rules["lowerarm_l"]["hinge"] and rules["lowerarm_l"]["flex"] == 145
    assert rules["calf_r"]["extend"] == 0
    # Cone centres turn from the Unreal mesh's +Y forward to the rig's -Y forward; right is mirrored.
    hip_l, hip_r = rules["thigh_l"]["cone"][0], rules["thigh_r"]["cone"][0]
    assert hip_l[1] < 0 and hip_l[2] < 0  # forward and down
    assert hip_l[0] == pytest.approx(-hip_r[0])
    assert rules["upperarm_l"]["cone"][1] is None  # the shoulder's cone is round
    assert rules["hand_l"]["cone"] is None


def test_anatomy_widens_only_the_ranges_it_names():
    rules = cc.joint_rules()
    ragdoll = {bone: twist for bone, _, twist, *_ in cc.ragdoll_tables()[0]}
    # The shoulder turns further than the ragdoll lets a limp arm (issue #143)...
    assert ragdoll["upperarm_r"] < 70.0
    assert rules["upperarm_r"]["twist"] == 70.0 and rules["upperarm_l"]["twist"] == 70.0
    # ...and every other joint keeps the ragdoll's range.
    named = {bone for bone, _, _ in cc.ANATOMY}
    for bone, twist in ragdoll.items():
        if bone not in named:
            assert rules[bone]["twist"] == twist


def test_twist_is_the_turn_about_the_axis_only():
    up = (0.0, 0.0, 1.0)
    assert cc.twist_deg(quat(up, 30), up) == pytest.approx(30)
    assert cc.twist_deg(quat(up, -50), up) == pytest.approx(-50)
    assert cc.twist_deg(quat((1.0, 0.0, 0.0), 40), up) == pytest.approx(0, abs=1e-9)
    # A swing then a twist: the twist is found whatever the swing.
    swung = mul(quat((1.0, 0.0, 0.0), 35), quat(up, 25))
    assert cc.twist_deg(swung, up) == pytest.approx(25, abs=1e-6)


def test_round_and_elliptical_cones():
    centre = (0.0, -1.0, 0.0)
    inside = (math.sin(math.radians(50)), -math.cos(math.radians(50)), 0.0)
    assert cc.cone_excess_deg(inside, centre, 60, 60) == pytest.approx(-10)
    # 75 deg front to back (in the plane at right angles to the axis), 45 sideways (along it).
    side = (1.0, 0.0, 0.0)
    forward_60 = (0.0, -math.cos(math.radians(60)), math.sin(math.radians(60)))
    sideways_60 = (math.sin(math.radians(60)), -math.cos(math.radians(60)), 0.0)
    assert cc.cone_excess_deg(forward_60, centre, 75, 45, side) == pytest.approx(-15)
    assert cc.cone_excess_deg(sideways_60, centre, 75, 45, side) == pytest.approx(15)


def test_distances_and_angles():
    assert cc.point_segment_distance((0, 5, 0), (0, 0, -10), (0, 0, 10)) == pytest.approx(5)
    assert cc.point_segment_distance((0, 0, 20), (0, 0, -10), (0, 0, 10)) == pytest.approx(10)
    assert cc.angle_deg((1, 0, 0), (0, 1, 0)) == pytest.approx(90)
    # 1% of 40 cm is 0.4, under the 0.5 cm floor; 1% of 80 cm is 0.8.
    assert cc.stretch_excess_cm(40.0, 40.4) < 0
    assert cc.stretch_excess_cm(80.0, 81.0) == pytest.approx(0.2)


def test_findings_keep_the_worst_and_one_line_per_bone():
    f = cc.Findings()
    f.note("A_Jab", "slide", 0.5, "cm a frame", 3, "ball_l", 1.5)
    f.note("A_Jab", "slide", 2.0, "cm a frame", 7, "ball_l", 1.5)
    f.note("A_Jab", "slide", 3.0, "cm a frame", 8, "ball_l", 1.5)
    assert f.failed == ["STRIKES A_Jab OVER slide: frame 7, ball_l: 2.0 cm a frame (limit 1.5)"]
    assert f.lines("A_Jab") == ["STRIKES A_Jab check slide: worst 3.0 cm a frame at frame 8 (ball_l), limit 1.5: OVER"]
    assert f.lines("A_Cross") == []
