"""Checks for the strike and locomotion clips (issue #143), without Blender.

build_strikes.py poses every frame of every clip it builds and hands the bone positions and
rotations to these functions. Each check prints its worst value per clip (ok or OVER), and a value
over its limit adds a `STRIKES <clip> OVER <check>` line naming the frame and the bone. For now
they only report: with --strict, a clip over any limit stops the build before anything is
exported. Only the two weapon swings are still over (their grip holds the weapon cocked over the
shoulder; issue #143), so --strict becomes the default once that grip is redone. The math
here takes plain sequences (x, y, z) and quaternions (w, x, y, z), so tools/tests can run it
without Blender.

The joint limits are the ragdoll's: RAGDOLL and CONES are read from
Game/Content/Python/import_base_character.py, the one place they are written, so a clip is held to
the same ranges the physics body (and CSPhysicsBodyTests.cpp) uses. ANATOMY lists the few ranges
where the ragdoll is kept tighter than a body on purpose; there a clip is held to the body's.

Coordinates are the rig's character space: centimetres, the character faces -Y, its left is +X,
up is +Z. The ragdoll's cone centres are written in the Unreal mesh's space (+Y forward), so -Y
here.
"""

import ast
import math
from pathlib import Path

REPO = Path(__file__).resolve().parents[4]
RAGDOLL_SOURCE = REPO / "Game" / "Content" / "Python" / "import_base_character.py"

# Tolerances. Each is the room a check allows beyond the strict rule, for solver and capture noise.
STRETCH_CM = 0.5          # a bone's distance to its parent may differ from the rest by this much
STRETCH_SHARE = 0.01      # or by this share of the rest distance, whichever is larger
SCALE = 0.01              # a pose bone's scale may differ from 1 by this much
JOINT_DEG = 10.0          # a joint may go this far past the ragdoll's swing, twist or bend limit
FLOOR_CM = 2.0            # an ankle, ball or toe may go this far below its standing height
PLANT_CM = 1.5            # a ball of the foot this close to its standing height is planted
SLIDE_CM = 1.5            # a planted ball may move this far along the floor in one frame
HEAD_RADIUS_CM = 8.0      # the head as a ball around a point 8 cm up the head bone
HEAD_UP_CM = 8.0
TORSO_RADIUS_CM = 9.0     # the torso as a capsule along the spine

# Where a clip may go past the ragdoll: (bone, rule, degrees) for joints the ragdoll keeps tighter than
# a body so a limp body does not look broken. A shoulder turns about 70 degrees inward (a rear hook
# with the elbow up, a boxer's turned-in jab); the ragdoll's 45 stops a limp arm spinning.
ANATOMY = (
    ("upperarm_l", "twist", 70.0),
    ("upperarm_r", "twist", 70.0),
)


def ragdoll_tables(source: Path = RAGDOLL_SOURCE):
    """(RAGDOLL, CONES) as written in the import script, read without running it."""
    tree = ast.parse(source.read_text("utf-8"))
    found = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
            if node.targets[0].id in ("RAGDOLL", "CONES"):
                found[node.targets[0].id] = ast.literal_eval(node.value)
    if set(found) != {"RAGDOLL", "CONES"}:
        raise ValueError(f"{source} has no RAGDOLL and CONES literals")
    return found["RAGDOLL"], found["CONES"]


def joint_rules(source: Path = RAGDOLL_SOURCE):
    """One rule a jointed body: {bone: dict(parent, swing, twist, hinge, flex, extend, cone)}.

    The parent is the nearest earlier body in RAGDOLL that the bone hangs from (the caller passes
    the ancestry); here it is the body's place in the chain: pelvis has none. `cone` is
    (centre, swing1 axis or None, swing2) in character space for hips and shoulders, else None.
    """
    ragdoll, cones = ragdoll_tables(source)
    rules = {}
    for bone, swing, twist, hinge, flex, extend in ragdoll:
        cone = None
        name, _, side = bone.rpartition("_")
        if name in cones and side in ("l", "r"):
            sign = 1.0 if side == "l" else -1.0
            centre, axis, swing2 = cones[name]
            cone = (mesh_to_rig(sign, *centre), None if axis is None else mesh_to_rig(sign, *axis), swing2)
        rules[bone] = {"swing": swing, "twist": twist, "hinge": hinge, "flex": flex, "extend": extend, "cone": cone}
    for bone, rule, degrees in ANATOMY:
        if bone in rules:
            rules[bone][rule] = max(rules[bone][rule], degrees)
    return rules


