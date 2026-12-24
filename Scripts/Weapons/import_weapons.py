"""UE Python commandlet: import Saved/Weapons/<Id>/SM_*.fbx into
/Game/Weapons/Generated/<Id>/, bind shared MI_Wep_* materials by slot name,
and verify bounds + the Blender->UE axis map against report.json.

Run (from project root, after Scripts/Weapons/build_weapons.ps1):
  UnrealEditor-Cmd.exe EbbingRainbow.uproject -run=pythonscript \
    -script=Scripts/Weapons/import_weapons.py -AllowCommandletRendering -unattended -nosplash -nop4

Material masters M_Wep_PBR / M_Wep_Glass live in /Game/Weapons/Generated/Materials.
Palette source of truth: Art/Weapons/weapon_palette.json (shared with Blender).
"""
from __future__ import annotations

import csv
import json
import stat
import sys
from pathlib import Path

import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / "Common"),
                str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT

PKG = "/Game/Weapons/Generated"
MAT_PKG = PKG + "/Materials"
SAVED = PROJECT_ROOT / "Saved/Weapons"
ART = PROJECT_ROOT / "Art/Weapons"

lib = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mp = ue.MaterialProperty


def writable(path: str, ext=".uasset") -> None:
    local = PROJECT_ROOT / "Content" / (path.removeprefix("/Game/") + ext)
    if local.exists():
        local.chmod(local.stat().st_mode | stat.S_IWRITE)


def asset(pkg: str, name: str, cls, factory):
    path = f"{pkg}/{name}"
    writable(path)
    obj = ue.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(name, pkg, cls, factory)
    assert isinstance(obj, cls), path
    return obj


