"""Cuts single strikes out of CMU boxing takes into the strike builder's frame (decision 0023, 0025).

Reads the CMU Graphics Lab ASF/AMC files (downloaded from mocap.cs.cmu.edu into _scratch/cmu; never
committed) and writes _scratch/cmu/segments.json: for each strike, the joints the builder needs at
30 fps, in Blender axes with the opponent along -Y (x: the fighter's left, z: up), in cm, unscaled.
build_strikes.py adds their motion onto its own guard.

    uv run --project tools --with numpy python Art/Characters/Base/Strikes/extract_mocap.py [--fetch] [cut ...]

--fetch first downloads the skeleton and take files the cuts need that are not in _scratch/cmu yet,
from the CMU site only (decision 0023). Without it, a missing file stops the script with its name.

The cuts (take, the 120 fps frame of the strike's full extension, the punching hand) were picked from
an analysis of every punch in subjects 13 and 14: fast, alone or leading a combination, a straight
path for jab and cross, a wide one with the elbow up for the hooks.
"""
import json
import sys
import urllib.request
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[4]
CMU = REPO / "_scratch" / "cmu"
CMU_URL = "http://mocap.cs.cmu.edu/subjects"
SCALE = 2.54 / 0.45     # ASF units to cm
SRC_FPS, FPS = 120, 30

# name: (take, peak frame at 120 fps, punching hand in the take, mirrored)
# The lead hook is a southpaw's (right hand, right foot forward) mirrored into the orthodox stance:
# the takes hold no clean orthodox one.
CUTS = {
    "jab": ("14_03", 5026, "l", False),  # full body (decision 0031): hips stay bladed, the shoulders turn 20 degrees
    "cross": ("14_01", 2607, "r", False),
    "hook_rear": ("14_03", 4718, "r", False),
    "hook_lead": ("14_01", 2858, "r", True),
    # Weapon swings (decision 0029) from subject 2's swordplay: a level forehand (right hand from the
    # right side across the front) and the backhand after it (from the left side back across).
    "swing_fore": ("02_08", 219, "r", False),
    "swing_back": ("02_08", 669, "r", False),
}
# A swing is played this many times faster than captured: the swordplay is slow (the wrist peaks at
# about 3 to 4 m/s, a punch at 6 to 9). Swings are framed on the body, not on the arm: a swing's
# hand at its peak is out to the side, not toward the opponent.
SWING_SPEED = 2
SWINGS = ("swing_fore", "swing_back")

JOINTS = {
    # joint: (bone, which end) -- 0 the bone's start, 1 its end
    "root": ("root", 1), "hip_l": ("lhipjoint", 1), "hip_r": ("rhipjoint", 1),
    "chest": ("thorax", 1), "neck": ("upperneck", 1),
    "shoulder_l": ("lhumerus", 0), "shoulder_r": ("rhumerus", 0),
    "elbow_l": ("lradius", 0), "elbow_r": ("rradius", 0),
    "wrist_l": ("lwrist", 0), "wrist_r": ("rwrist", 0),
    "ankle_l": ("lfoot", 0), "ankle_r": ("rfoot", 0),
    "ball_l": ("ltoes", 0), "ball_r": ("rtoes", 0),
    # The hand's turn, for a held weapon (decision 0029): the knuckles and the thumb tip.
    "knuckles_l": ("lhand", 1), "knuckles_r": ("rhand", 1),
    "thumb_l": ("lthumb", 1), "thumb_r": ("rthumb", 1),
}

# The captured bones whose turn the full-body retarget copies (decision 0031): each one's rotation
# from the ASF rest pose (a T-pose) in world space, per frame, and its rest direction.
ROT_BONES = ("root", "lowerback", "upperback", "thorax", "lowerneck", "upperneck", "head",
             "lclavicle", "lhumerus", "lradius", "lhand", "rclavicle", "rhumerus", "rradius", "rhand",
             "lfemur", "ltibia", "lfoot", "ltoes", "rfemur", "rtibia", "rfoot", "rtoes")


