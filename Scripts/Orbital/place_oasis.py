"""Run with -ExecutePythonScript, -nullrhi and -AgentMode. The editor ticks PCG before saving."""
from pathlib import Path
import sys
import time
import traceback
import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
from import_meridian import LEVEL, writable
from import_oasis import PACKAGE, GRAPH


def place():
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.load_level(LEVEL)
    mesh, graph = ue.load_asset(PACKAGE+'/SM_Oasis'), ue.load_asset(GRAPH)
    assert mesh and graph
    existing = [a for a in actors.get_all_level_actors() if isinstance(a, ue.OrbitalHabitat)]
    if existing:
        station, = existing
    else:
        station = actors.spawn_actor_from_class(ue.OrbitalHabitat, ue.Vector(140000,-131000,31500),
                                               ue.Rotator(roll=0, pitch=-5, yaw=-102))
        station.set_actor_label('Oasis | 奥尼尔生态筒')
        station.set_folder_path('Orbital')
    hull = station.get_component_by_class(ue.StaticMeshComponent)
    hull.set_static_mesh(mesh)
    hull.set_collision_profile_name('BlockAll')
    hull.set_editor_property('generate_overlap_events', False)
    hull.set_editor_property('can_ever_affect_navigation', False)
    assert hull.get_collision_enabled() == ue.CollisionEnabled.QUERY_AND_PHYSICS
    assert mesh.get_editor_property('body_setup').get_editor_property('collision_trace_flag') == ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
    pcg = station.get_component_by_class(ue.PCGComponent)
    pcg.set_editor_property('generation_trigger',ue.PCGComponentGenerationTrigger.GENERATE_ON_DEMAND)
    pcg.set_graph(graph)
    started = time.monotonic()
    ready = [0]

    def finish(delta):
        try:
            assert time.monotonic()-started < 360, 'PCG generation timed out'
            if not pcg.get_editor_property('generated'):
                return
            # Allow the component registry and instance tree to finish their updates.
            ready[0] += 1
            if ready[0] < 6:
                return
            def safe_set(obj, prop, value):
                try:
                    obj.set_editor_property(prop, value)
                except Exception as exc:
                    ue.log(f'[Oasis] skip optional prop {prop}: {exc}')

            counts = {}
            for c in station.get_components_by_class(ue.InstancedStaticMeshComponent):
                asset = c.get_editor_property('static_mesh')
                if not asset or not c.get_instance_count():
                    continue
                safe_set(c, 'can_ever_affect_navigation', False)
                safe_set(c, 'affect_distance_field_lighting', False)
                safe_set(c, 'visible_in_ray_tracing', False)
                safe_set(c, 'generate_overlap_events', False)
                key = asset.get_name()
                counts[key] = counts.get(key,0)+c.get_instance_count()
            skinned = {}
            for c in station.get_components_by_class(ue.InstancedSkinnedMeshComponent):
                asset = c.get_skinned_asset()
                if not asset:
                    continue
                safe_set(c, 'can_ever_affect_navigation', False)
                safe_set(c, 'affect_distance_field_lighting', False)
                safe_set(c, 'visible_in_ray_tracing', False)
                safe_set(c, 'generate_overlap_events', False)
                key = asset.get_name()
                skinned[key] = skinned.get(key,0)+c.get_instance_count()
            ue.log(f'[Oasis] PCG output {counts}')
            ue.log(f'[Oasis] PCG skinned output {skinned} total={sum(skinned.values())}')
            assert sum(v for k,v in counts.items() if 'Fir_Tree' in k) > 7500, counts
            assert sum(v for k,v in counts.items() if k.startswith('SM_Bush_')) > 1800, counts
            for prefix in ('Tree_Himalayan_Cedar', 'Tree_Japanese_Cypress', 'Tree_Black_Alder',
                           'Tree_Ginkgo', 'Tree_Yoshino_Cherry'):
                assert sum(v for k,v in skinned.items() if k.startswith(prefix)) > 180, prefix
            assert sum(v for k,v in skinned.items() if k.startswith('Shrub_Japanese_Knotweed')) > 150, skinned
            assert ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world().get_path_name().split('.')[0] == LEVEL
            writable(LEVEL,'.umap')
            assert levels.save_current_level()
            ue.log('[Oasis] Baked woodland PASS')
        except Exception:
            ue.log_error(traceback.format_exc())
        ue.unregister_slate_post_tick_callback(handle)
        ue.EditorPythonScripting.set_keep_python_script_alive(False)

    ue.log('[Oasis] Starting PCG')
    station.grow_woodland()
    handle = ue.register_slate_post_tick_callback(finish)
    ue.EditorPythonScripting.set_keep_python_script_alive(True)


place()
