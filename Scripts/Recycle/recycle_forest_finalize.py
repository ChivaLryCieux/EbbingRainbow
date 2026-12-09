# -*- coding: utf-8 -*-
"""Finalize: verify counts, fix collision on generated ISMs, save level, print summary."""
import unreal

def log(m):
    unreal.log("[ForestFinal] " + str(m))
    print("[ForestFinal] " + str(m))

volume = None
for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if isinstance(a, unreal.PCGVolume) and a.get_actor_label() == "RecycleForestPCG":
        volume = a
assert volume, "no volume"

per_mesh = {}
total = 0
sample_logged = False
ncols = 0
for comp in volume.get_components_by_class(unreal.InstancedStaticMeshComponent):
    mesh = comp.get_editor_property("static_mesh")
    n = comp.get_instance_count()
    if n == 0:
        continue
    name = mesh.get_name() if mesh else "None"
    per_mesh[name] = per_mesh.get(name, 0) + n
    total += n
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
log("collision fixed on %d components" % ncols)
for k in sorted(per_mesh):
    log("  %s: %d" % (k, per_mesh[k]))
log("TOTAL: %d" % total)

# z histogram + scale stats + giant count estimate (scale >= 2.3)
zs = []
giants = 0
npts = 0
minscale = 99
maxscale = 0
for comp in volume.get_components_by_class(unreal.InstancedStaticMeshComponent):
    cnt = comp.get_instance_count()
    for i in range(cnt):
        t = comp.get_instance_transform(i, True)
        zs.append(t.translation.z)
        s = t.scale3d.x
        minscale = min(minscale, s)
        maxscale = max(maxscale, s)
        if s >= 2.3:
            giants += 1
        npts += 1
if npts:
    zs.sort()
    log("z: min=%.0f p10=%.0f p50=%.0f p90=%.0f max=%.0f" % (zs[0], zs[npts // 10], zs[npts // 2], zs[9 * npts // 10], zs[-1]))
    log("scale min=%.2f max=%.2f giants(scale>=2.3)=%d" % (minscale, maxscale, giants))

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
log("save -> %s" % les.save_current_level())