def euler_xyz(deg):
    x, y, z = np.deg2rad(deg)
    cx, sx, cy, sy, cz, sz = np.cos(x), np.sin(x), np.cos(y), np.sin(y), np.cos(z), np.sin(z)
    rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return rz @ ry @ rx


def read_asf(path):
    bones, parent, section, cur = {}, {}, None, None
    for line in open(path):
        t = line.split()
        if not t:
            continue
        if t[0].startswith(":"):
            section = t[0]
        elif section == ":bonedata":
            if t[0] == "begin":
                cur = {"dof": []}
            elif t[0] == "end":
                bones[cur["name"]] = cur
            elif t[0] == "name":
                cur["name"] = t[1]
            elif t[0] == "direction":
                cur["dir"] = np.array([float(v) for v in t[1:4]])
            elif t[0] == "length":
                cur["len"] = float(t[1]) * SCALE
            elif t[0] == "axis":
                cur["C"] = euler_xyz([float(v) for v in t[1:4]])
            elif t[0] == "dof":
                cur["dof"] = t[1:]
        elif section == ":hierarchy" and t[0] not in ("begin", "end"):
            for child in t[1:]:
                parent[child] = t[0]
    order = []

    def visit(p):
        for child, par in parent.items():
            if par == p:
                order.append(child)
                visit(child)
    visit("root")
    for name, b in bones.items():
        b["parent"] = parent[name]
    return bones, order


def read_amc(path):
    frames, cur = [], None
    for line in open(path):
        t = line.split()
        if not t or t[0][0] in "#:":
            continue
        if len(t) == 1 and t[0].isdigit():
            cur = {}
            frames.append(cur)
        else:
            cur[t[0]] = [float(v) for v in t[1:]]
    return frames


def fk(bones, order, frame):
    r = frame["root"]
    root = np.array(r[:3]) * SCALE
    out = {"root": (root, root, euler_xyz(r[3:6]))}
    for n in order:
        b = bones[n]
        deg = np.zeros(3)
        for k, d in enumerate(b["dof"]):
            deg["xyz".index(d[1])] = frame.get(n, [0, 0, 0])[k]
        _, start, prot = out[b["parent"]]
        rot = prot @ b["C"] @ euler_xyz(deg) @ b["C"].T
        out[n] = (start, start + rot @ (b["dir"] * b["len"]), rot)
    return out


