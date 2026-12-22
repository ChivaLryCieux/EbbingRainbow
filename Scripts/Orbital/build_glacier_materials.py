"""Idempotent UE 5.9 Python script to author Glacier atmosphere, cloud shell, and cloud sea materials."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

lib = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mp = ue.MaterialProperty

PKG = "/Game/Orbital/Materials"


def clear_readonly(asset_path: str) -> None:
    rel = asset_path.removeprefix("/Game/") + ".uasset"
    disk = PROJECT_ROOT / "Content" / rel
    if disk.exists():
        disk.chmod(disk.stat().st_mode | stat.S_IWRITE)


def load_or_create_material(name: str) -> ue.Material:
    full_path = f"{PKG}/{name}"
    clear_readonly(full_path)
    if lib.does_asset_exist(full_path):
        mat = ue.load_asset(full_path)
    else:
        mat = tools.create_asset(name, PKG, ue.Material, ue.MaterialFactoryNew())
    assert mat is not None, f"Failed to load/create {full_path}"
    mel.delete_all_material_expressions(mat)
    return mat


def make_custom(mat: ue.Material, code: str, input_names: list[str], out_type, x: int, y: int):
    pins = []
    for name in input_names:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node = mel.create_material_expression(mat, ue.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("inputs", pins)
    node.set_editor_property("output_type", out_type)
    return node


def save_material(mat: ue.Material, name: str) -> None:
    full_path = f"{PKG}/{name}"
    errors = mel.recompile_material(mat)
    assert not errors, f"Material compile errors in {name}: {errors}"
    clear_readonly(full_path)
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False), f"Failed to save {full_path}"
    ue.log(f"[Glacier] PASS saved material {full_path}")


ATMO_CODE = r"""
float3 eye = (EyeCm - Centre) * 0.01;
float3 p = (HitCm - Centre) * 0.01;
float outerR = max(1.0, Radii.z);
float eyeLen = length(eye);
if (eyeLen > outerR + 5.0) return Scene.rgb;

float3 ray = p - eye;
float sceneDist = length(ray);
float3 dir = ray / max(1e-4, sceneDist);

float tMin = 10.0;
float tMax = sceneDist;
if (tMax <= tMin) return Scene.rgb;

float b = dot(eye, dir);
float cEye = dot(eye, eye);

// Helper inline chord lengths for concentric spheres
float surfR = max(1.0, Radii.x);
float seaR = max(surfR, Radii.y);
float highInR = max(surfR, FogParams.x);
float highOutR = max(highInR + 1.0, FogParams.y);
float stormA = saturate(FogParams.z);

// Sphere chord helper macro
float dAtmo = b * b - (cEye - outerR * outerR);
float atmoLen = 0.0;
float atmoT0 = tMin;
float atmoT1 = tMin;
if (dAtmo > 0.0)
{
    float s = sqrt(dAtmo);
    atmoT0 = clamp(-b - s, tMin, tMax);
    atmoT1 = clamp(-b + s, tMin, tMax);
    atmoLen = max(0.0, atmoT1 - atmoT0);
}

float dHighOut = b * b - (cEye - highOutR * highOutR);
float dHighIn = b * b - (cEye - highInR * highInR);
float highOutLen = 0.0;
float highInLen = 0.0;
float highMidT = 0.5 * (tMin + tMax);
if (dHighOut > 0.0)
{
    float s = sqrt(dHighOut);
    float a0 = clamp(-b - s, tMin, tMax);
    float a1 = clamp(-b + s, tMin, tMax);
    highOutLen = max(0.0, a1 - a0);
    highMidT = 0.5 * (a0 + a1);
}
if (dHighIn > 0.0)
{
    float s = sqrt(dHighIn);
    float a0 = clamp(-b - s, tMin, tMax);
    float a1 = clamp(-b + s, tMin, tMax);
    highInLen = max(0.0, a1 - a0);
}
float highLen = max(0.0, highOutLen - highInLen);
float3 highMidDir = normalize(eye + dir * highMidT);
float eyeDot = dot(highMidDir, normalize(SiteAxis));
float highEyeMask = lerp(0.32, 1.0, 1.0 - smoothstep(0.84, 0.96, eyeDot));
float highAlpha = 0.78 * (1.0 - exp(-highLen * 0.018 * highEyeMask));

