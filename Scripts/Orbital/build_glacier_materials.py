"""Idempotent UE 5.9 Python script to author Glacier atmosphere, cloud shell, and grove materials."""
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

float tMin = 3.0;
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

// The opaque back face supplies the ceiling. Scatter along the view ray up to
// the first visible surface, never through nearby weapons or the cockpit.
float submersion = 1.0 - smoothstep(ShellRadiusM, ShellRadiusM + 5.0, eyeLen);
float3 submerged = Scene.rgb;
if (submersion > 0.0)
{
    float travel = min(sceneDist - tMin, 350.0);
    float3 up = eye / max(eyeLen, 0.01);
    float elevation = dot(dir, up);
    float overhead = smoothstep(-0.12, 0.92, elevation);
    float depth = saturate((ShellRadiusM - eyeLen) / max(1.0, ShellRadiusM - surfR));
    float sheen = pow(saturate(dot(dir, SunDir)), 6.0);
    float farVeil = smoothstep(6.0, 85.0, travel);
    float light = 0.10 + 0.45 * smoothstep(-0.65, 0.32, elevation) + 0.45 * overhead;
    float3 scatter = lerp(AbyssBlue, SurfaceBlue, light * (0.42 + 0.58 * farVeil));
    float3 skylight = float3(0.73, 0.95, 1.0);
    scatter = lerp(scatter, skylight, farVeil * (0.50 * overhead + 0.20 * sheen));
    scatter *= 1.0 - 0.17 * stormA;

    // Sample a soft altitude gradient rather than intersecting a hard tidal surface.
    // Limit the integral to the foreground, where the tide can still affect visibility.
    float path = min(travel, 120.0);
    float4 t = tMin + path * float4(0.125, 0.375, 0.625, 0.875);
    float4 sampleRadius = sqrt(max(0.0, cEye + t * (2.0 * b + t)));
    float4 altitude = sampleRadius - seaR;
    float4 density = 1.0 - smoothstep(-16.0, 16.0, altitude);
    float tideFrac = saturate((seaR - surfR - 10.0) / 50.0);
    float eyeMask = smoothstep(0.94, 0.975, dot(up, normalize(SiteAxis)));
    float shelter = 1.0 - 0.86 * eyeMask * (1.0 - smoothstep(0.0, 0.75, tideFrac));
    // Advect broad low strands across the same four samples. Both axes rotate with
    // Glacier. Integral multiples of the weather phase meet at the 180 s wrap.
    float3 across = normalize(cross(SiteAxis, GroveAxis));
    float4 u = (dot(eye, GroveAxis) + t * dot(dir, GroveAxis)) * MistMotion.y;
    float4 v = (dot(eye, across) + t * dot(dir, across)) * MistMotion.y;
    float4 bands = sin(u * 0.104 + v * 0.05 - MistMotion.x * 2.0)
                 * sin(v * 0.143 - u * 0.035 + MistMotion.x);
    float4 drifts = smoothstep(-0.55, 0.85, bands);
    float4 low = 1.0 - smoothstep(4.0, 40.0, altitude * MistMotion.y);
    float4 local = low * drifts;
    float veil = dot(local, float4(0.25, 0.25, 0.25, 0.25));
    float fogPath = path * (dot(density, float4(0.25, 0.25, 0.25, 0.25)) * shelter
                   + MistMotion.z * veil * (0.35 + 0.65 * shelter));
    scatter = lerp(scatter, float3(0.20, 0.65, 0.78), 0.38 * veil * farVeil);

    // Clear first-person space, dark foreground, then a denser veil between the crowns.
    // Desaturate transmitted reds without turning dark silhouettes rusty against the cyan.
    float opticalDepth = travel * (0.017 + 0.009 * depth + 0.008 * farVeil + 0.006 * stormA)
                       + fogPath * 0.025;
    // Keep the forest dense. Outside the headland, open a longer line of sight
    // over low water so the next swell can be read before it reaches the Skiff.
    float4 lowAir = 1.0 - smoothstep(7., 45., (sampleRadius - surfR) * MistMotion.y);
    float marine = (1.0 - eyeMask) * dot(lowAir, float4(.25, .25, .25, .25));
    opticalDepth *= lerp(1.0, 0.21 + 0.07 * stormA, marine);
    float transmission = exp(-opticalDepth);
    float3 filtered = Scene.rgb * exp(-opticalDepth * float3(1.45, 0.20, 0.0));
    submerged = lerp(scatter, filtered, transmission);

    // Only the empty clearance above the crowns can hit this band. Remap the existing
    // moving ink to backlit ice on the inside, preserving its swirls and orbital palette.
    float hitRadius = length(p);
    float ceiling = smoothstep(0.987, 0.994, hitRadius / ShellRadiusM);
    float ink = saturate(dot(Scene.rgb, float3(0.30, 0.58, 0.12)));
    float3 ice = lerp(float3(0.045, 0.48, 0.64), skylight, smoothstep(0.015, 0.62, ink));
    float3 roof = lerp(scatter, ice, 0.30 + 0.46 * overhead);
    roof += float3(0.11, 0.09, 0.055) * (overhead + sheen) * (1.0 - stormA * 0.6);
    submerged = lerp(submerged, roof, ceiling * smoothstep(0.0, 9.0, travel));
    // Cover near-plane clipping at the crossing and any sky pixels without geometry depth.
    if (hitRadius > ShellRadiusM + 0.5) submerged = scatter;
    if (submersion >= 1.0) return submerged;
}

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
return lerp(col, submerged, submersion);
"""


# Tunable look of Glacier's opaque cloud atmosphere: advected two-level domain-warped fBm ink
# (reference "c3_cinema" generator parameters). Defaults follow the reference frame:
# 1280x536, seed 7, view 3.2, warp 1.2, contrast 1.4, relief 2.5, step 1.2 / 536.
CLOUD_SHELL_SCALARS = {
    "Seed": 7.0,
    "ViewScale": 3.2,
    "Warp": 1.2,
    "Contrast": 1.4,
    "Relief": 2.5,
    "ReliefStep": 1.2 / 536.0,
    "InkFlowSpeed": 1.0,
    "LimbGlow": 0.0,
    "EyeGlow": 0.0,
    # HDR gain applied after the reference 0..1 linear clamp. 1.6 matches the reference frame
    # brightness in the neutral-exposure editor viewport; Lvl_Cosmos PIE clamps auto exposure at
    # EV100 2..4 (~x0.21), so raise this to ~3.5-4.0 in the MI if the in-flight planet reads dark.
    "EmissiveScale": 1.6,
}
# Colour stops are authored in the reference's sRGB display space and squared to linear in the
# shader (interpolated with per-segment smoothstep before squaring, exactly like the reference).
CLOUD_SHELL_COLORS = {
    "InkColor": (0.02, 0.04, 0.07, 1.0),
    "DeepTealColor": (0.06, 0.22, 0.30, 1.0),
    "TealColor": (0.20, 0.42, 0.46, 1.0),
    "AmberColor": (0.80, 0.52, 0.28, 1.0),
    "CreamColor": (1.00, 0.92, 0.78, 1.0),
}

# Advect the local sphere before projection, without a second noise layer. The 2D
# chart formula is the reference one (lowbias32 hash -> 8 fixed gradients, quintic fade,
# 5-octave fBm with seed + o*1013, two-level domain warp, 5-stop ramp, false relief from the
# warped field's finite differences). On the sphere the chart is sampled from the primitive
# local direction: chart A is equirectangular (poles +-Z, seam at -X); chart B (poles +-X) is
# blended in inside the |z| > 0.90 polar caps so the pole pinch never shows. The chart-A seam
# at u -> -1 fades into the u + 2 copy so both sides of the -180/+180 meridian match.
CLOUD_SHELL_SHADER_CODE = r"""
struct FGlacierInk
{
    static uint HashMix(uint x)
    {
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        x ^= x >> 16;
        return x;
    }

