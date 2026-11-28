"""Helpers shared by the editor scripts that build maps (create_capture_stage.py,
create_movement_maps.py), so the capture stage and the play maps are built and lit the same way.

Imported by name: the project's Content/Python folder is on the editor's Python path.
"""

import unreal

# Sky fill: at the engine default (1) shadows lit only by the sky read as saturated navy, and the
# owner's head shadow on the chest in first person looked like a hole.
SKY_INTENSITY = 2.0
SUN_INTENSITY = 10.0
SUN_ROTATION = (-45.0, 30.0)  # pitch, yaw


def spawn(actor_class, label, location, rotation=None, folder="Map"):
    """Spawns actor_class in the open level, labelled and filed under folder in the outliner."""
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actors.spawn_actor_from_class(actor_class, location, rotation or unreal.Rotator())
    if actor is None:
        raise RuntimeError("Could not spawn " + label)
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


def build_sky_and_sun(folder):
    """Physical atmosphere lit by the sun, a real-time captured sky light at SKY_INTENSITY, light
    height fog, and the directional sun: the one lighting rig of every map."""
    spawn(unreal.SkyAtmosphere, "SkyAtmosphere", unreal.Vector(0, 0, 0), folder=folder)
    sky = spawn(unreal.SkyLight, "SkyLight", unreal.Vector(0, 0, 300), folder=folder)
    sky.light_component.set_editor_property("real_time_capture", True)
    sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky.light_component.set_editor_property("intensity", SKY_INTENSITY)
    spawn(unreal.ExponentialHeightFog, "HeightFog", unreal.Vector(0, 0, 0), folder=folder)
    pitch, yaw = SUN_ROTATION
    sun = spawn(unreal.DirectionalLight, "Sun", unreal.Vector(0, 0, 500), unreal.Rotator(roll=0, pitch=pitch, yaw=yaw), folder=folder)
    sun.light_component.set_editor_property("atmosphere_sun_light", True)
    sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun.light_component.set_editor_property("intensity", SUN_INTENSITY)


def new_map(path, log=None):
    """Opens an empty level at path. An existing map is loaded and every actor in it destroyed:
    deleting a map package in the commandlet leaves it registered, and new_level then refuses the
    path, so the map is emptied in place instead. The result is the same as a new level."""
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if not levels.load_level(path):
            raise RuntimeError("Could not load " + path)
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        doomed = [a for a in actors.get_all_level_actors() if not isinstance(a, unreal.WorldSettings)]
        if doomed and not actors.destroy_actors(doomed):
            raise RuntimeError("Could not empty " + path)
        if log:
            log("emptied %s (%d actors)" % (path, len(doomed)))
    elif not levels.new_level(path):
        raise RuntimeError("Could not create " + path)


def save_map(path, log=None):
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.save_current_level():
        raise RuntimeError("Could not save " + path)
    if log:
        log("saved " + path)


def delete_if_exists(path):
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(path) and not assets.delete_asset(path):
        raise RuntimeError("Could not delete existing " + path)
