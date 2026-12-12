# -*- coding: utf-8 -*-
"""Build + generate the PCG forest for Lvl_Recycle. Idempotent.

Creates/overwrites /Game/Recycle/PCG/PCG_RecycleForest, spawns or reuses APCGVolume
'RecycleForestPCG' covering the full landscape, generates on demand.
Run inside the editor: python -m steeragents py Scripts/Recycle/recycle_make_forest_pcg.py
"""
import stat
import sys
from pathlib import Path
import unreal
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

PKG = "/Game/Recycle/PCG"
GRAPH_NAME = "PCG_RecycleForest"
GRAPH_PATH = PKG + "/" + GRAPH_NAME
LEVEL_PATH = "/Game/Battle/Maps/Lvl_Recycle"
VOLUME_LABEL = "RecycleForestPCG"

TREES = ["/Game/Fishermans_Cabin/Meshes/Foliage/Tree/SM_Fir_Tree_0%d" % i for i in range(1, 9)]
GIANT_TREES = [TREES[5], TREES[6], TREES[7]]

MEGAPLANT_CONIFERS = [
    ("/Game/Megaplant_Library/Tree_Himalayan_Cedar/Tree_Himalayan_Cedar_01/Tree_Himalayan_Cedar_01_A.Tree_Himalayan_Cedar_01_A", 4),
    ("/Game/Megaplant_Library/Tree_Himalayan_Cedar/Tree_Himalayan_Cedar_01/Tree_Himalayan_Cedar_01_B.Tree_Himalayan_Cedar_01_B", 4),
    ("/Game/Megaplant_Library/Tree_Himalayan_Cedar/Tree_Himalayan_Cedar_01/Tree_Himalayan_Cedar_01_C.Tree_Himalayan_Cedar_01_C", 3),
    ("/Game/Megaplant_Library/Tree_Himalayan_Cedar/Tree_Himalayan_Cedar_01/Tree_Himalayan_Cedar_01_D.Tree_Himalayan_Cedar_01_D", 2),
    ("/Game/Megaplant_Library/Tree_Himalayan_Cedar/Tree_Himalayan_Cedar_01/Tree_Himalayan_Cedar_01_E.Tree_Himalayan_Cedar_01_E", 2),
    ("/Game/Megaplant_Library/Tree_Japanese_Cypress/Tree_Japanese_Cypress_01/Tree_Japanese_Cypress_01_A.Tree_Japanese_Cypress_01_A", 3),
    ("/Game/Megaplant_Library/Tree_Japanese_Cypress/Tree_Japanese_Cypress_01/Tree_Japanese_Cypress_01_B.Tree_Japanese_Cypress_01_B", 4),
    ("/Game/Megaplant_Library/Tree_Japanese_Cypress/Tree_Japanese_Cypress_01/Tree_Japanese_Cypress_01_F.Tree_Japanese_Cypress_01_F", 3),
    ("/Game/Megaplant_Library/Tree_Japanese_Cypress/Tree_Japanese_Cypress_01/Tree_Japanese_Cypress_01_C.Tree_Japanese_Cypress_01_C", 3),
    ("/Game/Megaplant_Library/Tree_Japanese_Cypress/Tree_Japanese_Cypress_01/Tree_Japanese_Cypress_01_D.Tree_Japanese_Cypress_01_D", 2),
    ("/Game/Megaplant_Library/Tree_Japanese_Cypress/Tree_Japanese_Cypress_01/Tree_Japanese_Cypress_01_G.Tree_Japanese_Cypress_01_G", 2),
]

