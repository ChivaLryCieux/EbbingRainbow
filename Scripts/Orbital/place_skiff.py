"""Place one editable Skiff in Lvl_Cosmos. -SkiffVerify only reads the saved level."""
from pathlib import Path
import stat
import sys

import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
from oasis_surface import plant_frame

LEVEL = "/Game/Battle/Maps/Lvl_Cosmos"
SIZE = 1.2


def dock_pose(habitat):
    # The editor commandlet need not have a physics scene. Sample the same
    # triangle grid and mirrored Y axis used by SM_Oasis and its foliage.
    pose = habitat.get_actor_transform()

    def surface(x, y):
        return pose.transform_location(ue.Vector(*plant_frame(0, x, -y))*100.)

    point = surface(12.5, 24.)
    dx = surface(12.51, 24.) - point
    dy = surface(12.5, 24.01) - point
    normal = ue.Vector(dx.y*dy.z-dx.z*dy.y, dx.z*dy.x-dx.x*dy.z, dx.x*dy.y-dx.y*dy.x)
    normal = normal / (normal.x**2 + normal.y**2 + normal.z**2)**.5
    forward = point - surface(0., 14.68)
    return point + normal*(142*SIZE+8), ue.MathLibrary.make_rot_from_zx(normal, forward)


def check(ship, habitat):
    assert ship.get_attach_parent_actor() == habitat
    meshes = ship.get_components_by_class(ue.StaticMeshComponent)
    names = [m.static_mesh.get_name() for m in meshes if m.static_mesh]
    assert names.count("SM_Skiff") == 1 and names.count("SM_SkiffCanopy") == 2, names
    eye, = ship.get_components_by_class(ue.ArrowComponent)
    assert eye.get_attach_parent() == ship.root_component
    scale = ship.get_actor_scale3d()
    assert scale.x > 0 and max(abs(scale.x-scale.y), abs(scale.x-scale.z)) < .001
    ue.log(f"[SkiffActor] local={ship.root_component.get_editor_property('relative_location')} "
           f"scale={scale.x:.3f} eye={eye.get_editor_property('relative_location')}")


def run():
    args = ue.SystemLibrary.get_command_line().lower()
    assert "-run=pythonscript" in args
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.load_level(LEVEL)
    all_actors = actors.get_all_level_actors()
    habitat, = [a for a in all_actors if isinstance(a, ue.OrbitalHabitat)]
    ships = [a for a in all_actors if isinstance(a, ue.OrbitalSkiff)]
    if not ships and "-skiffverify" not in args:
        location, rotation = dock_pose(habitat)
        ship = actors.spawn_actor_from_class(ue.OrbitalSkiff, location, rotation)
        ship.set_actor_label("Skiff | 单人飞船")
        ship.set_folder_path(habitat.get_folder_path())
        ship.set_actor_scale3d(ue.Vector(SIZE, SIZE, SIZE))
        keep = ue.AttachmentRule.KEEP_WORLD
        assert ship.attach_to_actor(habitat, "None", keep, keep, keep, False)
        check(ship, habitat)
        path = PROJECT_ROOT / "Content" / (LEVEL.removeprefix("/Game/") + ".umap")
        path.chmod(path.stat().st_mode | stat.S_IWRITE)
        assert levels.save_current_level()
        ships.append(ship)
    ship, = ships
    check(ship, habitat)
    ue.log("[SkiffActor] PASS " + ship.get_path_name())


run()
