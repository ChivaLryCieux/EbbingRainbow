"""Fix Rifle_1 4K PBR textures, create M_Rifle1_PBR, and wire blinn2..blinn5."""
from __future__ import annotations

from pathlib import Path
import stat
import sys
import unreal

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT


PKG = "/Game/Fab/FPS_Guns_4K_-_Rifle_1"
MASTER_NAME = "M_Rifle1_PBR"
MASTER_PATH = f"{PKG}/{MASTER_NAME}"
RIFLE_PATH = f"{PKG}/Rifle_1"
CONTENT_DIR = PROJECT_ROOT / "Content" / "Fab" / "FPS_Guns_4K_-_Rifle_1"

# Slot mapping verified against blinn2 (Body) / blinn3 (Stock) / blinn4 (Scope_Glass) / blinn5 (Bullet).
SLOT_SPECS = [
    ("blinn2", "Body", (1.0, 1.0, 1.0, 1.0), 1.0),
    ("blinn3", "Stock", (1.0, 1.0, 1.0, 1.0), 1.0),
    ("blinn4", "Scope_Glass", (0.85, 0.92, 1.0, 1.0), 0.12),
    ("blinn5", "Bullet", (1.0, 1.0, 1.0, 1.0), 1.0),
]

PREFIXES = ("Body", "Stock", "Scope_Glass", "Bullet")


def clear_readonly_tree(root: Path) -> None:
    if not root.exists():
        return
    for p in root.rglob("*"):
        if p.is_file():
            p.chmod(p.stat().st_mode | stat.S_IWRITE | stat.S_IREAD)


def save_asset_verified(asset_path: str) -> None:
    clear_readonly_tree(CONTENT_DIR)
    ok = unreal.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=False)
    if not ok:
        raise RuntimeError(f"Failed to save asset: {asset_path}")


def load_tex(name: str) -> unreal.Texture2D:
    path = f"{PKG}/{name}"
    tex = unreal.EditorAssetLibrary.load_asset(path)
    if not isinstance(tex, unreal.Texture2D):
        raise RuntimeError(f"Missing Texture2D: {path}")
    return tex


def fix_textures() -> None:
    for prefix in PREFIXES:
        base_tex = load_tex(f"{prefix}_Base_Color")
        changed = False
        if not base_tex.srgb:
            base_tex.srgb = True
            changed = True
        if base_tex.compression_settings != unreal.TextureCompressionSettings.TC_DEFAULT:
            base_tex.compression_settings = unreal.TextureCompressionSettings.TC_DEFAULT
            changed = True
        if changed:
            save_asset_verified(f"{PKG}/{prefix}_Base_Color")

        for suffix in ("Metallic", "Roughness", "Mixed_AO", "Specular", "Opacity"):
            path = f"{PKG}/{prefix}_{suffix}"
            if not unreal.EditorAssetLibrary.does_asset_exist(path):
                continue
            tex = load_tex(f"{prefix}_{suffix}")
            if tex.srgb:
                tex.srgb = False
                save_asset_verified(path)

        norm_path = f"{PKG}/{prefix}_Normal_OpenGL"
        if unreal.EditorAssetLibrary.does_asset_exist(norm_path):
            ntex = load_tex(f"{prefix}_Normal_OpenGL")
            n_changed = False
            if ntex.srgb:
                ntex.srgb = False
                n_changed = True
            if ntex.compression_settings != unreal.TextureCompressionSettings.TC_NORMALMAP:
                ntex.compression_settings = unreal.TextureCompressionSettings.TC_NORMALMAP
                n_changed = True
            if not ntex.flip_green_channel:
                ntex.flip_green_channel = True
                n_changed = True
            if n_changed:
                save_asset_verified(norm_path)


