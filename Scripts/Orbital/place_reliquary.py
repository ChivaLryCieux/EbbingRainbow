"""Place the persistent AOrbitalReliquaryActor once in Lvl_Cosmos. -ReliquaryVerify checks without saving."""
from pathlib import Path
import stat
import sys

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

_SCRIPT_DIR = Path(__file__).resolve().parent
if str(_SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(_SCRIPT_DIR))
from build_orbital_solar_system import eval_kepler_transform_t0, set_orbit_props

LEVEL = "/Game/Battle/Maps/Lvl_Cosmos"


def check(rel):
    assert rel.get_editor_property("gravity_scale") > 0.1
    falloff = rel.get_editor_property("gravity_falloff_start_half")
    outer = rel.get_editor_property("gravity_outer_half")
    assert 40000.0 <= falloff < outer, (falloff, outer)
    assert outer >= 90000.0, outer
    ism_count = len(rel.get_components_by_class(ue.InstancedStaticMeshComponent))
    inst_total = sum(m.get_instance_count() for m in rel.get_components_by_class(ue.InstancedStaticMeshComponent))
    assert ism_count > 10 and inst_total > 15000, (ism_count, inst_total)
    ue.log(f"[ReliquaryActor] isms={ism_count} instances={inst_total} "
           f"falloff={falloff:.0f} outer={outer:.0f} loc={rel.get_actor_location()}")


def run():
    flags = ue.SystemLibrary.get_command_line().lower()
    assert "-run=pythonscript" in flags
    verify = "-reliquaryverify" in flags
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.load_level(LEVEL)
    all_actors = list(actors.get_all_level_actors())
    suns = [a for a in all_actors if isinstance(a, ue.OrbitalSunActor)]
    sun_loc = suns[0].get_actor_location() if suns else ue.Vector(0, 0, 0)
    rels = [a for a in all_actors if isinstance(a, ue.OrbitalReliquaryActor)]
    if not rels and not verify:
        pos, rot = eval_kepler_transform_t0(
            4450000.0, 0.025, 4.0, 0.0, 0.0, 242.0, 6600.0,
            0.0, 0.0, False, ue.Rotator(roll=0.0, pitch=0.0, yaw=245.0))
        rel = actors.spawn_actor_from_class(ue.OrbitalReliquaryActor, sun_loc + pos, rot)
        rel.set_actor_label("Reliquary | 圣匣")
        rel.set_folder_path("Orbital/Orbit5_Reliquary")
        rel.set_editor_property("use_orbit", True)
        orbit = rel.get_editor_property("orbit")
        set_orbit_props(orbit, 5, 4450000.0, 0.025, 4.0, 0.0, 0.0, 242.0, 6600.0,
                        0.0, 0.0, 0.0, False, ue.Rotator(roll=0.0, pitch=0.0, yaw=245.0))
        rel.set_editor_property("orbit", orbit)
        rel.set_editor_property("gravity_scale", 1.25)
        rel.set_editor_property("gravity_falloff_start_half", 56000.0)
        rel.set_editor_property("gravity_outer_half", 96000.0)
        check(rel)
        path = PROJECT_ROOT / "Content" / (LEVEL.removeprefix("/Game/") + ".umap")
        path.chmod(path.stat().st_mode | stat.S_IWRITE)
        assert levels.save_current_level()
        ue.log("[ReliquaryActor] saved " + LEVEL)
        rels.append(rel)
    rel, = rels
    check(rel)
    ue.log("[ReliquaryActor] PASS " + rel.get_path_name())


run()