// Tidal main cloud sea
float dSea = b * b - (cEye - seaR * seaR);
float seaCapInR = max(surfR, seaR - 26.0);
float dSeaIn = b * b - (cEye - seaCapInR * seaCapInR);
float seaLen = 0.0;
float seaCapLen = 0.0;
float seaMidT = 0.5 * (tMin + tMax);
if (dSea > 0.0)
{
    float s = sqrt(dSea);
    float a0 = clamp(-b - s, tMin, tMax);
    float a1 = clamp(-b + s, tMin, tMax);
    seaLen = max(0.0, a1 - a0);
    seaMidT = 0.5 * (a0 + a1);
}
if (dSeaIn > 0.0)
{
    float s = sqrt(dSeaIn);
    float a0 = clamp(-b - s, tMin, tMax);
    float a1 = clamp(-b + s, tMin, tMax);
    seaCapLen = max(0.0, a1 - a0);
}
float seaShellLen = max(0.0, seaLen - seaCapLen);
float3 seaMidDir = normalize(eye + dir * seaMidT);
float seaEyeDot = dot(seaMidDir, normalize(SiteAxis));
float tideFrac = saturate((seaR - (surfR + 20.0)) / 48.0);
float cityClearMask = lerp(lerp(1.0, 0.14, smoothstep(0.94, 0.975, seaEyeDot)), 1.0, smoothstep(0.18, 0.65, tideFrac));
float seaEff = (seaLen + seaCapLen * 0.75 + seaShellLen * 1.1) * 0.55 * cityClearMask;
float seaAlpha = 0.96 * (1.0 - exp(-seaEff * 0.055));

// Subtle ambient atmospheric depth scatter inside [surfR, outerR]
float outerFade = 1.0 - smoothstep(outerR - 55.0, outerR + 2.0, eyeLen);
float atmoAlpha = min(0.28, 0.28 * (1.0 - exp(-atmoLen * 0.0022))) * outerFade;

float sunAlign = saturate(dot(dir, normalize(SunDir)) * 0.5 + 0.5);
float forwardScatter = pow(sunAlign, 3.0);
float heightT = saturate((length(eye + dir * (0.5 * (atmoT0 + atmoT1))) - surfR) / max(1.0, outerR - surfR));
float3 hazeCol = lerp(DeepColor, FogColor, saturate(0.25 + 0.75 * heightT));
hazeCol += float3(0.08, 0.16, 0.22) * forwardScatter * (0.35 + 0.65 * (1.0 - stormA * 0.35));

float3 col = Scene.rgb;
col = lerp(col, hazeCol, saturate(atmoAlpha));
float3 highCol = lerp(FogColor, float3(0.82, 0.94, 1.0), 0.35 + 0.25 * forwardScatter);
col = lerp(col, highCol, saturate(highAlpha * outerFade));
float3 seaCol = lerp(DeepColor * 1.15, FogColor * 1.08, lerp(0.45, 0.85, saturate(seaCapLen / 20.0 + 0.25)));
col = lerp(col, seaCol, saturate(seaAlpha * outerFade));
return col;
"""


# Tunable look of Glacier's opaque cloud atmosphere (same shader architecture as M_OrbitalSun).
CLOUD_SHELL_SCALARS = {
    "FlowSpeed": 0.45,
    "EmissiveScale": 0.85,
    "WarpFreq": 1.65,
    "WarpStrength": 1.85,
    "CloudFreq": 2.10,
    "DetailFreq": 2.20,
    "FineFreq": 5.50,
    "Contrast": 1.85,
    "VeinPower": 3.20,
    "SpotFreq": 1.15,
    "RimPower": 3.40,
}
CLOUD_SHELL_COLORS = {
    "DeepColor": (0.035, 0.135, 0.240, 1.0),
    "MidColor": (0.240, 0.560, 0.720, 1.0),
    "HotColor": (0.780, 0.920, 0.980, 1.0),
    "RimColor": (0.420, 0.880, 1.000, 1.0),
}

# Same procedural 3D gradient noise & fBm as M_OrbitalSun (build_sun_visuals.py).
_SOLAR_NOISE_HLSL = r"""
struct FSolarNoise
{
    static float3 hash33(float3 p3)
    {
        p3 = frac(p3 * float3(0.1031, 0.1030, 0.0973));
        p3 += dot(p3, p3.yxz + 33.33);
        return frac((p3.xxy + p3.yxx) * p3.zyx) * 2.0 - 1.0;
    }

