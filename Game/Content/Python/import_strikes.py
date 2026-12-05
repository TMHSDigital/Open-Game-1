"""Import the strike clips (decision 0025) onto the base character's skeleton.

Source: Art/Characters/Base/Strikes/*.fbx, keyframed by build_strikes.py on the committed
character's own rig, so they need no retarget: they are imported straight onto
SK_BaseCharacter_Skeleton as AnimSequences in /Game/Characters/Base/Strikes. The strike component
plays them in the DefaultSlot as dynamic montages; strikes.json next to the FBX files gives each
clip's active frames, which CSStrikeMove.cpp carries as its defaults.

Run headless:
    UnrealEditor-Cmd.exe Game/CombatSimulator.uproject -run=pythonscript -script=Game/Content/Python/import_strikes.py
Safe to rerun: clips are reimported over the old ones. A clip whose AnimSequence already carries
the keys_sha1 that strikes.json gives it (the StrikeKeysSha1 metadata tag, set on import) is
skipped, so a rebuild that changed one clip rewrites one .uasset. To force an import, delete the
AnimSequence first.
"""

import json
import os

import unreal

DEST = "/Game/Characters/Base/Strikes"
SKELETON = "/Game/Characters/Base/SK_BaseCharacter_Skeleton"
KEYS_TAG = "StrikeKeysSha1"


def log(msg):
    unreal.log("import_strikes: " + msg)


def source_dir():
    game_dir = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    return os.path.join(os.path.dirname(game_dir), "Art", "Characters", "Base", "Strikes")


def import_clip(path, skeleton):
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.save = False
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    common = pipeline.get_editor_property("common_skeletal_meshes_and_animations_properties")
    common.set_editor_property("skeleton", skeleton)
    common.set_editor_property("import_only_animations", True)
    # An animation-only FBX has no bind pose (no mesh is exported), so Interchange warned "Imported
    # skeleton has some invalid bind poses" once per clip and fell back to the time-zero pose. That
    # pose only feeds the skeleton it would build, and with a skeleton given here that skeleton node is
    # disabled (InterchangeGenericCommonSkeletalMeshesAndAnimationsProperties.cpp, UE 5.8): asking for
    # time zero up front changes nothing in the import and leaves out the warning (issue #85).
    common.set_editor_property("use_t0_as_ref_pose", True)
    pipeline.get_editor_property("mesh_pipeline").set_editor_property("import_skeletal_meshes", False)
    pipeline.get_editor_property("mesh_pipeline").set_editor_property("import_static_meshes", False)
    pipeline.get_editor_property("animation_pipeline").set_editor_property("import_animations", True)
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    override = unreal.InterchangePipelineStackOverride()
    override.add_pipeline(pipeline)
    task.options = override
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(p) for p in task.imported_object_paths]


def main():
    skeleton = unreal.load_asset(SKELETON)
    if not skeleton:
        raise RuntimeError("missing " + SKELETON)
    folder = source_dir()
    meta = json.load(open(os.path.join(folder, "strikes.json"), encoding="utf-8"))
    for name, info in meta.items():
        path = os.path.join(folder, name + ".fbx")
        asset_path = DEST + "/" + name
        keys = info.get("keys_sha1")
        if keys and unreal.EditorAssetLibrary.does_asset_exist(asset_path):
            current = unreal.load_asset(asset_path)
            if unreal.EditorAssetLibrary.get_metadata_tag(current, KEYS_TAG) == keys:
                log("%s: unchanged (keys %s), not reimported" % (name, keys[:12]))
                continue
        with open(path, "rb") as f:
            if f.read(64).startswith(b"version https://git-lfs"):
                raise RuntimeError(path + " is a Git LFS pointer; run git lfs pull")
        imported = import_clip(path, skeleton)
        # Only what this import made counts. A failed import raises nothing and leaves the old clip in
        # place, which must not then be tagged with the new keys and skipped from then on (#131).
        seqs = [unreal.load_asset(p.split(".")[0]) for p in imported]
        seqs = [s for s in seqs if isinstance(s, unreal.AnimSequence)]
        if not seqs:
            raise RuntimeError("no AnimSequence from " + path + ": " + repr(imported))
        # Interchange may name an animation-only import after the file's take: move it into place.
        anim = next((s for s in seqs if s.get_path_name().split(".")[0] == asset_path), seqs[0])
        made = anim.get_path_name().split(".")[0]
        if made != asset_path:
            lib = unreal.EditorAssetLibrary
            if lib.does_asset_exist(asset_path) and not lib.delete_asset(asset_path):
                raise RuntimeError("could not delete the old " + asset_path + " to put " + made + " in its place")
            if not lib.rename_asset(made, asset_path):
                raise RuntimeError("could not rename " + made + " to " + asset_path)
            anim = unreal.load_asset(asset_path)
            if not isinstance(anim, unreal.AnimSequence):
                raise RuntimeError("no AnimSequence at " + asset_path + " after renaming " + made)
        anim.set_editor_property("enable_root_motion", False)
        length = anim.get_play_length()
        log("%s: %.3f s (built %.3f s), skeleton %s" % (name, length, info["seconds"], anim.get_editor_property("skeleton").get_name()))
        if abs(length - info["seconds"]) > 0.05:
            raise RuntimeError("%s imported %.3f s long, built %.3f s" % (name, length, info["seconds"]))
        if keys:
            unreal.EditorAssetLibrary.set_metadata_tag(anim, KEYS_TAG, keys)
        unreal.EditorAssetLibrary.save_loaded_asset(anim)
    # Drop anything else the import left in the folder (a skeleton or mesh from the file).
    for p in unreal.EditorAssetLibrary.list_assets(DEST, recursive=False):
        a = unreal.load_asset(p.split(".")[0])
        if not isinstance(a, unreal.AnimSequence):
            log("removing stray " + p)
            unreal.EditorAssetLibrary.delete_asset(p.split(".")[0])
    log("done")


main()