    static uint Hash2i(int x, int y, int s)
    {
        return HashMix((uint)x * 0x9E3779B9u + (uint)y * 0x85EBCA6Bu + (uint)s * 0xC2B2AE35u);
    }

    static float2 Grad(uint h)
    {
        // Same eight directions without dynamically indexing a local array.
        uint k = h & 7u;
        float2 v = float2((k & 3u) == 2u ? 0.0 : 1.0, (k & 3u) == 0u ? 0.0 : 1.0);
        v *= float2(k >= 3u && k <= 5u ? -1.0 : 1.0, k > 4u ? -1.0 : 1.0);
        return v * ((k & 1u) != 0u ? 0.70710678 : 1.0);
    }

    static float GradNoise(float2 p, int s)
    {
        float2 fl = floor(p);
        float2 f = p - fl;
        int2 ci = int2((int)fl.x, (int)fl.y);
        float2 w = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
        float n00 = dot(Grad(Hash2i(ci.x, ci.y, s)), f);
        float n10 = dot(Grad(Hash2i(ci.x + 1, ci.y, s)), f - float2(1.0, 0.0));
        float n01 = dot(Grad(Hash2i(ci.x, ci.y + 1, s)), f - float2(0.0, 1.0));
        float n11 = dot(Grad(Hash2i(ci.x + 1, ci.y + 1, s)), f - float2(1.0, 1.0));
        return lerp(lerp(n00, n10, w.x), lerp(n01, n11, w.x), w.y) * 1.41421356;
    }