    static float gnoise(float3 p)
    {
        float3 i = floor(p);
        float3 f = p - i;
        float3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
        float n000 = dot(hash33(i), f);
        float n100 = dot(hash33(i + float3(1.0, 0.0, 0.0)), f - float3(1.0, 0.0, 0.0));
        float n010 = dot(hash33(i + float3(0.0, 1.0, 0.0)), f - float3(0.0, 1.0, 0.0));
        float n110 = dot(hash33(i + float3(1.0, 1.0, 0.0)), f - float3(1.0, 1.0, 0.0));
        float n001 = dot(hash33(i + float3(0.0, 0.0, 1.0)), f - float3(0.0, 0.0, 1.0));
        float n101 = dot(hash33(i + float3(1.0, 0.0, 1.0)), f - float3(1.0, 0.0, 1.0));
        float n011 = dot(hash33(i + float3(0.0, 1.0, 1.0)), f - float3(0.0, 1.0, 1.0));
        float n111 = dot(hash33(i + float3(1.0, 1.0, 1.0)), f - float3(1.0, 1.0, 1.0));
        return lerp(
            lerp(lerp(n000, n100, u.x), lerp(n010, n110, u.x), u.y),
            lerp(lerp(n001, n101, u.x), lerp(n011, n111, u.x), u.y),
            u.z);
    }

    static float3 rot(float3 p)
    {
        return float3(
            0.00 * p.x + 0.80 * p.y + 0.60 * p.z,
           -0.80 * p.x + 0.36 * p.y - 0.48 * p.z,
           -0.60 * p.x - 0.48 * p.y + 0.64 * p.z);
    }

    static float fbm2(float3 p)
    {
        float sum = 0.5 * gnoise(p);
        p = rot(p) * 2.03 + float3(17.3, 5.9, 9.7);
        sum += 0.25 * gnoise(p);
        return saturate(0.5 + 0.72 * sum * 1.3333);
    }

    static float fbm4(float3 p)
    {
        float sum = 0.0;
        float amp = 0.5;
        for (int octave = 0; octave < 4; ++octave)
        {
            sum += amp * gnoise(p);
            p = rot(p) * 2.03 + float3(17.3, 5.9, 9.7);
            amp *= 0.5;
        }
        return saturate(0.5 + 0.72 * sum * 1.0667);
    }
};
"""

CLOUD_SHELL_SHADER_CODE = _SOLAR_NOISE_HLSL + r"""
float3 u = normalize(LocalPos);
float3 n = normalize(NormalWS);
float3 v = normalize(ViewDir);
float ndv = saturate(dot(n, v));
float t = Time * FlowSpeed;

// Low-frequency domain warp so cloud bands drift and curl with planet rotation.
float3 w = u * WarpFreq + float3(0.0, 0.0, t * 0.04);
float3 warp = float3(
    FSolarNoise::gnoise(w + float3(3.1, 7.7, 1.3)),
    FSolarNoise::gnoise(w + float3(9.2, 2.8, 5.5)),
    FSolarNoise::gnoise(w + float3(1.7, 4.4, 8.9))) - 0.5;

float3 p = u * CloudFreq + warp * WarpStrength + float3(t * 0.018, -t * 0.012, t * 0.008);