MEGAPLANT_BROADLEAF = [
    ("/Game/Megaplant_Library/Tree_Black_Alder/Tree_Black_Alder_01/Tree_Black_Alder_01_A.Tree_Black_Alder_01_A", 5),
    ("/Game/Megaplant_Library/Tree_Black_Alder/Tree_Black_Alder_01/Tree_Black_Alder_01_B.Tree_Black_Alder_01_B", 4),
    ("/Game/Megaplant_Library/Tree_Black_Alder/Tree_Black_Alder_01/Tree_Black_Alder_01_C.Tree_Black_Alder_01_C", 4),
    ("/Game/Megaplant_Library/Tree_Black_Alder/Tree_Black_Alder_01/Tree_Black_Alder_01_D.Tree_Black_Alder_01_D", 5),
    ("/Game/Megaplant_Library/Tree_Ginkgo/Tree_Ginkgo_01/Tree_Ginkgo_01_A.Tree_Ginkgo_01_A", 4),
    ("/Game/Megaplant_Library/Tree_Ginkgo/Tree_Ginkgo_01/Tree_Ginkgo_01_B.Tree_Ginkgo_01_B", 4),
    ("/Game/Megaplant_Library/Tree_Ginkgo/Tree_Ginkgo_01/Tree_Ginkgo_01_C.Tree_Ginkgo_01_C", 3),
    ("/Game/Megaplant_Library/Tree_Ginkgo/Tree_Ginkgo_01/Tree_Ginkgo_01_D.Tree_Ginkgo_01_D", 2),
    ("/Game/Megaplant_Library/Tree_Yoshino_Cherry/Tree_Yoshino_Cherry_01/Tree_Yoshino_Cherry_01_A.Tree_Yoshino_Cherry_01_A", 3),
    ("/Game/Megaplant_Library/Tree_Yoshino_Cherry/Tree_Yoshino_Cherry_01/Tree_Yoshino_Cherry_01_B.Tree_Yoshino_Cherry_01_B", 2),
]

SNOW_WORLD_Z = 2000.0   # MW_SnowWorldPosition from MTL_MWAM_Landscape_IslandExample
TREELINE_Z = SNOW_WORLD_Z - 2000.0  # snow start - 20m = 0cm

def log(m):
    unreal.log("[ForestPCG] " + str(m))

# ---------- level ----------
if not unreal.EditorLevelLibrary.get_editor_world().get_path_name().startswith(LEVEL_PATH):
    ok = unreal.EditorLevelLibrary.load_level(LEVEL_PATH)
    log("load_level -> %s" % ok)

actors = unreal.EditorLevelLibrary.get_all_level_actors()
ps = None
landscape = None
for a in actors:
    if isinstance(a, unreal.PlayerStart):
        ps = a
    if a.get_class().get_name() == "Landscape":
        landscape = a
assert ps is not None, "no PlayerStart in level"
assert landscape is not None, "no Landscape in level"
psl = ps.get_actor_location()
PLAYERSTART_XY = (psl.x, psl.y)
log("playerstart=%s landscape=%s" % (psl, landscape.get_actor_label()))

# ---------- graph asset ----------
if unreal.EditorAssetLibrary.does_asset_exist(GRAPH_PATH):
    graph = unreal.load_asset(GRAPH_PATH)
    existing = list(graph.get_editor_property("nodes"))
    if existing:
        for nd in existing:
            graph.remove_node(nd)
    log("reusing graph, cleared %d nodes" % len(existing))
else:
    graph = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        GRAPH_NAME, PKG, unreal.PCGGraph, None)
    log("graph created")
assert graph, "graph creation failed"

def add_node(cls, label):
    res = graph.add_node_of_type(cls)
    if isinstance(res, tuple):
        node, settings = res[0], res[1]
    else:
        node, settings = res, None
    if settings is None:
        settings = node.get_editor_property("settings")
    log("node %-16s settings=%s" % (label, settings.get_class().get_name() if settings else None))
    return node, settings

def edge(a, pin_a, b, pin_b):
    r = graph.add_edge(a, pin_a, b, pin_b)
    log("edge [%s]->[%s] : %s" % (pin_a, pin_b, bool(r)))
    assert r, "edge failed: %s -> %s" % (pin_a, pin_b)
    return r

