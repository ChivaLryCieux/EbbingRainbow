"""Place the Hall once. -OasisHallVerify checks the saved actor without saving edits."""
from math import atan2, degrees
from pathlib import Path
import stat
import sys

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

LEVEL = "/Game/Battle/Maps/Lvl_Cosmos"


def check(hall, habitat):
    assert hall.get_attach_parent_actor() == habitat
    lights = hall.get_components_by_class(ue.PointLightComponent)
    assert len(lights) >= 7
    assert hall.get_editor_property("home_marker").get_attach_parent() == hall.root_component
    for light in lights:
        assert light.get_editor_property("mobility") == ue.ComponentMobility.MOVABLE
    meshes = hall.get_components_by_class(ue.StaticMeshComponent)
    interiors = [m for m in meshes if m.static_mesh and m.static_mesh.get_name() == "SM_OasisHall"]
    assert len(interiors) == 1
    parts = sum(m.get_instance_count() for m in meshes if isinstance(m, ue.InstancedStaticMeshComponent))
    assert parts > 1000
    ue.log(f"[HallActor] lights={len(lights)} interiors={len(interiors)} parts={parts} "
           f"local={hall.root_component.get_editor_property('relative_location')} "
           f"rot={hall.root_component.get_editor_property('relative_rotation')}")


def run():
    flags = ue.SystemLibrary.get_command_line().lower()
    assert "-run=pythonscript" in flags
    verify = "-oasishallverify" in flags
    relocate = "-oasishallrelocate" in flags
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.load_level(LEVEL)
    all_actors = actors.get_all_level_actors()
    habitat, = [a for a in all_actors if isinstance(a, ue.OrbitalHabitat)]
    halls = [a for a in all_actors if isinstance(a, ue.OrbitalOasisHall)]
    target_loc = ue.Vector(81000, 0, -44080)
    target_rot = ue.Rotator(pitch=0, yaw=180, roll=0)
    if not halls and not verify:
        hall = actors.spawn_actor_from_class(ue.OrbitalOasisHall, habitat.get_actor_location(),
                                             habitat.get_actor_rotation())
        hall.set_actor_label("Oasis | 大厅基地")
        hall.set_folder_path(habitat.get_folder_path())
        snap = ue.AttachmentRule.SNAP_TO_TARGET
        assert hall.attach_to_actor(habitat, "None", snap, snap, snap, False)
        root = hall.root_component
        root.set_relative_location(target_loc, False, True)
        root.set_relative_rotation(target_rot, False, True)
        check(hall, habitat)
        path = PROJECT_ROOT / "Content" / (LEVEL.removeprefix("/Game/") + ".umap")
        path.chmod(path.stat().st_mode | stat.S_IWRITE)
        assert levels.save_current_level()
        ue.log("[HallActor] saved " + LEVEL)
        halls.append(hall)
    hall, = halls
    if relocate and not verify:
        root = hall.root_component
        root.set_relative_location(target_loc, False, True)
        root.set_relative_rotation(target_rot, False, True)
        check(hall, habitat)
        path = PROJECT_ROOT / "Content" / (LEVEL.removeprefix("/Game/") + ".umap")
        path.chmod(path.stat().st_mode | stat.S_IWRITE)
        assert levels.save_current_level()
        ue.log("[HallActor] relocated and saved " + LEVEL)
    check(hall, habitat)
    if verify:
        # Exercise a component override across a construction rerun, in memory only.
        light = hall.get_editor_property("atrium_light")
        before = light.get_editor_property("intensity")
        light.set_intensity(before + 1.5)
        hall.set_editor_property("glow_strength", 0.8)
        assert abs(light.get_editor_property("intensity") - before - 1.5) < .01
        check(hall, habitat)
    ue.log("[HallActor] PASS " + hall.get_path_name())


run()
