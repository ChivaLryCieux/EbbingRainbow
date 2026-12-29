"""Import the Blender Queen parts + create Arena/Queen material instances.

Run with the Python plugin (editor MCP or UnrealEditor-Cmd -run=pythonscript):
    python -m steeragents py Scripts/Arena/import_arena_assets.py
Outputs:
    /Game/Arena/Materials/{M_Arena_PBR,M_Arena_Additive,MI_Arena_*,MI_Queen_*}
    /Game/Arena/Queen/SM_Queen_* (all meshes listed in Saved/Arena/Queen/report.json)
"""
from __future__ import annotations

import json
import stat
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

QUEEN_PKG = "/Game/Arena/Queen"
MAT_PKG = "/Game/Arena/Materials"
SAVED = PROJECT_ROOT / "Saved/Arena/Queen"
QUEEN_PALETTE = json.loads((PROJECT_ROOT / "Art/Arena/Queen/queen_palette.json").read_text(encoding="utf-8"))["materials"]
ARENA_PALETTE = json.loads((PROJECT_ROOT / "Art/Arena/arena_palette.json").read_text(encoding="utf-8"))["materials"]

lib = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mp = ue.MaterialProperty


def writable(path: str, ext: str = ".uasset") -> None:
    local = PROJECT_ROOT / "Content" / (path.removeprefix("/Game/") + ext)
    if local.exists():
        local.chmod(local.stat().st_mode | stat.S_IWRITE)


def asset(pkg: str, name: str, cls, factory):
    path = f"{pkg}/{name}"
    writable(path)
    obj = ue.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(name, pkg, cls, factory)
    assert isinstance(obj, cls), f"{path} wrong class/load failure: {obj!r}"
    return obj


def node(mat, cls, x, y, **props):
    expr = mel.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        expr.set_editor_property(k, v)
    return expr


def wire(src, src_pin, dst, dst_pin):
    ok = mel.connect_material_expressions(src, src_pin, dst, dst_pin)
    assert ok, f"connect_material_expressions failed pins=({src_pin!r},{dst_pin!r})"


def output(src, src_pin, prop):
    ok = mel.connect_material_property(src, src_pin, prop)
    assert ok, f"connect_material_property failed {prop} {src_pin!r}"