# ----- chain: landscape -> sampler -----
n_land, s_land = add_node(unreal.PCGGetLandscapeSettings, "landscape")

n_samp, s_samp = add_node(unreal.PCGSurfaceSamplerSettings, "sampler")
s_samp.set_editor_property("points_per_squared_meter", 0.015)
s_samp.set_editor_property("unbounded", True)
s_samp.set_editor_property("point_extents", unreal.Vector(360, 360, 150))
s_samp.set_editor_property("looseness", 1.2)
edge(n_land, "Out", n_samp, "Surface")

# slope filter: normal.z >= cos(30deg) = 0.866
n_ntd, s_ntd = add_node(unreal.PCGNormalToDensitySettings, "normal2dens")
s_ntd.set_editor_property("normal", unreal.Vector(0, 0, 1))
edge(n_samp, "Out", n_ntd, "In")
n_slope, s_slope = add_node(unreal.PCGDensityFilterSettings, "slopefilter")
s_slope.set_editor_property("lower_bound", 0.866)
s_slope.set_editor_property("upper_bound", 1.0)
edge(n_ntd, "Out", n_slope, "In")

# ----- masks: clearing around playerstart + everything above treeline -----
def make_mask_point(x, y, z, ex, ey, ez):
    pt = unreal.PCGPoint()
    pt.set_editor_property("transform", unreal.Transform(location=unreal.Vector(x, y, z)))
    pt.set_editor_property("density", 1.0)
    pt.set_editor_property("steepness", 1.0)
    pt.set_editor_property("bounds_min", unreal.Vector(-ex, -ey, -ez))
    pt.set_editor_property("bounds_max", unreal.Vector(ex, ey, ez))
    pt.set_editor_property("seed", 12345)
    return pt

clearing = make_mask_point(PLAYERSTART_XY[0], PLAYERSTART_XY[1], 147.0, 3000.0, 3000.0, 14000.0)
cap_top = 25000.0
cap_cz = (TREELINE_Z + cap_top) / 2.0
cap_ez = (cap_top - TREELINE_Z) / 2.0
treeline_cap = make_mask_point(0.0, 0.0, cap_cz, 60000.0, 60000.0, cap_ez)

n_mask, s_mask = add_node(unreal.PCGCreatePointsSettings, "masks")
s_mask.set_editor_property("points_to_create", [clearing, treeline_cap])
try:
    s_mask.set_editor_property("coordinate_space", unreal.PCGCoordinateSpace.WORLD)
except Exception as e:
    log("coordinate_space set failed: %s" % e)
log("masks: clearing xy=(%.0f,%.0f) r=30m, treeline z>=%.0f" % (PLAYERSTART_XY[0], PLAYERSTART_XY[1], TREELINE_Z))

n_diff, s_diff = add_node(unreal.PCGDifferenceSettings, "subtract")
edge(n_slope, "Out", n_diff, "Source")
edge(n_mask, "Out", n_diff, "Differences")

# ----- forest masses noise: PCGSpatialNoise already applies MAGIC_SCALE_FACTOR=0.0001 (1 unit = 100m) -----
n_noise, s_noise = add_node(unreal.PCGSpatialNoiseSettings, "clumpnoise")
s_noise.set_editor_property("mode", unreal.PCGSpatialNoiseMode.PERLIN2D)
s_noise.set_editor_property("iterations", 4)
s_noise.set_editor_property("contrast", 1.4)
sc = 10000.0 / 12000.0  # ~120m macro forest masses
s_noise.set_editor_property("transform", unreal.Transform(scale=unreal.Vector(sc, sc, 1.0)))
edge(n_diff, "Out", n_noise, "In")

# clump branch: density > 0.46, then ~36m glade cutout inside clumps
n_clump, s_clump = add_node(unreal.PCGDensityFilterSettings, "clumpfilter")
s_clump.set_editor_property("lower_bound", 0.46)
s_clump.set_editor_property("upper_bound", 1.0)
edge(n_noise, "Out", n_clump, "In")

