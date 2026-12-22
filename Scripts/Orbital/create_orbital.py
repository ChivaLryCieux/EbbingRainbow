"""UE Python commandlet: create /Game/Orbital/Materials/* and /Game/Battle/Maps/Lvl_Cosmos."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT


def clear_readonly(path: Path) -> None:
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def build_orbital_material(mat_name: str, translucent: bool) -> None:
    assets = ue.EditorAssetLibrary
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mel = ue.MaterialEditingLibrary

    folder = "/Game/Orbital/Materials"
    mat_pkg = f"{folder}/{mat_name}"
    uasset_path = PROJECT_ROOT / "Content" / "Orbital" / "Materials" / f"{mat_name}.uasset"
    clear_readonly(uasset_path)

    default_tex = ue.load_asset("/Game/UI/Textures/T_UI_White")
    if not default_tex:
        default_tex = ue.load_asset("/Engine/EngineResources/WhiteSquareTexture")

    if assets.does_asset_exist(mat_pkg):
        mat = ue.load_asset(mat_pkg)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(mat_name, folder, ue.Material, ue.MaterialFactoryNew())

    if not mat:
        raise RuntimeError(f"Failed to create/load material: {mat_pkg}")

    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT if translucent else ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)

    def node(cls, x, y, **props):
        expr = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            expr.set_editor_property(k, v)
        return expr

    tex_props = {
        "parameter_name": "Tex",
        "sampler_type": ue.MaterialSamplerType.SAMPLERTYPE_COLOR,
    }
    if default_tex:
        tex_props["texture"] = default_tex

    tex_param = node(ue.MaterialExpressionTextureSampleParameter2D, -640, -160, **tex_props)
    emissive_scale = node(
        ue.MaterialExpressionScalarParameter,
        -640, 120,
        parameter_name="EmissiveScale",
        default_value=1.0,
    )
    emissive_mul = node(ue.MaterialExpressionMultiply, -320, -120)
    assert mel.connect_material_expressions(tex_param, "RGB", emissive_mul, "A")
    assert mel.connect_material_expressions(emissive_scale, "", emissive_mul, "B")
    assert mel.connect_material_property(emissive_mul, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

    if translucent:
        opacity_scale = node(
            ue.MaterialExpressionScalarParameter,
            -640, 260,
            parameter_name="OpacityScale",
            default_value=1.0,
        )
        opacity_mul = node(ue.MaterialExpressionMultiply, -320, 220)
        assert mel.connect_material_expressions(tex_param, "A", opacity_mul, "A")
        assert mel.connect_material_expressions(opacity_scale, "", opacity_mul, "B")
        assert mel.connect_material_property(opacity_mul, "", ue.MaterialProperty.MP_OPACITY)

    mel.recompile_material(mat)
    clear_readonly(uasset_path)
    assert assets.save_loaded_asset(mat, only_if_is_dirty=False), f"Failed to save {mat_pkg}"
    ue.log(f"[Orbital] Saved material: {mat_pkg}")


def build_planet_surface_material() -> None:
    assets = ue.EditorAssetLibrary
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mel = ue.MaterialEditingLibrary

    folder = "/Game/Orbital/Materials"
    mat_name = "M_OrbitalPlanetSurface"
    mat_pkg = f"{folder}/{mat_name}"
    uasset_path = PROJECT_ROOT / "Content" / "Orbital" / "Materials" / f"{mat_name}.uasset"
    clear_readonly(uasset_path)

    if assets.does_asset_exist(mat_pkg):
        mat = ue.load_asset(mat_pkg)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(mat_name, folder, ue.Material, ue.MaterialFactoryNew())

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

    vcol = node(ue.MaterialExpressionVertexColor, -640, -180)
    rough = node(ue.MaterialExpressionScalarParameter, -420, 40, parameter_name="Roughness", default_value=0.78)
    metal = node(ue.MaterialExpressionScalarParameter, -420, 140, parameter_name="Metallic", default_value=0.08)
    em_boost = node(ue.MaterialExpressionScalarParameter, -640, 260, parameter_name="EmissiveBoost", default_value=0.05)
    em_mul = node(ue.MaterialExpressionMultiply, -320, 240)

    assert mel.connect_material_expressions(vcol, "RGB", em_mul, "A")
    assert mel.connect_material_expressions(em_boost, "", em_mul, "B")
    assert mel.connect_material_property(vcol, "RGB", ue.MaterialProperty.MP_BASE_COLOR)
    assert mel.connect_material_property(metal, "", ue.MaterialProperty.MP_METALLIC)
    assert mel.connect_material_property(rough, "", ue.MaterialProperty.MP_ROUGHNESS)
    assert mel.connect_material_property(em_mul, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)
    clear_readonly(uasset_path)
    assert assets.save_loaded_asset(mat, only_if_is_dirty=False), f"Failed to save {mat_pkg}"
    ue.log(f"[Orbital] Saved material: {mat_pkg}")


def build_atmosphere_material() -> None:
    assets = ue.EditorAssetLibrary
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mel = ue.MaterialEditingLibrary

    folder = "/Game/Orbital/Materials"
    mat_name = "M_OrbitalAtmosphere"
    mat_pkg = f"{folder}/{mat_name}"
    uasset_path = PROJECT_ROOT / "Content" / "Orbital" / "Materials" / f"{mat_name}.uasset"
    clear_readonly(uasset_path)

    if assets.does_asset_exist(mat_pkg):
        mat = ue.load_asset(mat_pkg)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(mat_name, folder, ue.Material, ue.MaterialFactoryNew())

    if not mat:
        raise RuntimeError(f"Failed to create/load material: {mat_pkg}")

    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", False)

    def node(cls, x, y, **props):
        expr = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            expr.set_editor_property(k, v)
        return expr

    fresnel = node(ue.MaterialExpressionFresnel, -760, -140, exponent=3.2, base_reflect_fraction=0.02)
    atmo_col = node(
        ue.MaterialExpressionVectorParameter,
        -760, 80,
        parameter_name="AtmosphereColor",
        default_value=ue.LinearColor(0.28, 0.78, 1.0, 1.0),
    )
    em_scale = node(ue.MaterialExpressionScalarParameter, -760, 240, parameter_name="EmissiveScale", default_value=2.4)
    op_scale = node(ue.MaterialExpressionScalarParameter, -760, 340, parameter_name="OpacityScale", default_value=0.85)

    col_mul = node(ue.MaterialExpressionMultiply, -460, -60)
    em_mul = node(ue.MaterialExpressionMultiply, -240, -20)
    op_mul = node(ue.MaterialExpressionMultiply, -340, 280)

    assert mel.connect_material_expressions(fresnel, "", col_mul, "A")
    assert mel.connect_material_expressions(atmo_col, "", col_mul, "B")
    assert mel.connect_material_expressions(col_mul, "", em_mul, "A")
    assert mel.connect_material_expressions(em_scale, "", em_mul, "B")

    assert mel.connect_material_expressions(fresnel, "", op_mul, "A")
    assert mel.connect_material_expressions(op_scale, "", op_mul, "B")

    assert mel.connect_material_property(em_mul, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
    assert mel.connect_material_property(op_mul, "", ue.MaterialProperty.MP_OPACITY)

    mel.recompile_material(mat)
    clear_readonly(uasset_path)
    assert assets.save_loaded_asset(mat, only_if_is_dirty=False), f"Failed to save {mat_pkg}"
    ue.log(f"[Orbital] Saved material: {mat_pkg}")


SKYBOX_CUSTOM_CODE = r"""
// World-space unit ray pointing from camera toward sky sphere.
float3 dir = normalize(-ViewDir);
// True pixel angular footprint measured before cube-face branching (seam-free fwidth).
float pxAng = clamp(max(length(ddx(dir)), length(ddy(dir))), 0.00035, 0.0018);
// Gentle organic clustering along a tilted galactic arc (modulates star density only; void stays pure black).
float3 galN = normalize(float3(0.38, -0.54, 0.75));
float galBand = exp(-dot(dir, galN) * dot(dir, galN) * 3.6);
float macroWave = 0.5 + 0.5 * (sin(dir.x * 5.3 + cos(dir.y * 4.1)) * cos(dir.z * 4.7 - dir.x * 3.2));
float clusterMod = lerp(0.38, 1.12, saturate(0.55 * galBand + 0.45 * macroWave));
float3 skyColor = float3(0.0004, 0.0005, 0.0008);
for (int layer = 0; layer < 4; ++layer)
{
    float3 rotAxis;
    float rotAng;
    float gridN;
    float baseProb;
    float rMinPx;
    float rMaxPx;
    float bMin;
    float bMax;
    float brightExp;
    float layerCluster;
    if (layer == 0)
    {
        // Dense faint micro dust pinpoints
        rotAxis = normalize(float3(0.37, 0.79, 0.49));
        rotAng = 0.61;
        gridN = 104.0;
        baseProb = 0.133;
        rMinPx = 0.82;
        rMaxPx = 1.02;
        bMin = 0.12;
        bMax = 0.45;
        brightExp = 2.8;
        layerCluster = clusterMod;
    }
    else if (layer == 1)
    {
        // Crisp small background stars
        rotAxis = normalize(float3(0.81, -0.43, 0.39));
        rotAng = 1.47;
        gridN = 60.0;
        baseProb = 0.105;
        rMinPx = 0.90;
        rMaxPx = 1.18;
        bMin = 0.28;
        bMax = 1.05;
        brightExp = 2.6;
        layerCluster = lerp(1.0, clusterMod, 0.55);
    }
    else if (layer == 2)
    {
        // Medium crisp white stars
        rotAxis = normalize(float3(-0.52, 0.31, 0.79));
        rotAng = 2.31;
        gridN = 32.0;
        baseProb = 0.091;
        rMinPx = 1.05;
        rMaxPx = 1.50;
        bMin = 0.65;
        bMax = 2.35;
        brightExp = 2.85;
        layerCluster = lerp(1.0, clusterMod, 0.25);
    }
    else
    {
        // Sparse bright anchor stars
        rotAxis = normalize(float3(0.29, -0.84, -0.45));
        rotAng = 1.05;
        gridN = 14.0;
        baseProb = 0.091;
        rMinPx = 1.24;
        rMaxPx = 1.95;
        bMin = 1.70;
        bMax = 5.60;
        brightExp = 2.5;
        layerCluster = 1.0;
    }
    // Orthonormal Rodrigues rotation per layer to eliminate any grid alignment.
    float cs = cos(rotAng);
    float sn = sin(rotAng);
    float3 rd = dir * cs + cross(rotAxis, dir) * sn + rotAxis * dot(rotAxis, dir) * (1.0 - cs);
    float3 ad = abs(rd);
    int faceId = 0;
    float2 pUV = float2(0.0, 0.0);
    if (ad.x >= ad.y && ad.x >= ad.z)
    {
        faceId = (rd.x >= 0.0) ? 0 : 1;
        pUV = float2(rd.y, rd.z) / max(ad.x, 1e-5);
    }
    else if (ad.y >= ad.z)
    {
        faceId = (rd.y >= 0.0) ? 2 : 3;
        pUV = float2(rd.x, rd.z) / max(ad.y, 1e-5);
    }
    else
    {
        faceId = (rd.z >= 0.0) ? 4 : 5;
        pUV = float2(rd.x, rd.y) / max(ad.z, 1e-5);
    }
    // Equi-angular warp maps [-1, 1]^2 uniformly onto cube-sphere solid angle.
    float2 theta = atan(pUV) * 1.27323954;
    float2 gCoord = (theta * 0.5 + 0.5) * gridN;
    float2 cell = clamp(floor(gCoord), 0.0, gridN - 1.0);
    // Decorrelated integer PCG hash (zero trigonometric banding).
    uint h = (uint)cell.x * 747796405u + (uint)cell.y * 2891336453u
           + (uint)faceId * 277803737u + (uint)layer * 1597334677u + 1664525u;
    h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
    h = (h >> 22u) ^ h;
    float rSpawn = float(h & 0x00FFFFFFu) / 16777216.0;
    float spawnProb = saturate(baseProb * layerCluster * max(0.0, StarDensity));
    if (rSpawn < spawnProb)
    {
        h = h * 747796405u + 2891336453u;
        uint w1 = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        float rX = float((w1 ^ (w1 >> 22u)) & 0x00FFFFFFu) / 16777216.0;
        uint w2 = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        float rY = float((w2 ^ (w2 >> 22u)) & 0x00FFFFFFu) / 16777216.0;
        uint w3 = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        float rSize = float((w3 ^ (w3 >> 22u)) & 0x00FFFFFFu) / 16777216.0;
        uint w4 = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        float rBright = float((w4 ^ (w4 >> 22u)) & 0x00FFFFFFu) / 16777216.0;
        uint w5 = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        float rTemp = float((w5 ^ (w5 >> 22u)) & 0x00FFFFFFu) / 16777216.0;
        // Margin 0.18 keeps every star strictly inside its own cell & cube face.
        float2 localC = 0.18 + 0.64 * float2(rX, rY);
        float2 sTheta = ((cell + localC) / gridN) * 2.0 - 1.0;
        float2 sPlane = tan(sTheta * 0.785398163);
        float3 sDir;
        if (faceId == 0) sDir = float3(1.0, sPlane.x, sPlane.y);
        else if (faceId == 1) sDir = float3(-1.0, sPlane.x, sPlane.y);
        else if (faceId == 2) sDir = float3(sPlane.x, 1.0, sPlane.y);
        else if (faceId == 3) sDir = float3(sPlane.x, -1.0, sPlane.y);
        else if (faceId == 4) sDir = float3(sPlane.x, sPlane.y, 1.0);
        else sDir = float3(sPlane.x, sPlane.y, -1.0);
        sDir = normalize(sDir);
        float angDist = length(rd - sDir);
        float cellMinRad = (0.18 * 1.5707963) / gridN;
        // pow(rSize, 0.72) biases toward the upper radius so a few stars read slightly larger.
        float rAng = min(lerp(rMinPx, rMaxPx, pow(rSize, 0.72)) * pxAng, cellMinRad * 0.48);
        float dNorm = angDist / max(rAng, 1e-5);
        if (dNorm < 2.0)
        {
            float starMask = exp(-2.2 * dNorm * dNorm) * (1.0 - smoothstep(1.35, 2.0, dNorm));
            float bright = lerp(bMin, bMax, pow(rBright, brightExp));
            // Spectral accents inspired by Outer Wilds: 25% crisp white, the rest
            // blue-white, blue-violet, yellow, amber and orange-red stars; dust stays subdued.
            float3 tint = float3(1.00, 0.99, 0.97);
            if (rTemp < 0.19) tint = float3(0.68, 0.82, 1.00);
            else if (rTemp < 0.35) tint = float3(0.72, 0.64, 1.00);
            else if (rTemp < 0.60) tint = float3(1.00, 0.99, 0.97);
            else if (rTemp < 0.77) tint = float3(1.00, 0.88, 0.56);
            else if (rTemp < 0.91) tint = float3(1.00, 0.66, 0.36);
            else tint = float3(1.00, 0.46, 0.32);
            float tintAmt = saturate(0.42 + 0.58 * rSize);
            if (layer == 0) tintAmt *= 0.72;
            else if (layer == 3) tintAmt = saturate(tintAmt + 0.12);
            float3 starCol = lerp(float3(1.0, 1.0, 1.0), tint, tintAmt);
            skyColor += starCol * (bright * starMask * StarBrightness);
        }
    }
}
return skyColor * EmissiveScale;
"""


def build_skybox_material() -> None:
    assets = ue.EditorAssetLibrary
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mel = ue.MaterialEditingLibrary

    folder = "/Game/Orbital/Materials"
    mat_name = "M_OrbitalSkybox"
    mat_pkg = f"{folder}/{mat_name}"
    uasset_path = PROJECT_ROOT / "Content" / "Orbital" / "Materials" / f"{mat_name}.uasset"
    clear_readonly(uasset_path)

    if assets.does_asset_exist(mat_pkg):
        mat = ue.load_asset(mat_pkg)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(mat_name, folder, ue.Material, ue.MaterialFactoryNew())

    if not mat:
        raise RuntimeError(f"Failed to create/load material: {mat_pkg}")

    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)

    def node(cls, x, y, **props):
        expr = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            expr.set_editor_property(k, v)
        return expr

    def enum_value(enum_type, *names):
        for name in names:
            if hasattr(enum_type, name):
                return getattr(enum_type, name)
        raise RuntimeError(f"Enum value {names} not found on {enum_type}")

    # World-space ray from camera to sky sphere: the only geometry input.
    view_dir = node(ue.MaterialExpressionCameraVectorWS, -840, -220)

    custom = node(ue.MaterialExpressionCustom, -460, -220)
    custom.set_editor_property("code", SKYBOX_CUSTOM_CODE)
    custom.set_editor_property("description", "Procedural Crisp Outer-Wilds Starfield")
    custom.set_editor_property(
        "output_type",
        enum_value(ue.CustomMaterialOutputType, "CMOT_FLOAT3", "CMOT_Float3"),
    )
    custom_inputs = []
    for pin_name in ("ViewDir", "StarBrightness", "StarDensity", "EmissiveScale"):
        entry = ue.CustomInput()
        entry.set_editor_property("input_name", pin_name)
        custom_inputs.append(entry)
    custom.set_editor_property("inputs", custom_inputs)

    def scalar_param(name, default, y):
        return node(
            ue.MaterialExpressionScalarParameter,
            -840, y,
            parameter_name=name,
            default_value=default,
        )

    star_brightness = scalar_param("StarBrightness", 1.0, -80)
    star_density = scalar_param("StarDensity", 1.0, 20)
    emissive_scale = scalar_param("EmissiveScale", 1.0, 140)

    assert mel.connect_material_expressions(view_dir, "", custom, "ViewDir")
    assert mel.connect_material_expressions(star_brightness, "", custom, "StarBrightness")
    assert mel.connect_material_expressions(star_density, "", custom, "StarDensity")
    assert mel.connect_material_expressions(emissive_scale, "", custom, "EmissiveScale")
    assert mel.connect_material_property(custom, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)
    clear_readonly(uasset_path)
    assert assets.save_loaded_asset(mat, only_if_is_dirty=False), f"Failed to save {mat_pkg}"
    ue.log(f"[Orbital] Saved procedural starfield material: {mat_pkg}")


def build_orbital_level() -> None:
    map_pkg = "/Game/Battle/Maps/Lvl_Cosmos"
    map_file = PROJECT_ROOT / "Content" / "Battle" / "Maps" / "Lvl_Cosmos.umap"
    clear_readonly(map_file)

    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)

    if map_file.exists() or ue.EditorAssetLibrary.does_asset_exist(map_pkg):
        assert levels.load_level(map_pkg)
        ue.log(f"[Orbital] Loaded existing level: {map_pkg}")
    else:
        assert levels.new_level(map_pkg)
        start = actors.spawn_actor_from_class(ue.PlayerStart, ue.Vector(-550.0, 0.0, 112.0))
        assert start
        start.set_actor_rotation(ue.Rotator(0.0, 0.0, 0.0), False)
        ue.log(f"[Orbital] Created new level: {map_pkg}")

    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("default_game_mode", ue.OrbitalGameMode)
    clear_readonly(map_file)
    assert levels.save_current_level() and map_file.exists()
    ue.log(f"[Orbital] Saved level: {map_pkg}")


def main() -> None:
    import os

    # Optional partial rebuild: ER_ORBITAL_ONLY=skybox rebuilds only M_OrbitalSkybox.
    only = os.environ.get("ER_ORBITAL_ONLY", "").strip().lower()
    if only == "skybox":
        build_skybox_material()
        return
    assert only in ("", "all"), f"Unknown ER_ORBITAL_ONLY={only}"

    build_orbital_material("M_OrbitalUnlitTex", translucent=False)
    build_orbital_material("M_OrbitalRing", translucent=True)
    build_planet_surface_material()
    build_atmosphere_material()
    build_skybox_material()
    build_orbital_level()


if __name__ == "__main__":
    main()
