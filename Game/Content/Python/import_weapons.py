"""Import the six blunt weapons (decisions 0028, 0029) exported by
Art/ThirdParty/MeleeWeaponsPack/export_weapons.py (3dmodelscc0 Melee Weapons Pack, CC0).

Run headless:
    UnrealEditor-Cmd.exe Game/CombatSimulator.uproject -run=pythonscript -script=Game/Content/Python/import_weapons.py

Writes, per weapon, into /Game/ThirdParty/MeleeWeaponsPack/<Name>/:
  SM_Weapon_<Name>   the mesh (pivot at the grip, +X to the head) with one box collision over its bounds
  T_Weapon_<Name>_*  its base colour, normal, roughness and metallic textures (the height map is left out)
  MI_Weapon_<Name>   an instance of M_Weapon (/Game/ThirdParty/MeleeWeaponsPack/M_Weapon) with them
Safe to rerun.
"""

import json
import os

import unreal

ROOT = "/Game/ThirdParty/MeleeWeaponsPack"
PARENT = ROOT + "/M_Weapon"
MEL = unreal.MaterialEditingLibrary

# M_Weapon's texture parameters: the property each feeds, its sampler type, and a default texture
# of the same type (an engine texture whose compression matches the sampler).
PARAMS = {
    "BaseColor": (unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
                  "/Engine/EngineResources/DefaultTexture"),
    "Normal": (unreal.MaterialProperty.MP_NORMAL, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
               "/Engine/EngineMaterials/DefaultNormal"),
    "Roughness": (unreal.MaterialProperty.MP_ROUGHNESS, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE,
                  "/Engine/EngineMaterials/BaseFlattenGrayscaleMap"),
    "Metallic": (unreal.MaterialProperty.MP_METALLIC, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE,
                 "/Engine/EngineMaterials/BaseFlattenGrayscaleMap"),
}


def art_dir():
    game_dir = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    return os.path.join(os.path.dirname(game_dir), "Art", "ThirdParty", "MeleeWeaponsPack")


def check_not_pointer(path):
    with open(path, "rb") as f:
        if f.read(64).startswith(b"version https://git-lfs"):
            raise RuntimeError(path + " is a Git LFS pointer; run git lfs pull")


def import_file(path, dest, name, options=None):
    check_not_pointer(path)
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = dest
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    if options is not None:
        task.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset = unreal.load_asset(dest + "/" + name)
    if asset is None:
        raise RuntimeError("import of %s failed" % path)
    return asset


def parent_material():
    """M_Weapon: base colour, normal, roughness and metallic, each a texture parameter."""
    existing = unreal.load_asset(PARENT)
    if existing:
        set_parent_defaults(existing)
        return existing
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_Weapon", ROOT, unreal.Material, unreal.MaterialFactoryNew())
    for row, (name, (prop, sampler, _default)) in enumerate(PARAMS.items()):
        node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -400, row * 250)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("sampler_type", sampler)
        MEL.connect_material_property(node, "RGB" if prop != unreal.MaterialProperty.MP_ROUGHNESS and prop != unreal.MaterialProperty.MP_METALLIC else "R", prop)
    set_parent_defaults(mat)
    return mat


def set_parent_defaults(mat):
    """Gives every texture parameter of M_Weapon a default texture its sampler type accepts.

    The parent material is compiled with its own defaults. Left at the engine's DefaultTexture (a
    colour texture), the Normal and Linear Grayscale samplers fail to compile, and a cooked game
    draws every weapon with the engine's default material (issue #151).
    """
    found = 0
    for node in MEL.get_material_expressions(mat) if hasattr(MEL, "get_material_expressions") else []:
        if not isinstance(node, unreal.MaterialExpressionTextureSampleParameter2D):
            continue
        name = str(node.get_editor_property("parameter_name"))
        if name not in PARAMS:
            continue
        default = unreal.load_asset(PARAMS[name][2])
        if not default:
            raise RuntimeError("no default texture %s for %s" % (PARAMS[name][2], name))
        node.set_editor_property("texture", default)
        found += 1
    if found != len(PARAMS):
        raise RuntimeError("M_Weapon has %d of its %d texture parameters" % (found, len(PARAMS)))
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat, only_if_is_dirty=False)


def texture(path, dest, name, kind):
    tex = import_file(path, dest, name)
    if kind == "normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        # The pack's plain "_Normal" maps are OpenGL (green up); Unreal reads DirectX.
        tex.set_editor_property("flip_green_channel", "DirectX" not in os.path.basename(path))
    elif kind in ("roughness", "metallic"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
        tex.set_editor_property("srgb", False)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def set_box_collision(mesh):
    body = mesh.get_editor_property("body_setup")
    if body is None:
        raise RuntimeError("no body setup on " + mesh.get_name())
    bounds = mesh.get_bounding_box()
    lo, hi = bounds.min, bounds.max
    box = unreal.KBoxElem()
    box.set_editor_property("center", (lo + hi) * 0.5)
    box.set_editor_property("x", hi.x - lo.x)
    box.set_editor_property("y", hi.y - lo.y)
    box.set_editor_property("z", hi.z - lo.z)
    geom = body.get_editor_property("agg_geom")
    geom.set_editor_property("box_elems", [box])
    geom.set_editor_property("sphyl_elems", [])
    geom.set_editor_property("sphere_elems", [])
    geom.set_editor_property("convex_elems", [])
    body.set_editor_property("agg_geom", geom)
    body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    mesh.modify()
    return len(body.get_editor_property("agg_geom").get_editor_property("box_elems"))


def find(folder, suffixes):
    for f in sorted(os.listdir(folder)):
        low = f.lower()
        if low.endswith(".png") and any(low.endswith(s) for s in suffixes):
            return os.path.join(folder, f)
    return None


def main():
    base = art_dir()
    table = json.load(open(os.path.join(base, "weapons.json")))
    parent = parent_material()
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name, info in table.items():
        folder = os.path.join(base, info["folder"])
        dest = ROOT + "/" + name
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_as_skeletal = False
        opts.import_materials = False
        opts.import_textures = False
        opts.import_animations = False
        opts.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
        opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
        mesh = import_file(os.path.join(folder, "SM_Weapon_%s.fbx" % name), dest, "SM_Weapon_" + name, opts)
        maps = {
            "BaseColor": ("basecolor", find(folder, ["_base_color.png"])),
            "Normal": ("normal", find(folder, ["_normal_directx.png", "_normal.png"])),
            "Roughness": ("roughness", find(folder, ["_roughness.png"])),
            "Metallic": ("metallic", find(folder, ["_metallic.png"])),
        }
        mi_path = dest + "/MI_Weapon_" + name
        mi = unreal.load_asset(mi_path) or tools.create_asset(
            "MI_Weapon_" + name, dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, parent)
        for param, (kind, path) in maps.items():
            if path:
                tex = texture(path, dest, "T_Weapon_%s_%s" % (name, param), kind)
                MEL.set_material_instance_texture_parameter_value(mi, param, tex)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
        mesh.set_material(0, mi)
        # One box over the bounds for the loose prop, written into the body setup directly: the
        # Interchange importer does not read UCX_ hulls, and the collision helpers of the static
        # mesh library refuse to run in a headless commandlet.
        count = set_box_collision(mesh)
        if count < 1:
            raise RuntimeError("no collision on " + name)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
        unreal.log("import_weapons: %s, %d collision shape(s)" % (name, count))
    unreal.log("import_weapons: done, %d weapons in %s" % (len(table), ROOT))


if __name__ == "__main__":
    main()