def _param_nodes(mat, x0, grain=None, normal=None):
    def node(cls, x, y, **params):
        expr = mel.create_material_expression(mat, cls, x, y)
        for k, v in params.items():
            expr.set_editor_property(k, v)
        return expr

    def vec(name, default, y):
        d = tuple(default)
        return node(ue.MaterialExpressionVectorParameter, x0, y,
                    parameter_name=name,
                    default_value=ue.LinearColor(*(d if len(d) == 4 else (*d, 1))))

    def sca(name, default, y):
        return node(ue.MaterialExpressionScalarParameter, x0, y,
                    parameter_name=name, default_value=default)

    def wire(src, dst, pin=""):
        assert mel.connect_material_expressions(src, "", dst, pin), pin

    def output(src, prop, pin=""):
        assert mel.connect_material_property(src, pin, prop), prop

    base = vec("BaseColor", (0.5, 0.5, 0.5, 1), -420)
    rough = sca("Roughness", 0.5, -120)
    if grain:
        # Periodic grain uses the authored 10 cm local UV tile, including in orbit.
        sample = node(ue.MaterialExpressionTextureSample, x0-320, -830,
                      texture=grain, sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
        variation = node(ue.MaterialExpressionMultiply, x0, -740,
                         const_b=0.64)
        assert mel.connect_material_expressions(sample, "R", variation, "A")
        tint = node(ue.MaterialExpressionAdd, x0+200, -740, const_b=0.68)
        wire(variation, tint, "A")
        def modulate(value, y):
            mul = node(ue.MaterialExpressionMultiply, x0+440, y)
            wire(value, mul, "A")
            wire(tint, mul, "B")
            return mul
        base = modulate(base, -420)
        rough = modulate(rough, -120)
        normal_sample = node(ue.MaterialExpressionTextureSample, x0+410, 380,
                             texture=normal, sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        output(normal_sample, mp.MP_NORMAL)
    output(base, mp.MP_BASE_COLOR)
    output(sca("Metallic", 0.0, -240), mp.MP_METALLIC)
    output(rough, mp.MP_ROUGHNESS)
    glow = vec("EmissiveColor", (0, 0, 0, 1), 20)
    inten = sca("EmissiveIntensity", 0.0, 150)
    mul = node(ue.MaterialExpressionMultiply, x0 + 320, 60)
    wire(glow, mul, "A")
    wire(inten, mul, "B")
    output(mul, mp.MP_EMISSIVE_COLOR, "")
    return output, sca


def build_masters():
    pbr = asset(MAT_PKG, "M_Wep_PBR", ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(pbr)
    pbr.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    pbr.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    _param_nodes(pbr, -900)
    errors = mel.recompile_material(pbr)
    assert not errors, errors
    assert lib.save_loaded_asset(pbr, only_if_is_dirty=False)

    glass = asset(MAT_PKG, "M_Wep_Glass", ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(glass)
    glass.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    glass.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    glass.set_editor_property("two_sided", True)
    output, sca = _param_nodes(glass, -900)
    output(sca("Opacity", 0.45, 320), mp.MP_OPACITY)
    errors = mel.recompile_material(glass)
    assert not errors, errors
    assert lib.save_loaded_asset(glass, only_if_is_dirty=False)
    return {"pbr": pbr, "glass": glass}


def build_instances(masters, palette, package):
    result = {}
    for name, f in palette.items():
        parent = masters["glass"] if f["alpha"] < 1.0 else masters["pbr"]
        mi = asset(package, "MI_Wep_" + name, ue.MaterialInstanceConstant,
                   ue.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, parent)
        mel.set_material_instance_vector_parameter_value(
            mi, "BaseColor", ue.LinearColor(*f["color"], 1))
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", float(f["metallic"]))
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", float(f["roughness"]))
        mel.set_material_instance_vector_parameter_value(
            mi, "EmissiveColor", ue.LinearColor(*f["emission"], 1))
        mel.set_material_instance_scalar_parameter_value(
            mi, "EmissiveIntensity", float(f["emission_strength"]))
        if f["alpha"] < 1.0:
            mel.set_material_instance_scalar_parameter_value(mi, "Opacity", float(f["alpha"]))
        mel.update_material_instance(mi)
        assert lib.save_loaded_asset(mi, only_if_is_dirty=False), name
        result[name] = mi
    return result


def import_part(package, name, fbx, materials):
    writable(f"{package}/{name}")
    task = ue.AssetImportTask()
    task.filename = str(fbx)
    task.destination_path, task.destination_name = package, name
    task.automated = task.replace_existing = task.replace_existing_settings = True
    task.save = False
    ui = ue.FbxImportUI()
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
    ui.import_mesh = True
    ui.import_as_skeletal = ui.import_animations = ui.import_materials = ui.import_textures = False
    data = ui.static_mesh_import_data
    data.combine_meshes = data.convert_scene = data.convert_scene_unit = True
    data.generate_lightmap_u_vs = data.auto_generate_collision = False
    data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    task.options = ui
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    flag = "Interchange.FeatureFlags.Import.FBX"
    old = ue.SystemLibrary.get_console_variable_bool_value(flag)
    ue.SystemLibrary.execute_console_command(world, flag + " 0")
    try:
        tools.import_asset_tasks([task])
    finally:
        ue.SystemLibrary.execute_console_command(world, flag + (" 1" if old else " 0"))
    mesh, = [o for o in task.get_objects() if isinstance(o, ue.StaticMesh)]
    assert mesh.get_name() == name, (mesh.get_name(), name)
    slots = [str(s.get_editor_property("material_slot_name"))
             for s in mesh.get_editor_property("static_materials")]
    assert set(slots) <= set(materials), f"{name}: unbound slots {set(slots) - set(materials)}"
    for i, slot in enumerate(slots):
        mesh.set_material(i, materials[slot])
        assert mesh.get_material(i) == materials[slot]
    body = mesh.get_editor_property("body_setup")
    body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert lib.save_loaded_asset(mesh, only_if_is_dirty=False), name
    return mesh, slots


def cast_texture(package, name, compression):
    task = ue.AssetImportTask()
    task.filename = str(ART / (name + ".tga"))
    task.destination_path = package
    task.automated = task.replace_existing = True
    writable(package + "/" + name)
    tools.import_asset_tasks([task])
    grain, = [o for o in task.get_objects() if isinstance(o, ue.Texture2D)]
    grain.set_editor_property("srgb", False)
    grain.set_editor_property("compression_settings", compression)
    assert lib.save_loaded_asset(grain, only_if_is_dirty=False)
    return grain


def gnomon_flow(package):
    # All three meshes share the grip origin. A wavefront crosses branch
    # junctions without a UV seam, including across the cheek/body boundary.
    mat = asset(package, "M_GnomonFlow", ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    pos = mel.create_material_expression(mat, ue.MaterialExpressionLocalPosition, -850, 0)
    pos.set_editor_property("local_origin", ue.LocalPositionOrigin.PRIMITIVE)
    time = mel.create_material_expression(mat, ue.MaterialExpressionTime, -850, 200)
    expr = mel.create_material_expression(mat, ue.MaterialExpressionCustom, -440, 0)
    expr.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
    expr.set_editor_property("description", "Ion pulse toward muzzle")
    expr.set_editor_property("code", """
        float phase = frac(Seconds * 1.25 - LocalCm.x / 42.0);
        float d = phase - 0.18;
        float head = exp2(-480.0 * d * d);
        float tail = exp2(-36.0 * (d - 0.12) * (d - 0.12));
        // Keep the aiming dots and rear sight at constant luminance.
        if (abs(LocalCm.x - 6.3) < 0.2 && abs(LocalCm.z - 17.0) < 0.2 ||
            LocalCm.x < -5.0 && LocalCm.z > 13.6)
            return float3(0.13, 4.06, 5.2);
        return float3(0.014, 0.56, 0.85) + float3(0.12, 4.6, 6.0) * tail
             + float3(8.0, 15.0, 13.0) * head;
    """)
    sources = {"LocalCm": pos, "Seconds": time}
    pins = []
    for name in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    expr.set_editor_property("inputs", pins)
    for name, source in sources.items():
        assert mel.connect_material_expressions(source, "", expr, name)
    assert mel.connect_material_property(expr, "", mp.MP_EMISSIVE_COLOR)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    return mat


def reliquary_materials():
    package = PKG + "/ReliquaryMaterials"
    grain = cast_texture(package, "T_CastGrain", ue.TextureCompressionSettings.TC_MASKS)
    normal = cast_texture(package, "T_CastGrain_N", ue.TextureCompressionSettings.TC_NORMALMAP)
    pbr = asset(package, "M_ReliquaryCast", ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(pbr)
    _param_nodes(pbr, -900, grain, normal)
    errors = mel.recompile_material(pbr)
    assert not errors, errors
    assert lib.save_loaded_asset(pbr, only_if_is_dirty=False)
    glass = ue.load_asset(MAT_PKG + "/M_Wep_Glass")
    assert glass and glass.get_editor_property("blend_mode") == ue.BlendMode.BLEND_TRANSLUCENT
    palette = json.loads((ART / "reliquary_palette.json").read_text(encoding="utf-8"))["materials"]
    return build_instances({"pbr": pbr, "glass": glass}, palette, package)


def save_catalog():
    # Shipping loads the cooked table. Validate all soft references before saving it.
    source = PROJECT_ROOT / "Content/Weapons/Data/DT_Weapons.csv"
    with source.open(encoding="utf-8-sig", newline="") as f:
        rows = list(csv.DictReader(f))
    for row in rows:
        report = SAVED / row["---"] / "anchors.json"
        if report.is_file() and row["---"] in ("Fifth_Censer", "Fifth_Vesper", "Fifth_Gnomon"):
            muzzle = json.loads(report.read_text(encoding="utf-8"))["anchors_ue_cm"]["Muzzle"]
            assert muzzle == [float(row["Muzzle" + axis]) for axis in "XYZ"], row["---"]
        for path in row["MeshPaths"].split(";"):
            assert lib.does_asset_exist(path.split(".")[0]), path
    writable("/Game/Weapons/Data/DT_Weapons")
    factory = ue.CSVImportFactory()
    settings = ue.CSVImportSettings()
    settings.import_row_struct = ue.ERWeaponRow.static_struct()
    factory.automated_import_settings = settings
    task = ue.AssetImportTask()
    task.filename = str(source)
    task.destination_path = "/Game/Weapons/Data"
    task.destination_name = "DT_Weapons"
    task.automated = task.replace_existing = True
    task.factory = factory
    tools.import_asset_tasks([task])
    table, = [o for o in task.get_objects() if isinstance(o, ue.DataTable)]
    names = ue.DataTableFunctionLibrary.get_data_table_row_names(table)
    assert set(map(str, names)) == {r["---"] for r in rows}
    assert lib.save_loaded_asset(table, only_if_is_dirty=False)
    ue.log(f"[Weapons] cooked catalog source PASS ({len(rows)} weapons)")


def main():
    if "--catalog-only" in sys.argv:
        save_catalog()
        return
    only = sys.argv[sys.argv.index("--only")+1] if "--only" in sys.argv else None
    sets = {}
    y_votes = []
    total_tris = 0
    recipes = sorted((ART / "Recipes").glob("*.json"))
    for recipe in recipes:
        if only and recipe.stem != only:
            continue
        wdir = SAVED / recipe.stem
        report = json.loads((wdir / "report.json").read_text(encoding="utf-8"))
        wid = report["weapon"]
        assert recipe.stem == wid
        is_fifth = report.get("template") == "reliquary"
        if is_fifth not in sets:
            if is_fifth:
                sets[True] = reliquary_materials()
            else:
                palette = json.loads((ART / "weapon_palette.json").read_text(encoding="utf-8"))["materials"]
                sets[False] = build_instances(build_masters(), palette, MAT_PKG)
        materials = sets[is_fifth]
        if wid == "Fifth_Gnomon":
            materials = dict(materials, Ion=gnomon_flow(PKG + "/ReliquaryMaterials"))
        package = f"{PKG}/{wid}"
        for part_name, info in report["parts"].items():
            mesh, slots = import_part(package, f"SM_{wid}_{part_name}",
                                      wdir / info["fbx"], materials)
            # FBX reimport keeps old material slots for component overrides.
            # Validate every section actually rendered, including on reimports.
            # The commandlet has no live StaticMeshEditorSubsystem. Its read-only
            # query only uses the mesh argument, so use the class default object.
            editor = ue.get_default_object(ue.StaticMeshEditorSubsystem)
            indices = [editor.get_lod_material_slot(mesh, 0, i)
                       for i in range(mesh.get_num_sections(0))]
            assert all(0 <= i < len(slots) for i in indices), (wid, part_name, indices)
            used = {slots[i] for i in indices}
            assert used == set(info["materials"]), \
                f"{wid}/{part_name}: sections {sorted(used)} != report {info['materials']}"
            b = mesh.get_bounding_box()
            exp = info["bounds_ue_cm_expected"]
            if is_fifth:
                for end in ("min", "max"):
                    got = getattr(b, end)
                    assert max(abs(a-e) for a, e in zip((got.x, got.y, got.z), exp[end])) < .05, (wid, part_name, got, exp)
            dx = abs((b.max.x - b.min.x) - (exp["max"][0] - exp["min"][0]))
            dz = abs((b.max.z - b.min.z) - (exp["max"][2] - exp["min"][2]))
            assert dx < 2.0 and dz < 2.0, f"{wid}/{part_name}: bounds drift dx={dx:.2f} dz={dz:.2f}"
            cen_ue_y = (b.max.y + b.min.y) / 2
            cen_exp_y = (exp["max"][1] + exp["min"][1]) / 2
            if abs(cen_exp_y) > 0.5:
                # +1 = actual UE centre agrees with the documented mirrored
                # expectation (UE = (x, -y, z)); -1 = it landed on the far side.
                y_votes.append(1 if cen_ue_y * cen_exp_y > 0 else -1)
            ue.log(f"[Weapons] {wid}/{part_name}: bounds X[{b.min.x:.1f},{b.max.x:.1f}] "
                   f"Y[{b.min.y:.1f},{b.max.y:.1f}] Z[{b.min.z:.1f},{b.max.z:.1f}] "
                   f"slots={slots} expected_cenY={cen_exp_y:.1f}")
        total_tris += report["total_triangles"]
        ue.log(f"[Weapons] {wid}: import PASS ({report['total_triangles']} tris)")
    assert total_tris, "no weapons imported"
    assert y_votes or only, "no asymmetric parts to verify the Y axis map"
    mirrored = not y_votes or sum(y_votes) > 0
    assert mirrored, "Y axis map flipped vs anchors.json convention (UE=(x,-y,z)) -- update anchors!"
    ue.log(f"[Weapons] AXISMAP Blender +Y -> UE -Y (mirrored, matches anchors.json; "
           f"{sum(1 for v in y_votes if v > 0)}/{len(y_votes)} parts agree)")
    save_catalog()
    ue.log(f"[Weapons] ALL PASS: {total_tris} tris across Saved/Weapons")


main()