float big = saturate((FSolarNoise::fbm4(p) - 0.5) * Contrast + 0.5);
float mid = saturate((FSolarNoise::fbm4(p * DetailFreq + float3(11.0, 3.0, 7.0)) - 0.5) * (Contrast + 0.2) + 0.5);
float veins = pow(saturate(1.0 - abs(2.0 * mid - 1.0)), max(1.0, VeinPower));
float fine = saturate((FSolarNoise::fbm2(p * FineFreq + float3(23.0, 5.0, 2.0)) - 0.5) * (Contrast + 0.35) + 0.5);
float crackle = pow(saturate(1.0 - abs(2.0 * fine - 1.0)), max(1.0, VeinPower));

// Deep storm depressions (sunspot umbra equivalent).
float spotN = FSolarNoise::fbm4(u * SpotFreq + float3(5.0, 2.0, 9.0) + t * 0.006);
float spot = 1.0 - smoothstep(0.40, 0.55, spotN);

float density = saturate(big * 0.7 + mid * 0.3);
float active = smoothstep(0.35, 0.85, density) * (1.0 - spot);

float3 col = lerp(DeepColor.rgb, MidColor.rgb, smoothstep(0.28, 0.88, density));
float network = saturate(veins * (0.45 + 0.85 * active) + crackle * (0.28 + 0.45 * active));
col = lerp(col, HotColor.rgb, network);
col *= lerp(0.80, 1.12, fine);
col *= lerp(1.0, 0.35, spot);
col += HotColor.rgb * active * 0.10;

// Soft limb darkening + ignited cyan atmospheric scattering rim.
float limb = pow(ndv, 0.45);
col *= lerp(0.42, 1.0, limb);
float rim = pow(1.0 - ndv, max(1.0, RimPower));
col += RimColor.rgb * rim;

