"""Keyframe the fighting stance and the strikes on the base character's rig (decision 0025).

Run headless on the committed character:
    pwsh tools/blender/run.ps1 -Blend Art/Characters/Base/SK_BaseCharacter.blend \
        -Script Art/Characters/Base/Strikes/build_strikes.py -- [--install] [--render DIR]

Every clip is posed from a few key poses written in character space (centimetres, the character
faces -Y, its left is +X, up is +Z): where the pelvis is and how it turns, how far the spine
turns and leans, where each wrist and ankle goes and which way the elbows and knees point, and
how the hands and feet are turned. Each frame is solved by script (two-bone IK for the limbs,
the hands and feet turned to their targets, the fingers closed into a fist) and keyed on every
bone, so the clip is the same every time it is built.

Orthodox stance: left foot and left hand lead. A clip starts and ends in the stance, so they
blend into each other and into the stance loop.

Writes, per clip, an action A_<Name> in a copy of the character's .blend and an FBX through the
export skill (--kind anim), into _scratch/strikes (or into this folder with --install), plus
strikes.json with each clip's length and its active frames (when the fist or foot can land).

An FBX is written only when its clip changed: strikes.json keeps a digest of each clip's keyed
poses, the character's .blend and the export script (keys_sha1), and a clip with the same digest
and its FBX in place is not exported again (FBX files differ byte for byte on every export).
--export-all exports every clip anyway.
"""

import argparse
import hashlib
import json
import math
import subprocess
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import clip_checks  # noqa: E402  (beside this script; Blender does not put it on the path)
REPO = HERE.parents[3]
SCRATCH = REPO / "_scratch" / "strikes"
EXPORT_SCRIPT = REPO / ".claude" / "skills" / "blender-to-unreal-export" / "export_unreal_fbx.py"
FPS = 30

FORWARD = Vector((0.0, -1.0, 0.0))
UP = Vector((0.0, 0.0, 1.0))

# How far each finger joint closes for a fist, degrees (knuckle, middle, tip), and the thumb.
FIST = {"index": (85, 105, 70), "middle": (90, 105, 70), "ring": (92, 105, 70), "pinky": (95, 105, 70)}
THUMB = {"thumb_01": 50, "thumb_02": 35, "thumb_03": 35}
SPINE = ("spine_01", "spine_02", "spine_03", "spine_04", "spine_05")
# Share of the spine's turn each bone takes, bottom to top.
SPINE_SHARE = (0.15, 0.2, 0.2, 0.25, 0.2)


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--install", action="store_true", help="write into Art/Characters/Base/Strikes")
    p.add_argument("--render", help="render preview frames of every clip into this folder")
    p.add_argument("--only", help="comma-separated clip names")
    p.add_argument("--export-all", action="store_true",
                   help="export every built clip, even those whose keys_sha1 did not change")
    p.add_argument("--weapon", help="render previews with this weapon FBX in the right hand (static export, metres)")
    p.add_argument("--keyframed", action="store_true",
                   help="build the strikes from the hand-set key poses even when motion capture cuts exist")
    p.add_argument("--report-only", action="store_true",
                   help="export even when a clip check is over its limit (clip_checks.py, issue #143); "
                        "by default an over check stops the build before anything is exported")
    return p.parse_args(argv)


# --------------------------------------------------------------------------------------------
# Poses


def V(x, y, z):
    return Vector((x, y, z))


def stance(**over):
    """The orthodox guard every clip starts and ends in. Keyword arguments override parts."""
    pose = {
        "pelvis": V(0.0, 1.5, -5.5),    # offset from the rest pelvis: a little back, knees bent
        "pelvis_yaw": -28.0,            # degrees about +Z; negative turns the left hip forward
        "pelvis_pitch": 0.0,            # degrees; positive tips the pelvis forward
        "spine_yaw": -8.0,              # added on the pelvis, spread over the spine
        "spine_pitch": 6.0,             # positive leans forward
        "spine_roll": 0.0,              # positive leans to the character's left
        "head_yaw": 0.0,                # the head stays on the opponent (-Y), whatever the spine does
        "head_pitch": 8.0,              # chin down
        "clav_l": 0.0, "clav_r": 0.0,   # degrees the shoulder rises (protects the chin on a punch)
        "wrist_l": V(13.0, -30.0, 143.0),
        "wrist_r": V(-17.0, -11.0, 143.0),
        "elbow_l": V(30.0, 0.0, 95.0),  # pole points: which way the elbow goes
        "elbow_r": V(-30.0, 10.0, 95.0),
        "palm_l": V(-1.0, -0.2, 0.0),   # which way the palm faces (wrist kept straight)
        "palm_r": V(1.0, -0.3, 0.0),
        "ankle_l": V(15.0, -18.0, 7.5),
        "ankle_r": V(-15.0, 20.0, 7.5),
        "foot_yaw_l": -12.0, "foot_yaw_r": -40.0,  # toe direction, degrees from forward; negative turns right
        "heel_l": 0.0, "heel_r": 0.0,   # degrees the heel is lifted, turning about the ball
        "knee_l": V(40.0, -60.0, 50.0),
        "knee_r": V(-30.0, -40.0, 50.0),
        "toe_dir_r": None,              # a kicking foot: where the toes point (overrides yaw and heel)
    }
    pose.update(over)
    return pose


# The ragdoll's joint ranges (clip_checks reads them from the import script), for the build to keep to.
JOINTS = clip_checks.joint_rules()
STANCE_FOOT_YAW = {"l": stance()["foot_yaw_l"], "r": stance()["foot_yaw_r"]}


def jab():
    peak = stance(
        pelvis=V(0.0, -3.0, -5.5), pelvis_yaw=-36.0, spine_yaw=-14.0, spine_pitch=9.0, spine_roll=-3.0,
        clav_l=14.0, wrist_l=V(5.0, -66.0, 149.0), elbow_l=V(60.0, -30.0, 110.0), palm_l=V(0.0, 0.0, -1.0),
        wrist_r=V(-9.0, -16.0, 146.0), ankle_l=V(15.0, -24.0, 7.5), knee_l=V(40.0, -70.0, 50.0))
    load = stance(pelvis=V(0.0, 2.5, -6.5), wrist_l=V(9.0, -32.0, 140.0))
    return [(0, stance(), "inout"), (2, load, "out"), (5, peak, "inout"), (6, peak, "inout"), (13, stance(), None)], (3, 6)


def cross():
    load = stance(pelvis=V(0.0, 2.0, -7.0), pelvis_yaw=-32.0, spine_yaw=-10.0)
    peak = stance(
        pelvis=V(-2.0, -7.0, -6.0), pelvis_yaw=2.0, spine_yaw=28.0, spine_pitch=12.0, spine_roll=2.0,
        clav_r=14.0, wrist_r=V(-3.0, -65.0, 148.0), elbow_r=V(-60.0, -30.0, 110.0), palm_r=V(0.0, 0.0, -1.0),
        wrist_l=V(4.0, -24.0, 147.0), palm_l=V(-1.0, 0.3, 0.0),
        heel_r=38.0, foot_yaw_r=-10.0, ankle_r=V(-14.0, 17.0, 7.5), knee_r=V(10.0, -80.0, 45.0))
    return [(0, stance(), "inout"), (3, load, "out"), (6, peak, "inout"), (7, peak, "inout"), (16, stance(), None)], (4, 7)


def hook_lead():
    load = stance(pelvis=V(1.0, 1.0, -7.5), pelvis_yaw=-18.0, spine_yaw=4.0,
                  wrist_l=V(22.0, -28.0, 144.0), elbow_l=V(70.0, -10.0, 150.0), palm_l=V(-0.3, 0.0, -1.0))
    peak = stance(
        pelvis=V(-1.0, -8.0, -7.0), pelvis_yaw=-62.0, spine_yaw=-26.0, spine_pitch=14.0, spine_roll=-4.0,
        clav_l=10.0, wrist_l=V(-3.0, -57.0, 148.0), elbow_l=V(70.0, -40.0, 160.0), palm_l=V(0.4, 0.3, -1.0),
        wrist_r=V(-10.0, -18.0, 147.0),
        foot_yaw_l=-65.0, heel_l=18.0, knee_l=V(-10.0, -70.0, 50.0),
        # The head turns part of the way with the shoulders (a neck turns about 80 degrees at most):
        # eyes still on the opponent, chin tucked behind the lead shoulder.
        head_yaw=-35.0)
    return [(0, stance(), "inout"), (3, load, "out"), (7, peak, "inout"), (8, peak, "inout"), (18, stance(), None)], (5, 8)


def hook_rear():
    load = stance(pelvis=V(-1.0, 2.0, -7.0), pelvis_yaw=-34.0, spine_yaw=-14.0,
                  wrist_r=V(-24.0, -10.0, 144.0), elbow_r=V(-70.0, 10.0, 150.0), palm_r=V(0.3, 0.0, -1.0))
    peak = stance(
        pelvis=V(-1.0, -11.0, -7.0), pelvis_yaw=6.0, spine_yaw=30.0, spine_pitch=14.0, spine_roll=4.0,
        clav_r=10.0, wrist_r=V(3.0, -58.0, 148.0), elbow_r=V(-70.0, -40.0, 160.0), palm_r=V(0.0, 0.3, -1.0),
        wrist_l=V(5.0, -24.0, 147.0), palm_l=V(-1.0, 0.3, 0.0),
        heel_r=40.0, foot_yaw_r=0.0, knee_r=V(20.0, -80.0, 45.0))
    return [(0, stance(), "inout"), (3, load, "out"), (7, peak, "inout"), (8, peak, "inout"), (18, stance(), None)], (5, 8)


# --------------------------------------------------------------------------------------------
# Strikes from motion capture (decision 0023): the CMU cuts made by extract_mocap.py, added onto
# this script's own guard. Every joint moves by how far the captured one moved from the first frame
# (scaled from the boxer's arm to this rig's), the pelvis and spine turn by how far the captured hips
# and shoulders turned, and in the last part of the recovery the added motion fades out, so the clip
# ends exactly in the stance it started from.

# The strikes built from capture. The hooks stay hand-set for now: their cuts turn and roll the torso
# so far that the lead shoulder ends level with the body, and the fist only reaches with a straight
# arm (a swing, not a hook); they need limits on the lean as well as the turn first.
MOCAP_CLIPS = (("A_Strike_Jab", "jab"), ("A_Strike_Cross", "cross"),
               ("A_Strike_WeaponForehand", "swing_fore"), ("A_Strike_WeaponBackhand", "swing_back"))
# Weapon swings (decision 0029): the hand's turn comes from the capture (it aims the weapon), there
# is no steering to a punch's peak, and the shoulder does not rise.
SWING_CUTS = ("swing_fore", "swing_back")
SEGMENTS_PATH = REPO / "_scratch" / "cmu" / "segments.json"
SEGMENTS = {}
RIG_ARM_CM = 0.0   # set by build() from the rig
# What the captured motion does not carry: the shoulder raise and the palm at full extension.
# The fist is steered onto the same target as the hand-set strike at full extension (wrist), so the
# strikes land where the game expects them; the captured path and timing get it there.
MOCAP_PEAK = {
    "jab": dict(clav=14.0, palm=V(0.0, 0.0, -1.0), wrist=V(5.0, -66.0, 149.0)),
    "cross": dict(clav=14.0, palm=V(0.0, 0.0, -1.0), wrist=V(-3.0, -65.0, 148.0)),
    # A hook lands with the elbow bent: closer in than the straights, the shoulder turned into it.
    "hook_lead": dict(clav=10.0, palm=V(0.0, 0.3, -1.0), wrist=V(-3.0, -52.0, 148.0)),
    "hook_rear": dict(clav=10.0, palm=V(0.0, 0.3, -1.0), wrist=V(3.0, -52.0, 148.0)),
    "swing_fore": dict(clav=0.0, palm=None, wrist=None),
    "swing_back": dict(clav=0.0, palm=None, wrist=None),
}
# The most each strike turns the hips and the shoulders (degrees) and moves the body (cm): a cut
# keeps the shape of its captured curves, scaled down to these where the boxer turned or stepped
# more (a cut can start square-on, or step in).
MOCAP_LIMIT = {
    "jab": dict(hips=12.0, shoulders=22.0, travel=12.0),
    "cross": dict(hips=45.0, shoulders=65.0, travel=15.0),
    "hook_lead": dict(hips=45.0, shoulders=80.0, travel=12.0),
    "hook_rear": dict(hips=45.0, shoulders=75.0, travel=12.0),
    "swing_fore": dict(hips=40.0, shoulders=80.0, travel=15.0),
    "swing_back": dict(hips=30.0, shoulders=50.0, travel=15.0),  # more and the back turns to the opponent
}
GUARD_SHARE = 0.3  # how much of the captured guard hand's motion the other hand takes