def cut(name, take, peak, hand, mirror):
    swing = name in SWINGS
    rate = SWING_SPEED if swing else 1
    bones, order = read_asf(CMU / (take.split("_")[0] + ".asf"))
    frames = read_amc(CMU / (take + ".amc"))
    pts = {j: [] for j in JOINTS}
    rots = {b: [] for b in ROT_BONES}
    for f in frames[max(0, peak - 120):peak + 120]:
        o = fk(bones, order, f)
        for j, (bone, end) in JOINTS.items():
            pts[j].append(o[bone][end])
        for b in ROT_BONES:
            rots[b].append(o[b][2])
    pts = {j: np.array(v) for j, v in pts.items()}
    pk = min(peak, 120)
    ext = np.linalg.norm(pts["wrist_" + hand] - pts["shoulder_" + hand], axis=1)
    # Wind-up: back from the peak while the arm was still extending (a hook barely extends, so its
    # start is where the fist began to move fast instead).
    speed = np.linalg.norm(np.gradient(pts["wrist_" + hand], axis=0), axis=1) * SRC_FPS
    start = pk
    windup_max = 96 if swing else 48  # a swing draws back further than a punch
    while start > 1 and speed[start - 1] > 120.0 and pk - start < windup_max:
        start -= 1
    if not swing:
        # A punch thrown in a combination is still pulling back from the one before when it starts
        # moving: begin at the guard, where the fist is closest to the shoulder before the peak.
        start = pk - int(np.argmin(ext[pk - min(windup_max, pk - 1):pk + 1][::-1]))
    # Recovery: on until the fist is back near where it started, or 0.3 s (the builder fades the
    # rest back to its guard).
    end = pk
    home = pts["wrist_" + hand][start]
    recover_max = 72 if swing else 36
    while end < len(ext) - 1 and end - pk < recover_max and np.linalg.norm(pts["wrist_" + hand][end] - home) > 6.0:
        end += 1
    if not swing:
        # And end back in the guard, where the fist is closest again, before the next punch leaves.
        end = pk + int(np.argmin(ext[pk:min(len(ext), pk + recover_max + 1)]))
    lead_in = 8  # 2 frames at 30 fps of the guard before the strike moves
    first = max(0, start - lead_in)
    up = np.array([0.0, 1.0, 0.0])
    if swing:
        # The opponent: straight ahead of the hips at the peak.
        left = pts["hip_l"][pk] - pts["hip_r"][pk]
        left[1] = 0.0
        left /= np.linalg.norm(left)
        fwd = np.cross(left, up)
    else:
        # The opponent: along the strike, flattened. A hook's arm crosses the body at the hit, so
        # its opponent is where the fist lands seen from the body's middle instead.
        fwd = (pts["wrist_" + hand][pk] - (pts["root"][pk] if name.startswith("hook") else pts["shoulder_" + hand][pk]))
        fwd[1] = 0.0
        fwd /= np.linalg.norm(fwd)
        left = np.cross(up, fwd)
    basis = np.stack([left, -fwd, up])  # rows: Blender x, y, z
    step = SRC_FPS // FPS * rate
    idx = list(range(first, end + 1, step))
    out = {j: [list(np.round(basis @ v[i], 2)) for i in idx] for j, v in pts.items()}
    # Rotations into the same frame: R' = B R B^T; rest directions B d. (The root's "direction" is
    # unused: it has no length.)
    rot = {b: [list(np.round((basis @ v[i] @ basis.T).flatten(), 5)) for i in idx] for b, v in rots.items()}
    rest_dir = {b: list(np.round(basis @ bones[b]["dir"], 5)) for b in ROT_BONES if b != "root"}
    # The captured body's rest frame (the ASF T-pose: +x its left, +y up) in the builder's axes.
    rest_left, rest_up = basis @ np.array([1.0, 0.0, 0.0]), basis @ np.array([0.0, 1.0, 0.0])
    if mirror:
        # Left for right: swap the sides and flip x.
        swap = {j: j[:-1] + ("r" if j.endswith("l") else "l") if j[-2:] in ("_l", "_r") else j for j in out}
        out = {swap[j]: [[-p[0], p[1], p[2]] for p in v] for j, v in out.items()}
        # A rotation mirrors as M R M (M flips x); CMU bone names carry their side as the first letter.
        M = np.diag([-1.0, 1.0, 1.0])

        def side_swap(b):
            return ("r" + b[1:] if b[0] == "l" else "l" + b[1:]) if b[0] in "lr" and b[1:] in (
                "clavicle", "humerus", "radius", "hand", "femur", "tibia", "foot", "toes") else b
        rot = {side_swap(b): [list(np.round((M @ np.array(m).reshape(3, 3) @ M).flatten(), 5)) for m in v] for b, v in rot.items()}
        rest_dir = {side_swap(b): list(np.round(M @ np.array(d), 5)) for b, d in rest_dir.items()}
        # Mirrored, the body's left is where its right was.
        rest_left, rest_up = M @ -rest_left, M @ rest_up
    arm = bones[hand + "humerus"]["len"] + bones[hand + "radius"]["len"]
    leg = bones[hand + "femur"]["len"] + bones[hand + "tibia"]["len"]
    meta = {
        "take": take, "peak_120": peak, "hand": ("l" if hand == "r" else "r") if mirror else hand,
        "mirrored": mirror, "frames": len(idx), "rate": rate,
        "start": (start - first) / step, "peak": (pk - first) / step,
        "arm_cm": round(arm, 2), "leg_cm": round(leg, 2),
        "fist_speed_cm_s": round(float(speed[start:pk + 1].max()) * rate, 1),
    }
    print(name, meta)
    return {"meta": meta, "joints": out, "rot": rot, "rest_dir": rest_dir,
            "rest_left": list(np.round(rest_left, 5)), "rest_up": list(np.round(rest_up, 5))}


