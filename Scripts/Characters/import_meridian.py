"""Import Meridian_15 character(s) into UE 5.9 on the existing SK_Mannequin skeleton.

Reads normalized FBX assets and writes LOD0/1/2 SkeletalMesh, 8K BaseColor + 4K RM (ORM)
+ 4K Normal textures, shared M_Meridian_PBR and per-character MI_<CharName>, binds
SK_Mannequin and PA_Mannequin, and verifies inherited SK_Mannequin Skeleton sockets
(HandGrip_R, HandGrip_L, foot sockets).

Usage (UE Python commandlet):
    UnrealEditor-Cmd.exe EbbingRainbow.uproject -run=pythonscript -script=Scripts/Characters/import_meridian.py
    # Optional args via command line: -MeridianChars=SK_C3_Paradox,SK_S2_Reed
"""
from __future__ import annotations

from pathlib import Path
import stat
import sys
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

DEST_ROOT = "/Game/Characters/Meridian"
MASTER_MAT_NAME = "M_Meridian_PBR"
MASTER_MAT_PATH = f"{DEST_ROOT}/{MASTER_MAT_NAME}"
MANNY_PATH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
SKEL_PATH = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
PA_PATH = "/Game/Characters/Mannequins/Rigs/PA_Mannequin"

MERIDIAN_RAW_DIR = PROJECT_ROOT / "Meridian_15" / "Meridian" / "Characters"
MERIDIAN_FBX_DIR = PROJECT_ROOT / "Saved" / "Meridian"


def clear_readonly(path: Path) -> None:
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE | stat.S_IREAD)


def clear_readonly_tree(root: Path) -> None:
    if not root.exists():
        return
    for p in root.rglob("*"):
        if p.is_file():
            clear_readonly(p)


def save_asset_verified(asset_path: str) -> None:
    clear_readonly_tree(PROJECT_ROOT / "Content" / "Characters" / "Meridian")
    if not u.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=False):
        raise RuntimeError(f"Failed to save asset: {asset_path}")


def import_texture(src_file: Path, dest_pkg: str, asset_name: str, is_srgb: bool, compression, flip_green: bool = False) -> u.Texture2D:
    if not src_file.is_file():
        raise FileNotFoundError(f"Missing texture file: {src_file}")
    eal = u.EditorAssetLibrary
    if not eal.does_directory_exist(dest_pkg):
        eal.make_directory(dest_pkg)

    clear_readonly_tree(PROJECT_ROOT / "Content" / "Characters" / "Meridian")
    task = u.AssetImportTask()
    task.filename = src_file.as_posix()
    task.destination_path = dest_pkg
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = False
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    obj_path = f"{dest_pkg}/{asset_name}"
    tex = eal.load_asset(obj_path)
    if not isinstance(tex, u.Texture2D):
        raise RuntimeError(f"Failed to import Texture2D: {obj_path}")

    tex.set_editor_property("srgb", is_srgb)
    tex.set_editor_property("compression_settings", compression)
    if flip_green:
        tex.set_editor_property("flip_green_channel", True)
    save_asset_verified(obj_path)
    return tex


