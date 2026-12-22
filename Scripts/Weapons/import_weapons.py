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
PALETTE = json.loads((PROJECT_ROOT / "Art/Weapons/weapon_palette.json").read_text(encoding="utf-8"))["materials"]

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


def _param_nodes(mat, x0):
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
    output(base, mp.MP_BASE_COLOR)
    output(sca("Metallic", 0.0, -240), mp.MP_METALLIC)
    output(sca("Roughness", 0.5, -120), mp.MP_ROUGHNESS)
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


def build_instances(masters):
    result = {}
    for name, f in PALETTE.items():
        parent = masters["glass"] if f["alpha"] < 1.0 else masters["pbr"]
        mi = asset(MAT_PKG, "MI_Wep_" + name, ue.MaterialInstanceConstant,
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


def main():
    masters = build_masters()
    materials = build_instances(masters)
    y_votes = []
    total_tris = 0
    for wdir in sorted(p for p in SAVED.iterdir() if p.is_dir()):
        report = json.loads((wdir / "report.json").read_text(encoding="utf-8"))
        wid = report["weapon"]
        package = f"{PKG}/{wid}"
        for part_name, info in report["parts"].items():
            mesh, slots = import_part(package, f"SM_{wid}_{part_name}",
                                      wdir / info["fbx"], materials)
            assert set(slots) == set(info["materials"]), \
                f"{wid}/{part_name}: slots {sorted(slots)} != report {info['materials']}"
            b = mesh.get_bounding_box()
            exp = info["bounds_ue_cm_expected"]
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
    assert y_votes, "no asymmetric parts to verify the Y axis map"
    mirrored = sum(y_votes) > 0
    assert mirrored, "Y axis map flipped vs anchors.json convention (UE=(x,-y,z)) -- update anchors!"
    ue.log(f"[Weapons] AXISMAP Blender +Y -> UE -Y (mirrored, matches anchors.json; "
           f"{sum(1 for v in y_votes if v > 0)}/{len(y_votes)} parts agree)")
    ue.log(f"[Weapons] ALL PASS: {total_tris} tris across Saved/Weapons")


main()