return col * EmissiveScale;
"""


CLOUD_SEA_COLOR_CODE = r"""
float3 u = normalize(LocalPos);
float3 axis = normalize(SiteAxisLocal);
float3 ref = abs(axis.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
float3 t1 = normalize(cross(ref, axis));
float3 t2 = cross(axis, t1);
float lat = dot(u, axis);
float lon = atan2(dot(u, t2), dot(u, t1));

float swirl = lon * 4.0 + SimTime * 0.09 + sin(lat * 22.0) * 1.8;
float wave = 0.5 + 0.5 * sin(swirl + cos(lat * 37.0 - SimTime * 0.14) * 1.2);
float ndv = abs(dot(normalize(NWS), normalize(VWS)));
float rim = pow(saturate(1.0 - ndv), 2.0);
float term = lerp(0.45, 1.10, saturate(dot(normalize(NWS), normalize(SunDirWS)) * 0.5 + 0.5));
float3 deepTint = CloudColor * float3(0.48, 0.72, 0.84);
float3 col = lerp(deepTint, CloudColor * 1.18, saturate(0.55 * wave + 0.45 * rim));
return col * term;
"""


CLOUD_SEA_OPACITY_CODE = r"""
float3 u = normalize(LocalPos);
float3 axis = normalize(SiteAxisLocal);
float lat = dot(u, axis);
// Keep the city plaza clearer at low tide while high tide thickly blankets everything
float cityHole = lerp(1.0 - smoothstep(0.935, 0.985, lat), 1.0, saturate(TideAlpha * 1.6));
float3 ref = abs(axis.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
float3 t1 = normalize(cross(ref, axis));
float3 t2 = cross(axis, t1);
float lon = atan2(dot(u, t2), dot(u, t1));
float wave = 0.5 + 0.5 * sin(lon * 5.0 + SimTime * 0.11 + lat * 28.0);
float ndv = abs(dot(normalize(NWS), normalize(VWS)));
float rim = pow(saturate(1.0 - ndv), 1.8);
return saturate((0.46 + 0.28 * wave + 0.22 * rim) * cityHole * OpacityScale);
"""


def build_atmosphere_material():
    name = "M_GlacierAtmosphere"
    mat = load_or_create_material(name)
    mat.set_editor_property("material_domain", ue.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", ue.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

    scene = mel.create_material_expression(mat, ue.MaterialExpressionSceneTexture, -960, -640)
    scene.set_editor_property("scene_texture_id", ue.SceneTextureId.PPI_POST_PROCESS_INPUT0)

    sources = {
        "Scene": scene,
        "HitCm": mel.create_material_expression(mat, ue.MaterialExpressionWorldPosition, -960, -420),
        "EyeCm": mel.create_material_expression(mat, ue.MaterialExpressionCameraPositionWS, -960, -260),
    }
    vec_defaults = {
        "Centre": ue.LinearColor(0.0, 0.0, 0.0, 1.0),
        "SiteAxis": ue.LinearColor(0.42, -0.58, 0.70, 1.0),
        "SunDir": ue.LinearColor(0.0, 0.0, 1.0, 1.0),
        "Radii": ue.LinearColor(222.75, 242.75, 432.0, 1.0),
        "FogParams": ue.LinearColor(315.0, 368.0, 0.1, 1.0),
        "FogColor": ue.LinearColor(0.68, 0.85, 0.94, 1.0),
        "DeepColor": ue.LinearColor(0.07, 0.20, 0.34, 1.0),
    }
    for i, (key, default_val) in enumerate(vec_defaults.items()):
        p = mel.create_material_expression(mat, ue.MaterialExpressionVectorParameter, -960, -80 + i * 180)
        p.set_editor_property("parameter_name", key)
        p.set_editor_property("default_value", default_val)
        sources[key] = p

    fog = make_custom(mat, ATMO_CODE, list(sources.keys()), ue.CustomMaterialOutputType.CMOT_FLOAT3, -380, 0)
    for key, expr in sources.items():
        assert mel.connect_material_expressions(expr, "", fog, key), f"connect {key}"
    assert mel.connect_material_property(fog, "", mp.MP_EMISSIVE_COLOR)
    save_material(mat, name)


def build_cloud_shell_material():
    """Opaque procedural cloud atmosphere using M_OrbitalSun's noise & rim shader architecture."""
    name = "M_GlacierCloudShell"
    mat = load_or_create_material(name)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)

    local_pos = mel.create_material_expression(mat, ue.MaterialExpressionLocalPosition, -960, -600)
    local_pos.set_editor_property("local_origin", ue.LocalPositionOrigin.PRIMITIVE)
    local_pos.set_editor_property("included_offsets", ue.PositionIncludedOffsets.EXCLUDE_OFFSETS)

    sources = {
        "LocalPos": local_pos,
        "NormalWS": mel.create_material_expression(mat, ue.MaterialExpressionVertexNormalWS, -960, -480),
        "ViewDir": mel.create_material_expression(mat, ue.MaterialExpressionCameraVectorWS, -960, -380),
        "Time": mel.create_material_expression(mat, ue.MaterialExpressionTime, -960, -280),
    }
    y = -180
    for key, val in CLOUD_SHELL_SCALARS.items():
        p = mel.create_material_expression(mat, ue.MaterialExpressionScalarParameter, -960, y)
        p.set_editor_property("parameter_name", key)
        p.set_editor_property("default_value", float(val))
        sources[key] = p
        y += 95

    y += 20
    for key, rgba in CLOUD_SHELL_COLORS.items():
        p = mel.create_material_expression(mat, ue.MaterialExpressionVectorParameter, -960, y)
        p.set_editor_property("parameter_name", key)
        p.set_editor_property("default_value", ue.LinearColor(*rgba))
        sources[key] = p
        y += 165

    custom = make_custom(
        mat, CLOUD_SHELL_SHADER_CODE, list(sources.keys()),
        ue.CustomMaterialOutputType.CMOT_FLOAT3, -360, 0,
    )
    for k, expr in sources.items():
        pin = "RGB" if k in CLOUD_SHELL_COLORS else ""
        assert mel.connect_material_expressions(expr, pin, custom, k), f"cloud shell {k}"

    assert mel.connect_material_property(custom, "", mp.MP_EMISSIVE_COLOR)
    save_material(mat, name)


def build_cloud_shell_instance():
    """Author MI_GlacierCloudShell so noise & colors are directly editable in the Details panel."""
    name = "MI_GlacierCloudShell"
    mi_pkg = f"{PKG}/{name}"
    clear_readonly(mi_pkg)
    if lib.does_asset_exist(mi_pkg):
        mi = ue.load_asset(mi_pkg)
    else:
        mi = tools.create_asset(
            name, PKG, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew()
        )
    assert mi is not None, f"Failed to create/load {mi_pkg}"
    parent = ue.load_asset(f"{PKG}/M_GlacierCloudShell")
    assert parent is not None, "Missing M_GlacierCloudShell"
    mel.set_material_instance_parent(mi, parent)
    for param, value in CLOUD_SHELL_SCALARS.items():
        mel.set_material_instance_scalar_parameter_value(mi, param, float(value))
    for param, rgba in CLOUD_SHELL_COLORS.items():
        mel.set_material_instance_vector_parameter_value(mi, param, ue.LinearColor(*rgba))
    mel.update_material_instance(mi)
    clear_readonly(mi_pkg)
    assert lib.save_loaded_asset(mi, only_if_is_dirty=False), f"Failed to save {mi_pkg}"
    ue.log(f"[Glacier] PASS saved material instance {mi_pkg}")


def build_cloud_sea_material():
    name = "M_GlacierCloudSea"
    mat = load_or_create_material(name)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)

    local_pos = mel.create_material_expression(mat, ue.MaterialExpressionLocalPosition, -960, -480)
    local_pos.set_editor_property("local_origin", ue.LocalPositionOrigin.PRIMITIVE)
    local_pos.set_editor_property("included_offsets", ue.PositionIncludedOffsets.EXCLUDE_OFFSETS)

    sources = {
        "LocalPos": local_pos,
        "NWS": mel.create_material_expression(mat, ue.MaterialExpressionPixelNormalWS, -960, -320),
        "VWS": mel.create_material_expression(mat, ue.MaterialExpressionCameraVectorWS, -960, -200),
    }
    vecs = {
        "SiteAxisLocal": ue.LinearColor(0.42, -0.58, 0.70, 1.0),
        "SunDirWS": ue.LinearColor(0.0, 0.0, 1.0, 1.0),
        "CloudColor": ue.LinearColor(0.76, 0.89, 0.96, 1.0),
    }
    for i, (key, default_val) in enumerate(vecs.items()):
        p = mel.create_material_expression(mat, ue.MaterialExpressionVectorParameter, -960, -60 + i * 170)
        p.set_editor_property("parameter_name", key)
        p.set_editor_property("default_value", default_val)
        sources[key] = p

    scalars = {
        "SimTime": 0.0,
        "TideAlpha": 0.0,
        "OpacityScale": 0.78,
    }
    for i, (key, default_val) in enumerate(scalars.items()):
        p = mel.create_material_expression(mat, ue.MaterialExpressionScalarParameter, -960, 500 + i * 110)
        p.set_editor_property("parameter_name", key)
        p.set_editor_property("default_value", default_val)
        sources[key] = p

    col_inputs = ["LocalPos", "NWS", "VWS", "SiteAxisLocal", "SunDirWS", "CloudColor", "SimTime"]
    op_inputs = ["LocalPos", "NWS", "VWS", "SiteAxisLocal", "SimTime", "TideAlpha", "OpacityScale"]

    col_node = make_custom(mat, CLOUD_SEA_COLOR_CODE, col_inputs, ue.CustomMaterialOutputType.CMOT_FLOAT3, -360, -140)
    op_node = make_custom(mat, CLOUD_SEA_OPACITY_CODE, op_inputs, ue.CustomMaterialOutputType.CMOT_FLOAT1, -360, 220)
    for k in col_inputs:
        assert mel.connect_material_expressions(sources[k], "", col_node, k), f"sea col {k}"
    for k in op_inputs:
        assert mel.connect_material_expressions(sources[k], "", op_node, k), f"sea op {k}"

    assert mel.connect_material_property(col_node, "", mp.MP_EMISSIVE_COLOR)
    assert mel.connect_material_property(op_node, "", mp.MP_OPACITY)
    save_material(mat, name)


if __name__ == "__main__":
    build_atmosphere_material()
    build_cloud_shell_material()
    build_cloud_shell_instance()
    build_cloud_sea_material()
    ue.log("[Glacier] ALL glacier materials built and saved successfully.")