# Locomotion loops (decision 0031): name -> take. One gait cycle from the middle of a straight take,
# cut from one left step to the next, in place (the builder takes the travel out).
LOOPS = {
    "walk": "35_01",   # a natural walk, about 1.3 m/s
    "jog": "35_17",    # about 3.2 m/s
    "run": "16_46",    # about 4.2 m/s, the fastest straight run in the database (the sprint plays it faster)
}


# The boxer's footwork in the guard (decision 0031): name -> (take, first, last frame at 120 fps).
# Stretches where subject 14 holds the guard without punching, found by scanning the boxing takes:
# standing (bouncing), stepping forward, and stepping to the right.
GUARD_LOOPS = {
    # name: (take, first, last, align): the builder turns the loop so the hips sit at the stance's
    # angle ("stance"), or so the travel goes toward the opponent ("forward") or to the right ("right").
    "guard": ("14_03", 2232, 2328, "stance"),  # the calmest guard: the feet move under 7 cm
    "shuffle": ("14_03", 108, 180, "forward"),
    "side": ("14_02", 384, 456, "right"),
}


# Kicks (decision 0031): name -> (take, 120 fps frame where the kicking foot is highest, side).
KICKS = {
    "kick": ("144_05", 801, "r"),  # subject 144, a rear-leg front kick
}


def cut_kick(name, take, peak, side):
    """A kick from the kicking foot's lift-off to its landing, facing along the kick."""
    bones, order = read_asf(CMU / (take.split("_")[0] + ".asf"))
    frames = read_amc(CMU / (take + ".amc"))
    lo = max(0, peak - 150)
    fks = [fk(bones, order, f) for f in frames[lo:peak + 150]]
    pk = peak - lo
    h = np.array([o[side + "foot"][0][1] for o in fks])
    ground = h.min()
    start = pk
    while start > 0 and h[start] > ground + 4.0:
        start -= 1
    end = pk
    while end < len(h) - 1 and h[end] > ground + 4.0:
        end += 1
    lead = 8
    first, last = max(0, start - lead), min(len(fks) - 1, end + lead)
    step = SRC_FPS // FPS
    idx = list(range(first, last + 1, step))
    up = np.array([0.0, 1.0, 0.0])
    fwd = fks[pk][side + "foot"][0] - fks[pk]["root"][1]
    fwd[1] = 0.0
    fwd /= np.linalg.norm(fwd)
    left = np.cross(up, fwd)
    basis = np.stack([left, -fwd, up])
    pts = {j: [list(np.round(basis @ fks[i][bone][end_], 2)) for i in idx] for j, (bone, end_) in JOINTS.items()}
    rot = {b: [list(np.round((basis @ fks[i][b][2] @ basis.T).flatten(), 5)) for i in idx] for b in ROT_BONES}
    rest_dir = {b: list(np.round(basis @ bones[b]["dir"], 5)) for b in ROT_BONES if b != "root"}
    meta = {
        "take": take, "peak_120": peak, "hand": side, "kick": True, "frames": len(idx),
        "start": (start - first) / step, "peak": (pk - first) / step,
        "leg_cm": round(bones["lfemur"]["len"] + bones["ltibia"]["len"], 2),
        "arm_cm": round(bones["lhumerus"]["len"] + bones["lradius"]["len"], 2),
    }
    print(name, meta)
    return {"meta": meta, "joints": pts, "rot": rot, "rest_dir": rest_dir,
            "rest_left": list(np.round(basis @ np.array([1.0, 0.0, 0.0]), 5)),
            "rest_up": list(np.round(basis @ np.array([0.0, 1.0, 0.0]), 5))}


