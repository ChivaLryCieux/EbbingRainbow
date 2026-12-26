"""Place one editable Skiff in Lvl_Cosmos on the central Ruined Landing Pad facing -X.
-SkiffVerify only reads the saved level; -SkiffRelocate moves an existing Skiff to the pad center.
"""
from pathlib import Path
import stat
import sys

import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT

LEVEL = "/Game/Battle/Maps/Lvl_Cosmos"
SIZE = 1.2
# Central Ruined Brutalist Landing Pad deck top in Habitat local cm (matches OrbitalOasisGameplay.h)
PAD_DECK_Z = -44440.0
SKIFF_LOCAL_LOC = ue.Vector(0.0, 0.0, PAD_DECK_Z + 142.0 * SIZE + 4.0)
SKIFF_LOCAL_ROT = ue.Rotator(pitch=0.0, yaw=180.0, roll=0.0)


def apply_pad_dock(ship, habitat):
    snap = ue.AttachmentRule.SNAP_TO_TARGET
    assert ship.attach_to_actor(habitat, "None", snap, snap, snap, False)
    root = ship.root_component
    root.set_relative_location(SKIFF_LOCAL_LOC, False, True)
    root.set_relative_rotation(SKIFF_LOCAL_ROT, False, True)
    ship.set_actor_scale3d(ue.Vector(SIZE, SIZE, SIZE))


def check(ship, habitat):
    assert ship.get_attach_parent_actor() == habitat
    meshes = ship.get_components_by_class(ue.StaticMeshComponent)
    names = [m.static_mesh.get_name() for m in meshes if m.static_mesh]
    assert names.count("SM_Skiff") == 1 and names.count("SM_SkiffCanopy") == 2, names
    lights = ship.get_components_by_class(ue.SpotLightComponent)
    assert len(lights) == 4
    for light in lights:
        upper = light.get_editor_property('relative_location').z > 0
        expected = ship.get_editor_property('upper_searchlight_intensity' if upper else 'lower_searchlight_intensity')
        assert abs(light.get_editor_property('intensity') - expected) < .001
        assert light.get_editor_property('attenuation_radius') == 1000.
    eye, = ship.get_components_by_class(ue.ArrowComponent)
    assert eye.get_attach_parent() == ship.root_component
    scale = ship.get_actor_scale3d()
    assert scale.x > 0 and max(abs(scale.x-scale.y), abs(scale.x-scale.z)) < .001
    ue.log(f"[SkiffActor] local={ship.root_component.get_editor_property('relative_location')} "
           f"rot={ship.root_component.get_editor_property('relative_rotation')} "
           f"scale={scale.x:.3f} eye={eye.get_editor_property('relative_location')}")


def run():
    args = ue.SystemLibrary.get_command_line().lower()
    assert "-run=pythonscript" in args
    verify = "-skiffverify" in args
    relocate = "-skiffrelocate" in args
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.load_level(LEVEL)
    all_actors = actors.get_all_level_actors()
    habitat, = [a for a in all_actors if isinstance(a, ue.OrbitalHabitat)]
    ships = [a for a in all_actors if isinstance(a, ue.OrbitalSkiff)]
    if not ships and not verify:
        ship = actors.spawn_actor_from_class(ue.OrbitalSkiff, habitat.get_actor_location(),
                                             habitat.get_actor_rotation())
        ship.set_actor_label("Skiff | 单人飞船")
        ship.set_folder_path(habitat.get_folder_path())
        apply_pad_dock(ship, habitat)
        check(ship, habitat)
        path = PROJECT_ROOT / "Content" / (LEVEL.removeprefix("/Game/") + ".umap")
        path.chmod(path.stat().st_mode | stat.S_IWRITE)
        assert levels.save_current_level()
        ships.append(ship)
    ship, = ships
    if relocate and not verify:
        apply_pad_dock(ship, habitat)
        check(ship, habitat)
        path = PROJECT_ROOT / "Content" / (LEVEL.removeprefix("/Game/") + ".umap")
        path.chmod(path.stat().st_mode | stat.S_IWRITE)
        assert levels.save_current_level()
        ue.log("[SkiffActor] relocated to central Ruined Landing Pad (0, 0) facing -X and saved " + LEVEL)
    check(ship, habitat)
    ue.log("[SkiffActor] PASS " + ship.get_path_name())


run()
