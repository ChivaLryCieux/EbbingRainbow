# -*- coding: utf-8 -*-
"""Finalize the PCG output and bake the valley. Run only after PCG has finished."""
import math
import stat
import sys
from pathlib import Path
import unreal
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

def log(m):
    unreal.log("[ForestFinal] " + str(m))
    print("[ForestFinal] " + str(m))

level = "/Game/Battle/Maps/Lvl_Recycle"
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world.get_path_name().split(".")[0] != level:
    assert "-ExecutePythonScript=" in unreal.SystemLibrary.get_command_line(), "Open Lvl_Recycle first"
    assert les.load_level(level)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
volume = None
old_layers = []
for a in actors.get_all_level_actors():
    if isinstance(a, unreal.PCGVolume) and a.get_actor_label() == "RecycleForestPCG":
        volume = a
    if isinstance(a, unreal.RecycleValley):
        old_layers.append(a)
assert volume, "no volume"
pre_ism = sum(c.get_instance_count() for c in volume.get_components_by_class(
    unreal.InstancedStaticMeshComponent))
pre_sk = sum(c.get_instance_count() for c in volume.get_components_by_class(
    unreal.InstancedSkinnedMeshComponent))
assert pre_ism + pre_sk > 2500 and pre_sk > 500, (
    f"incomplete PCG output: ism={pre_ism} skinned={pre_sk}")
assert len(old_layers) <= 1, "unexpected valley layer count"
start, = [a for a in actors.get_all_level_actors() if isinstance(a, unreal.PlayerStart)]
layer = actors.spawn_actor_from_class(unreal.RecycleValley, unreal.Vector(0, 0, 0))
# Site bearings are authored in landscape space. The shot direction follows
# the resulting tower position and must never feed back into the next bake.
previous = start.get_actor_rotation()
try:
    start.set_actor_rotation(unreal.Rotator(), False)
    assert layer and layer.bake_valley(volume), "valley bake failed, do not save"
finally:
    start.set_actor_rotation(previous, False)
origin = start.get_actor_location()
# The original player start was over 22 m above the playable valley floor.
ground = unreal.SystemLibrary.line_trace_single(
    world, unreal.Vector(origin.x,origin.y,8000), unreal.Vector(origin.x,origin.y,-12000),
    unreal.TraceTypeQuery.ECC_VISIBILITY, False, [layer,*old_layers],
    unreal.DrawDebugTrace.NONE, True)
assert ground, "no terrain at player start"
origin.z = ground.to_tuple()[4].z+132
start.set_actor_location(origin,False,False)
log("entry height=%.1f" % origin.z)
tower = layer.get_editor_property("monuments")[0]
# Frame both the near tower and the southern oculus at the entry.
yaw = math.degrees(math.atan2(tower.y - origin.y, tower.x - origin.x)) - 9.0
start.set_actor_rotation(unreal.Rotator(yaw=yaw), False)
log("entry yaw=%.1f" % yaw)
for old in old_layers:
    assert actors.destroy_actor(old)
layer.set_actor_label("RecycleValley")

per_mesh = {}
species_counts = {}
total = 0
fir_total = 0
skinned_total = 0
sample_logged = False
ncols = 0
for comp in volume.get_components_by_class(unreal.InstancedStaticMeshComponent):
    mesh = comp.get_editor_property("static_mesh")
    n = comp.get_instance_count()
    if n == 0:
        continue
    name = mesh.get_name() if mesh else "None"
    per_mesh[name] = per_mesh.get(name, 0) + n
    sp_key = "SM_Fir_Tree" if name.startswith("SM_Fir_Tree") else name
    species_counts[sp_key] = species_counts.get(sp_key, 0) + n
    total += n
    fir_total += n
    # fix collision: query-only, WorldStatic object type, ignore all except Pawn=Block
    comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_ONLY)
    comp.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
    comp.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
    comp.set_collision_response_to_channel(unreal.CollisionChannel.ECC_PAWN, unreal.CollisionResponseType.ECR_BLOCK)
    ncols += 1
    if not sample_logged:
        sample_logged = True
        log("sample %s mesh=%s n=%d WS=%s Vis=%s Pawn=%s enabled=%s objtype=%s" % (
            comp.get_name(), name, n,
            comp.get_collision_response_to_channel(unreal.CollisionChannel.ECC_WORLD_STATIC),
            comp.get_collision_response_to_channel(unreal.CollisionChannel.ECC_VISIBILITY),
            comp.get_collision_response_to_channel(unreal.CollisionChannel.ECC_PAWN),
            comp.get_collision_enabled(), comp.get_collision_object_type()))