def ensure_master_material(default_base: u.Texture2D, default_rm: u.Texture2D, default_normal: u.Texture2D) -> u.Material:
    eal = u.EditorAssetLibrary
    mel = u.MaterialEditingLibrary
    if not eal.does_directory_exist(DEST_ROOT):
        eal.make_directory(DEST_ROOT)
    clear_readonly_tree(PROJECT_ROOT / "Content" / "Characters" / "Meridian")

    if eal.does_asset_exist(MASTER_MAT_PATH):
        mat = u.load_asset(MASTER_MAT_PATH)
        mel.delete_all_material_expressions(mat)
    else:
        mat = u.AssetToolsHelpers.get_asset_tools().create_asset(
            MASTER_MAT_NAME, DEST_ROOT, u.Material, u.MaterialFactoryNew()
        )
    if not isinstance(mat, u.Material):
        raise RuntimeError(f"Failed to create/load material: {MASTER_MAT_PATH}")

    mat.set_editor_property("blend_mode", u.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", u.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", False)
    mat.set_editor_property("used_with_skeletal_mesh", True)

    def make_tex(param_name: str, tex: u.Texture2D, sampler_type, x: int, y: int):
        node = mel.create_material_expression(mat, u.MaterialExpressionTextureSampleParameter2D, x, y)
        node.set_editor_property("parameter_name", param_name)
        node.set_editor_property("texture", tex)
        node.set_editor_property("sampler_type", sampler_type)
        return node

    def link(src, src_pin: str, dst, dst_pin: str) -> None:
        if not mel.connect_material_expressions(src, src_pin, dst, dst_pin):
            raise RuntimeError(f"Failed to connect {src} ({src_pin}) -> {dst} ({dst_pin})")

    def link_prop(src, src_pin: str, prop) -> None:
        if not mel.connect_material_property(src, src_pin, prop):
            raise RuntimeError(f"Failed to connect {src} ({src_pin}) -> {prop}")

    # BaseColor = BaseColorTex * TintColor
    base_node = make_tex("BaseColorTex", default_base, u.MaterialSamplerType.SAMPLERTYPE_COLOR, -700, -360)
    tint_node = mel.create_material_expression(mat, u.MaterialExpressionVectorParameter, -700, -140)
    tint_node.set_editor_property("parameter_name", "TintColor")
    tint_node.set_editor_property("default_value", u.LinearColor(1.0, 1.0, 1.0, 1.0))
    mul_color = mel.create_material_expression(mat, u.MaterialExpressionMultiply, -340, -280)
    link(base_node, "RGB", mul_color, "A")
    link(tint_node, "", mul_color, "B")
    link_prop(mul_color, "", u.MaterialProperty.MP_BASE_COLOR)

    # RM_Tex (ORM packed: R=AO, G=Roughness, B=Metallic)
    rm_node = make_tex("RM_Tex", default_rm, u.MaterialSamplerType.SAMPLERTYPE_MASKS, -700, 160)
    link_prop(rm_node, "R", u.MaterialProperty.MP_AMBIENT_OCCLUSION)

    rough_scale = mel.create_material_expression(mat, u.MaterialExpressionScalarParameter, -700, 420)
    rough_scale.set_editor_property("parameter_name", "RoughnessScale")
    rough_scale.set_editor_property("default_value", 1.0)
    mul_rough = mel.create_material_expression(mat, u.MaterialExpressionMultiply, -380, 260)
    link(rm_node, "G", mul_rough, "A")
    link(rough_scale, "", mul_rough, "B")
    clamp_rough = mel.create_material_expression(mat, u.MaterialExpressionClamp, -180, 260)
    clamp_rough.set_editor_property("min_default", 0.04)
    clamp_rough.set_editor_property("max_default", 1.0)
    link(mul_rough, "", clamp_rough, "")
    link_prop(clamp_rough, "", u.MaterialProperty.MP_ROUGHNESS)

    link_prop(rm_node, "B", u.MaterialProperty.MP_METALLIC)

    # Normal (OpenGL -> DirectX via texture flip_green_channel=True)
    norm_node = make_tex("NormalTex", default_normal, u.MaterialSamplerType.SAMPLERTYPE_NORMAL, -700, 620)
    link_prop(norm_node, "", u.MaterialProperty.MP_NORMAL)

    errors = mel.recompile_material(mat)
    if errors:
        raise RuntimeError(f"Material compile errors: {errors}")
    save_asset_verified(MASTER_MAT_PATH)
    return mat