def mesh_to_rig(side_sign, forward, outward, up):
    """A (forward, outward, up) direction of the ragdoll table in the rig's space."""
    return normalized((outward * side_sign, -forward, up))


# ---------------------------------------------------------------- vector math on plain sequences

def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def length(a):
    return math.sqrt(dot(a, a))


def normalized(a):
    n = length(a)
    return (a[0] / n, a[1] / n, a[2] / n) if n > 1e-9 else (0.0, 0.0, 0.0)


def angle_deg(a, b):
    """Angle between two directions, degrees."""
    return math.degrees(math.acos(max(-1.0, min(1.0, dot(normalized(a), normalized(b))))))


def point_segment_distance(p, a, b):
    ab = sub(b, a)
    t = 0.0 if dot(ab, ab) < 1e-12 else max(0.0, min(1.0, dot(sub(p, a), ab) / dot(ab, ab)))
    return length(sub(p, add(a, scale(ab, t))))


def twist_deg(q, axis):
    """The twist of rotation q (w, x, y, z) about a unit axis, degrees in -180..180."""
    w, v = q[0], (q[1], q[2], q[3])
    along = dot(v, axis)
    if abs(w) < 1e-12 and abs(along) < 1e-12:
        return 0.0  # a half turn of pure swing: no twist
    return math.degrees(2.0 * math.atan2(along, w)) if w >= 0 else math.degrees(2.0 * math.atan2(-along, -w))


def cone_excess_deg(direction, centre, swing1, swing2, axis=None):
    """How far a direction is outside an elliptical cone, degrees (0 or less is inside).

    The cone is centred on `centre`; it reaches swing1 degrees in the plane at right angles to
    `axis` (front to back for a hip) and swing2 along `axis` (sideways). Without an axis it is round
    (swing1 every way).
    """
    d, c = normalized(direction), normalized(centre)
    if axis is None or abs(swing1 - swing2) < 1e-6:
        return angle_deg(d, c) - swing1
    side = normalized(sub(axis, scale(c, dot(axis, c))))
    front = cross(side, c)
    a = math.degrees(math.atan2(dot(d, front), dot(d, c)))   # front-back
    b = math.degrees(math.asin(max(-1.0, min(1.0, dot(d, side)))))  # sideways
    # On the ellipse (a/swing1)^2 + (b/swing2)^2 = 1, the excess along the ray from the centre.
    r = math.hypot(a, b)
    if r < 1e-9:
        return -min(swing1, swing2)
    limit = 1.0 / math.sqrt((a / r / swing1) ** 2 + (b / r / swing2) ** 2)
    return r - limit


def stretch_excess_cm(rest_cm, posed_cm):
    """How far a bone's distance to its parent is off its rest beyond the tolerance (0 or less: fine)."""
    return abs(posed_cm - rest_cm) - max(STRETCH_CM, STRETCH_SHARE * rest_cm)


class Findings:
    """The worst value of each check per clip, and every failure (one line each, first frame only)."""

    def __init__(self):
        self.worst = {}
        self.failed = []
        self._seen = set()

    def note(self, clip, check, value, unit, frame, bone, limit):
        """Record value against limit (a failure when value > limit)."""
        key = (clip, check)
        if key not in self.worst or value > self.worst[key][0]:
            self.worst[key] = (value, unit, frame, bone, limit)
        if value > limit and (clip, check, bone) not in self._seen:
            self._seen.add((clip, check, bone))
            self.failed.append(f"STRIKES {clip} OVER {check}: frame {frame}, {bone}: "
                               f"{value:.1f} {unit} (limit {limit:.1f})")

    def lines(self, clip):
        out = []
        for (c, check), (value, unit, frame, bone, limit) in sorted(self.worst.items()):
            if c == clip:
                state = "ok" if value <= limit else "OVER"
                out.append(f"STRIKES {clip} check {check}: worst {value:.1f} {unit} at frame {frame} ({bone}), "
                           f"limit {limit:.1f}: {state}")
        return out