# Full-body retargets (decision 0031): every body bone takes its captured turn, not the key poses.
# Target bone -> CMU bone. Where the rig has more bones than the capture (the spine, the neck), the
# bones share the captured bone's turn. Twist and finger bones follow their parents (fists).
FULLBODY_CLIPS = (("A_Strike_Jab", "jab"), ("A_Strike_Cross", "cross"),
                  ("A_Strike_HookRear", "hook_rear"), ("A_Strike_FrontKick", "kick"))
# The lead hook stays hand-set: no cut in the database is a lead hook (the candidates are swings, lunges
# or low straights).
# The most a captured strike moves the body, cm: a boxer stepping in is cut down to this, and the
# planted feet are held where they are (foot locking), so the step-in the game does is not doubled.
FULLBODY_TRAVEL_CM = 15.0
# A captured foot counts as planted below this height over its lowest, cm, and slower than this, cm/s.
PLANT_HEIGHT_CM, PLANT_SPEED_CM_S = 4.0, 40.0
# A plant broken for this many frames or fewer, with the foot still low, is one plant; a held foot
# eases from and back to the captured path over PLANT_BLEND_FRAMES frames.
PLANT_GAP_FRAMES, PLANT_BLEND_FRAMES = 3, 4
# Where the captured kick's ball of the foot is steered at full extension (character space, cm): to
# the body at hip height, where the game's kick counts and a crouched target can be reached; the
# capture is a high martial-arts kick.
KICK_BALL_TARGET = Vector((-8.0, -85.0, 112.0))
# Full-body locomotion loops (decision 0031): one gait cycle each, in place, the last frame the first.
LOCO_CLIPS = (("A_Loco_Walk", "walk"), ("A_Loco_Jog", "jog"), ("A_Loco_Run", "run"),
              # The boxer's footwork in the guard: these replace the keyframed stance loops.
              ("A_Stance_Idle", "guard"), ("A_Stance_Shuffle", "shuffle"), ("A_Stance_ShuffleSide", "side"))
LOCO_HAND_CURL = 0.35  # share of the fist the hands close to when walking and running
FULLBODY_MAP = {
    "pelvis": "root",
    "spine_01": "lowerback", "spine_02": "lowerback", "spine_03": "upperback", "spine_04": "thorax", "spine_05": "thorax",
    "neck_01": "lowerneck", "neck_02": "upperneck", "head": "head",
    "clavicle_l": "lclavicle", "upperarm_l": "lhumerus", "lowerarm_l": "lradius", "hand_l": "lhand",
    "clavicle_r": "rclavicle", "upperarm_r": "rhumerus", "lowerarm_r": "rradius", "hand_r": "rhand",
    "thigh_l": "lfemur", "calf_l": "ltibia", "foot_l": "lfoot", "ball_l": "ltoes",
    "thigh_r": "rfemur", "calf_r": "rtibia", "foot_r": "rfoot", "ball_r": "rtoes",
}
FADE_SHARE = 0.6  # the last share of the recovery over which the captured motion fades out


def _yaw(v):
    return math.degrees(math.atan2(v.y, v.x))


def _wrap(deg):
    return (deg + 180.0) % 360.0 - 180.0


SWING_LAG = 3       # frames a swing's hit window runs past the hand's peak
SWING_RISE = 0.35    # how far a swung weapon points up from level, as a share of its outward direction
SWING_HOLD = V(-0.5, 0.2, 1.0)  # where the weapon points in the guard: up, a little back and to the right


def aim_swing(keys, hand, backhand, fade_from):
    """Turn the swinging hand so the weapon it holds (grip_matrix) points out from the body through
    the hand and a little up, with the palm (forehand) or the back of the hand (backhand) leading
    along the hand's path. The capture's own hand turn is not used: the swordplay's hand markers do
    not give a usable grip. Over the recovery the weapon returns to SWING_HOLD."""
    wrists = [k[1][f"wrist_{hand}"] for k in keys]
    n = len(keys)
    hold = SWING_HOLD.normalized()
    for i, (_, pose, _) in enumerate(keys):
        out = Vector((wrists[i].x, wrists[i].y, 0.0))
        out = out.normalized() if out.length > 1e-3 else Vector((0.0, -1.0, 0.0))
        d = (out + UP * SWING_RISE).normalized()
        a, b = wrists[max(i - 1, 0)], wrists[min(i + 1, n - 1)]
        path = b - a
        w = 1.0 if i <= fade_from else ease("inout", 1.0 - (i - fade_from) / max(n - 1 - fade_from, 1e-3))
        # Before the swing moves (and as it fades) the weapon is held up.
        d = hold.lerp(d, w * min(1.0, path.length / 4.0)).normalized()
        lead = path if path.length > 1e-3 else -d.cross(UP)
        lead = (lead - d * lead.dot(d))
        lead = lead.normalized() if lead.length > 1e-3 else d.cross(UP).normalized()
        palm = -lead if backhand else lead
        fwd, palm = hand_for_weapon(d, palm)
        pose[f"hand_fwd_{hand}"] = fwd
        pose[f"palm_{hand}"] = palm


def hand_for_weapon(d, palm):
    """The right hand's knuckle direction and palm that make grip_matrix point the weapon along d.
    The grip's shaft is cos(t) * (knuckles x palm) + sin(t) * knuckles, t = GRIP_TILT_DEG; solved for
    the knuckles with the palm held across d."""
    t = math.radians(GRIP_TILT_DEG)
    palm = (palm - d * palm.dot(d)).normalized()
    fwd = (d * math.sin(t) + palm.cross(d) * math.cos(t)).normalized()
    return fwd, palm


def mocap(name):
    seg = SEGMENTS[name]
    meta, J = seg["meta"], {k: [Vector(p) for p in v] for k, v in seg["joints"].items()}
    hand = meta["hand"]
    k = RIG_ARM_CM / meta["arm_cm"]
    n = meta["frames"]
    peak = meta["peak"]
    fade_from = peak + (n - 1 - peak) * (1.0 - FADE_SHARE)
    home = stance()
    ext0 = (J["wrist_" + hand][0] - J["shoulder_" + hand][0]).length
    ext_pk = (J["wrist_" + hand][round(peak)] - J["shoulder_" + hand][round(peak)]).length
    hips0 = _yaw(J["hip_l"][0] - J["hip_r"][0])
    shoulders0 = _yaw(J["shoulder_l"][0] - J["shoulder_r"][0])
    torso0 = J["chest"][0] - J["root"][0]
    lim = MOCAP_LIMIT[name]
    hip_curve = [_wrap(_yaw(J["hip_l"][i] - J["hip_r"][i]) - hips0) for i in range(n)]
    sh_curve = [_wrap(_yaw(J["shoulder_l"][i] - J["shoulder_r"][i]) - shoulders0) for i in range(n)]
    hip_scale = min(1.0, lim["hips"] / max(max(abs(a) for a in hip_curve), 1e-3))
    sh_scale = min(1.0, lim["shoulders"] / max(max(abs(a) for a in sh_curve), 1e-3))
    moved = max((Vector((J["root"][i].x - J["root"][0].x, J["root"][i].y - J["root"][0].y, 0.0))).length * k for i in range(n))
    body_scale = min(1.0, lim["travel"] / max(moved, 1e-3))
    pk = round(peak)
    reach = home["wrist_" + hand] + (J["wrist_" + hand][pk] - J["wrist_" + hand][0]) * k
    swing = name in SWING_CUTS
    steer = Vector((0.0, 0.0, 0.0)) if swing else MOCAP_PEAK[name]["wrist"] - reach
    travel_pk = (J["wrist_" + hand][pk] - J["wrist_" + hand][0]).length
    keys = []
    for i in range(n):
        w = 1.0 if i <= fade_from else ease("inout", 1.0 - (i - fade_from) / max(n - 1 - fade_from, 1e-3))

        def d(j, i=i, w=w):
            return (J[j][i] - J[j][0]) * (k * w)
        pose = stance()
        pose["pelvis"] = home["pelvis"] + d("root") * body_scale
        hip_turn = hip_curve[i] * hip_scale
        sh_turn = sh_curve[i] * sh_scale
        pose["pelvis_yaw"] = home["pelvis_yaw"] + hip_turn * w
        pose["spine_yaw"] = home["spine_yaw"] + (sh_turn - hip_turn) * w
        torso = J["chest"][i] - J["root"][i]
        pitch = math.degrees(math.atan2(-torso.y, torso.z) - math.atan2(-torso0.y, torso0.z))
        roll = math.degrees(math.atan2(torso.x, torso.z) - math.atan2(torso0.x, torso0.z))
        pose["spine_pitch"] = home["spine_pitch"] + pitch * w
        pose["spine_roll"] = home["spine_roll"] + roll * w
        for side in ("l", "r"):
            share = 1.0 if side == hand else GUARD_SHARE
            pose[f"wrist_{side}"] = home[f"wrist_{side}"] + d(f"wrist_{side}") * share
            pose[f"elbow_{side}"] = home[f"elbow_{side}"] + d(f"elbow_{side}") * share
            foot = d(f"ankle_{side}") * body_scale
            pose[f"ankle_{side}"] = home[f"ankle_{side}"] + Vector((foot.x, foot.y, 0.0))
            pose[f"knee_{side}"] = home[f"knee_{side}"] + (d(f"hip_{side}") * body_scale + foot) * 0.5
            # The heel: how far the ankle rose over the ball; the toes: how far the foot turned.
            rise = ((J[f"ankle_{side}"][i].z - J[f"ball_{side}"][i].z) - (J[f"ankle_{side}"][0].z - J[f"ball_{side}"][0].z))
            pose[f"heel_{side}"] = home[f"heel_{side}"] + max(0.0, math.degrees(math.asin(max(-1.0, min(1.0, rise / 14.0))))) * w
            turn = _wrap(_yaw(J[f"ball_{side}"][i] - J[f"ankle_{side}"][i]) - _yaw(J[f"ball_{side}"][0] - J[f"ankle_{side}"][0]))
            pose[f"foot_yaw_{side}"] = home[f"foot_yaw_{side}"] + turn * w
        # How far out the punching arm is, 0 (guard) to 1 (full extension): the shoulder rises and
        # the palm turns down with it.
        ext = (J["wrist_" + hand][i] - J["shoulder_" + hand][i]).length
        f = max(0.0, min(1.0, (ext - ext0) / max(ext_pk - ext0, 1.0))) * w
        peak_extra = MOCAP_PEAK[name]
        # Steer by how far the fist has gone along its path to the peak: none in the guard, all of it
        # at full extension, so the whole path bends toward the target, not only its end.
        travel = (J["wrist_" + hand][i] - J["wrist_" + hand][0]).length / max(travel_pk, 1.0)
        pose[f"wrist_{hand}"] = pose[f"wrist_{hand}"] + steer * (min(travel, 1.0) * w)
        pose[f"clav_{hand}"] = peak_extra["clav"] * f
        if not swing:
            pose[f"palm_{hand}"] = home[f"palm_{hand}"].lerp(peak_extra["palm"], f)
        keys.append((i, pose, "lin"))
    if swing:
        aim_swing(keys, hand, backhand=name == "swing_back", fade_from=fade_from)
    if swing:
        # A swing can land anywhere on its arc in front: from when the weapon starts across until
        # SWING_LAG frames past the hand's peak (the weapon's head trails the hand and crosses the
        # middle after it).
        active = (int(math.ceil(meta["start"])) + 1, min(int(round(peak)) + SWING_LAG, meta["frames"] - 2))
    else:
        active = (max(0, int(math.floor(meta["start"] + (peak - meta["start"]) * 0.5))), int(round(peak)))
    return keys, active


