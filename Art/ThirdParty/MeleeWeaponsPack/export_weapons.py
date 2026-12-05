"""Exports the six blunt weapons of the 3dmodelscc0 Melee Weapons Pack for Unreal (decisions 0028, 0029).

Run headless:
    pwsh tools/blender/run.ps1 -Script Art/ThirdParty/MeleeWeaponsPack/export_weapons.py -- [--render DIR]

For each weapon it imports the pack's FBX (unmodified, in metres), finds its long axis and which
end is the grip (the thinner end), and puts the mesh in the weapon's own frame:

- the origin is the grip: GRIP_IN_CM in from the grip end, on the middle of the shaft there;
- the weapon points along +X from the grip to its head;
- the head's widest side is along +Y (so a hammer's head, a crowbar's hook and the pipe's bend lie
  in the XY plane), which the game's grip transform turns to face the swing.

It names the mesh SM_Weapon_<Name> and its material M_Weapon_<Name> (the collision box is added in
Unreal by import_weapons.py: the Interchange importer does not read UCX_ hulls), and exports SM_Weapon_<Name>.fbx next to the source through the project's export
preset (static kind, metre scene). weapons.json, next to this script, gets each weapon's length
from the grip to the tip, how far the handle runs behind the grip, and the striking segment.
"""

import json
import subprocess
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
EXPORT_SCRIPT = REPO / ".claude" / "skills" / "blender-to-unreal-export" / "export_unreal_fbx.py"

# Folder in the pack: (game name, display name)
WEAPONS = {
    "Rusty_pipe": ("RustyPipe", "Rusty pipe"),
    "NailBat": ("NailBat", "Nail bat"),
    "Hammer": ("Hammer", "Hammer"),
    "Crowbar": ("Crowbar", "Crowbar"),
    "TireIron": ("TireIron", "Tire iron"),
    "PoliceBaton": ("PoliceBaton", "Police baton"),
}
GRIP_IN_CM = 7.0      # the middle of the hand from the grip end
END_SHARE = 0.15      # the share of the length at each end compared to find the grip end
HEAD_CM = 10.0        # a short weapon's striking part: the last this many cm
STRIKE_SHARE = 0.45   # a long weapon's striking part: the last share of its length past the grip


def args():
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    return Path(a[a.index("--render") + 1]) if "--render" in a else None


def world_verts(obj):
    return [obj.matrix_world @ v.co for v in obj.data.vertices]


def frame_for(verts):
    """The weapon's frame: origin at the grip, +X to the head, +Y along the head's widest side."""
    lo = Vector([min(v[i] for v in verts) for i in range(3)])
    hi = Vector([max(v[i] for v in verts) for i in range(3)])
    size = hi - lo
    axis = max(range(3), key=lambda i: size[i])
    length = size[axis]
    ends = []
    for sign in (-1, 1):
        edge = lo[axis] if sign < 0 else hi[axis]
        near = [v for v in verts if abs(v[axis] - edge) < length * END_SHARE]
        spread = sum(max(v[i] for v in near) - min(v[i] for v in near) for i in range(3) if i != axis)
        ends.append((spread, sign, edge, near))
    ends.sort(key=lambda e: e[0])
    _, grip_sign, grip_edge, handle = ends[0]
    _, _, _, head = ends[1]
    x = Vector((0, 0, 0))
    x[axis] = -float(grip_sign)  # from the grip end toward the head
    # The grip point: GRIP_IN_CM in, centred across the handle end's bounds (a low-poly shaft has
    # no vertices partway along it, so a slice there can be empty).
    at = grip_edge - grip_sign * GRIP_IN_CM / 100.0
    centre = Vector([(max(v[i] for v in handle) + min(v[i] for v in handle)) * 0.5 for i in range(3)])
    centre[axis] = at
    # +Y: the head's widest direction across the axis.
    others = [i for i in range(3) if i != axis]
    widest = max(others, key=lambda i: max(v[i] for v in head) - min(v[i] for v in head))
    y = Vector((0, 0, 0))
    y[widest] = 1.0
    # Which way along +Y the head sticks out from the shaft: make it +Y.
    head_mid = sum((v[widest] for v in head), 0.0) / len(head)
    if head_mid < centre[widest]:
        y = -y
    z = x.cross(y)
    rot = Matrix((x, y, z))  # rows: world to weapon axes
    to_weapon = rot.to_4x4() @ Matrix.Translation(-centre)
    return to_weapon