sk_ncols = 0
for comp in volume.get_components_by_class(unreal.InstancedSkinnedMeshComponent):
    mesh = comp.get_editor_property("skinned_asset")
    n = comp.get_instance_count()
    if n == 0:
        continue
    name = mesh.get_name() if mesh else "None"
    per_mesh[name] = per_mesh.get(name, 0) + n
    sp_key = name.split("_01_")[0] if "_01_" in name else name
    species_counts[sp_key] = species_counts.get(sp_key, 0) + n
    total += n
    skinned_total += n
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
    sk_ncols += 1

log("collision fixed on %d ISM and %d Skinned components" % (ncols, sk_ncols))
for k in sorted(per_mesh):
    log("  %s: %d" % (k, per_mesh[k]))
log("SPECIES: " + str(dict(sorted(species_counts.items()))))
log("TOTAL: %d (fir=%d megaplant=%d)" % (total, fir_total, skinned_total))

# Fir root systems extend below their pivot. Measure the crown above it.
zs = []
giants = 0
npts = 0
minscale = 99
maxscale = 0
for comp in volume.get_components_by_class(unreal.InstancedStaticMeshComponent):
    cnt = comp.get_instance_count()
    if not cnt:
        continue
    crown = comp.get_editor_property("static_mesh").get_bounding_box().max.z
    for i in range(cnt):
        t = comp.get_instance_transform(i, True)
        zs.append(t.translation.z)
        s = t.scale3d.z * crown / 100.0
        minscale = min(minscale, s)
        maxscale = max(maxscale, s)
        if s >= 33:
            giants += 1
        npts += 1
for comp in volume.get_components_by_class(unreal.InstancedSkinnedMeshComponent):
    cnt = comp.get_instance_count()
    if not cnt:
        continue
    b = comp.get_editor_property("skinned_asset").get_bounds()
    crown = b.origin.z + b.box_extent.z
    comp_xf = comp.get_world_transform()
    comp_scale_z = comp_xf.scale3d.z
    for item in comp.get_editor_property("instance_data"):
        t3f = item.get_editor_property("transform")
        loc3f = t3f.get_editor_property("translation")
        sc3f = t3f.get_editor_property("scale3d")
        wpos = unreal.MathLibrary.transform_location(
            comp_xf, unreal.Vector(loc3f.x, loc3f.y, loc3f.z))
        zs.append(wpos.z)
        s = sc3f.z * comp_scale_z * crown / 100.0
        minscale = min(minscale, s)
        maxscale = max(maxscale, s)
        if s >= 33:
            giants += 1
        npts += 1
if npts:
    zs.sort()
    log("z: min=%.0f p10=%.0f p50=%.0f p90=%.0f max=%.0f" % (zs[0], zs[npts // 10], zs[npts // 2], zs[9 * npts // 10], zs[-1]))
    log("crown height (m) min=%.2f max=%.2f giants(>=33m)=%d" % (minscale, maxscale, giants))

assert total > 2500 and fir_total > 500 and skinned_total > 1000 and giants > 15
sys.path.insert(0, str(PROJECT_ROOT / "Scripts/Recycle"))
from place_field_stations import place_stations
place_stations(layer)
asset = PROJECT_ROOT / "Content/Battle/Maps/Lvl_Recycle.umap"
asset.chmod(asset.stat().st_mode | stat.S_IWRITE)
assert les.save_current_level(), "level save failed"
log("PASS saved Lvl_Recycle")