def cut_window(name, take, first, last, align):
    """A stretch of a take as a loop, in the builder's frame: facing (-y) where the hips face on
    average, whichever way the boxer travels. The builder takes the travel out and closes the loop."""
    bones, order = read_asf(CMU / (take.split("_")[0] + ".asf"))
    frames = read_amc(CMU / (take + ".amc"))
    fks = [fk(bones, order, f) for f in frames[first:last + 1]]
    up = np.array([0.0, 1.0, 0.0])
    left = np.mean([o["lhipjoint"][1] - o["rhipjoint"][1] for o in fks], axis=0)
    left[1] = 0.0
    left /= np.linalg.norm(left)
    fwd = np.cross(left, up)
    step = SRC_FPS // FPS
    n = max(2, round((last - first) / step))
    idx = [round(i * (last - first) / n) for i in range(n + 1)]
    basis = np.stack([left, -fwd, up])
    pts = {j: [list(np.round(basis @ fks[i][bone][end], 2)) for i in idx] for j, (bone, end) in JOINTS.items()}
    rot = {b: [list(np.round((basis @ fks[i][b][2] @ basis.T).flatten(), 5)) for i in idx] for b in ROT_BONES}
    rest_dir = {b: list(np.round(basis @ bones[b]["dir"], 5)) for b in ROT_BONES if b != "root"}
    travel = basis @ (fks[-1]["root"][1] - fks[0]["root"][1])
    travel[2] = 0.0
    meta = {
        "take": take, "loop": True, "align": align, "frames": n + 1, "first_120": first, "last_120": last,
        "stride_cm_s": round(float(np.linalg.norm(travel)) / ((last - first) / SRC_FPS), 2),
        "leg_cm": round(bones["lfemur"]["len"] + bones["ltibia"]["len"], 2),
        "arm_cm": round(bones["lhumerus"]["len"] + bones["lradius"]["len"], 2),
        "hand": "l", "start": 0.0, "peak": 0.0,
    }
    print(name, meta, "travel", list(np.round(travel, 1)))
    return {"meta": meta, "joints": pts, "rot": rot, "rest_dir": rest_dir,
            "rest_left": list(np.round(basis @ np.array([1.0, 0.0, 0.0]), 5)),
            "rest_up": list(np.round(basis @ np.array([0.0, 1.0, 0.0]), 5))}