def front_kick():
    # Rear-leg push kick: the knee comes up, the foot drives out to the body, the torso leans back
    # over the standing leg, and the foot comes back down to the stance.
    chamber = stance(
        pelvis=V(3.0, -2.0, -4.0), pelvis_yaw=-12.0, spine_yaw=-10.0, spine_pitch=-4.0,
        ankle_r=V(-9.0, -22.0, 62.0), knee_r=V(-10.0, -80.0, 110.0), toe_dir_r=V(0.0, -0.6, -0.8),
        wrist_r=V(-14.0, -14.0, 140.0), ankle_l=V(13.0, -16.0, 7.5), knee_l=V(40.0, -60.0, 50.0))
    peak = stance(
        pelvis=V(3.0, -6.0, -3.0), pelvis_yaw=-6.0, pelvis_pitch=-12.0, spine_yaw=-8.0, spine_pitch=-10.0,
        ankle_r=V(-8.0, -80.0, 98.0), knee_r=V(-10.0, -60.0, 140.0), toe_dir_r=V(0.0, -0.35, 0.94),
        wrist_r=V(-20.0, -6.0, 130.0), wrist_l=V(10.0, -26.0, 141.0), ankle_l=V(13.0, -16.0, 7.5),
        knee_l=V(40.0, -60.0, 50.0), foot_yaw_l=-25.0)
    back = stance(
        pelvis=V(2.0, -2.0, -4.5), pelvis_yaw=-14.0, ankle_r=V(-10.0, -18.0, 55.0),
        knee_r=V(-10.0, -80.0, 100.0), toe_dir_r=V(0.0, -0.6, -0.8), ankle_l=V(13.0, -16.0, 7.5))
    return [(0, stance(), "inout"), (6, chamber, "out"), (11, peak, "inout"), (13, peak, "inout"),
            (19, back, "inout"), (26, stance(), None)], (9, 13)


def stance_loop():
    # A loose bounce on the balls of the feet, one cycle per clip, so it loops.
    keys = []
    n = 40
    for f in range(0, n + 1, 5):
        a = 2.0 * math.pi * f / n
        b = math.sin(a)
        c = math.sin(a + 1.2)
        keys.append((f, stance(
            pelvis=V(0.0, 1.5, -5.5 + 1.3 * b), spine_yaw=-8.0 + 2.0 * c,
            wrist_l=V(13.0, -30.0 + 1.0 * c, 143.0 + 1.2 * b), wrist_r=V(-17.0, -11.0, 143.0 + 1.0 * c)), "linear"))
    return keys, None


def block_loop():
    # The high guard: forearms up in front of the face, fists at the forehead, elbows in over the
    # ribs, chin down behind the gloves and the knees a little deeper. A slow breath so it loops.
    keys = []
    n = 40
    for f in range(0, n + 1, 10):
        b = math.sin(2.0 * math.pi * f / n)
        keys.append((f, stance(
            pelvis=V(0.0, 2.0, -8.0 + 0.8 * b), pelvis_yaw=-22.0, spine_yaw=-6.0, spine_pitch=14.0,
            head_pitch=16.0, clav_l=6.0, clav_r=6.0,
            wrist_l=V(8.0, -27.0, 147.0 + 0.6 * b), wrist_r=V(-8.0, -23.0, 148.0 + 0.6 * b),
            elbow_l=V(10.0, -30.0, 85.0), elbow_r=V(-10.0, -30.0, 85.0),
            palm_l=V(-0.3, 1.0, 0.0), palm_r=V(0.3, 1.0, 0.0)), "linear"))
    return keys, None


# The shuffle: how far each foot travels per cycle (cm) and the cycle length (frames). In place, so
# the planted foot slides back at the ground speed while the other swings forward.
SHUFFLE_STRIDE = 30.0
SHUFFLE_FRAMES = 12
# Share of the cycle each foot is in the air; it is planted, sliding back the stride, for the rest.
SHUFFLE_SWING = 0.36


def shuffle_stride_cm_s(stride, fps, frames, swing):
    """The ground speed (cm/s) at which a shuffle's planted foot stays still: it slides back the whole
    stride while planted, which is the (1 - swing) share of the cycle, not all of it (issue #129)."""
    return stride * fps / (frames * (1.0 - swing))


def shuffle_loop():
    # Forward in the stance: the lead foot steps, the rear foot follows, low and short, the heel of
    # the rear foot up. Played backward for backing off; the legs turn toward a sideways move.
    def foot(phase, start, swing):
        local = (phase - start) % 1.0
        if local < swing:
            t = local / swing
            return SHUFFLE_STRIDE * (0.5 - (t * t * (3.0 - 2.0 * t))), 5.0 * math.sin(math.pi * t)
        t = (local - swing) / (1.0 - swing)
        return SHUFFLE_STRIDE * (-0.5 + t), 0.0
    keys = []
    for f in range(SHUFFLE_FRAMES + 1):
        phase = f / SHUFFLE_FRAMES
        lead, lead_up = foot(phase, 0.0, SHUFFLE_SWING)
        rear, rear_up = foot(phase, 0.4, SHUFFLE_SWING)
        keys.append((f, stance(
            pelvis=V(0.0, 1.5, -5.5 - 0.8 * abs(math.sin(2.0 * math.pi * phase))),
            ankle_l=V(15.0, -18.0 + lead, 7.5 + lead_up), ankle_r=V(-15.0, 20.0 + rear, 7.5 + rear_up),
            heel_r=12.0 if rear_up < 0.5 else 0.0), "linear"))
    return keys, None


def side_shuffle_loop():
    # Sideways in the stance, to the right: the right foot steps out, the left follows, the stance
    # kept (no crossing the feet). Played backward for a step to the left.
    def foot(phase, start, swing):
        local = (phase - start) % 1.0
        if local < swing:
            t = local / swing
            return SHUFFLE_STRIDE * (0.5 - (t * t * (3.0 - 2.0 * t))), 5.0 * math.sin(math.pi * t)
        t = (local - swing) / (1.0 - swing)
        return SHUFFLE_STRIDE * (-0.5 + t), 0.0
    keys = []
    for f in range(SHUFFLE_FRAMES + 1):
        phase = f / SHUFFLE_FRAMES
        right, right_up = foot(phase, 0.0, SHUFFLE_SWING)
        left, left_up = foot(phase, 0.4, SHUFFLE_SWING)
        # Moving right is -X: a planted foot slides toward +X (behind the motion).
        keys.append((f, stance(
            pelvis=V(0.0, 1.5, -5.5 - 0.8 * abs(math.sin(2.0 * math.pi * phase))),
            ankle_l=V(15.0 + left, -18.0, 7.5 + left_up), ankle_r=V(-15.0 + right, 20.0, 7.5 + right_up),
            heel_r=12.0 if right_up < 0.5 else 0.0), "linear"))
    return keys, None


CLIPS = {
    "A_Stance_Idle": stance_loop,
    "A_Stance_ShuffleSide": side_shuffle_loop,
    "A_Stance_Shuffle": shuffle_loop,
    "A_Block_High": block_loop,
    "A_Strike_Jab": jab,
    "A_Strike_Cross": cross,
    "A_Strike_HookLead": hook_lead,
    "A_Strike_HookRear": hook_rear,
    "A_Strike_FrontKick": front_kick,
}


# --------------------------------------------------------------------------------------------
# Interpolation


def ease(kind, t):
    if kind == "out":       # fast start, soft stop: a strike going out
        return 1.0 - (1.0 - t) ** 3
    if kind == "inout":
        return t * t * (3.0 - 2.0 * t)
    return t


def blend(a, b, t):
    out = {}
    for k, va in a.items():
        vb = b[k]
        if va is None or vb is None:
            out[k] = vb if t >= 0.5 else va
        elif isinstance(va, Vector):
            out[k] = va.lerp(vb, t)
        else:
            out[k] = va + (vb - va) * t
    return out


def pose_at(keys, frame):
    for (f0, p0, kind), (f1, p1, _) in zip(keys, keys[1:]):
        if f0 <= frame <= f1:
            return blend(p0, p1, ease(kind, (frame - f0) / max(f1 - f0, 1)))
    return keys[-1][1]


# --------------------------------------------------------------------------------------------
# Solving a pose