def create_character_material_instance(
    char_name: str, char_pkg: str, master: u.Material, tex_base: u.Texture2D, tex_rm: u.Texture2D, tex_normal: u.Texture2D
) -> u.MaterialInstanceConstant:
    eal = u.EditorAssetLibrary
    mel = u.MaterialEditingLibrary
    mi_name = f"MI_{char_name}"
    mi_path = f"{char_pkg}/{mi_name}"
    clear_readonly_tree(PROJECT_ROOT / "Content" / "Characters" / "Meridian")

    if eal.does_asset_exist(mi_path):
        mi = u.load_asset(mi_path)
    else:
        mi = u.AssetToolsHelpers.get_asset_tools().create_asset(
            mi_name, char_pkg, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew()
        )
    if not isinstance(mi, u.MaterialInstanceConstant):
        raise RuntimeError(f"Failed to create/load MI: {mi_path}")

    mel.clear_all_material_instance_parameters(mi)
    mi.set_editor_property("parent", master)
    mel.set_material_instance_vector_parameter_value(mi, "TintColor", u.LinearColor(1.0, 1.0, 1.0, 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", 1.0)
    mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", tex_base)
    mel.set_material_instance_texture_parameter_value(mi, "RM_Tex", tex_rm)
    mel.set_material_instance_texture_parameter_value(mi, "NormalTex", tex_normal)
    mel.update_material_instance(mi)
    save_asset_verified(mi_path)
    return mi


def verify_mannequin_sockets(skm: u.SkeletalMesh) -> list[str]:
    sub = u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem)
    sockets = [str(s.name) for s in sub.list_sockets(skm)]
    required = {"HandGrip_R", "HandGrip_L", "foot_r_Socket", "foot_l_Socket"}
    missing = sorted(required - set(sockets))
    if missing:
        raise RuntimeError(f"Target SkeletalMesh {skm.get_name()} is missing required sockets: {missing}")
    return sockets


def import_character(char_name: str, master_mat: u.Material | None) -> u.Material:
    raw_tex_dir = MERIDIAN_RAW_DIR / char_name / "Textures"
    fbx_dir = MERIDIAN_FBX_DIR / char_name
    lod0_fbx = fbx_dir / f"{char_name}.fbx"
    if not lod0_fbx.is_file():
        raise FileNotFoundError(f"Missing UE-normalized FBX: {lod0_fbx}. Run export_meridian_fbx.py first.")

    char_pkg = f"{DEST_ROOT}/{char_name}"
    tex_pkg = f"{char_pkg}/Textures"
    eal = u.EditorAssetLibrary
    if not eal.does_directory_exist(char_pkg):
        eal.make_directory(char_pkg)

    tex_base = import_texture(
        raw_tex_dir / f"{char_name}_basecolor.jpg",
        tex_pkg,
        f"T_{char_name}_BaseColor",
        True,
        u.TextureCompressionSettings.TC_DEFAULT,
    )
    tex_rm = import_texture(
        raw_tex_dir / f"{char_name}_rm.jpg",
        tex_pkg,
        f"T_{char_name}_RM",
        False,
        u.TextureCompressionSettings.TC_MASKS,
    )
    tex_normal = import_texture(
        raw_tex_dir / f"{char_name}_normal.jpg",
        tex_pkg,
        f"T_{char_name}_Normal",
        False,
        u.TextureCompressionSettings.TC_NORMALMAP,
        flip_green=True,
    )

    if master_mat is None:
        master_mat = ensure_master_material(tex_base, tex_rm, tex_normal)
    mi = create_character_material_instance(char_name, char_pkg, master_mat, tex_base, tex_rm, tex_normal)

    skel = u.load_asset(SKEL_PATH)
    pa = u.load_asset(PA_PATH)
    manny = u.load_asset(MANNY_PATH)
    if not skel or not pa or not manny:
        raise RuntimeError("Missing SK_Mannequin / PA_Mannequin / SKM_Manny_Simple")

    clear_readonly_tree(PROJECT_ROOT / "Content" / "Characters" / "Meridian")
    task = u.AssetImportTask()
    task.filename = lod0_fbx.as_posix()
    task.destination_path = char_pkg
    task.destination_name = char_name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = False

    opts = u.FbxImportUI()
    opts.automated_import_should_detect_type = False
    opts.mesh_type_to_import = u.FBXImportType.FBXIT_SKELETAL_MESH
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.skeleton = skel
    sdata = opts.skeletal_mesh_import_data
    sdata.convert_scene = True
    sdata.convert_scene_unit = True
    sdata.force_front_x_axis = False
    sdata.normal_import_method = u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    task.options = opts

    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    skm = next((o for o in task.get_objects() if isinstance(o, u.SkeletalMesh)), None)
    if not skm:
        raise RuntimeError(f"Failed to import SkeletalMesh from {lod0_fbx}")

    sub = u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem)

    # Import LOD1 and LOD2
    for lod_idx, screen_size in ((1, "0.300000"), (2, "0.150000")):
        lod_fbx = fbx_dir / f"{char_name}_LOD{lod_idx}.fbx"
        if lod_fbx.is_file():
            res_idx = sub.import_lod(skm, lod_idx, lod_fbx.as_posix())
            if res_idx != lod_idx:
                raise RuntimeError(f"Failed importing LOD{lod_idx} for {char_name}: res={res_idx}")
            sub.set_lod_properties(skm, lod_idx, {"ScreenSize": f"(Default={screen_size})"})

    # Wire material slot(s)
    mats = list(skm.get_editor_property("materials"))
    for idx in range(len(mats)):
        mats[idx].set_editor_property("material_interface", mi)
    skm.set_editor_property("materials", mats)

    # Assign PA_Mannequin and verify compatibility
    if not sub.is_physics_asset_compatible(skm, pa):
        raise RuntimeError(f"PA_Mannequin is incompatible with {char_name}")
    if not sub.assign_physics_asset(skm, pa):
        raise RuntimeError(f"Failed to assign PA_Mannequin to {char_name}")

    skm_path = f"{char_pkg}/{char_name}"
    save_asset_verified(skm_path)
    sockets = verify_mannequin_sockets(skm)
    u.log(
        f"[Meridian] Imported {skm.get_path_name()} LODs={sub.get_lod_count(skm)} "
        f"bounds={skm.get_bounds()} sockets={sockets}"
    )
    return master_mat


def main() -> None:
    cmd = u.SystemLibrary.get_command_line()
    chars = ["SK_C3_Paradox"]
    for tok in cmd.split():
        if tok.startswith("-MeridianChars="):
            val = tok.split("=", 1)[1].strip()
            if val.lower() == "all":
                chars = sorted(p.name for p in MERIDIAN_RAW_DIR.iterdir() if p.is_dir())
            elif val:
                chars = [c.strip() for c in val.split(",") if c.strip()]

    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    key = "Interchange.FeatureFlags.Import.FBX"
    prev_interchange = u.SystemLibrary.get_console_variable_bool_value(key)
    u.SystemLibrary.execute_console_command(world, f"{key} 0")
    try:
        master = u.load_asset(MASTER_MAT_PATH) if u.EditorAssetLibrary.does_asset_exist(MASTER_MAT_PATH) else None
        for name in chars:
            master = import_character(name, master)
    finally:
        u.SystemLibrary.execute_console_command(world, f"{key} {int(prev_interchange)}")


if __name__ == "__main__":
    main()