    static float Fbm(float2 p, int s)
    {
        float sum = 0.0;
        float amp = 1.0;
        float norm = 0.0;
        float2 q = p;
        for (int o = 0; o < 5; ++o)
        {
            sum += amp * GradNoise(q, s + o * 1013);
            norm += amp;
            amp *= 0.5;
            q *= 2.0;
        }
        return sum / norm;
    }

    static float WarpField(float2 p, int s, float warp)
    {
        float w4 = 4.0 * warp;
        float qx = Fbm(p, s + 101);
        float qy = Fbm(p + float2(5.2, 1.3), s + 211);
        float2 rp = p + w4 * float2(qx, qy);
        float rx = Fbm(rp + float2(1.7, 9.2), s + 307);
        float ry = Fbm(rp + float2(8.3, 2.8), s + 401);
        return Fbm(p + w4 * float2(rx, ry), s + 503);
    }

    static float3 Ramp(float tc, float3 c0, float3 c1, float3 c2, float3 c3, float3 c4)
    {
        float3 c = lerp(c0, c1, smoothstep(0.00, 0.30, tc));
        c = lerp(c, c2, smoothstep(0.30, 0.55, tc));
        c = lerp(c, c3, smoothstep(0.55, 0.75, tc));
        c = lerp(c, c4, smoothstep(0.75, 1.00, tc));
        return c;
    }

    static float3 Pixel(float u, float v, float viewScale, int seed, float warp, float contrast,
                        float relief, float stepV, float3 c0, float3 c1, float3 c2, float3 c3, float3 c4)
    {
        float2 p = float2(u, v) * viewScale;
        float t = WarpField(p, seed, warp);
        float diff = 0.733;
        [branch] if (relief != 0.0)
        {
            float tx = WarpField(float2(u + stepV, v) * viewScale, seed, warp);
            float ty = WarpField(float2(u, v + stepV) * viewScale, seed, warp);
            diff = saturate(diff + relief * (0.40 * (tx - t) + 0.55 * (ty - t)));
        }
        float shade = 0.45 + 0.85 * diff;
        float tc = saturate(0.5 + 0.5 * t * contrast);
        float3 srgb = Ramp(tc, c0, c1, c2, c3, c4);
        return saturate(srgb * srgb * shade);
    }

    static float3 Chart(float u, float v, float viewScale, int seed, float warp, float contrast,
                        float relief, float stepV, float3 c0, float3 c1, float3 c2, float3 c3, float3 c4)
    {
        float3 c = Pixel(u, v, viewScale, seed, warp, contrast, relief, stepV, c0, c1, c2, c3, c4);
        [branch] if (u < -0.992)
        {
            float w = 1.0 - smoothstep(-1.0, -0.992, u);
            float3 alt = Pixel(u + 2.0, v, viewScale, seed, warp, contrast, relief, stepV, c0, c1, c2, c3, c4);
            c = lerp(c, alt, w);
        }
        return c;
    }
};

const float kInkPi = 3.14159265358979;
int seedI = (int)floor(Seed + 0.5);
float3 radial = normalize(LocalPos);
float3 axis = normalize(SiteAxisLocal);
float lat = dot(radial, axis);
float seconds = ClockPlusOne > 0.0 ? ClockPlusOne - 1.0 : PreviewTime;
float phase = seconds * InkFlowSpeed * (2.0 * kInkPi / 180.0);
float storm = ClockPlusOne > 0.0 ? Storm : 0.85;
// Differential rotation around the entry corridor. Rigid transport plus bounded shear
// keeps long sessions from stretching the pattern and leaves the storm eye fixed.
float eye = smoothstep(0.82, 0.985, lat);
float shear = 0.095 * (sin(11.0 * lat - phase) - sin(11.0 * lat));
float angle = -0.5 * phase + shear - 0.42 * eye * sin(phase);
float sn, cs;
sincos(angle, sn, cs);
float3 dir = radial * cs + cross(axis, radial) * sn + axis * lat * (1.0 - cs);

// Fade the two offset evaluations as the relief baseline falls below a pixel.
float footprint = max(length(ddx(radial)), length(ddy(radial)));
float baseline = max(1e-5, kInkPi * abs(ReliefStep));
float fine = 1.0 - smoothstep(baseline, 2.2 * baseline, footprint);
float relief = Relief * fine;