class Rig:
    def __init__(self, arm):
        self.arm = arm
        self.pb = arm.pose.bones
        self.rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
        for p in self.pb:
            p.rotation_mode = "QUATERNION"
        self.len = {n: (self.rest_head(c) - self.rest_head(n)).length for n, c in (
            ("upperarm_l", "lowerarm_l"), ("lowerarm_l", "hand_l"), ("upperarm_r", "lowerarm_r"), ("lowerarm_r", "hand_r"),
            ("thigh_l", "calf_l"), ("calf_l", "foot_l"), ("thigh_r", "calf_r"), ("calf_r", "foot_r"))}
        self.fist_basis = self._fist_basis()

    def rest_head(self, name):
        return self.rest[name].translation.copy()

    def update(self):
        bpy.context.view_layer.update()

    def head(self, name):
        return self.pb[name].matrix.translation.copy()

    def dir(self, name):
        m = self.pb[name].matrix
        return Vector((m[0][1], m[1][1], m[2][1])).normalized()

    def rotate_about(self, name, rot, pivot=None):
        """Turn a bone (and so everything below it) by rot (a 3x3) in armature space."""
        p = self.pb[name]
        c = self.head(name) if pivot is None else pivot
        m = Matrix.Translation(c) @ rot.to_4x4() @ Matrix.Translation(-c)
        p.matrix = m @ p.matrix
        self.update()

    def aim(self, name, target):
        """Swing a bone so its tail points at target, the least turn from where it is now."""
        d = (target - self.head(name)).normalized()
        self.rotate_about(name, self.dir(name).rotation_difference(d).to_matrix())

    def two_bone(self, upper, lower, end_target, pole):
        """Place upper and lower so the end of lower reaches end_target, bending toward pole."""
        root = self.head(upper)
        a, b = self.len[upper], self.len[lower]
        to = end_target - root
        d = min(max(to.length, abs(a - b) + 0.1), a + b - 0.05)
        axis = to.normalized()
        # Elbow (knee) on the side of the pole, in the plane of root, target and pole.
        side = (pole - root) - axis * (pole - root).dot(axis)
        side = side.normalized() if side.length > 1e-3 else UP.cross(axis).normalized()
        along = (a * a - b * b + d * d) / (2.0 * d)
        up = math.sqrt(max(a * a - along * along, 0.0))
        mid = root + axis * along + side * up
        self.aim(upper, mid)
        self.aim(lower, root + axis * d)

    def orient(self, name, forward, normal, rest_forward, rest_normal):
        """Turn a bone so rest_forward (armature space at rest) goes to forward, rest_normal to normal."""
        def frame(f, n):
            f = f.normalized()
            n = (n - f * n.dot(f)).normalized()
            return Matrix((f, n, f.cross(n))).transposed()
        want = frame(forward, normal) @ frame(rest_forward, rest_normal).inverted()
        p = self.pb[name]
        rest_rot = self.rest[name].to_3x3()
        m = (want @ rest_rot).to_4x4()
        m.translation = self.head(name)
        p.matrix = m
        self.update()

    def _fist_basis(self):
        """Local rotations that close each hand into a fist (signs found against the palm)."""
        out = {}
        for side, medial in (("l", -1.0), ("r", 1.0)):
            n = self.palm_normal(side, medial)
            for finger, angles in FIST.items():
                for i, deg in enumerate(angles, start=1):
                    name = f"{finger}_0{i}_{side}"
                    out[name] = self._curl(name, deg, n)
            for name, deg in THUMB.items():
                # The thumb folds across the front of the fingers: about the hand's length.
                along = (self.rest_head(f"middle_01_{side}") - self.rest_head(f"hand_{side}")).normalized()
                out[f"{name}_{side}"] = self._curl(f"{name}_{side}", deg, n, along)
        return out

    def palm_normal(self, side, medial):
        """At rest the palms face the thighs: the normal is the one pointing to the midline."""
        idx, pky = self.rest_head(f"index_01_{side}"), self.rest_head(f"pinky_01_{side}")
        down = (self.rest_head(f"middle_01_{side}") - self.rest_head(f"hand_{side}")).normalized()
        n = (pky - idx).cross(down).normalized()
        return n if n.x * medial > 0 else -n

    def _curl(self, name, deg, palm, axis=None):
        # Flexion turns a finger about the axis across it in the plane of the palm (not about the
        # bone's own X, which on this rig leans about 30 degrees and bent the fingers into claws).
        rest = self.rest[name]
        tail = self.arm.data.bones[name].tail_local - self.arm.data.bones[name].head_local
        world_axis = axis if axis is not None else tail.normalized().cross(palm).normalized()
        local_axis = rest.to_3x3().inverted() @ world_axis
        best = None
        for sign in (1.0, -1.0):
            q = Quaternion(local_axis, math.radians(deg) * sign)
            moved = rest.to_3x3() @ q.to_matrix() @ rest.to_3x3().inverted() @ tail
            score = moved.dot(palm)
            if best is None or score > best[0]:
                best = (score, q)
        return best[1]

    def solve(self, pose):
        """Set every bone for one pose."""
        for p in self.pb:
            p.matrix_basis = Matrix.Identity(4)
        self.update()

        # Pelvis: moved and turned about its own head.
        pel = self.rest_head("pelvis")
        rot = (Matrix.Rotation(math.radians(pose["pelvis_yaw"]), 3, "Z")
               @ Matrix.Rotation(math.radians(pose["pelvis_pitch"]), 3, "X"))
        p = self.pb["pelvis"]
        m = Matrix.Translation(pel + pose["pelvis"]) @ rot.to_4x4() @ Matrix.Translation(-pel) @ self.rest["pelvis"]
        p.matrix = m
        self.update()

        # Spine: the turn and lean on top of the pelvis, spread up the spine. The lean is about the
        # character's own side axis, so it leans toward where the chest faces.
        for name, share in zip(SPINE, SPINE_SHARE):
            yaw = Matrix.Rotation(math.radians(pose["spine_yaw"] * share), 3, "Z")
            self.rotate_about(name, yaw)
            facing = Matrix.Rotation(math.radians(pose["pelvis_yaw"] + pose["spine_yaw"]), 3, "Z")
            side_axis = facing @ Vector((1.0, 0.0, 0.0))
            fwd_axis = facing @ FORWARD
            self.rotate_about(name, Matrix.Rotation(math.radians(pose["spine_pitch"] * share), 3, side_axis))
            self.rotate_about(name, Matrix.Rotation(math.radians(-pose["spine_roll"] * share), 3, fwd_axis))

        # Neck and head: back to looking at the opponent, chin down.
        want = (Matrix.Rotation(math.radians(pose["head_yaw"]), 3, "Z")
                @ Matrix.Rotation(math.radians(pose["head_pitch"]), 3, "X"))
        have = self.pb["head"].matrix.to_3x3() @ self.rest["head"].to_3x3().inverted()
        fix = (want @ have.inverted()).to_quaternion()
        half = Quaternion().slerp(fix, 0.5).to_matrix()
        self.rotate_about("neck_01", half)
        have = self.pb["head"].matrix.to_3x3() @ self.rest["head"].to_3x3().inverted()
        self.rotate_about("head", want @ have.inverted())

        # Shoulders up on the punching side.
        for side in ("l", "r"):
            deg = pose[f"clav_{side}"]
            if deg:
                axis = self.dir(f"clavicle_{side}").cross(UP).normalized()
                self.rotate_about(f"clavicle_{side}", Matrix.Rotation(math.radians(deg), 3, axis))

        # Arms and hands.
        for side in ("l", "r"):
            self.two_bone(f"upperarm_{side}", f"lowerarm_{side}", pose[f"wrist_{side}"], pose[f"elbow_{side}"])
            # The hand follows the forearm (the wrist kept straight) unless the pose turns it (a swing).
            fwd = pose.get(f"hand_fwd_{side}")
            fwd = self.dir(f"lowerarm_{side}") if fwd is None else fwd
            rest_fwd = (self.rest_head(f"middle_01_{side}") - self.rest_head(f"hand_{side}")).normalized()
            rest_palm = self.palm_normal(side, -1.0 if side == "l" else 1.0)
            before = self.pb[f"hand_{side}"].matrix.to_3x3()
            self.orient(f"hand_{side}", fwd, pose[f"palm_{side}"], rest_fwd, rest_palm)
            # Half the hand's twist about the forearm goes to the forearm twist bone, so the wrist
            # does not wring the skin.
            after = self.pb[f"hand_{side}"].matrix.to_3x3()
            q = (after @ before.inverted()).to_quaternion()
            proj = Vector((q.x, q.y, q.z)).dot(fwd)
            twist = Quaternion((q.w, fwd.x * proj, fwd.y * proj, fwd.z * proj)).normalized()
            self.rotate_about(f"lowerarm_twist_01_{side}", Quaternion().slerp(twist, 0.5).to_matrix())

        # Legs and feet.
        for side in ("l", "r"):
            toe_dir = pose.get(f"toe_dir_{side}")
            ball_rest = self.rest_head(f"ball_{side}")
            ankle_rest = self.rest_head(f"foot_{side}")
            yaw = Matrix.Rotation(math.radians(pose[f"foot_yaw_{side}"]), 3, "Z")
            if toe_dir is None:
                # Planted: the ball on the floor where the ankle target puts it; a lifted heel turns
                # the foot about the ball.
                heel = math.radians(pose[f"heel_{side}"])
                lift = Matrix.Rotation(heel, 3, yaw @ Vector((1.0, 0.0, 0.0)))
                # The ankle target is where the ankle stands with the stance's toe direction, so a foot
                # that turns pivots on the ball, which stays where it is (issue #143).
                home_yaw = Matrix.Rotation(math.radians(STANCE_FOOT_YAW[side]), 3, "Z")
                ball = pose[f"ankle_{side}"] + home_yaw @ (ball_rest - ankle_rest)
                ankle = ball + lift @ (yaw @ (ankle_rest - ball_rest))
                self.two_bone(f"thigh_{side}", f"calf_{side}", ankle, pose[f"knee_{side}"])
                self.orient(f"foot_{side}", lift @ yaw @ (ball_rest - ankle_rest), lift @ yaw @ UP,
                            ball_rest - ankle_rest, UP)
                if heel:
                    self.orient(f"ball_{side}", yaw @ self._rest_dir(f"ball_{side}"), yaw @ UP,
                                self._rest_dir(f"ball_{side}"), UP)
            else:
                self.two_bone(f"thigh_{side}", f"calf_{side}", pose[f"ankle_{side}"], pose[f"knee_{side}"])
                rest_toe = (ball_rest - ankle_rest).normalized()
                self.orient(f"foot_{side}", toe_dir, self._foot_top(toe_dir), rest_toe, UP)

        # Fists.
        for name, q in self.fist_basis.items():
            self.pb[name].rotation_quaternion = q
        self.update()
        self.grip_miss = None
        swing = pose.get("hand_fwd_r") is not None
        if swing:
            for side in ("l", "r"):
                self.settle_arm(side)
            self.fit_grip("r")
        for side in ("l", "r"):
            self.share_wrist_twist(side)
        if swing:
            # The captured swordplay turns the guard hand's forearm, the head and the feet past the
            # ragdoll's ranges too (issue #143).
            for side in ("l", "r"):
                self.untwist(f"upperarm_{side}", f"lowerarm_{side}")
                self.clamp_ankle(side)
            self.untwist("spine_05", "head")

    def fit_grip(self, side):
        """Turn the forearm about its length and the hand at the wrist, inside the ragdoll's ranges
        (forearm twist, wrist swing and twist), so the held weapon (grip_matrix) points as near as
        they allow to where the pose aims it, its knuckle side leading as aimed (issue #143). The
        aim alone bent the wrist up to 124 degrees; a real swing turns the forearm and lets the
        weapon trail. Sets grip_miss: how far the shaft ends from its aim, degrees."""
        upper, lower, hand = f"upperarm_{side}", f"lowerarm_{side}", f"hand_{side}"
        U, L, H = (self.pb[n].matrix.to_3x3() for n in (upper, lower, hand))
        Ur, Lr, Hr = (self.rest[n].to_3x3() for n in (upper, lower, hand))
        G = self.arm.matrix_world.to_3x3().inverted() @ grip_matrix(self.arm).to_3x3()
        shaft_h, lead_h = H.inverted() @ G.col[0], H.inverted() @ G.col[1]
        want_shaft, want_lead = G.col[0].normalized(), G.col[1].normalized()
        R0 = Lr.inverted() @ Hr
        rest_y = R0.col[1].normalized()
        e1 = rest_y.orthogonal().normalized()
        e2 = rest_y.cross(e1)
        fore_ref, fore_axis = Ur.inverted() @ Lr, (Ur.inverted() @ Lr.col[1]).normalized()
        dl = L.col[1].normalized()
        fore_keep, hand_keep, swing_keep = JOINTS[lower]["twist"], JOINTS[hand]["twist"], JOINTS[hand]["swing"]

        def fore_ok(a):
            rel = ((U.inverted() @ Matrix.Rotation(math.radians(a), 3, dl) @ L) @ fore_ref.inverted()).to_quaternion()
            return abs(clip_checks.twist_deg(tuple(rel), tuple(fore_axis))) <= fore_keep

        def hand_of(a, theta, phi, t):
            axis = e1 * math.cos(math.radians(phi)) + e2 * math.sin(math.radians(phi))
            q = Matrix.Rotation(math.radians(theta), 3, axis) @ Matrix.Rotation(math.radians(t), 3, rest_y)
            return Matrix.Rotation(math.radians(a), 3, dl) @ L @ q @ R0

        def cost(x):
            h = hand_of(*x)
            return ((h @ shaft_h).angle(want_shaft, 0.0) + GRIP_LEAD_WEIGHT * (h @ lead_h).angle(want_lead, 0.0))

        feasible = [a for a in range(-180, 180, 10) if fore_ok(a)]
        if not feasible:
            return
        start = [(a, th, ph, t) for a in feasible for th in range(0, int(swing_keep) + 1, 10)
                 for ph in (range(0, 360, 30) if th else (0,)) for t in (-hand_keep, 0.0, hand_keep)]
        best = min(start, key=cost)
        best_cost = cost(best)
        step = (5.0, 5.0, 15.0, 5.0)
        for _ in range(5):
            improved = True
            while improved:
                improved = False
                for i in range(4):
                    for sgn in (-1.0, 1.0):
                        x = list(best)
                        x[i] += sgn * step[i]
                        x[1] = max(0.0, min(swing_keep, x[1]))
                        x[3] = max(-hand_keep, min(hand_keep, x[3]))
                        if not fore_ok(x[0]):
                            continue
                        c = cost(x)
                        if c < best_cost - 1e-6:
                            best, best_cost, improved = tuple(x), c, True
            step = tuple(s * 0.5 for s in step)
        a, theta, phi, t = best
        self.rotate_about(lower, Matrix.Rotation(math.radians(a), 3, dl))
        h = hand_of(a, theta, phi, t).to_4x4()
        h.translation = self.head(hand)
        self.pb[hand].matrix = h
        self.update()
        # The forearm's twist bone takes half the hand's turn about the forearm, as in solve().
        tw = f"lowerarm_twist_01_{side}"
        if tw in self.pb:
            m = (self.pb[lower].matrix.to_3x3() @ Lr.inverted() @ self.rest[tw].to_3x3())
            m = Matrix.Rotation(math.radians(t * 0.5), 3, self.dir(lower)) @ m
            m4 = m.to_4x4()
            m4.translation = self.head(tw)
            saved = self.pb[hand].matrix.copy()
            self.pb[tw].matrix = m4
            self.update()
            self.pb[hand].matrix = saved
            self.update()
        g = self.arm.matrix_world.to_3x3().inverted() @ grip_matrix(self.arm).to_3x3()
        self.grip_miss = math.degrees(g.col[0].angle(want_shaft, 0.0))

    def _rest_dir(self, name):
        b = self.arm.data.bones[name]
        return (b.tail_local - b.head_local).normalized()

    @staticmethod
    def _foot_top(toe_dir):
        """Which way the top of a foot faces when its toes point along toe_dir (no roll about it)."""
        # Toes forward gives +Z, toes up gives a top facing back (the sole forward).
        return toe_dir.cross(Vector((1.0, 0.0, 0.0))).normalized()

    def key(self, frame):
        for p in self.pb:
            p.keyframe_insert("location", frame=frame, group=p.name)
            p.keyframe_insert("rotation_quaternion", frame=frame, group=p.name)


    # ---- full-body retarget (decision 0031) ----

    def order(self):
        out = []

        def visit(b):
            out.append(b.name)
            for c in b.children:
                visit(c)
        for b in self.arm.data.bones:
            if b.parent is None:
                visit(b)
        return out

    def fullbody_prep(self, seg, loop=False):
        """Per clip: how each mapped bone's rest lines up with the capture's T-pose, the scale, the floor."""
        def frame(left, up):
            left = left.normalized()
            up = (up - left * up.dot(left)).normalized()
            return Matrix((left, up.cross(left), up)).transposed()
        q = {}
        for t, c in FULLBODY_MAP.items():
            rest = self.rest[t].to_3x3()
            if c == "root":
                # The pelvis: the rig's rest frame (left +X, up +Z) onto the capture's rest frame.
                q[t] = frame(Vector(seg["rest_left"]), Vector(seg["rest_up"])) @ frame(Vector((1, 0, 0)), UP).inverted()
            else:
                rest_dir = Vector((rest[0][1], rest[1][1], rest[2][1])).normalized()
                q[t] = rest_dir.rotation_difference(Vector(seg["rest_dir"][c]).normalized()).to_matrix()
        leg = self.len["thigh_l"] + self.len["calf_l"]
        # Boxers circle while they punch, so a cut turns as a whole as well as into the punch. Take
        # the drift out: turn each frame about the vertical so the hips start and end at the
        # stance's angle, by a turn that changes evenly over the clip; the turn into the punch stays.
        hips = [math.degrees(math.atan2((Vector(a) - Vector(b)).y, (Vector(a) - Vector(b)).x))
                for a, b in zip(seg["joints"]["hip_l"], seg["joints"]["hip_r"])]
        n = len(hips)
        roots = [Vector(p) for p in seg["joints"]["root"]]
        if loop:
            # Walking and running: square to the travel on average, and in place (the travel taken
            # out evenly, so the feet stay where they are planted relative to the body).
            mean = math.degrees(math.atan2(sum(math.sin(math.radians(h)) for h in hips), sum(math.cos(math.radians(h)) for h in hips)))
            travel = roots[-1] - roots[0]
            travel.z = 0.0
            align = seg["meta"].get("align")
            heading = math.degrees(math.atan2(travel.y, travel.x))
            if align == "stance":
                turn = stance()["pelvis_yaw"] - mean  # the guard: hips at the stance's angle
            elif align == "forward":
                turn = -90.0 - heading  # the travel toward the opponent (-y)
            elif align == "right":
                turn = 180.0 - heading  # the travel to the fighter's right (-x)
            else:
                turn = -mean  # walking and running: square to the travel
            yaw = [turn] * n
            shift = [travel * (i / max(n - 1, 1)) for i in range(n)]
        else:
            stance_yaw = stance()["pelvis_yaw"]
            first, last = _wrap(stance_yaw - hips[0]), _wrap(stance_yaw - hips[-1])
            yaw = [first + (_wrap(last - first)) * i / max(n - 1, 1) for i in range(n)]
            shift = [Vector((0.0, 0.0, 0.0))] * n
        travel_k = 1.0
        if not loop:
            # The step the boxer keeps (where the body ends up), not how far it leans on the way: a
            # kick's hips go out over the standing foot and come back, and cutting that would pull
            # the standing leg out from under the body.
            moved = math.hypot(roots[-1].x - roots[0].x, roots[-1].y - roots[0].y) * leg / seg["meta"]["leg_cm"]
            travel_k = min(1.0, FULLBODY_TRAVEL_CM / max(moved, 1e-3))
            print(f"STRIKES travel: kept {travel_k:.2f} of the step ({moved:.1f} cm)")
        prep = {"q": q, "scale": leg / seg["meta"]["leg_cm"], "dz": 0.0, "order": self.order(), "travel_k": travel_k,
                "yaw": [Matrix.Rotation(math.radians(a), 3, "Z") for a in yaw], "shift": shift,
                "curl": 1.0 if not loop or seg["meta"].get("align") else LOCO_HAND_CURL}
        rest_ball = (self.rest_head("ball_l").z + self.rest_head("ball_r").z) * 0.5
        low = None
        for i in (range(n) if loop else (0,)):
            self.pose_fullbody(seg, i, prep)
            z = min(self.head("ball_l").z, self.head("ball_r").z)
            low = z if low is None else min(low, z)
        prep["dz"] = rest_ball - low
        return prep

    def pose_fullbody(self, seg, i, prep):
        """Set every bone for frame i of a captured cut: mapped bones take the captured turn."""
        root0 = Vector(seg["joints"]["root"][0])
        turn = prep["yaw"][i]
        d = Vector(seg["joints"]["root"][i]) - root0 - prep["shift"][i]
        d.x *= prep.get("travel_k", 1.0)
        d.y *= prep.get("travel_k", 1.0)
        pel = self.rest_head("pelvis") + turn @ d * prep["scale"] + Vector((0.0, 0.0, prep["dz"]))
        posed = {}
        for name in prep["order"]:
            bone = self.arm.data.bones[name]
            rest = self.rest[name]
            base = posed[bone.parent.name] @ self.rest[bone.parent.name].inverted() @ rest if bone.parent else rest.copy()
            if name in FULLBODY_MAP:
                r = seg["rot"][FULLBODY_MAP[name]][i]
                want = (turn @ Matrix((r[0:3], r[3:6], r[6:9])) @ prep["q"][name] @ rest.to_3x3()).to_4x4()
                want.translation = pel if name == "pelvis" else base.translation
                basis = base.inverted() @ want
            elif name in self.fist_basis:
                basis = Quaternion().slerp(self.fist_basis[name], prep["curl"]).to_matrix().to_4x4()
            else:
                basis = Matrix.Identity(4)
            posed[name] = base @ basis
            self.pb[name].matrix_basis = basis
        self.update()

    def lock_foot(self, side, target, follow_calf=False):
        """Bend the leg so the ankle reaches target. A planted foot keeps its own turn in the world
        (the sole stays where it is); with follow_calf the foot turns with the shin instead (a
        kicking foot steered through the air keeps its captured angle at the ankle)."""
        foot = self.pb[f"foot_{side}"].matrix.to_3x3()
        calf = self.pb[f"calf_{side}"].matrix.to_3x3()
        knee = self.head(f"calf_{side}")
        hip = self.head(f"thigh_{side}")
        pole = knee + (knee - (hip + target) * 0.5).normalized() * 10.0
        self.two_bone(f"thigh_{side}", f"calf_{side}", target, pole)
        if follow_calf:
            foot = self.pb[f"calf_{side}"].matrix.to_3x3() @ calf.inverted() @ foot
        m = foot.to_4x4()
        m.translation = self.head(f"foot_{side}")
        self.pb[f"foot_{side}"].matrix = m
        self.update()

    def _relative(self, parent, bone):
        """(bone's turn from its rest relative to parent as a quaternion, bone's rest direction in the
        parent's rest frame), as clip_checks measures a joint."""
        P, B = self.pb[parent].matrix.to_3x3(), self.pb[bone].matrix.to_3x3()
        Pr, Br = self.rest[parent].to_3x3(), self.rest[bone].to_3x3()
        rel = ((P.inverted() @ B) @ (Pr.inverted() @ Br).inverted()).to_quaternion()
        return rel, (Pr.inverted() @ Br.col[1]).normalized(), P, Pr

    def share_wrist_twist(self, side):
        """Move the hand's turn about the forearm past what the ragdoll's wrist allows onto the forearm
        bone (issue #143): the rig turns the forearm at the wrist, the ragdoll at the elbow, so a
        pronated fist looked like a wrung wrist. The hand stays where and how it is in the world."""
        lower, hand = f"lowerarm_{side}", f"hand_{side}"
        keep = JOINTS[hand]["twist"]
        for _ in range(2):
            rel, axis, _, _ = self._relative(lower, hand)
            twist = clip_checks.twist_deg(tuple(rel), tuple(axis))
            excess = twist - max(-keep, min(keep, twist))
            if abs(excess) < 0.5:
                return
            saved = self.pb[hand].matrix.copy()
            self.rotate_about(lower, Matrix.Rotation(math.radians(excess), 3, self.dir(lower)))
            self.pb[hand].matrix = saved
            self.update()

    def clamp_ankle(self, side):
        """Turn a foot back inside the ragdoll's ankle range where the capture or a steer bent it
        further (issue #143), about the ankle."""
        calf, foot = f"calf_{side}", f"foot_{side}"
        limit = JOINTS[foot]["swing"]
        P, B = self.pb[calf].matrix.to_3x3(), self.pb[foot].matrix.to_3x3()
        Pr, Br = self.rest[calf].to_3x3(), self.rest[foot].to_3x3()
        local, rest_local = P.inverted() @ B.col[1], Pr.inverted() @ Br.col[1]
        angle = math.degrees(local.angle(rest_local, 0.0))
        if angle > limit:
            q = local.rotation_difference(rest_local)
            part = Quaternion().slerp(q, (angle - limit) / angle).to_matrix()
            self.rotate_about(foot, P @ part @ P.inverted())
        # And the roll of the foot about its length (the sole on its edge) back to the ragdoll's twist.
        self.untwist(calf, foot)

    def untwist(self, parent, bone, child=None):
        """Turn bone about its own length back inside the ragdoll's twist range relative to parent.
        With child, the child is kept where it is in the world, so the bone above it takes the twist
        out and the next joint up the chain takes it in (a spine that turns over several bones)."""
        keep = JOINTS[bone]["twist"]
        rel, axis, _, _ = self._relative(parent, bone)
        twist = clip_checks.twist_deg(tuple(rel), tuple(axis))
        excess = twist - max(-keep, min(keep, twist))
        if abs(excess) < 0.5:
            return
        saved = self.pb[child].matrix.copy() if child else None
        self.rotate_about(bone, Matrix.Rotation(math.radians(-excess), 3, self.dir(bone)))
        if saved is not None:
            self.pb[child].matrix = saved
            self.update()

    def clamp_elbow(self, side):
        """Open an elbow the capture bent past the ragdoll's flex, about the hinge (the hand moves out)."""
        upper, lower = f"upperarm_{side}", f"lowerarm_{side}"
        flex = JOINTS[lower]["flex"]
        a, b = self.dir(upper), self.dir(lower)
        bend = math.degrees(a.angle(b, 0.0))
        if bend <= flex:
            return
        axis = b.cross(a)
        if axis.length < 1e-6:
            return
        self.rotate_about(lower, Matrix.Rotation(math.radians(bend - flex), 3, axis.normalized()))

    def joint_excess(self, parent, bone):
        """How far bone is past the ragdoll's range relative to parent, degrees, as clip_checks
        measures it (the larger of twist and swing past their limits; 0 or less is inside)."""
        rule = JOINTS[bone]
        rel, axis, P, Pr = self._relative(parent, bone)
        twist = abs(clip_checks.twist_deg(tuple(rel), tuple(axis))) - rule["twist"]
        B, Br = self.pb[bone].matrix.to_3x3(), self.rest[bone].to_3x3()
        local, rest_local = P.inverted() @ B.col[1], Pr.inverted() @ Br.col[1]
        if rule["cone"]:
            centre, cone_axis, swing2 = rule["cone"]
            a = None if cone_axis is None else tuple(Pr.inverted() @ Vector(cone_axis))
            swing = clip_checks.cone_excess_deg(tuple(local), tuple(Pr.inverted() @ Vector(centre)), rule["swing"], swing2, a)
        else:
            swing = math.degrees(local.angle(rest_local, 0.0)) - rule["swing"]
        return max(twist, swing)

    def settle_knee(self, side, parent="pelvis"):
        """Swing the leg about the hip-to-ankle line to where the hip is furthest inside its range
        (issue #143): the ankle stays where it is, the knee points another way, the foot turns with
        the leg. Any knee position on that circle reaches the same ankle."""
        thigh, foot = f"thigh_{side}", f"foot_{side}"
        hip, ankle = self.head(thigh), self.head(foot)
        axis = ankle - hip
        if axis.length < 1e-3:
            return
        axis.normalize()
        start = self.save_leg(side)
        best, best_score = 0.0, self.joint_excess(parent, thigh)
        for deg in range(-60, 61, 2):
            if not deg:
                continue
            self.restore_leg(side, start)
            self.rotate_about(thigh, Matrix.Rotation(math.radians(deg), 3, axis), pivot=hip)
            score = self.joint_excess(parent, thigh)
            if score < best_score - 0.5:
                best, best_score = deg, score
        self.restore_leg(side, start)
        if best:
            self.rotate_about(thigh, Matrix.Rotation(math.radians(best), 3, axis), pivot=hip)

    def tip_pelvis(self, side):
        """Tip the pelvis (and the body above it) back about the line through both hips, and swing the
        kicking knee again (settle_knee), until the kicking hip is back inside its range, as a kicker
        leans back at full extension (issue #143). Both feet stay where they are in the world, so the
        kick lands where it was steered. The least tip that does it, up to TIP_PELVIS_MAX_DEG."""
        thigh = f"thigh_{side}"
        if self.joint_excess("pelvis", thigh) <= 0.0:
            return
        pivot = self.head("thigh_r")
        axis = (self.head("thigh_l") - pivot).normalized()
        legs = self.save_leg("l") + self.save_leg("r")
        start = self.pb["pelvis"].matrix.copy()

        def trial(deg):
            self.pb["pelvis"].matrix = start
            self.update()
            if deg:
                self.rotate_about("pelvis", Matrix.Rotation(math.radians(deg), 3, axis), pivot=pivot)
            self.restore_leg("l", legs[:4])
            self.restore_leg("r", legs[4:])
            if deg:
                self.settle_knee(side)
            return self.joint_excess("pelvis", thigh)

        best, best_score = 0.0, self.joint_excess("pelvis", thigh)
        for sign in (1, -1):
            for deg in range(2, TIP_PELVIS_MAX_DEG + 1, 2):
                score = trial(deg * sign)
                if score < best_score - 0.1 or (score <= 0.0 and best_score <= 0.0 and deg < abs(best)):
                    best, best_score = deg * sign, score
                if score <= 0.0:
                    break
        trial(best)

    def settle_arm(self, side, parent="spine_05"):
        """Swing an arm about the shoulder-to-wrist line, the elbow pointing another way, to where the
        shoulder is back inside its range, when it is past it (issue #143); the wrist stays where it is."""
        upper, wrist_bone = f"upperarm_{side}", f"hand_{side}"
        if self.joint_excess(parent, upper) <= 0.0:
            return
        shoulder, wrist = self.head(upper), self.head(wrist_bone)
        axis = wrist - shoulder
        if axis.length < 1e-3:
            return
        axis.normalize()
        start = self.pb[upper].matrix.copy()
        best, best_score = 0.0, self.joint_excess(parent, upper)
        for deg in range(-60, 61, 2):
            if not deg:
                continue
            self.pb[upper].matrix = start
            self.update()
            self.rotate_about(upper, Matrix.Rotation(math.radians(deg), 3, axis), pivot=shoulder)
            score = self.joint_excess(parent, upper)
            if score < best_score - 0.5 or (best_score <= 0.0 and score <= 0.0 and abs(deg) < abs(best)):
                best, best_score = deg, score
        self.pb[upper].matrix = start
        self.update()
        if best:
            self.rotate_about(upper, Matrix.Rotation(math.radians(best), 3, axis), pivot=shoulder)

    def save_leg(self, side):
        return [(n, self.pb[n].matrix.copy()) for n in (f"thigh_{side}", f"calf_{side}", f"foot_{side}", f"ball_{side}")]

    def restore_leg(self, side, saved):
        for name, m in saved:
            self.pb[name].matrix = m
            self.update()

    def toe_tip(self, side):
        b = self.arm.data.bones[f"ball_{side}"]
        return self.pb[f"ball_{side}"].matrix @ Vector((0.0, b.length, 0.0))

    def keep_above_floor(self, side):
        """Lift a foot that the capture or a lock put through the floor (issue #143): the ankle and
        the ball no lower than they stand, then the toes bent up at the ball until the tip is too."""
        b = self.arm.data.bones[f"ball_{side}"]
        under = max(self.rest_head(f"foot_{side}").z - self.head(f"foot_{side}").z,
                    self.rest_head(f"ball_{side}").z - self.head(f"ball_{side}").z)
        if under > 0.0:
            self.lock_foot(side, self.head(f"foot_{side}") + Vector((0.0, 0.0, under)))
        tip = self.toe_tip(side)
        floor = b.tail_local.z
        if tip.z < floor:
            head = self.head(f"ball_{side}")
            rise = floor - head.z
            if abs(rise) < b.length:
                flat = Vector((tip.x - head.x, tip.y - head.y, 0.0))
                if flat.length > 1e-3:
                    flat = flat.normalized() * math.sqrt(b.length ** 2 - rise ** 2)
                    self.aim(f"ball_{side}", head + flat + Vector((0.0, 0.0, rise)))

    def steer_fist(self, side, target):
        """Bend the punching arm so the wrist reaches target, keeping the hand's own turn."""
        hand = self.pb[f"hand_{side}"].matrix.to_3x3()
        elbow = self.head(f"lowerarm_{side}")
        root = self.head(f"upperarm_{side}")
        pole = elbow + (elbow - (root + target) * 0.5).normalized() * 10.0
        self.two_bone(f"upperarm_{side}", f"lowerarm_{side}", target, pole)
        m = hand.to_4x4()
        m.translation = self.head(f"hand_{side}")
        self.pb[f"hand_{side}"].matrix = m
        self.update()