n_glade_noise, s_glade_noise = add_node(unreal.PCGSpatialNoiseSettings, "gladenoise")
s_glade_noise.set_editor_property("mode", unreal.PCGSpatialNoiseMode.PERLIN2D)
s_glade_noise.set_editor_property("iterations", 2)
s_glade_noise.set_editor_property("contrast", 1.4)
gsc = 10000.0 / 3600.0  # ~36m glades
s_glade_noise.set_editor_property("transform", unreal.Transform(
    location=unreal.Vector(17300, 41900, 0),
    scale=unreal.Vector(gsc, gsc, 1.0)))
edge(n_clump, "Out", n_glade_noise, "In")

n_glade_filter, s_glade_filter = add_node(unreal.PCGDensityFilterSettings, "gladefilter")
s_glade_filter.set_editor_property("lower_bound", 0.30)
s_glade_filter.set_editor_property("upper_bound", 1.0)
edge(n_glade_noise, "Out", n_glade_filter, "In")

# lone-tree branch: outside clumps (density < 0.46), then uniform random 6%
n_outside, s_outside = add_node(unreal.PCGDensityFilterSettings, "outsidefilter")
s_outside.set_editor_property("lower_bound", 0.0)
s_outside.set_editor_property("upper_bound", 0.46)
edge(n_noise, "Out", n_outside, "In")

n_jitter, s_jitter = add_node(unreal.PCGAttributeNoiseSettings, "lonerandom")
s_jitter.set_editor_property("mode", unreal.PCGAttributeNoiseMode.SET)
s_jitter.set_editor_property("noise_min", 0.0)
s_jitter.set_editor_property("noise_max", 1.0)
edge(n_outside, "Out", n_jitter, "In")

n_lone, s_lone = add_node(unreal.PCGDensityFilterSettings, "lonefilter")
s_lone.set_editor_property("lower_bound", 0.94)
s_lone.set_editor_property("upper_bound", 1.0)
edge(n_jitter, "Out", n_lone, "In")

# union branches + self-prune before species splitting so crowns stay separated across species
n_union, s_union = add_node(unreal.PCGUnionSettings, "union")
edge(n_glade_filter, "Out", n_union, "In")
edge(n_lone, "Out", n_union, "In")

n_prune, s_prune = add_node(unreal.PCGSelfPruningSettings, "selfprune")
edge(n_union, "Out", n_prune, "In")

# ----- coherent multi-species grove partitioning (~55m groves) -----
n_sp_noise, s_sp_noise = add_node(unreal.PCGSpatialNoiseSettings, "speciesnoise")
s_sp_noise.set_editor_property("mode", unreal.PCGSpatialNoiseMode.PERLIN2D)
s_sp_noise.set_editor_property("iterations", 2)
s_sp_noise.set_editor_property("contrast", 1.8)
spsc = 10000.0 / 5500.0
s_sp_noise.set_editor_property("transform", unreal.Transform(
    location=unreal.Vector(83100, -29400, 0),
    scale=unreal.Vector(spsc, spsc, 1.0)))
edge(n_prune, "Out", n_sp_noise, "In")

n_sp_fuzz, s_sp_fuzz = add_node(unreal.PCGAttributeNoiseSettings, "speciesfuzz")
s_sp_fuzz.set_editor_property("mode", unreal.PCGAttributeNoiseMode.ADD)
s_sp_fuzz.set_editor_property("noise_min", -0.14)
s_sp_fuzz.set_editor_property("noise_max", 0.14)
s_sp_fuzz.set_editor_property("clamp_result", True)
edge(n_sp_noise, "Out", n_sp_fuzz, "In")

n_fir_filter, s_fir_filter = add_node(unreal.PCGDensityFilterSettings, "firfilter")
s_fir_filter.set_editor_property("lower_bound", 0.0)
s_fir_filter.set_editor_property("upper_bound", 0.34)
edge(n_sp_fuzz, "Out", n_fir_filter, "In")