float capW = smoothstep(0.90, 0.95, abs(dir.z));
float3 col = 0.0;
[branch] if (capW < 1.0)
{
    float uA = atan2(dir.y, dir.x) / kInkPi;
    float vA = -asin(clamp(dir.z, -1.0, 1.0)) / kInkPi;
    col = FGlacierInk::Chart(uA, vA, ViewScale, seedI, Warp, Contrast, relief, ReliefStep,
        InkColor, DeepTealColor, TealColor, AmberColor, CreamColor);
}
[branch] if (capW > 0.0)
{
    float uB = atan2(dir.z, dir.y) / kInkPi;
    float vB = -asin(clamp(dir.x, -1.0, 1.0)) / kInkPi;
    float3 colB = FGlacierInk::Chart(uB, vB, ViewScale, seedI, Warp, Contrast, relief, ReliefStep,
        InkColor, DeepTealColor, TealColor, AmberColor, CreamColor);
    col = lerp(col, colB, capW);
}

// Optional highlights, off by default so the flowing ink has no painted rings.
float rim = 1.0 - saturate(abs(dot(NWS, VWS)));
float edge = 1.0 - smoothstep(0.003, 0.022, abs(lat - 0.958));
float light = 0.35 + 0.65 * saturate(col.g * 3.0);
col *= 1.0 - 0.18 * smoothstep(0.96, 0.99, lat);
col += float3(0.21, 0.76, 1.0) * (rim * rim * rim * LimbGlow);
col += float3(0.68, 0.96, 1.0) * (edge * light * EyeGlow * (0.65 + 0.35 * storm));
return col * EmissiveScale;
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
        "Radii": ue.LinearColor(445.5, 455.5, 810.0, 1.0),
        "FogParams": ue.LinearColor(707.25, 760.25, 0.1, 1.0),
        "FogColor": ue.LinearColor(0.68, 0.85, 0.94, 1.0),
        "DeepColor": ue.LinearColor(0.07, 0.20, 0.34, 1.0),
        "AbyssBlue": ue.LinearColor(0.003, 0.060, 0.117, 1.0),
        "SurfaceBlue": ue.LinearColor(0.20, 0.69, 0.84, 1.0),
        "GroveAxis": ue.LinearColor(1, 0, 0, 1),
        "MistMotion": ue.LinearColor(0, 1, 1, 1),
    }
    for i, (key, default_val) in enumerate(vec_defaults.items()):
        p = mel.create_material_expression(mat, ue.MaterialExpressionVectorParameter, -960, -80 + i * 180)
        p.set_editor_property("parameter_name", key)
        p.set_editor_property("default_value", default_val)
        sources[key] = p

    shell = mel.create_material_expression(mat, ue.MaterialExpressionScalarParameter, -960, 1920)
    shell.set_editor_property("parameter_name", "ShellRadiusM")
    shell.set_editor_property("default_value", 677.25)
    sources["ShellRadiusM"] = shell
    fog = make_custom(mat, ATMO_CODE, list(sources.keys()), ue.CustomMaterialOutputType.CMOT_FLOAT3, -380, 0)
    for key, expr in sources.items():
        assert mel.connect_material_expressions(expr, "", fog, key), f"connect {key}"
    assert mel.connect_material_property(fog, "", mp.MP_EMISSIVE_COLOR)
    save_material(mat, name)