# --------------------------------------------------------------------------------------------


def fullbody_frames(rig, name):
    """Pose each frame of a captured cut on the rig (decision 0031) and yield the frame number after
    posing it. The punching fist is steered onto the same target as the hand-set strike at full
    extension, more of the way the further it has travelled, so strikes land where the game aims."""
    seg = SEGMENTS[name]
    meta = seg["meta"]
    hand = meta["hand"]
    kick = meta.get("kick", False)
    prep = rig.fullbody_prep(seg)
    n, pk = meta["frames"], round(meta["peak"])
    steer = kick_steer = None
    if kick:
        rig.pose_fullbody(seg, pk, prep)
        kick_steer = KICK_BALL_TARGET - rig.head(f"ball_{hand}")
        print(f"STRIKES {name}: ball of the foot at the peak {tuple(round(c, 1) for c in rig.head(f'ball_{hand}'))}, steered by {tuple(round(c, 1) for c in kick_steer)}")
    if not kick:
        rig.pose_fullbody(seg, pk, prep)
        steer = MOCAP_PEAK[name]["wrist"] - rig.head(f"hand_{hand}")
        print(f"STRIKES {name}: fist at the peak {tuple(round(c, 1) for c in rig.head(f'hand_{hand}'))}, steered by {tuple(round(c, 1) for c in steer)}")
    wrist = [prep["yaw"][i] @ Vector(p) for i, p in enumerate(seg["joints"]["wrist_" + hand])]
    travel_pk = max((wrist[pk] - wrist[0]).length, 1.0)
    ankle = [Vector(p) for p in seg["joints"]["ankle_" + hand]]
    ankle_pk = max((ankle[pk] - ankle[0]).length, 1.0)
    targets = ball_targets(rig, seg, prep)

    def pose(i, kick_steer):
        rig.pose_fullbody(seg, i, prep)
        for side in ("l", "r"):
            target = targets[side][i]
            # Twice: the lock bends the leg, which changes the ankle's angle the clamp kept to.
            for _ in range(2 if target is not None else 1):
                rig.clamp_ankle(side)
                if target is not None:
                    # Keep the foot's captured turn and move the ankle so the ball lands on its
                    # target: a planted foot pivots on the ball, as a boxer's does.
                    rig.lock_foot(side, target - (rig.head(f"ball_{side}") - rig.head(f"foot_{side}")))
        if kick_steer is not None and targets[hand][i] is None:
            share = min((ankle[i] - ankle[0]).length / ankle_pk, 1.0)
            if i > pk:
                share = min(share, max(0.0, 1.0 - (i - pk) / max(n - 1 - pk, 1)))
            push = kick_steer * share
            # Down by at most half the foot's height: a foot leaving the floor is not pushed back
            # onto it and dragged.
            height = rig.head(f"ball_{hand}").z - rig.rest_head(f"ball_{hand}").z
            push.z = max(push.z, -0.5 * max(height, 0.0))
            # The ball goes where it is steered, the ankle kept in range: the foot turns with the shin,
            # so where the ball sits off the ankle changes as the leg moves; a few passes settle it.
            # Each pass starts from the captured leg, so the turns of one pass do not pile onto the next.
            ball = rig.head(f"ball_{hand}") + push
            leg = rig.save_leg(hand)
            rig.clamp_ankle(hand)
            offset = rig.head(f"ball_{hand}") - rig.head(f"foot_{hand}")
            for _ in range(3):
                rig.restore_leg(hand, leg)
                rig.clamp_ankle(hand)
                rig.lock_foot(hand, ball - offset, follow_calf=True)
                offset = rig.head(f"ball_{hand}") - rig.head(f"foot_{hand}")
            rig.untwist(f"thigh_{hand}", f"calf_{hand}")
            rig.settle_knee(hand)
            rig.tip_pelvis(hand)
        for side in ("l", "r"):
            rig.keep_above_floor(side)
        if steer is not None:
            share = min((wrist[i] - wrist[0]).length / travel_pk, 1.0)
            if i > pk:
                # Back from the peak the steering lets go as the fist returns to the guard.
                share = min(share, max(0.0, 1.0 - (i - pk) / max(n - 1 - pk, 1)))
            rig.steer_fist(hand, rig.head(f"hand_{hand}") + steer * share)
        rig.untwist("pelvis", "spine_01", child="spine_02")
        for side in ("l", "r"):
            rig.clamp_elbow(side)
            rig.share_wrist_twist(side)

    if kick_steer is not None:
        # The clamps and the knee move the ball a little off where it was steered: pose the peak with
        # everything and correct the steer by what is left, so the kick lands on KICK_BALL_TARGET.
        for _ in range(2):
            pose(pk, kick_steer)
            kick_steer = kick_steer + (KICK_BALL_TARGET - rig.head(f"ball_{hand}"))
    for i in range(n):
        pose(i, kick_steer)
        yield i