def cut_loop(name, take):
    """One gait cycle of a locomotion take, in the builder's frame: forward along the travel (-y)."""
    bones, order = read_asf(CMU / (take.split("_")[0] + ".asf"))
    frames = read_amc(CMU / (take + ".amc"))
    fks = [fk(bones, order, f) for f in frames]
    root = np.array([o["root"][1] for o in fks])
    travel = root[-1] - root[0]
    travel[1] = 0.0
    fwd = travel / np.linalg.norm(travel)
    up = np.array([0.0, 1.0, 0.0])
    left = np.cross(up, fwd)
    # How far the left ankle is ahead of the right: a cycle runs from one peak to the next.
    lead = np.array([(o["lfoot"][0] - o["rfoot"][0]) @ fwd for o in fks])
    lead = np.convolve(lead, np.ones(5) / 5, mode="same")  # capture noise makes false peaks
    peaks = []
    for i in range(1, len(lead) - 1):
        if lead[i] == lead[max(0, i - 3):i + 4].max() and lead[i] > 0.5 * lead.max():
            if peaks and i - peaks[-1] < SRC_FPS // 3:
                continue  # a step takes longer than a third of a second
            peaks.append(i)
    if len(peaks) < 2:
        raise SystemExit(f"{name}: no full gait cycle in {take}")
    mid = len(lead) / 2
    a = min(range(len(peaks) - 1), key=lambda k: abs((peaks[k] + peaks[k + 1]) / 2 - mid))
    first, last = peaks[a], peaks[a + 1]
    step = SRC_FPS // FPS
    n = max(2, round((last - first) / step))
    idx = [first + round(i * (last - first) / n) for i in range(n + 1)]  # n + 1 frames: the last closes the loop
    basis = np.stack([left, -fwd, up])
    pts = {j: [list(np.round(basis @ fks[i][bone][end], 2)) for i in idx] for j, (bone, end) in JOINTS.items()}
    rot = {b: [list(np.round((basis @ fks[i][b][2] @ basis.T).flatten(), 5)) for i in idx] for b in ROT_BONES}
    rest_dir = {b: list(np.round(basis @ bones[b]["dir"], 5)) for b in ROT_BONES if b != "root"}
    seconds = (last - first) / SRC_FPS
    dist = float((root[last] - root[first]) @ fwd)
    meta = {
        "take": take, "loop": True, "frames": n + 1, "first_120": first, "last_120": last,
        "stride_cm_s": round(dist / seconds, 2),
        "leg_cm": round(bones["lfemur"]["len"] + bones["ltibia"]["len"], 2),
        "arm_cm": round(bones["lhumerus"]["len"] + bones["lradius"]["len"], 2),
        "hand": "l", "start": 0.0, "peak": 0.0,
    }
    print(name, meta)
    return {"meta": meta, "joints": pts, "rot": rot, "rest_dir": rest_dir,
            "rest_left": list(np.round(basis @ np.array([1.0, 0.0, 0.0]), 5)),
            "rest_up": list(np.round(basis @ np.array([0.0, 1.0, 0.0]), 5))}


def needed_files(names):
    """The CMU files the named cuts read: each take's .amc and its subject's .asf."""
    files = []
    for n in names:
        take = LOOPS[n] if n in LOOPS else GUARD_LOOPS[n][0] if n in GUARD_LOOPS else KICKS[n][0] if n in KICKS else CUTS[n][0]
        for f in (take.split("_")[0] + ".asf", take + ".amc"):
            if f not in files:
                files.append(f)
    return files


def fetch(files):
    CMU.mkdir(parents=True, exist_ok=True)
    for f in files:
        dest = CMU / f
        if dest.exists():
            continue
        url = f"{CMU_URL}/{f.split('_')[0].split('.')[0]}/{f}"
        print("downloading", url)
        tmp = dest.with_suffix(dest.suffix + ".part")
        with urllib.request.urlopen(url, timeout=60) as r:
            tmp.write_bytes(r.read())
        tmp.replace(dest)


def main():
    args = sys.argv[1:]
    known = list(CUTS) + list(LOOPS) + list(GUARD_LOOPS) + list(KICKS)
    names = [a for a in args if a != "--fetch"] or known
    unknown = [n for n in names if n not in known]
    if unknown:
        sys.exit(f"unknown cut(s): {', '.join(unknown)} (known: {', '.join(known)})")
    files = needed_files(names)
    if "--fetch" in args:
        fetch(files)
    missing = [f for f in files if not (CMU / f).exists()]
    if missing:
        sys.exit(f"missing in {CMU}: {', '.join(missing)}; run again with --fetch to download them "
                 "from mocap.cs.cmu.edu")
    out = {n: cut_loop(n, LOOPS[n]) if n in LOOPS else cut_window(n, *GUARD_LOOPS[n]) if n in GUARD_LOOPS
           else cut_kick(n, *KICKS[n]) if n in KICKS else cut(n, *CUTS[n]) for n in names}
    (CMU / "segments.json").write_text(json.dumps(out))
    print("wrote", CMU / "segments.json")


if __name__ == "__main__":
    main()
