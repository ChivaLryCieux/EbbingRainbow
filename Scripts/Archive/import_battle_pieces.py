"""Headless UE 5.8 import & PBR material setup for the 4 Blender tactics chess pieces.

Run headless:
  "<UE_ROOT>/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "<PROJECT_ROOT>/EbbingRainbow.uproject" ^
    -ExecutePythonScript="<PROJECT_ROOT>/Scripts/Archive/import_battle_pieces.py" ^
    -unattended -nop4 -nosplash -nullrhi -stdout
"""

import os
import unreal


def _project_root():
    try:
        return os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    except Exception:
        return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


PKG_DIR = "/Game/Battle/Units/Pieces"
EXP_DIR = os.path.join(_project_root(), "blend", "export")

UNITS = [
    "Unit1_Basalt",
    "Unit2_Flint",
    "Unit3_Arc",
    "Unit4_Verdigris",
]

mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary


def ensure_material(name, base_color, metallic, roughness, emissive_color=None):
    path = f"{PKG_DIR}/{name}.{name}"
    mat = None
    if eal.does_asset_exist(path):
        mat = unreal.load_asset(path)
        try:
            mel.delete_all_material_expressions(mat)
        except Exception:
            pass
    if mat is None:
        mat = tools.create_asset(name, PKG_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        mat = unreal.load_asset(path)
    assert mat, f"Failed to create/load material {path}"

    bc_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -400, 0)
    bc_node.set_editor_property("constant", unreal.LinearColor(*base_color, 1.0))
    mel.connect_material_property(bc_node, "", unreal.MaterialProperty.MP_BASE_COLOR)

    met_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 140)
    met_node.set_editor_property("r", metallic)
    mel.connect_material_property(met_node, "", unreal.MaterialProperty.MP_METALLIC)

    rgh_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 260)
    rgh_node.set_editor_property("r", roughness)
    mel.connect_material_property(rgh_node, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if emissive_color is not None:
        em_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -400, 380)
        em_node.set_editor_property("constant", unreal.LinearColor(*emissive_color, 1.0))
        mel.connect_material_property(em_node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    for prop in ("b_used_with_skeletal_mesh", "used_with_skeletal_mesh"):
        try:
            mat.set_editor_property(prop, True)
            break
        except Exception:
            pass

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def import_skeletal_mesh(fbx_path, asset_name):
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = PKG_DIR
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.create_physics_asset = True
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    try:
        opts.skeletal_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    except Exception as e:
        unreal.log_warning(f"[Pieces] normal_import_method skip: {e}")
    task.options = opts

    tools.import_asset_tasks([task])
    objs = task.get_objects()
    skm = None
    for o in objs:
        if isinstance(o, unreal.SkeletalMesh):
            skm = o
            break
    if skm is None:
        skm = unreal.load_asset(f"{PKG_DIR}/{asset_name}.{asset_name}")
    assert skm, f"Failed to import SkeletalMesh {asset_name} from {fbx_path}"
    return skm


def import_anim(fbx_path, asset_name, skeleton):
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = PKG_DIR
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    opts = unreal.FbxImportUI()
    opts.import_mesh = False
    opts.import_as_skeletal = True
    opts.import_animations = True
    opts.import_materials = False
    opts.import_textures = False
    opts.skeleton = skeleton
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    try:
        opts.anim_sequence_import_data.animation_length = unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME
        opts.anim_sequence_import_data.import_meshes_in_bone_hierarchy = False
        opts.anim_sequence_import_data.remove_redundant_keys = False
    except Exception as e:
        unreal.log_warning(f"[Pieces] anim_sequence_import_data skip: {e}")
    task.options = opts

    tools.import_asset_tasks([task])
    objs = task.get_objects()
    seq = None
    for o in objs:
        if isinstance(o, unreal.AnimSequence):
            seq = o
            break
    if seq is None:
        seq = unreal.load_asset(f"{PKG_DIR}/{asset_name}.{asset_name}")
    assert seq, f"Failed to import AnimSequence {asset_name} from {fbx_path}"
    return seq


def main():
    unreal.log(f"[Pieces] Building materials in {PKG_DIR}")
    mats = {
        "M_Piece_Obsidian": ensure_material("M_Piece_Obsidian", (0.055, 0.060, 0.072), 0.35, 0.42),
        "M_Piece_Trim": ensure_material("M_Piece_Trim", (0.76, 0.78, 0.80), 0.30, 0.34),
        "M_Piece_Accent_1": ensure_material("M_Piece_Accent_1", (0.15, 0.14, 0.12), 0.25, 0.25, (2.09, 1.43, 0.31)),
        "M_Piece_Accent_2": ensure_material("M_Piece_Accent_2", (0.18, 0.12, 0.08), 0.25, 0.22, (2.60, 0.99, 0.16)),
        "M_Piece_Accent_3": ensure_material("M_Piece_Accent_3", (0.08, 0.14, 0.18), 0.25, 0.20, (0.21, 2.03, 2.60)),
        "M_Piece_Accent_4": ensure_material("M_Piece_Accent_4", (0.08, 0.16, 0.13), 0.25, 0.24, (0.34, 2.11, 1.34)),
    }

    for unit in UNITS:
        skm_name = f"SKM_{unit}"
        skm_fbx = os.path.join(EXP_DIR, f"{skm_name}.fbx")
        skm = import_skeletal_mesh(skm_fbx, skm_name)

        # Bind material slots by name (UE Python requires set_editor_property on array)
        slots = skm.get_editor_property("materials")
        new_slots = unreal.Array(unreal.SkeletalMaterial)
        for s in slots:
            sname = str(s.get_editor_property("material_slot_name"))
            matched = None
            for k, m in mats.items():
                if k in sname:
                    matched = m
                    break
            if matched is None:
                matched = mats["M_Piece_Obsidian"]
            ns = unreal.SkeletalMaterial()
            ns.set_editor_property("material_slot_name", s.get_editor_property("material_slot_name"))
            ns.set_editor_property("material_interface", matched)
            new_slots.append(ns)
        skm.set_editor_property("materials", new_slots)
        eal.save_loaded_asset(skm)

        skel = skm.skeleton
        assert skel, f"{skm_name} missing skeleton!"
        eal.save_loaded_asset(skel)
        if skm.physics_asset:
            eal.save_loaded_asset(skm.physics_asset)

        b = skm.get_bounds()
        unreal.log(
            f"[Pieces] {skm_name}: origin={b.origin} extent={b.box_extent} "
            f"bones={skel.get_editor_property('bone_tree').__len__() if hasattr(skel, 'bone_tree') else 'ok'} "
            f"slots={[str(s.material_slot_name) for s in new_slots]}"
        )

        for suffix in ("Idle", "Move", "Attack"):
            aname = f"AS_{unit}_{suffix}"
            afbx = os.path.join(EXP_DIR, f"{aname}.fbx")
            seq = import_anim(afbx, aname, skel)
            eal.save_loaded_asset(seq)
            unreal.log(f"[Pieces]   {aname}: length={seq.get_play_length():.3f}s")

    unreal.log("[Pieces] Done importing all 4 battle pieces.")


main()