def build_masters():
    pbr_path = f"{MAT_PKG}/M_Arena_PBR"
    add_path = f"{MAT_PKG}/M_Arena_Additive"
    if lib.does_asset_exist(pbr_path) and lib.does_asset_exist(add_path):
        # DeleteAllMaterialExpressions() asserts (!IsRooted) on an already
        # loaded/referenced material in UE 5.9, so re-imports update the
        # existing masters in place instead of rebuilding their graphs.
        pbr = ue.load_asset(pbr_path)
        add = ue.load_asset(add_path)
        pbr.set_editor_property("used_with_instanced_static_meshes", True)
        errors = mel.recompile_material(pbr)
        assert not errors, f"M_Arena_PBR compile errors: {errors}"
        errors = mel.recompile_material(add)
        assert not errors, f"M_Arena_Additive compile errors: {errors}"
        assert lib.save_loaded_asset(pbr, only_if_is_dirty=False)
        assert lib.save_loaded_asset(add, only_if_is_dirty=False)
        return pbr, add

    # ---- Opaque parameterised PBR master ------------------------------------------------
    pbr = asset(MAT_PKG, "M_Arena_PBR", ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(pbr)
    pbr.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    pbr.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    # Runtime chamber and editor preview draw architecture as InstancedStaticMeshComponents.
    # The usage flag must be authored into the master material for cooked builds.
    pbr.set_editor_property("used_with_instanced_static_meshes", True)
    base = node(pbr, ue.MaterialExpressionVectorParameter, -820, -360,
                parameter_name="BaseColor", default_value=ue.LinearColor(0.2, 0.2, 0.2, 1.0))
    output(base, "", mp.MP_BASE_COLOR)
    output(node(pbr, ue.MaterialExpressionScalarParameter, -820, -120,
                parameter_name="Metallic", default_value=0.0), "", mp.MP_METALLIC)
    output(node(pbr, ue.MaterialExpressionScalarParameter, -820, 20,
                parameter_name="Roughness", default_value=0.5), "", mp.MP_ROUGHNESS)
    emissive = node(pbr, ue.MaterialExpressionVectorParameter, -820, 160,
                    parameter_name="EmissiveColor", default_value=ue.LinearColor(0.0, 0.0, 0.0, 1.0))
    intensity = node(pbr, ue.MaterialExpressionScalarParameter, -820, 400,
                     parameter_name="EmissiveIntensity", default_value=0.0)
    mul = node(pbr, ue.MaterialExpressionMultiply, -420, 250)
    wire(emissive, "", mul, "A")
    wire(intensity, "", mul, "B")
    output(mul, "", mp.MP_EMISSIVE_COLOR)
    errors = mel.recompile_material(pbr)
    assert not errors, f"M_Arena_PBR compile errors: {errors}"
    assert lib.save_loaded_asset(pbr, only_if_is_dirty=False)

    # ---- Additive translucent master for laser/markers/shock rings ---------------------
    add = asset(MAT_PKG, "M_Arena_Additive", ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(add)
    add.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
    add.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    add.set_editor_property("two_sided", True)
    color = node(add, ue.MaterialExpressionVectorParameter, -1020, -180,
                 parameter_name="Color", default_value=ue.LinearColor(1.0, 0.3, 0.05, 1.0))
    power = node(add, ue.MaterialExpressionScalarParameter, -1020, 60,
                 parameter_name="Intensity", default_value=1.0)
    opacity = node(add, ue.MaterialExpressionScalarParameter, -1020, 190,
                   parameter_name="Opacity", default_value=1.0)
    mul1 = node(add, ue.MaterialExpressionMultiply, -700, -80)
    wire(color, "", mul1, "A")
    wire(power, "", mul1, "B")
    mul2 = node(add, ue.MaterialExpressionMultiply, -490, 40)
    wire(mul1, "", mul2, "A")
    wire(opacity, "", mul2, "B")
    output(mul2, "", mp.MP_EMISSIVE_COLOR)
    output(opacity, "", mp.MP_OPACITY)
    errors = mel.recompile_material(add)
    assert not errors, f"M_Arena_Additive compile errors: {errors}"
    assert lib.save_loaded_asset(add, only_if_is_dirty=False)
    return pbr, add


def make_instance(prefix: str, name: str, parent, f: dict):
    mi = asset(MAT_PKG, prefix + name, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_vector_parameter_value(mi, "BaseColor", ue.LinearColor(*f["color"], 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", float(f["metallic"]))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", float(f["roughness"]))
    mel.set_material_instance_vector_parameter_value(mi, "EmissiveColor", ue.LinearColor(*f["emission"], 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "EmissiveIntensity", float(f["emission_strength"]))
    mel.update_material_instance(mi)
    assert lib.save_loaded_asset(mi, only_if_is_dirty=False), f"failed saving {prefix}{name}"
    return mi


def import_part(name: str, fbx: Path, materials: dict, expected_bounds: dict):
    path = f"{QUEEN_PKG}/{name}"
    writable(path)
    task = ue.AssetImportTask()
    task.filename = str(fbx)
    task.destination_path = QUEEN_PKG
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = False
    ui = ue.FbxImportUI()
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_animations = False
    ui.import_materials = False
    ui.import_textures = False
    data = ui.static_mesh_import_data
    data.combine_meshes = True
    data.auto_generate_collision = False
    data.generate_lightmap_u_vs = False
    data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    data.convert_scene = True
    data.convert_scene_unit = True
    if lib.does_asset_exist(path):
        existing = ue.load_asset(path)
        previous = existing.get_editor_property("asset_import_data")
        previous.set_editor_property("normal_import_method", data.normal_import_method)
    task.options = ui
    tools.import_asset_tasks([task])
    meshes = [o for o in task.get_objects() if isinstance(o, ue.StaticMesh)]
    assert len(meshes) == 1, f"{name}: imported {len(meshes)} static meshes"
    mesh = meshes[0]
    assert mesh.get_name() == name, (mesh.get_name(), name)
    slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
    for slot in slots:
        assert slot in materials, f"{name}: unknown slot {slot!r}; known={sorted(materials)}"
    for i, slot in enumerate(slots):
        mesh.set_material(i, materials[slot])
        assert mesh.get_material(i) == materials[slot], (name, slot)
    b = mesh.get_bounding_box()
    exp = expected_bounds
    drift = [
        abs(b.min.x - exp["min"][0]), abs(b.max.x - exp["max"][0]),
        abs(b.min.y - exp["min"][1]), abs(b.max.y - exp["max"][1]),
        abs(b.min.z - exp["min"][2]), abs(b.max.z - exp["max"][2]),
    ]
    assert max(drift) < 6.0, f"{name}: bounds drift {max(drift):.2f} cm exp={exp} actual=({b.min},{b.max})"
    body = mesh.get_editor_property("body_setup")
    body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert lib.save_loaded_asset(mesh, only_if_is_dirty=False), f"failed saving {name}"
    ue.log(f"[ArenaImport] {name}: slots={slots} maxdrift={max(drift):.2f}cm")
    return mesh, slots


def main():
    assert (SAVED / "report.json").is_file(), "Run Scripts/Arena/build_arena.ps1 first"
    report = json.loads((SAVED / "report.json").read_text(encoding="utf-8"))
    pbr, add = build_masters()

    arena_mats = {}
    for name, f in ARENA_PALETTE.items():
        arena_mats[name] = make_instance("MI_Arena_", name, pbr, f)
    queen_mats = {}
    for name, f in QUEEN_PALETTE.items():
        queen_mats[name] = make_instance("MI_Queen_", name, pbr, f)

    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    flag = "Interchange.FeatureFlags.Import.FBX"
    previous = ue.SystemLibrary.get_console_variable_bool_value(flag)
    ue.SystemLibrary.execute_console_command(world, flag + " 0")
    total_tris = 0
    imported = 0
    try:
        for part_name, info in report["parts"].items():
            asset_name = f"SM_Queen_{part_name}"
            mesh, slots = import_part(asset_name, SAVED / info["fbx"], queen_mats, info["bounds_ue_cm_expected"])
            used = sorted(set(slots))
            assert set(used) == set(info["materials"]), f"{part_name}: slots {used} != report {sorted(info['materials'])}"
            total_tris += int(info["triangles"])
            imported += 1
    finally:
        ue.SystemLibrary.execute_console_command(world, flag + (" 1" if previous else " 0"))

    for req in ("SM_Queen_Body", "SM_Queen_Carapace", "SM_Queen_Head", "SM_Queen_Abdomen", "SM_Queen_MarkerRing", "SM_Queen_Missile"):
        assert lib.does_asset_exist(f"{QUEEN_PKG}/{req}"), f"missing {req}"
    for req in ("M_Arena_PBR", "M_Arena_Additive", "MI_Arena_FloorBase", "MI_Arena_Ember", "MI_Queen_Core"):
        assert lib.does_asset_exist(f"{MAT_PKG}/{req}"), f"missing material {req}"
    ue.log(f"[ArenaImport] ALL PASS meshes={imported} tris={total_tris} materials={len(arena_mats)}+{len(queen_mats)}")


if __name__ == "__main__":
    main()