def plant_spans(low, still, gap=PLANT_GAP_FRAMES, shortest=2):
    """Frame spans [(first, last, landed)] a foot is planted on: low and still (from `landed`), with
    short gaps closed (a foot that rocks on its ball for a frame or two stays where it is) and blips
    dropped, and widened to every frame around it the foot is still low."""
    down = [a and b for a, b in zip(low, still)]
    spans = []
    for i, d in enumerate(down):
        if not d:
            continue
        if spans and i - spans[-1][1] - 1 <= gap and all(low[spans[-1][1] + 1:i]):
            spans[-1] = (spans[-1][0], i)
        else:
            spans.append((i, i))
    spans = [s for s in spans if s[1] - s[0] + 1 >= shortest]
    # A foot that has landed stays put until it lifts, and is held from when it gets low: moving
    # along the floor while low is the capture's slide, not a step.
    n, out = len(low), []
    for s, e in spans:
        first, last = s, e
        while first > 0 and low[first - 1] and (not out or first - 1 > out[-1][1]):
            first -= 1
        while last < n - 1 and low[last + 1]:
            last += 1
        if out and first <= out[-1][1] + 1:
            out[-1] = (out[-1][0], max(out[-1][1], last), out[-1][2])
        else:
            out.append((first, last, s))
    return out