def build(folder, name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    src = next((HERE / folder).glob("*.fbx"))
    bpy.ops.import_scene.fbx(filepath=str(src))
    meshes = [o for o in scene.objects if o.type == "MESH"]
    if len(meshes) != 1:
        raise RuntimeError(f"{folder}: expected one mesh, found {len(meshes)}")
    obj = meshes[0]
    for o in list(scene.objects):
        if o is not obj:
            bpy.data.objects.remove(o)
    obj.parent = None
    verts = world_verts(obj)
    to_weapon = frame_for(verts)
    obj.data.transform(to_weapon @ obj.matrix_world)
    obj.matrix_world = Matrix.Identity(4)
    obj.name = obj.data.name = f"SM_Weapon_{name}"
    for slot in obj.material_slots:
        if slot.material:
            slot.material.name = f"M_Weapon_{name}"
    vs = [v.co for v in obj.data.vertices]
    lo = Vector([min(v[i] for v in vs) for i in range(3)])
    hi = Vector([max(v[i] for v in vs) for i in range(3)])
    tip_cm = hi.x * 100.0
    back_cm = -lo.x * 100.0
    if tip_cm < 40.0:
        start = max(0.0, tip_cm - HEAD_CM)
    else:
        start = tip_cm * (1.0 - STRIKE_SHARE)
    # The striking part's radius: half its widest cross-section, at least 3 cm.
    part = [v for v in vs if v.x * 100.0 >= start]
    radius = max(3.0, 50.0 * max(max(v.y for v in part) - min(v.y for v in part), max(v.z for v in part) - min(v.z for v in part)))
    # The working file goes in the repo's _scratch, not the system temp folder: the FBX records the
    # path of the .blend it came from, and a temp path names the user's account.
    blend = REPO / "_scratch" / "weapons" / f"SM_Weapon_{name}.blend"
    blend.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(blend))
    fbx = HERE / folder / f"SM_Weapon_{name}.fbx"
    cmd = [bpy.app.binary_path, "-b", str(blend), "--factory-startup", "--python-exit-code", "1",
           "--python", str(EXPORT_SCRIPT), "--", "--out", str(fbx), "--kind", "static", "--all"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout[-3000:], r.stderr[-2000:])
        raise RuntimeError(f"export of {name} failed")
    info = {
        "folder": folder, "display_name": WEAPONS[folder][1],
        "length_cm": round(tip_cm, 1), "behind_grip_cm": round(back_cm, 1),
        "width_cm": round((hi.y - lo.y) * 100.0, 1), "depth_cm": round((hi.z - lo.z) * 100.0, 1),
        "strike_start_cm": round(start, 1), "strike_end_cm": round(tip_cm, 1), "strike_radius_cm": round(radius, 1),
    }
    print("WEAPON", name, info)
    return blend, info


def render(blend, out_dir, name):
    bpy.ops.wm.open_mainfile(filepath=str(blend))
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.render.resolution_x, scene.render.resolution_y = 640, 360
    cam_data = bpy.data.cameras.new("cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 1.0
    cam = bpy.data.objects.new("cam", cam_data)
    scene.collection.objects.link(cam)
    cam.location = (0.35, 0.0, 2.0)  # looking down -Z onto the XY plane
    scene.camera = cam
    # Mark the grip with a small sphere.
    bpy.ops.mesh.primitive_uv_sphere_add(radius=0.012, location=(0, 0, 0.1))
    out_dir.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(out_dir / f"{name}_top.png")
    bpy.ops.render.render(write_still=True)


def main():
    render_dir = args()
    table = {}
    for folder, (name, _) in WEAPONS.items():
        blend, info = build(folder, name)
        table[name] = info
        if render_dir:
            render(blend, render_dir, name)
    (HERE / "weapons.json").write_text(json.dumps(table, indent=2) + "\n")


main()