n_xform, s_xform = add_node(unreal.PCGTransformPointsSettings, "transform")
s_xform.set_editor_property("rotation_min", unreal.Rotator(-3.0, 0.0, -3.0))
s_xform.set_editor_property("rotation_max", unreal.Rotator(3.0, 360.0, 3.0))
s_xform.set_editor_property("absolute_rotation", True)
s_xform.set_editor_property("scale_min", unreal.Vector(1.1, 1.1, 1.1))
s_xform.set_editor_property("scale_max", unreal.Vector(1.8, 1.8, 1.8))
s_xform.set_editor_property("uniform_scale", True)
s_xform.set_editor_property("absolute_scale", True)
s_xform.set_editor_property("offset_min", unreal.Vector(0, 0, -30))
s_xform.set_editor_property("offset_max", unreal.Vector(0, 0, -30))
edge(n_fir_filter, "Out", n_xform, "In")

# ---------- mesh descriptor helper ----------
def make_entry(mesh_path, weight):
    entry = unreal.PCGMeshSelectorWeightedEntry()
    desc = unreal.PCGSoftISMComponentDescriptor()
    try:
        desc.set_editor_property("static_mesh", unreal.load_asset(mesh_path))
    except Exception as e:
        log("static_mesh err: %s" % e)
    desc.set_editor_property("cast_shadow", True)
    try:
        desc.set_editor_property("world_position_offset_disable_distance", 6000)
    except Exception as e:
        log("wpo dist err: %s" % e)
    try:
        bi = desc.get_editor_property("body_instance")
        bi.set_editor_property("collision_enabled", unreal.CollisionEnabled.QUERY_ONLY)
        bi.set_editor_property("object_type", unreal.CollisionChannel.ECC_WORLD_STATIC)
        ignore = unreal.CollisionResponseType.ECR_IGNORE
        channels = ["WorldStatic", "WorldDynamic", "PhysicsBody", "Vehicle",
                    "Camera", "Visibility", "Destructible"]
        arr = []
        for ch in channels:
            rc = unreal.ResponseChannel()
            rc.set_editor_property("channel", ch)
            rc.set_editor_property("response", ignore)
            arr.append(rc)
        rcv = unreal.ResponseChannel()
        rcv.set_editor_property("channel", "Pawn")
        rcv.set_editor_property("response", unreal.CollisionResponseType.ECR_BLOCK)
        arr.append(rcv)
        cr = unreal.CollisionResponse()
        cr.set_editor_property("response_array", arr)
        bi.set_editor_property("collision_responses", cr)
        desc.set_editor_property("body_instance", bi)
    except Exception as e:
        log("body_instance err: %s" % e)
    entry.set_editor_property("descriptor", desc)
    entry.set_editor_property("weight", weight)
    return entry

def make_spawner(label, mesh_paths, weight=1):
    n_sp, s_sp = add_node(unreal.PCGStaticMeshSpawnerSettings, label)
    s_sp.set_editor_property("synchronous_load", True)
    s_sp.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted)
    sel = s_sp.get_editor_property("mesh_selector_parameters")
    log("%s selector=%s" % (label, sel.get_class().get_name() if sel else None))
    entries = [make_entry(p, weight) for p in mesh_paths]
    try:
        sel.set_editor_property("mesh_entries", entries)
        log("%s mesh_entries set: %d" % (label, len(entries)))
    except Exception as e:
        log("%s mesh_entries err: %s" % (label, e))
    return n_sp, s_sp

n_spawn, s_spawn = make_spawner("firspawner", TREES)
edge(n_xform, "Out", n_spawn, "In")