def build_grove_material(name, atlas, masked=True):
    """Ground cover and shrub stems keep their original texture UVs."""
    mat = load_or_create_material(name)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", True)
    # Persist all permutations required by the Nanite foliage meshes before cooking.
    for usage in ("used_with_instanced_static_meshes", "used_with_nanite", "used_with_voxels"):
        mat.set_editor_property(usage, True)
        assert mat.get_editor_property(usage), (name, usage)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED if masked else ue.BlendMode.BLEND_OPAQUE)

    def parameter(kind, key, value, y):
        expr = mel.create_material_expression(mat, kind, -960, y)
        expr.set_editor_property("parameter_name", key)
        expr.set_editor_property("default_value", value)
        return expr

    sources = {
        "Tint": parameter(ue.MaterialExpressionVectorParameter, "Tint", ue.LinearColor(.02, .22, .40, 1), -750),
        "NormalWS": mel.create_material_expression(mat, ue.MaterialExpressionPixelNormalWS, -960, -540),
        "ViewWS": mel.create_material_expression(mat, ue.MaterialExpressionCameraVectorWS, -960, -400),
    }
    sample = mel.create_material_expression(mat, ue.MaterialExpressionTextureSample, -960, 0)
    texture = ue.load_asset("/Game/Fishermans_Cabin/Textures/" + atlas)
    assert texture, atlas
    sample.set_editor_property("texture", texture)
    if masked:
        assert mel.connect_material_property(sample, "A", mp.MP_OPACITY_MASK)
    sources["Albedo"] = sample
    code = """
float value = 0.24 + 1.55 * sqrt(saturate(dot(Albedo.rgb, float3(0.30,0.60,0.10))));
float rim = 1.0 - saturate(abs(dot(NormalWS, ViewWS)));
return Tint.rgb * value * (0.72 + float3(0.7, 1.5, 1.25) * rim * rim * rim);
"""
    pigment = make_custom(mat, code, list(sources), ue.CustomMaterialOutputType.CMOT_FLOAT3, -480, -300)
    for key, node in sources.items():
        assert mel.connect_material_expressions(node, "", pigment, key), key
    assert mel.connect_material_property(pigment, "", mp.MP_BASE_COLOR)
    # A soft blue fill keeps the canopy legible in the solid shell's shadow.
    fill = parameter(ue.MaterialExpressionScalarParameter, "Fill", .42, 380)
    glow = mel.create_material_expression(mat, ue.MaterialExpressionMultiply, -260, 120)
    assert mel.connect_material_expressions(pigment, "", glow, "A")
    assert mel.connect_material_expressions(fill, "", glow, "B")
    assert mel.connect_material_property(glow, "", mp.MP_EMISSIVE_COLOR)
    save_material(mat, name)


def build_cloud_shell_material():
    """Single-pass, opaque cloud shell with body-local tidal advection."""
    name = "M_GlacierCloudShell"
    mat = load_or_create_material(name)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)

    local_pos = mel.create_material_expression(mat, ue.MaterialExpressionLocalPosition, -960, -600)
    local_pos.set_editor_property("local_origin", ue.LocalPositionOrigin.PRIMITIVE)
    local_pos.set_editor_property("included_offsets", ue.PositionIncludedOffsets.EXCLUDE_OFFSETS)

    sources = {
        "LocalPos": local_pos,
        "NWS": mel.create_material_expression(mat, ue.MaterialExpressionPixelNormalWS, -960, -810),
        "VWS": mel.create_material_expression(mat, ue.MaterialExpressionCameraVectorWS, -960, -950),
        "PreviewTime": mel.create_material_expression(mat, ue.MaterialExpressionTime, -960, -1090),
    }
    axis = mel.create_material_expression(mat, ue.MaterialExpressionConstant3Vector, -960, -1260)
    axis.set_editor_property("constant", ue.LinearColor(0.42, -0.58, 0.70, 1.0))
    sources["SiteAxisLocal"] = axis
    for index, key in enumerate(("ClockPlusOne", "Storm")):
        p = mel.create_material_expression(mat, ue.MaterialExpressionScalarParameter, -960, -1460 - 120 * index)
        p.set_editor_property("parameter_name", key)
        p.set_editor_property("use_custom_primitive_data", True)
        p.set_editor_property("primitive_data_index", index)
        sources[key] = p
    y = -420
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
    """Author MI_GlacierCloudShell so ink parameters & colour stops are editable in the Details panel."""
    name = "MI_GlacierCloudShell"
    mi_pkg = f"{PKG}/{name}"
    clear_readonly(mi_pkg)
    if lib.does_asset_exist(mi_pkg):
        mi = ue.load_asset(mi_pkg)
        assert mi and mi.get_editor_property("parent") == ue.load_asset(f"{PKG}/M_GlacierCloudShell")
        ue.log(f"[Glacier] Preserved authored overrides on {mi_pkg}")
        return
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


if __name__ == "__main__":
    flags = ue.SystemLibrary.get_command_line()
    shell_only = "GlacierShellOnly" in flags
    interior_only = "GlacierInteriorOnly" in flags
    mist_only = "GlacierMistOnly" in flags
    assert sum((shell_only, interior_only, mist_only)) <= 1
    if not shell_only:
        build_atmosphere_material()
    if not (shell_only or mist_only):
        build_grove_material("M_GlacierTwigs", "Foliage/T_Bark_DO", masked=False)
        build_grove_material("M_GlacierShrub", "Foliage/T_Bush_DO")
        build_grove_material("M_GlacierMeadow", "Tiling_Textures/Foliage_Atlas/T_Foliage_Atlas_DO")
    if not (interior_only or mist_only):
        build_cloud_shell_material()
        build_cloud_shell_instance()
    ue.log("[Glacier] PASS requested materials built and saved.")
