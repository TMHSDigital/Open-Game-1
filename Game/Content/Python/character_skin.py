"""The base character's skin material, with bruising (decision 0027).

Makes or refreshes:
  M_BaseCharacterSkin   the material on SK_BaseCharacter's one slot: the skin colour (BaseColor,
                        the grey of the import's M_BaseCharacter, which it replaces), darkened toward
                        BruiseColor, then DeepBruiseColor, as the vertex colour's red channel falls
                        from 1 (unhurt) to 0. UCSDamageComponent writes that channel per vertex from
                        the damage of each body part; a mesh with no override has white vertex
                        colours, so an unhurt character looks the same as before.

And turns on Allow CPU Access for every LOD of SK_BaseCharacter, so the skin weights the bruises are
spread by can be read in a packaged game (UCSMeshSetup, CSCharacter editor module: Python cannot
reach the LOD settings).

The dummies' tint sets BaseColor on their own material instances (ACSTargetDummy).

Run by import_base_character.py after every import, or on its own (editor closed):
    UnrealEditor-Cmd.exe <repo>/Game/CombatSimulator.uproject -run=pythonscript
        -script="<repo>/Game/Content/Python/character_skin.py" -unattended -nosplash -nullrhi
"""

import unreal

DEST = "/Game/Characters/Base"
MESH_PATH = DEST + "/SK_BaseCharacter"
MATERIAL_NAME = "M_BaseCharacterSkin"
MATERIAL_PATH = DEST + "/" + MATERIAL_NAME

# Linear colours. BaseColor is the 0.55 grey the import's material had. One hit takes the skin part
# of the way to BruiseColor (red); the vertex value reaching 0.5 is fully red, and from there to 0 it
# goes on to DeepBruiseColor (dark purple).
BASE_COLOR = (0.55, 0.55, 0.55)
BRUISE_COLOR = (0.32, 0.045, 0.045)
DEEP_BRUISE_COLOR = (0.09, 0.02, 0.075)
ROUGHNESS = 0.7


def log(message):
    unreal.log("character_skin: " + message)


def build_material():
    lib = unreal.MaterialEditingLibrary
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(MATERIAL_PATH):
        material = unreal.load_asset(MATERIAL_PATH)
        lib.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            MATERIAL_NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
    if material is None:
        raise RuntimeError("Could not create " + MATERIAL_PATH)

    def node(cls, x, y):
        made = lib.create_material_expression(material, cls, x, y)
        if made is None:
            raise RuntimeError("Could not add %s to %s" % (cls.__name__, MATERIAL_NAME))
        return made

    def connect(src, src_pin, dst, dst_pin):
        if not lib.connect_material_expressions(src, src_pin, dst, dst_pin):
            raise RuntimeError("Could not connect %s.%s to %s.%s" % (type(src).__name__, src_pin, type(dst).__name__, dst_pin))

    def colour(name, rgb, x, y):
        param = node(unreal.MaterialExpressionVectorParameter, x, y)
        param.set_editor_property("parameter_name", name)
        param.set_editor_property("default_value", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        return param

    # Bruise amount: 1 - vertex red, doubled; the first half goes to red, the second to purple.
    vertex = node(unreal.MaterialExpressionVertexColor, -1400, 0)
    bruise = node(unreal.MaterialExpressionOneMinus, -1200, 0)
    connect(vertex, "R", bruise, "")
    doubled = node(unreal.MaterialExpressionMultiply, -1000, 0)
    doubled.set_editor_property("const_b", 2.0)
    connect(bruise, "", doubled, "A")
    to_red = node(unreal.MaterialExpressionSaturate, -800, -100)
    connect(doubled, "", to_red, "")
    past_red = node(unreal.MaterialExpressionSubtract, -800, 100)
    past_red.set_editor_property("const_b", 1.0)
    connect(doubled, "", past_red, "A")
    to_purple = node(unreal.MaterialExpressionSaturate, -600, 100)
    connect(past_red, "", to_purple, "")

    base = colour("BaseColor", BASE_COLOR, -800, -500)
    red = colour("BruiseColor", BRUISE_COLOR, -800, -300)
    purple = colour("DeepBruiseColor", DEEP_BRUISE_COLOR, -600, -200)
    first = node(unreal.MaterialExpressionLinearInterpolate, -500, -400)
    connect(base, "", first, "A")
    connect(red, "", first, "B")
    connect(to_red, "", first, "Alpha")
    second = node(unreal.MaterialExpressionLinearInterpolate, -300, -300)
    connect(first, "", second, "A")
    connect(purple, "", second, "B")
    connect(to_purple, "", second, "Alpha")
    if not lib.connect_material_property(second, "", unreal.MaterialProperty.MP_BASE_COLOR):
        raise RuntimeError("Could not connect the base colour")

    roughness = node(unreal.MaterialExpressionScalarParameter, -300, 0)
    roughness.set_editor_property("parameter_name", "Roughness")
    roughness.set_editor_property("default_value", ROUGHNESS)
    if not lib.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS):
        raise RuntimeError("Could not connect the roughness")

    # Without the skeletal mesh usage flag a packaged game draws the default material instead.
    material.set_editor_property("used_with_skeletal_mesh", True)
    lib.recompile_material(material)
    if not assets.save_loaded_asset(material, False):
        raise RuntimeError("Could not save " + MATERIAL_PATH)
    log("built " + MATERIAL_PATH)
    return material


def apply_to_mesh(mesh, material):
    # Python edits of the slot list do not stick, so UCSMeshSetup sets the slots.
    if not unreal.CSMeshSetup.set_all_slot_materials(mesh, material):
        raise RuntimeError("Could not put %s on %s" % (MATERIAL_NAME, MESH_PATH))
    slots = mesh.get_editor_property("materials")
    wrong = [s for s in slots if s.material_interface != material]
    if wrong:
        raise RuntimeError("%d slot(s) of %s are not on %s" % (len(wrong), MESH_PATH, MATERIAL_NAME))
    if not unreal.CSMeshSetup.set_allow_cpu_access(mesh, True) or not unreal.CSMeshSetup.get_allow_cpu_access(mesh):
        raise RuntimeError("Could not turn on Allow CPU Access for " + MESH_PATH)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mesh, False):
        raise RuntimeError("Could not save " + MESH_PATH)
    log("%s: %d slot(s) on %s, CPU access on" % (MESH_PATH, len(slots), MATERIAL_NAME))


def build(mesh=None):
    mesh = mesh or unreal.load_asset(MESH_PATH)
    if mesh is None:
        raise RuntimeError("No " + MESH_PATH)
    apply_to_mesh(mesh, build_material())


if __name__ == "__main__":
    build()