# ---------- Megaplant skinned mesh branches ----------
def make_skinned_branch(prefix, weighted_paths, low_d, high_d, scale_min, scale_max):
    n_flt, s_flt = add_node(unreal.PCGDensityFilterSettings, prefix + "_filter")
    s_flt.set_editor_property("lower_bound", low_d)
    s_flt.set_editor_property("upper_bound", high_d)
    edge(n_sp_fuzz, "Out", n_flt, "In")

    n_match, s_match = add_node(unreal.PCGPointMatchAndSetSettings, prefix + "_match")
    s_match.set_editor_property("set_target_type", unreal.PCGMetadataTypes.SOFT_OBJECT_PATH)
    s_match.set_match_and_set_type(unreal.PCGMatchAndSetWeighted)
    target_sel = unreal.PCGAttributePropertyOutputSelector()
    target_sel.import_text("PCGBegin(MeshPath)PCGEnd")
    s_match.set_editor_property("set_target", target_sel)
    w_inst = s_match.get_editor_property("match_and_set_instance")
    entries = []
    for obj_path, weight in weighted_paths:
        e = unreal.PCGMatchAndSetWeightedEntry()
        val = unreal.PCGMetadataTypesConstantStruct()
        val.set_editor_property("type", unreal.PCGMetadataTypes.SOFT_OBJECT_PATH)
        val.set_editor_property("soft_object_path_value", unreal.SoftObjectPath(obj_path))
        e.set_editor_property("value", val)
        e.set_editor_property("weight", weight)
        entries.append(e)
    w_inst.set_editor_property("entries", entries)
    edge(n_flt, "Out", n_match, "In")

    n_xf, s_xf = add_node(unreal.PCGTransformPointsSettings, prefix + "_xform")
    s_xf.set_editor_property("rotation_min", unreal.Rotator(-2.5, 0.0, -2.5))
    s_xf.set_editor_property("rotation_max", unreal.Rotator(2.5, 360.0, 2.5))
    s_xf.set_editor_property("absolute_rotation", True)
    s_xf.set_editor_property("scale_min", unreal.Vector(scale_min, scale_min, scale_min))
    s_xf.set_editor_property("scale_max", unreal.Vector(scale_max, scale_max, scale_max))
    s_xf.set_editor_property("uniform_scale", True)
    s_xf.set_editor_property("absolute_scale", True)
    s_xf.set_editor_property("offset_min", unreal.Vector(0, 0, -15))
    s_xf.set_editor_property("offset_max", unreal.Vector(0, 0, -15))
    edge(n_match, "Out", n_xf, "In")

    n_sp, s_sp = add_node(unreal.PCGSkinnedMeshSpawnerSettings, prefix + "_spawn")
    s_sp.set_editor_property("synchronous_load", True)
    ssel = s_sp.get_editor_property("mesh_selector_parameters")
    in_sel = unreal.PCGAttributePropertyInputSelector()
    in_sel.import_text("PCGBegin(MeshPath)PCGEnd")
    ssel.set_editor_property("mesh_attribute", in_sel)
    td = ssel.get_editor_property("template_descriptor")
    td.set_editor_property("cast_shadow", True)
    bi = td.get_editor_property("body_instance")
    bi.set_editor_property("collision_enabled", unreal.CollisionEnabled.NO_COLLISION)
    td.set_editor_property("body_instance", bi)
    ssel.set_editor_property("template_descriptor", td)
    edge(n_xf, "Out", n_sp, "In")

make_skinned_branch("conifer", MEGAPLANT_CONIFERS, 0.3401, 0.72, 0.85, 1.18)
make_skinned_branch("broadleaf", MEGAPLANT_BROADLEAF, 0.7201, 1.0, 0.90, 1.25)

# ---------- giants chain ----------
n_sampg, s_sampg = add_node(unreal.PCGSurfaceSamplerSettings, "giantsampler")
s_sampg.set_editor_property("points_per_squared_meter", 0.000025)
s_sampg.set_editor_property("unbounded", True)
s_sampg.set_editor_property("point_extents", unreal.Vector(3500, 3500, 500))
s_sampg.set_editor_property("looseness", 1.0)
edge(n_land, "Out", n_sampg, "Surface")

