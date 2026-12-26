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
    # Curved shell replaces the old cube relief. Check the actual preview
    # surfaces and their finishes across construction reruns.
    surfaces = hall.get_components_by_class(ue.ProceduralMeshComponent)
    assert not any("HallLining" in map(str, m.get_editor_property("component_tags")) for m in surfaces)
    for tag, finish in (("HallVault", "M_OrbitalPrecast"), ("HallGlass", "M_HallClearGlass")):
        surface, = [m for m in surfaces if tag in map(str, m.get_editor_property("component_tags"))]
        assert surface.get_editor_property("is_editor_only")
        assert surface.get_attach_parent() == hall.root_component
        assert surface.get_editor_property("mobility") == ue.ComponentMobility.MOVABLE
        assert surface.get_num_sections() == 1
        material = surface.get_material(0)
        assert material.get_base_material().get_name() == finish
        if tag == "HallGlass":
            assert material.get_editor_property("blend_mode") == ue.BlendMode.BLEND_TRANSLUCENT
            assert material.get_editor_property("two_sided")
        else:
            concrete = material.get_editor_property("parent")
            assert concrete.get_name() == "MI_HallPrecast"
            overrides = concrete.get_editor_property("base_property_overrides")
            assert overrides.get_editor_property("override_two_sided") and overrides.get_editor_property("two_sided")
    assert parts and all(m.get_editor_property("is_editor_only") for m in meshes
                         if isinstance(m, ue.InstancedStaticMeshComponent))
    ue.log(f"[HallActor] lights={len(lights)} interiors={len(interiors)} parts={parts} "
           f"local={hall.root_component.get_editor_property('relative_location')} "
           f"rot={hall.root_component.get_editor_property('relative_rotation')}")


def verify_shape(hall):
    """Exercise the details panel in memory only, including the linked dimensions."""
    fields = ("spire_height", "wing_exponent", "skylight_width", "crown_depth", "foot_flare")
    defaults = (110., 2.65, 31., 9., 12.)
    low, high = (85., 1.8, 16., 5., 6.), (145., 3.4, 44., 15., 18.)
    original = hall.get_editor_property("shape").copy()
    cases = [defaults, low, high]
    for index in range(len(fields)):
        for limit in (low, high):
            cases.append(defaults[:index] + (limit[index],) + defaults[index+1:])
    for values in cases:
        shape = ue.OrbitalHallShape()
        for field, value in zip(fields, values):
            shape.set_editor_property(field, value)
        hall.set_editor_property("shape", shape)
        components = hall.get_components_by_class(ue.ProceduralMeshComponent)
        assert len(components) == 2, "Duplicate Hall previews"
        geometry = {str(c.get_editor_property("component_tags")[0]):
                    ue.ProceduralMeshLibrary.get_section_from_procedural_mesh(c, 0)[0]
                    for c in components}
        vault, glass = geometry["HallVault"], geometry["HallGlass"]
        height, exponent, width, depth, flare = values
        peak = height * 100
        assert abs(max(p.z for p in vault) - peak) < .1, values
        assert abs(max(p.y for p in vault) - (4400 + flare*100)) < .1, values
        # Sample the front shoulder halfway between the pier and the eave.
        shoulder = 2650 + (peak-2650)*(.5**exponent) + 1100*(.5**7)
        assert any(p.x > 3400 and abs(p.z-shoulder) < .1 for p in vault), values
        mouth = [p for p in glass if abs(p.z-(peak-100)) < .1]
        assert abs(min(p.x for p in mouth) - (depth*100-4400)) < .1, values
        assert abs(max(p.y for p in mouth) - width*50) < .1, values
    hall.set_editor_property("shape", original)
    ue.log(f"[HallActor] shape PASS cases={len(cases)}")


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
        verify_shape(hall)
        assert abs(light.get_editor_property("intensity") - before - 1.5) < .01
        check(hall, habitat)
    ue.log("[HallActor] PASS " + hall.get_path_name())


run()