def blend_targets(raw, spans, lock_at, frames=PLANT_BLEND_FRAMES):
    """Per frame, where the ball of a foot goes, or None to leave it as captured: held on its spot
    through each span, and eased from and back to the captured path over `frames` frames either
    side, so a foot never jumps when a lock starts or ends (issue #143). lock_at(landed) gives a
    span's spot from the frame the foot landed on."""
    n = len(raw)
    out = [None] * n
    weight = [0.0] * n
    offset = [Vector((0.0, 0.0, 0.0)) for _ in range(n)]
    for s, e, landed in spans:
        lock = lock_at(landed)
        for i in range(s, e + 1):
            out[i] = lock.copy()
        for i, edge in [(i, s) for i in range(max(0, s - frames), s)] + [(i, e) for i in range(e + 1, min(n, e + frames + 1))]:
            if out[i] is not None:
                continue
            w = 1.0 - abs(i - edge) / (frames + 1)
            offset[i] += (lock - raw[edge]) * w
            weight[i] += w
    for i in range(n):
        if out[i] is None and weight[i] > 0.0:
            out[i] = raw[i] + offset[i] / max(weight[i], 1.0)
    return out


def ball_targets(rig, seg, prep):
    """Where each ball of the foot goes on each frame of a captured strike: held on the floor where it
    landed while the foot is planted (low on the rig, still in the capture), eased in and out around that."""
    n = seg["meta"]["frames"]
    raw = {"l": [], "r": []}
    for i in range(n):
        rig.pose_fullbody(seg, i, prep)
        for side in ("l", "r"):
            raw[side].append(rig.head(f"ball_{side}"))
    out = {}
    for side in ("l", "r"):
        r = raw[side]
        floor = rig.rest_head(f"ball_{side}").z
        low = [p.z < floor + PLANT_HEIGHT_CM for p in r]
        # Still in the capture's own space: on the rig every frame also turns by the drift taken out.
        c = [Vector(p) * prep["scale"] for p in seg["joints"]["ball_" + side]]
        still = [math.hypot(c[min(i + 1, n - 1)].x - c[max(i - 1, 0)].x, c[min(i + 1, n - 1)].y - c[max(i - 1, 0)].y) * FPS / 2.0
                 < PLANT_SPEED_CM_S for i in range(n)]
        spans = plant_spans(low, still)
        out[side] = blend_targets(r, spans, lambda s, r=r, floor=floor: Vector((r[s].x, r[s].y, floor)))
    return out


def loco_keys(rig, name):
    """Pose and key a locomotion loop (decision 0031). The capture's cycle does not close exactly, so
    what is left between the last frame and the first is spread over the cycle: the last frame is
    the first, and the loop has no jump. Returns the frame count and the stride speed on the rig."""
    seg = SEGMENTS[name]
    prep = rig.fullbody_prep(seg, loop=True)
    n = seg["meta"]["frames"]
    poses = []
    for i in range(n):
        rig.pose_fullbody(seg, i, prep)
        poses.append({p.name: (p.location.copy(), p.rotation_quaternion.copy()) for p in rig.pb})
    first, last = poses[0], poses[-1]
    for i, pose in enumerate(poses):
        t = i / max(n - 1, 1)
        for bone, (loc, rot) in pose.items():
            fix = last[bone][1].rotation_difference(first[bone][1])
            p = rig.pb[bone]
            p.rotation_quaternion = Quaternion().slerp(fix, t) @ rot
            p.location = loc + (first[bone][0] - last[bone][0]) * t
        rig.update()
        rig.untwist("pelvis", "spine_01", child="spine_02")
        for side in ("l", "r"):
            rig.clamp_ankle(side)
            rig.keep_above_floor(side)
            rig.clamp_elbow(side)
            rig.share_wrist_twist(side)
        rig.key(i)
    return n, seg["meta"]["stride_cm_s"] * prep["scale"]


def fullbody_active(name):
    meta = SEGMENTS[name]["meta"]
    return (max(0, int(math.floor(meta["start"] + (meta["peak"] - meta["start"]) * 0.5))), int(round(meta["peak"])))


def checks_posed(rig):
    out = {}
    for side in ("l", "r"):
        out[f"fist_{side}"] = [round(c, 1) for c in rig.head(f"middle_01_{side}")]
    out["foot_r"] = [round(c, 1) for c in rig.head("ball_r")]
    for side in ("l", "r"):
        out[f"shoulder_{side}"] = [round(c, 1) for c in rig.head(f"upperarm_{side}")]
        out[f"elbow_{side}"] = [round(c, 1) for c in rig.head(f"lowerarm_{side}")]
    return out


def checks(rig, name, keys, active):
    """Numbers to compare against what the clip should do."""
    out = {}
    if active:
        peak = keys[[k[0] for k in keys].index(active[1])][1] if active[1] in [k[0] for k in keys] else None
        frame = active[1]
        rig.solve(pose_at(keys, frame))
        for side in ("l", "r"):
            fist = rig.head(f"middle_01_{side}")
            out[f"fist_{side}"] = [round(c, 1) for c in fist]
        out["foot_r"] = [round(c, 1) for c in rig.head("ball_r")]
        for side in ("l", "r"):
            out[f"shoulder_{side}"] = [round(c, 1) for c in rig.head(f"upperarm_{side}")]
            out[f"elbow_{side}"] = [round(c, 1) for c in rig.head(f"lowerarm_{side}")]
        del peak
    return out


def missing_capture(wanted, segments, have_file):
    """Why the captured strikes cannot be built, or None. Without the cuts the build would quietly
    make the keyframed jab and cross and, with --install, replace the captured clips."""
    fix = ("run `uv run --project tools --with numpy python Art/Characters/Base/Strikes/extract_mocap.py --fetch` "
           "(docs/TOOLS.md), or pass --keyframed to build them from the key poses")
    if not have_file:
        return f"_scratch/cmu/segments.json is missing, so {', '.join(c for c, _ in wanted)} cannot be built from motion capture; {fix}"
    absent = [f"{clip} ({cut})" for clip, cut in wanted if cut not in segments]
    if absent:
        return f"_scratch/cmu/segments.json has no cut for {', '.join(absent)}; {fix}"
    return None


def build(arm, only, keyframed=False):
    global RIG_ARM_CM
    rig = Rig(arm)
    RIG_ARM_CM = rig.len["upperarm_l"] + rig.len["lowerarm_l"]
    fullbody = {} if keyframed else {clip: cut for clip, cut in FULLBODY_CLIPS if not only or clip in only}
    loco = {} if keyframed else {clip: cut for clip, cut in LOCO_CLIPS if not only or clip in only}
    wanted = [(clip, cut) for clip, cut in MOCAP_CLIPS + FULLBODY_CLIPS + LOCO_CLIPS if not only or clip in only]
    if not keyframed and wanted:
        segments = json.loads(SEGMENTS_PATH.read_text()) if SEGMENTS_PATH.exists() else {}
        problem = missing_capture(wanted, segments, SEGMENTS_PATH.exists())
        if problem:
            raise SystemExit(f"STRIKES: {problem}")
        SEGMENTS.update(segments)
        for clip, cut in wanted:
            if clip not in fullbody and clip not in loco:
                CLIPS[clip] = (lambda c=cut: mocap(c))
            print(f"STRIKES {clip}: from motion capture ({SEGMENTS[cut]['meta']['take']}{', full body' if clip in fullbody else ''})")
    arm.animation_data_create()
    source = hashlib.sha1(EXPORT_SCRIPT.read_bytes())
    source.update(Path(bpy.data.filepath).read_bytes())
    meta = {}
    for name, cut in loco.items():
        action = bpy.data.actions.new(name)
        action.use_fake_user = True
        arm.animation_data.action = action
        frames, stride = loco_keys(rig, cut)
        digest = source.copy()
        for f in range(frames):
            bpy.context.scene.frame_set(f)
            digest.update(pose_text(rig.pb).encode())
        meta[name] = {
            "frames": frames, "seconds": round((frames - 1) / FPS, 4), "active": None, "loop": True,
            "stride_cm_s": round(stride, 2), "checks": {}, "keys_sha1": digest.hexdigest(),
        }
        print(f"STRIKES {name}: {frames} frames, full-body loop, {meta[name]}")
    for name, cut in fullbody.items():
        action = bpy.data.actions.new(name)
        action.use_fake_user = True
        arm.animation_data.action = action
        digest = source.copy()
        last = 0
        for f in fullbody_frames(rig, cut):
            rig.key(f)
            digest.update(pose_text(rig.pb).encode())
            last = f
        active = fullbody_active(cut)
        # Pose the peak again for the checks (the generator stops with the rig there).
        for f in fullbody_frames(rig, cut):
            if f == active[1]:
                break
        meta[name] = {
            "frames": last + 1, "seconds": round(last / FPS, 4),
            "active": {"start": round(active[0] / FPS, 4), "end": round(active[1] / FPS, 4)},
            "loop": False, "stride_cm_s": 0.0,
            "checks": checks_posed(rig),
            "keys_sha1": digest.hexdigest(),
        }
        print(f"STRIKES {name}: {last + 1} frames, full body, {meta[name]}")
    for name, make in CLIPS.items():
        if (only and name not in only) or name in fullbody or name in loco:
            continue
        keys, active = make()
        action = bpy.data.actions.new(name)
        action.use_fake_user = True
        arm.animation_data.action = action
        last = keys[-1][0]
        digest = source.copy()
        miss = []
        for f in range(0, last + 1):
            rig.solve(pose_at(keys, f))
            if rig.grip_miss is not None:
                miss.append((rig.grip_miss, f))
            rig.key(f)
            digest.update(pose_text(rig.pb).encode())
        if miss:
            print(f"STRIKES {name} grip: the weapon ends {max(miss)[0]:.0f} deg from its aim at worst (frame {max(miss)[1]}), "
                  f"{sum(m for m, _ in miss) / len(miss):.0f} on average")
        meta[name] = {
            "frames": last + 1, "seconds": round(last / FPS, 4),
            "active": None if active is None else {"start": round(active[0] / FPS, 4), "end": round(active[1] / FPS, 4)},
            "loop": active is None,
            "stride_cm_s": round(shuffle_stride_cm_s(SHUFFLE_STRIDE, FPS, SHUFFLE_FRAMES, SHUFFLE_SWING), 2) if name in ("A_Stance_Shuffle", "A_Stance_ShuffleSide") else 0.0,
            "checks": checks(rig, name, keys, active),
            "keys_sha1": digest.hexdigest(),
        }
        print(f"STRIKES {name}: {last + 1} frames, {meta[name]}")
    return meta


# --------------------------------------------------------------------------------------------
# Checks (issue #143): every frame of every clip built, as keyed, against clip_checks' rules


