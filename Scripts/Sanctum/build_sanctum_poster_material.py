"""UE Python commandlet: create/update /Game/Sanctum/Art/M_SanctumPoster."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

FOLDER = "/Game/Sanctum/Art"
MAT_NAME = "M_SanctumPoster"
PORTRAIT_PATH = "/Game/UI/Textures/T_UI_SanctumDispatchPortrait"
UASSET_PATH = PROJECT_ROOT / "Content" / "Sanctum" / "Art" / f"{MAT_NAME}.uasset"


def clear_readonly(path: Path) -> None:
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def main() -> None:
    assets = ue.EditorAssetLibrary
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mel = ue.MaterialEditingLibrary

    portrait_tex = ue.load_asset(PORTRAIT_PATH)
    if not portrait_tex:
        raise RuntimeError(f"Missing portrait texture: {PORTRAIT_PATH}")

    clear_readonly(UASSET_PATH)
    mat_pkg = f"{FOLDER}/{MAT_NAME}"
    if assets.does_asset_exist(mat_pkg):
        mat = ue.load_asset(mat_pkg)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(MAT_NAME, FOLDER, ue.Material, ue.MaterialFactoryNew())

    if not mat:
        raise RuntimeError(f"Failed to create/load material: {mat_pkg}")

    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)

    def node(cls, x, y, **props):
        expr = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            expr.set_editor_property(k, v)
        return expr

    tex_param = node(
        ue.MaterialExpressionTextureSampleParameter2D,
        -680, -180,
        parameter_name="PosterTexture",
        texture=portrait_tex,
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_COLOR,
    )
    tint_param = node(
        ue.MaterialExpressionVectorParameter,
        -680, 120,
        parameter_name="Tint",
        default_value=ue.LinearColor(0.94, 0.94, 0.92, 1.0),
    )
    base_mul = node(ue.MaterialExpressionMultiply, -320, -120)
    assert mel.connect_material_expressions(tex_param, "RGB", base_mul, "A")
    assert mel.connect_material_expressions(tint_param, "", base_mul, "B")

    rough_param = node(
        ue.MaterialExpressionScalarParameter,
        -420, 220,
        parameter_name="Roughness",
        default_value=0.78,
    )
    metal_const = node(
        ue.MaterialExpressionConstant,
        -420, 320,
        r=0.0,
    )
    emissive_boost = node(
        ue.MaterialExpressionScalarParameter,
        -680, 380,
        parameter_name="EmissiveBoost",
        default_value=0.18,
    )
    emissive_mul = node(ue.MaterialExpressionMultiply, -320, 360)
    assert mel.connect_material_expressions(tex_param, "RGB", emissive_mul, "A")
    assert mel.connect_material_expressions(emissive_boost, "", emissive_mul, "B")

    assert mel.connect_material_property(base_mul, "", ue.MaterialProperty.MP_BASE_COLOR)
    assert mel.connect_material_property(metal_const, "", ue.MaterialProperty.MP_METALLIC)
    assert mel.connect_material_property(rough_param, "", ue.MaterialProperty.MP_ROUGHNESS)
    assert mel.connect_material_property(emissive_mul, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)

    clear_readonly(UASSET_PATH)
    assert assets.save_loaded_asset(mat, only_if_is_dirty=False), f"Failed to save {mat_pkg}"
    reloaded = ue.load_asset(mat_pkg)
    assert reloaded is not None, f"Failed to reload {mat_pkg}"
    ue.log(f"[Sanctum] Saved poster material: {reloaded.get_path_name()}")


if __name__ == "__main__":
    main()