def build_master_material() -> unreal.Material:
    mel = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary

    if eal.does_asset_exist(MASTER_PATH):
        mat = unreal.load_asset(MASTER_PATH)
        mel.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            MASTER_NAME, PKG, unreal.Material, unreal.MaterialFactoryNew()
        )
    if not isinstance(mat, unreal.Material):
        raise RuntimeError(f"Failed to create/load master material: {MASTER_PATH}")

    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", False)

    def make_tex_param(param_name: str, default_tex: unreal.Texture2D, sampler_type: unreal.MaterialSamplerType, x: int, y: int):
        node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
        node.set_editor_property("parameter_name", param_name)
        node.set_editor_property("texture", default_tex)
        node.set_editor_property("sampler_type", sampler_type)
        return node

    def link(src, src_pin: str, dst, dst_pin: str) -> None:
        if not mel.connect_material_expressions(src, src_pin, dst, dst_pin):
            raise RuntimeError(f"Failed to connect {src} ({src_pin}) -> {dst} ({dst_pin})")

    def link_prop(src, src_pin: str, prop: unreal.MaterialProperty) -> None:
        if not mel.connect_material_property(src, src_pin, prop):
            raise RuntimeError(f"Failed to connect {src} ({src_pin}) -> {prop}")

    # BaseColor: BaseColorTex * TintColor
    base_node = make_tex_param("BaseColorTex", load_tex("Body_Base_Color"), unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -700, -360)
    tint_node = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -700, -140)
    tint_node.set_editor_property("parameter_name", "TintColor")
    tint_node.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    mul_color = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, -280)
    link(base_node, "RGB", mul_color, "A")
    link(tint_node, "", mul_color, "B")
    link_prop(mul_color, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # Metallic: R channel
    metal_node = make_tex_param("MetallicTex", load_tex("Body_Metallic"), unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -700, 80)
    link_prop(metal_node, "R", unreal.MaterialProperty.MP_METALLIC)

    # Roughness: Clamp(RoughnessTex.R * RoughnessScale, 0.04, 1.0)
    rough_node = make_tex_param("RoughnessTex", load_tex("Body_Roughness"), unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -700, 320)
    rough_scale = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 540)
    rough_scale.set_editor_property("parameter_name", "RoughnessScale")
    rough_scale.set_editor_property("default_value", 1.0)
    mul_rough = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -380, 380)
    link(rough_node, "R", mul_rough, "A")
    link(rough_scale, "", mul_rough, "B")
    clamp_rough = mel.create_material_expression(mat, unreal.MaterialExpressionClamp, -180, 380)
    clamp_rough.set_editor_property("min_default", 0.04)
    clamp_rough.set_editor_property("max_default", 1.0)
    link(mul_rough, "", clamp_rough, "")
    link_prop(clamp_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # Ambient Occlusion: R channel
    ao_node = make_tex_param("AOTex", load_tex("Body_Mixed_AO"), unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -700, 720)
    link_prop(ao_node, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

    # Normal: Tangent-space normal map
    norm_node = make_tex_param("NormalTex", load_tex("Body_Normal_OpenGL"), unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -700, 960)
    link_prop(norm_node, "", unreal.MaterialProperty.MP_NORMAL)

    mel.recompile_material(mat)
    save_asset_verified(MASTER_PATH)
    return mat


def update_material_instances(master: unreal.Material) -> None:
    mel = unreal.MaterialEditingLibrary
    for mi_name, prefix, tint, rough_scale in SLOT_SPECS:
        mi_path = f"{PKG}/{mi_name}"
        mi = unreal.EditorAssetLibrary.load_asset(mi_path)
        if not isinstance(mi, unreal.MaterialInstanceConstant):
            raise RuntimeError(f"Expected MaterialInstanceConstant at {mi_path}, got {type(mi)}")

        mel.clear_all_material_instance_parameters(mi)
        mi.set_editor_property("parent", master)
        mel.set_material_instance_vector_parameter_value(
            mi, "TintColor", unreal.LinearColor(tint[0], tint[1], tint[2], tint[3])
        )
        mel.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", float(rough_scale))
        mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", load_tex(f"{prefix}_Base_Color"))
        mel.set_material_instance_texture_parameter_value(mi, "MetallicTex", load_tex(f"{prefix}_Metallic"))
        mel.set_material_instance_texture_parameter_value(mi, "RoughnessTex", load_tex(f"{prefix}_Roughness"))
        mel.set_material_instance_texture_parameter_value(mi, "AOTex", load_tex(f"{prefix}_Mixed_AO"))
        mel.set_material_instance_texture_parameter_value(mi, "NormalTex", load_tex(f"{prefix}_Normal_OpenGL"))
        mel.update_material_instance(mi)
        save_asset_verified(mi_path)


def verify_rifle() -> None:
    mel = unreal.MaterialEditingLibrary
    sm = unreal.EditorAssetLibrary.load_asset(RIFLE_PATH)
    if not isinstance(sm, unreal.StaticMesh):
        raise RuntimeError(f"Failed to load StaticMesh: {RIFLE_PATH}")
    if unreal.EditorAssetLibrary.is_dirty(RIFLE_PATH) if hasattr(unreal.EditorAssetLibrary, "is_dirty") else False:
        save_asset_verified(RIFLE_PATH)

    for idx, static_mat in enumerate(sm.static_materials):
        mi = static_mat.material_interface
        if not isinstance(mi, unreal.MaterialInstanceConstant):
            raise RuntimeError(f"Slot {idx} ({static_mat.material_slot_name}) is not MaterialInstanceConstant")
        parent = mi.get_editor_property("parent")
        if not parent or parent.get_name() != MASTER_NAME:
            raise RuntimeError(f"Slot {idx} ({mi.get_name()}) has wrong parent: {parent}")
        tex_names = {}
        for p in ("BaseColorTex", "MetallicTex", "RoughnessTex", "AOTex", "NormalTex"):
            t = mel.get_material_instance_texture_parameter_value(mi, p)
            if t is None:
                raise RuntimeError(f"Slot {idx} ({mi.get_name()}) missing texture parameter {p}")
            tex_names[p] = t.get_name()
        unreal.log(
            f"[Rifle1Fix] Slot {idx} ({static_mat.material_slot_name} -> {mi.get_name()}): "
            f"parent={parent.get_name()} textures={tex_names}"
        )


def main() -> None:
    clear_readonly_tree(CONTENT_DIR)
    fix_textures()
    master = build_master_material()
    update_material_instances(master)
    verify_rifle()
    unreal.log("[Rifle1Fix] COMPLETE PASS")


if __name__ == "__main__":
    main()