def check_clips(arm, meta, findings):
    """Poses each built clip frame by frame and records stretch, joint, floor, slide and
    self-intersection numbers in findings (clip_checks.Findings)."""
    bones = arm.data.bones
    pb = arm.pose.bones
    rules = clip_checks.joint_rules()

    def body_parent(name):
        b = bones[name].parent
        while b is not None and b.name not in rules:
            b = b.parent
        return None if b is None else b.name

    joints = {name: (body_parent(name), rule) for name, rule in rules.items() if name in bones and body_parent(name)}
    rest = {b.name: b.matrix_local.copy() for b in bones}
    stretch = [(b.name, b.parent.name, (b.head_local - b.parent.head_local).length) for b in bones
               if b.parent is not None and b.parent.name != "root" and not b.name.startswith("ik_")]
    feet = [n for n in ("foot_l", "foot_r", "ball_l", "ball_r") if n in bones]
    toes = [n for n in ("ball_l", "ball_r") if n in bones]
    rot = {n: rest[n].to_3x3() for n in rest}
    for name in meta:
        action = bpy.data.actions.get(name)
        if action is None:
            continue
        arm.animation_data.action = action
        loop = meta[name].get("loop", False)
        planted = {}
        for f in range(meta[name]["frames"]):
            bpy.context.scene.frame_set(f)
            m = {n: pb[n].matrix for n in rest}
            # Stretch: no bone moves away from or toward its parent.
            for child, parent, rest_cm in stretch:
                posed_cm = (m[child].translation - m[parent].translation).length
                findings.note(name, "stretch", abs(posed_cm - rest_cm), "cm", f, child,
                              max(clip_checks.STRETCH_CM, clip_checks.STRETCH_SHARE * rest_cm))
            # Joints: inside the ragdoll's limits (past them by at most JOINT_DEG).
            for bone, (parent, rule) in joints.items():
                P, B = m[parent].to_3x3(), m[bone].to_3x3()
                Pr, Br = rot[parent], rot[bone]
                local, rest_local = P.inverted() @ B.col[1], Pr.inverted() @ Br.col[1]
                rel = ((P.inverted() @ B) @ (Pr.inverted() @ Br).inverted()).to_quaternion()
                twist = abs(clip_checks.twist_deg(tuple(rel), tuple(rest_local.normalized())))
                findings.note(name, "joint twist", twist - rule["twist"], "deg past the limit", f, bone, clip_checks.JOINT_DEG)
                if rule["hinge"]:
                    bend = clip_checks.angle_deg(tuple(P.col[1]), tuple(B.col[1]))
                    findings.note(name, "joint bend", bend - rule["flex"], "deg past the limit", f, bone, clip_checks.JOINT_DEG)
                elif rule["cone"]:
                    centre, axis, swing2 = rule["cone"]
                    c = Pr.inverted() @ Vector(centre)
                    a = None if axis is None else tuple(Pr.inverted() @ Vector(axis))
                    excess = clip_checks.cone_excess_deg(tuple(local), tuple(c), rule["swing"], swing2, a)
                    findings.note(name, "joint swing", excess, "deg past the limit", f, bone, clip_checks.JOINT_DEG)
                else:
                    swing = clip_checks.angle_deg(tuple(local), tuple(rest_local))
                    findings.note(name, "joint swing", swing - rule["swing"], "deg past the limit", f, bone, clip_checks.JOINT_DEG)
            # Floor: no ankle, ball or toe below its standing height.
            for n in feet:
                findings.note(name, "floor", bones[n].head_local.z - m[n].translation.z, "cm under", f, n, clip_checks.FLOOR_CM)
            for n in toes:
                toe = m[n] @ Vector((0.0, bones[n].length, 0.0))
                findings.note(name, "floor", bones[n].tail_local.z - toe.z, "cm under", f, n + " tip", clip_checks.FLOOR_CM)
            # Slide: a planted ball of the foot stays put (a looping clip walks in place, so it slides by design).
            for n in toes:
                at = m[n].translation
                down = at.z <= bones[n].head_local.z + clip_checks.PLANT_CM
                if not loop and down and n in planted:
                    findings.note(name, "slide", math.hypot(at.x - planted[n].x, at.y - planted[n].y), "cm a frame", f, n, clip_checks.SLIDE_CM)
                if down:
                    planted[n] = at.copy()
                else:
                    planted.pop(n, None)
            # Self-intersection: fists, wrists and forearms stay out of the head and the torso.
            head = m["head"].translation + m["head"].to_3x3().col[1].normalized() * clip_checks.HEAD_UP_CM
            spine_a, spine_b = m["spine_02"].translation, m["spine_05"].translation
            for side in ("l", "r"):
                points = {
                    f"fist_{side}": m[f"middle_01_{side}"].translation,
                    f"wrist_{side}": m[f"hand_{side}"].translation,
                    f"forearm_{side}": (m[f"lowerarm_{side}"].translation + m[f"hand_{side}"].translation) * 0.5,
                }
                for label, p in points.items():
                    findings.note(name, "into the head", clip_checks.HEAD_RADIUS_CM - (p - head).length, "cm deep", f, label, 0.0)
                    depth = clip_checks.TORSO_RADIUS_CM - clip_checks.point_segment_distance(tuple(p), tuple(spine_a), tuple(spine_b))
                    findings.note(name, "into the torso", depth, "cm deep", f, label, 0.0)
        for line in findings.lines(name):
            print(line)
    arm.animation_data.action = None


def grip_matrix(arm):
    """Where a held weapon sits, in world space, from the posed right hand: the shaft runs across the
    closed fist along the knuckle line (pinky to index, +X toward the index), inside the fist a
    little toward the palm from the knuckles; +Y points the way the knuckles do. The game's weapon_r
    socket is built from the same bones the same way (UCSWeaponComponent, decision 0029)."""
    pb, mw = arm.pose.bones, arm.matrix_world

    def head(n):
        return mw @ pb[n].head

    index, pinky, middle, hand = head("index_01_r"), head("pinky_01_r"), head("middle_01_r"), head("hand_r")
    tip = head("middle_03_r")
    x = (index - pinky).normalized()
    knuckle = (middle - hand).normalized()
    palmward = tip - middle
    palmward = (palmward - x * palmward.dot(x)).normalized()
    y = (knuckle - x * knuckle.dot(x)).normalized()
    # A club is not held square across the fist: the wrist tips the shaft toward the knuckles.
    tilt = math.radians(GRIP_TILT_DEG)
    x, y = (x * math.cos(tilt) + y * math.sin(tilt)).normalized(), (y * math.cos(tilt) - x * math.sin(tilt)).normalized()
    z = x.cross(y)
    grip = (index + pinky) * 0.5 + palmward * GRIP_PALMWARD_CM
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = grip
    return m


GRIP_PALMWARD_CM = 2.5
GRIP_TILT_DEG = 45.0
GRIP_LEAD_WEIGHT = 0.5
TIP_PELVIS_MAX_DEG = 16  # the most a kick tips the pelvis back to keep the hip in range (tip_pelvis)  # how much the knuckle side leading counts against the shaft's aim in fit_grip


def load_weapon(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(path))
    new = [o for o in bpy.data.objects if o not in before]
    weapon = next(o for o in new if o.type == "MESH")
    for o in new:
        if o is not weapon:
            bpy.data.objects.remove(o)
    weapon.parent = None
    bpy.context.view_layer.update()
    print("STRIKES weapon", weapon.name, "dimensions", tuple(round(d, 2) for d in weapon.dimensions), "scale", tuple(weapon.scale))
    return weapon


def render(arm, out_dir, only, weapon=None):
    """Side and front frames of each clip, workbench, for review."""
    out_dir.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.render.resolution_x, scene.render.resolution_y = 480, 480
    scene.render.film_transparent = False
    cams = {}
    for label, loc, rot in (("side", (320.0, -40.0, 110.0), (90.0, 0.0, 90.0)),
                            ("front", (60.0, -330.0, 120.0), (88.0, 0.0, 10.0))):
        cam = bpy.data.objects.new(f"CAM_{label}", bpy.data.cameras.new(label))
        cam.location = loc
        cam.rotation_euler = [math.radians(a) for a in rot]
        cam.data.lens = 40
        cam.data.clip_end = 5000
        scene.collection.objects.link(cam)
        cams[label] = cam
    for action in bpy.data.actions:
        if only and action.name not in only:
            continue
        arm.animation_data.action = action
        start, end = (int(v) for v in action.frame_range)
        for f in range(start, end + 1, 2 if end - start > 14 else 1):
            scene.frame_set(f)
            if weapon is not None:
                weapon.hide_render = "Weapon" not in action.name
                scale = weapon.matrix_world.to_scale()
                weapon.matrix_world = grip_matrix(arm) @ Matrix.Diagonal((*scale, 1.0))
            for label, cam in cams.items():
                scene.camera = cam
                scene.render.filepath = str(out_dir / f"{action.name}_{label}_{f:02d}.png")
                bpy.ops.render.render(write_still=True)


def export(blend_path, out_dir, names):
    for name in names:
        fbx = out_dir / f"{name}.fbx"
        cmd = [bpy.app.binary_path, "-b", str(blend_path), "--factory-startup", "--python-exit-code", "1",
               "--python", str(EXPORT_SCRIPT), "--", "--out", str(fbx), "--kind", "anim", "--all", "--action", name]
        r = subprocess.run(cmd, capture_output=True, text=True)
        print("\n".join(ln for ln in r.stdout.splitlines() if "EXPORT" in ln))
        if r.returncode != 0:
            print(r.stdout[-3000:], r.stderr[-2000:])
            raise RuntimeError(f"export of {name} failed")


def pose_text(bones):
    """The keyed values of one frame as text, rounded so float noise does not count as a change."""
    def fmt(values):
        return " ".join(f"{round(v, 5) + 0.0:.5f}" for v in values)
    return "".join(f"{p.name} {fmt(p.location)} {fmt(p.rotation_quaternion)}\n" for p in bones)


def changed_clips(previous, meta, have_fbx, export_all=False):
    """The built clips whose FBX has to be written: new or changed keys_sha1, or no FBX yet."""
    return [n for n in meta
            if export_all or not have_fbx(n) or previous.get(n, {}).get("keys_sha1") != meta[n]["keys_sha1"]]


def merge_meta(previous, meta, only, known=None):
    """The strikes.json to write. An --only build updates just the clips it built, so the other clips
    keep their entries (active window, stride) and their order. A build of every clip replaces it,
    except that clips in known it did not build keep their entries: a --keyframed build makes no
    weapon swings (they come only from capture) and must not drop them (issue #130). Names not in
    known (retired clips) are dropped."""
    if not only:
        merged = dict(meta)
        for name, entry in previous.items():
            if known is not None and name in known and name not in merged:
                merged[name] = entry
        return merged
    merged = dict(previous)
    merged.update(meta)
    return merged


def unknown_clips(only, known):
    """The --only names that are no clip of this script, sorted: a typo would otherwise build nothing."""
    return sorted(set(only or ()) - set(known))


def known_clips():
    """Every clip this script can build: the keyed ones and the captured ones."""
    return set(CLIPS) | {clip for clip, _ in MOCAP_CLIPS + FULLBODY_CLIPS + LOCO_CLIPS}


def main():
    args = parse_args()
    only = set(args.only.split(",")) if args.only else None
    unknown = unknown_clips(only, known_clips())
    if unknown:
        raise SystemExit(f"STRIKES: no clip named {', '.join(unknown)}; known: {', '.join(sorted(known_clips()))}")
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    for o in bpy.data.objects:
        if o.type == "MESH":
            for m in o.modifiers:
                if m.type == "ARMATURE":
                    m.show_viewport = not not args.render  # skinning only matters for the previews
    bpy.context.scene.render.fps = FPS
    meta = build(arm, only, args.keyframed)
    findings = clip_checks.Findings()
    check_clips(arm, meta, findings)
    for line in findings.failed:
        print(line)
    if findings.failed and not args.report_only:
        raise SystemExit(f"STRIKES: {len(findings.failed)} check(s) FAILED; nothing exported (clip_checks.py, issue #143; "
                         "--report-only exports anyway)")
    if findings.failed:
        print(f"STRIKES: {len(findings.failed)} check(s) over their limits; exported anyway (--report-only)")
    out_dir = HERE if args.install else SCRATCH
    out_dir.mkdir(parents=True, exist_ok=True)
    for o in bpy.data.objects:
        for m in getattr(o, "modifiers", []):
            m.show_viewport = True
        o.select_set(o.type == "ARMATURE")
    blend = (SCRATCH if not args.install else REPO / "_scratch" / "strikes") / "strikes_rig.blend"
    blend.parent.mkdir(parents=True, exist_ok=True)
    arm.animation_data.action = None
    bpy.ops.wm.save_as_mainfile(filepath=str(blend), copy=True)
    table = out_dir / "strikes.json"
    previous = json.loads(table.read_text("utf-8")) if table.is_file() else {}
    todo = changed_clips(previous, meta, lambda n: (out_dir / f"{n}.fbx").is_file(), args.export_all)
    for name in meta:
        if name not in todo:
            print(f"STRIKES {name}: unchanged, FBX not rewritten")
    export(blend, out_dir, todo)
    table.write_text(json.dumps(merge_meta(previous, meta, only, known_clips()), indent=2) + "\n", encoding="utf-8")
    if args.render:
        weapon = load_weapon(Path(args.weapon).resolve()) if args.weapon else None
        render(arm, Path(args.render).resolve(), only, weapon)
    print("STRIKES done")


main()
