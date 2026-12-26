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

            orbital_tree_leaves = ue.load_asset('/Game/Orbital/Foliage/MI_OrbitalTreeLeaves')
            orbital_bush_leaves = ue.load_asset('/Game/Orbital/Foliage/MI_OrbitalBushLeaves')
            mega_mat_map = {}
            for name in (
                'MI_Himalayan_Cedar_01_Bark', 'MI_Himalayan_Cedar_01_Foliage',
                'MI_Japanese_Cypress_Bark_01', 'MI_Japanese_Cypress_Decorations_01', 'MI_Japanese_Cypress_Foliage_01',
                'MI_Black_Alder_Bark_01', 'MI_Black_Alder_Foliage_01',
                'MI_Ginkgo_Bark_01', 'MI_Ginkgo_Foliage_01',
                'MI_Yoshino_Cherry_01_Bark', 'MI_Yoshino_Cherry_01_Foliage',
                'MI_Japanese_Knotweed_01_Foliage',
            ):
                dst_name = name.replace('MI_', 'MI_Orbital_', 1)
                mi = ue.load_asset(f'/Game/Orbital/Foliage/Megaplant/{dst_name}')
                if mi:
                    mega_mat_map[name] = mi

            counts = {}
            for c in station.get_components_by_class(ue.InstancedStaticMeshComponent):
                asset = c.get_editor_property('static_mesh')
                if not asset or not c.get_instance_count():
                    continue
                safe_set(c, 'can_ever_affect_navigation', False)
                safe_set(c, 'affect_distance_field_lighting', False)
                safe_set(c, 'visible_in_ray_tracing', False)
                safe_set(c, 'generate_overlap_events', False)
                safe_set(c, 'use_conservative_bounds', True)
                safe_set(c, 'world_position_offset_disable_distance', 2600)
                for slot in range(c.get_num_materials()):
                    mat = c.get_material(slot)
                    mname = mat.get_name() if mat else ''
                    if mname == 'MI_Tree_Leaves' and orbital_tree_leaves:
                        c.set_material(slot, orbital_tree_leaves)
                    elif mname == 'MI_Bush_Leaves' and orbital_bush_leaves:
                        c.set_material(slot, orbital_bush_leaves)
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
                is_shrub = 'Shrub_' in key
                safe_set(c, 'evaluate_world_position_offset', True)
                safe_set(c, 'world_position_offset_disable_distance', 2600 if is_shrub else 3000)
                for slot in range(c.get_num_materials()):
                    mat = c.get_material(slot)
                    mname = mat.get_name() if mat else ''
                    if mname in mega_mat_map:
                        c.set_material(slot, mega_mat_map[mname])
                skinned[key] = skinned.get(key,0)+c.get_instance_count()
            ue.log(f'[Oasis] PCG output {counts}')
            ue.log(f'[Oasis] PCG skinned output {skinned} total={sum(skinned.values())}')
            fir_total = sum(v for k,v in counts.items() if 'Fir_Tree' in k)
            bush_total = sum(v for k,v in counts.items() if k.startswith('SM_Bush_'))
            assert 750 <= fir_total <= 1800, counts
            assert bush_total >= 1100, counts
            species_totals = [fir_total]
            for prefix in ('Tree_Himalayan_Cedar', 'Tree_Japanese_Cypress', 'Tree_Black_Alder',
                           'Tree_Ginkgo', 'Tree_Yoshino_Cherry'):
                st = sum(v for k,v in skinned.items() if k.startswith(prefix))
                assert st >= 700, (prefix, st, skinned)
                species_totals.append(st)
            assert max(species_totals) <= min(species_totals) * 2, species_totals
            assert sum(v for k,v in skinned.items() if k.startswith('Shrub_Japanese_Knotweed')) >= 200, skinned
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