n_ntdg, s_ntdg = add_node(unreal.PCGNormalToDensitySettings, "giantnormal")
s_ntdg.set_editor_property("normal", unreal.Vector(0, 0, 1))
edge(n_sampg, "Out", n_ntdg, "In")
n_slopeg, s_slopeg = add_node(unreal.PCGDensityFilterSettings, "giantslope")
s_slopeg.set_editor_property("lower_bound", 0.9397)  # cos(20deg)
s_slopeg.set_editor_property("upper_bound", 1.0)
edge(n_ntdg, "Out", n_slopeg, "In")

n_diffg, s_diffg = add_node(unreal.PCGDifferenceSettings, "giantsubtract")
edge(n_slopeg, "Out", n_diffg, "Source")
edge(n_mask, "Out", n_diffg, "Differences")

n_pruneg, s_pruneg = add_node(unreal.PCGSelfPruningSettings, "giantprune")
edge(n_diffg, "Out", n_pruneg, "In")

n_xformg, s_xformg = add_node(unreal.PCGTransformPointsSettings, "gianttransform")
s_xformg.set_editor_property("rotation_min", unreal.Rotator(-3.0, 0.0, -3.0))
s_xformg.set_editor_property("rotation_max", unreal.Rotator(3.0, 360.0, 3.0))
s_xformg.set_editor_property("absolute_rotation", True)
s_xformg.set_editor_property("scale_min", unreal.Vector(2.4, 2.4, 2.4))
s_xformg.set_editor_property("scale_max", unreal.Vector(3.0, 3.0, 3.0))
s_xformg.set_editor_property("uniform_scale", True)
s_xformg.set_editor_property("absolute_scale", True)
s_xformg.set_editor_property("offset_min", unreal.Vector(0, 0, -30))
s_xformg.set_editor_property("offset_max", unreal.Vector(0, 0, -30))
edge(n_pruneg, "Out", n_xformg, "In")

n_spawng, s_spawng = make_spawner("giantspawner", GIANT_TREES)
edge(n_xformg, "Out", n_spawng, "In")

graph_file = PROJECT_ROOT / "Content/Recycle/PCG/PCG_RecycleForest.uasset"
if graph_file.exists():
    graph_file.chmod(graph_file.stat().st_mode | stat.S_IWRITE)
assert unreal.EditorAssetLibrary.save_asset(GRAPH_PATH), "save_asset PCG_RecycleForest failed"
log("graph saved")

# ---------- volume ----------
volume = None
for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if isinstance(a, unreal.PCGVolume) and a.get_actor_label() == VOLUME_LABEL:
        volume = a
        log("reusing existing volume")
if volume is None:
    volume = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.PCGVolume, unreal.Vector(0, 0, 147), unreal.Rotator())
    volume.set_actor_label(VOLUME_LABEL)
    log("volume spawned")
volume.set_actor_location(unreal.Vector(0, 0, 147), False, False)

sized = False
for comp in volume.get_components_by_class(unreal.BoxComponent):
    comp.set_box_extent(unreal.Vector(51000, 51000, 20000))
    sized = True
    log("box extent set on %s" % comp.get_name())
# never scale the volume actor: it distorts the execution space (noise wavelengths);
# sampling is unbounded anyway so the volume extent does not matter
volume.set_actor_scale3d(unreal.Vector(1, 1, 1))

pc = None
for comp in volume.get_components_by_class(unreal.PCGComponent):
    pc = comp
assert pc, "no PCGComponent"
pc.set_graph(graph)
pc.set_editor_property("generation_trigger", unreal.PCGComponentGenerationTrigger.GENERATE_ON_DEMAND)
log("graph assigned, trigger=OnDemand")

try:
    pc.cleanup_local(True)
except Exception as e:
    log("cleanup err: %s" % e)
pc.generate_local(True)
log("generate_local called - generation async; run wait/save step next")
