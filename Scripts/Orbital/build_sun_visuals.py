"""Rebuild the Languen V (阑宿五) visuals: black-red photosphere + camera-facing corona / flare billboard.

Run inside the running editor (``python -m steeragents py Scripts/Orbital/build_sun_visuals.py``)
or from ``build_orbital_solar_system.py`` (which imports the two builders below).

Both materials are procedural (no textures), so the star stays crisp at any distance:

* ``M_OrbitalSun``    - unlit opaque photosphere: warped fBm granulation, a bright vein network,
  black sunspot umbrae, limb darkening and a thin ignited chromosphere rim.
* ``M_OrbitalCorona`` - unlit additive billboard.  The quad is rotated to face the camera in the
  vertex shader (World Position Offset), and the pixel shader evaluates the *impact parameter*
  (distance between the view ray and the star centre) instead of a Fresnel term, so the glow
  fades to exactly zero at the outer edge and never shows a hard shell silhouette.
  The same quad draws the animated prominences / flares outside the limb.
"""
from pathlib import Path
import stat
import sys

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT  # noqa: E402

MATERIAL_FOLDER = "/Game/Orbital/Materials"

# Tunable look of the star.  These values are written both into the parent materials (as parameter
# defaults) and into the Material Instances the level assigns, so both stay in sync.
SUN_SCALARS = {
    "FlowSpeed": 1.0,
    "EmissiveScale": 1.0,
}
SUN_COLORS = {
    "DeepColor": (0.015, 0.000, 0.000, 1.0),
    "MidColor": (0.460, 0.008, 0.002, 1.0),
    "HotColor": (2.700, 0.230, 0.018, 1.0),
    "RimColor": (3.200, 0.330, 0.030, 1.0),
}
HALO_SCALARS = {
    "FlowSpeed": 1.0,
    "EmissiveScale": 1.0,
    "FlareScale": 2.6,
    # Geometry: overridden at runtime from AOrbitalSunActor (SunRadius / HaloRadius).
    "SunRadius": 225000.0,
    "HaloRadius": 600000.0,
    "HalfSize": 612000.0,
}
HALO_COLORS = {
    "InnerColor": (2.600, 0.300, 0.030, 1.0),
    "CoronaColor": (1.100, 0.070, 0.012, 1.0),
    "OuterColor": (0.420, 0.006, 0.002, 1.0),
    "FlareColor": (2.400, 0.200, 0.016, 1.0),
}

# Shared HLSL: value noise + 4 octave fBm (hash without sine, seamless on a sphere).
_NOISE_HLSL = r"""
struct FSolarNoise
{
    static float3 hash33(float3 p3)
    {
        p3 = frac(p3 * float3(0.1031, 0.1030, 0.0973));
        p3 += dot(p3, p3.yxz + 33.33);
        return frac((p3.xxy + p3.yxx) * p3.zyx) * 2.0 - 1.0;
    }

    // Gradient noise: no axis aligned lattice artefacts, so the cells stay organic at any scale.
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

    // Fixed rotation between octaves so successive lattices never line up.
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

SUN_SHADER_CODE = _NOISE_HLSL + r"""
float3 n = normalize(NormalWS);
float3 v = normalize(ViewDir);
float ndv = saturate(dot(n, v));
float t = Time * FlowSpeed;

// Low frequency domain warp so the convection cells drift instead of sliding as a rigid sheet.
float3 w = n * 2.4 + float3(0.0, 0.0, t * 0.05);
float3 warp = float3(
    FSolarNoise::gnoise(w + float3(3.1, 7.7, 1.3)),
    FSolarNoise::gnoise(w + float3(9.2, 2.8, 5.5)),
    FSolarNoise::gnoise(w + float3(1.7, 4.4, 8.9))) - 0.5;

float3 p = n * 3.0 + warp * 1.5 + float3(t * 0.02, -t * 0.015, t * 0.01);

// fBm values cluster around 0.5; expand the contrast so the cells and the vein network stay crisp.
float big = saturate((FSolarNoise::fbm4(p) - 0.5) * 2.4 + 0.5);
float mid = saturate((FSolarNoise::fbm4(p * 2.7 + float3(11.0, 3.0, 7.0)) - 0.5) * 2.6 + 0.5);
float veins = pow(saturate(1.0 - abs(2.0 * mid - 1.0)), 8.0);
float fine = saturate((FSolarNoise::fbm2(p * 7.5 + float3(23.0, 5.0, 2.0)) - 0.5) * 2.8 + 0.5);
float crackle = pow(saturate(1.0 - abs(2.0 * fine - 1.0)), 8.0);

// Black sunspot umbrae.
float spotN = FSolarNoise::fbm4(n * 1.35 + float3(5.0, 2.0, 9.0) + t * 0.008);
float spot = smoothstep(0.55, 0.40, spotN);

float heat = saturate(big * 0.7 + mid * 0.3);
float active = smoothstep(0.35, 0.85, heat) * (1.0 - spot);

float3 col = lerp(DeepColor.rgb, MidColor.rgb, smoothstep(0.32, 0.88, heat));
float network = saturate(veins * (0.45 + 1.0 * active) + crackle * (0.30 + 0.55 * active));
col = lerp(col, HotColor.rgb, network);
col *= lerp(0.75, 1.10, fine);
col *= lerp(1.0, 0.10, spot);

// Active regions: the hottest plateaus flare up next to the umbrae.
col += HotColor.rgb * active * 0.14;

// Limb darkening, then a thin ignited chromosphere rim so the disc edge stays crisp.
float limb = pow(ndv, 0.5);
col *= lerp(0.30, 1.0, limb);
float rim = pow(1.0 - ndv, 5.0);
col += RimColor.rgb * rim;

return col * EmissiveScale;
"""

HALO_VERTEX_CODE = r"""
// Rotate the quad into a camera facing billboard centred on the star.
float3 centre = SunCenter;
float3 fwd = normalize(CamPos - centre);
float3 upRef = abs(fwd.z) > 0.95 ? float3(0.0, 1.0, 0.0) : float3(0.0, 0.0, 1.0);
float3 rgt = normalize(cross(upRef, fwd));
float3 upv = cross(fwd, rgt);
float2 q = UV * 2.0 - 1.0;
float3 target = centre + (rgt * q.x + upv * q.y) * HalfSize;
return target - WorldPos;
"""

HALO_SHADER_CODE = _NOISE_HLSL + r"""
float sunR = max(SunRadius, 1.0);
float outerR = max(HaloRadius, sunR * 1.05);

// Impact parameter: perpendicular distance between the view ray and the star centre.
// b == SunRadius exactly on the silhouette at any camera distance, so r == 1 is the true limb.
float3 ray = normalize(WorldPos - CamPos);
float3 toCentre = SunCenter - CamPos;
float b = length(cross(ray, toCentre));
float r = b / sunR;
float x = max(r - 1.0, 0.0);
float span = max(outerR / sunR - 1.0, 0.001);
float fade = saturate(1.0 - x / span);
if (fade <= 0.0)
{
    return float3(0.0, 0.0, 0.0);
}

float t = Time * FlowSpeed;

// Three smooth glow layers, all reaching zero at the quad border.
float inner = exp(-x * 16.0) * 1.8;
float corona = exp(-x * 3.6) * 0.55;
float outer = pow(fade, 3.0) * 0.07;
float3 glow = InnerColor.rgb * inner + CoronaColor.rgb * corona + OuterColor.rgb * outer;

// Prominences: noise sampled on a cylinder (direction, outward flow) so the tongues stream
// radially and never show an angular seam.  Low radial frequency keeps them stretched outward.
float2 q = UV * 2.0 - 1.0;
float2 dir = q / max(length(q), 1e-4);
float n1 = FSolarNoise::fbm4(float3(dir * 4.5, x * 1.3 - t * 0.22));
float n2 = FSolarNoise::gnoise(float3(dir * 16.0, x * 2.4 - t * 0.45 + 7.0));
float n3 = FSolarNoise::gnoise(float3(dir * 34.0, x * 4.0 - t * 0.7 + 1.7));
float tongue = smoothstep(0.48, 0.62, n1);
float reach = exp(-x * (1.5 + 6.0 * (1.0 - n1)));
float filament = 0.45 + 0.55 * n2 + 0.35 * n3;
float flame = tongue * reach * filament;

// Sparse thin coronal rays, only in a few slowly drifting sectors.
float sector = smoothstep(0.35, 0.75, FSolarNoise::gnoise(float3(dir * 2.0, t * 0.05)));
float rayN = FSolarNoise::gnoise(float3(dir * 30.0, x * 0.25 - t * 0.05 + 3.3));
float rays = pow(saturate(rayN), 7.0) * exp(-x * 1.9) * sector;

float3 flare = FlareColor.rgb * ((flame + rays * 1.0) * FlareScale * fade);

float cut = smoothstep(0.99, 1.0, r);
return (glow + flare) * cut * EmissiveScale;
"""


def _clear_readonly(path: Path) -> None:
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def _open_material(mat_name: str):
    assets = ue.EditorAssetLibrary
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mel = ue.MaterialEditingLibrary
    mat_pkg = f"{MATERIAL_FOLDER}/{mat_name}"
    uasset_path = PROJECT_ROOT / "Content" / "Orbital" / "Materials" / f"{mat_name}.uasset"
    _clear_readonly(uasset_path)

    if assets.does_asset_exist(mat_pkg):
        mat = ue.load_asset(mat_pkg)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(mat_name, MATERIAL_FOLDER, ue.Material, ue.MaterialFactoryNew())
    assert mat, f"Failed to create/load {mat_pkg}"
    return mat, mat_pkg, uasset_path


def _node(mat, cls, x, y, **props):
    expr = ue.MaterialEditingLibrary.create_material_expression(mat, cls, x, y)
    for key, value in props.items():
        expr.set_editor_property(key, value)
    return expr


def _custom(mat, x, y, code, description, output_type, input_names):
    expr = _node(
        mat,
        ue.MaterialExpressionCustom,
        x, y,
        code=code,
        description=description,
        output_type=output_type,
    )
    pins = []
    for name in input_names:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    expr.set_editor_property("inputs", pins)
    return expr


def _vector_param(mat, x, y, name, rgba):
    return _node(
        mat, ue.MaterialExpressionVectorParameter, x, y,
        parameter_name=name,
        default_value=ue.LinearColor(*rgba),
    )


def _scalar_param(mat, x, y, name, value):
    return _node(
        mat, ue.MaterialExpressionScalarParameter, x, y,
        parameter_name=name,
        default_value=value,
    )


def _save(mat, mat_pkg, uasset_path):
    mel = ue.MaterialEditingLibrary
    errors = mel.recompile_material(mat)
    assert not errors, errors
    _clear_readonly(uasset_path)
    assert ue.EditorAssetLibrary.save_loaded_asset(mat, only_if_is_dirty=False), f"Failed to save {mat_pkg}"
    ue.log(f"[Orbital] Saved solar material: {mat_pkg}")


def build_sun_material() -> None:
    """Black-red photosphere material (unlit, opaque)."""
    mat, mat_pkg, uasset_path = _open_material("M_OrbitalSun")
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)

    inputs = ("NormalWS", "ViewDir", "Time", "FlowSpeed", "EmissiveScale",
              "DeepColor", "MidColor", "HotColor", "RimColor")
    custom = _custom(
        mat, -420, -120, SUN_SHADER_CODE, "Black-Red Solar Photosphere",
        ue.CustomMaterialOutputType.CMOT_FLOAT3, inputs,
    )

    normal_ws = _node(mat, ue.MaterialExpressionVertexNormalWS, -820, -420)
    view_dir = _node(mat, ue.MaterialExpressionCameraVectorWS, -820, -320)
    time_node = _node(mat, ue.MaterialExpressionTime, -820, -220)
    flow = _scalar_param(mat, -820, -120, "FlowSpeed", SUN_SCALARS["FlowSpeed"])
    em_scale = _scalar_param(mat, -820, -20, "EmissiveScale", SUN_SCALARS["EmissiveScale"])
    deep = _vector_param(mat, -820, 80, "DeepColor", SUN_COLORS["DeepColor"])
    mid = _vector_param(mat, -820, 240, "MidColor", SUN_COLORS["MidColor"])
    hot = _vector_param(mat, -820, 400, "HotColor", SUN_COLORS["HotColor"])
    rim = _vector_param(mat, -820, 560, "RimColor", SUN_COLORS["RimColor"])

    mel = ue.MaterialEditingLibrary
    assert mel.connect_material_expressions(normal_ws, "", custom, "NormalWS")
    assert mel.connect_material_expressions(view_dir, "", custom, "ViewDir")
    assert mel.connect_material_expressions(time_node, "", custom, "Time")
    assert mel.connect_material_expressions(flow, "", custom, "FlowSpeed")
    assert mel.connect_material_expressions(em_scale, "", custom, "EmissiveScale")
    assert mel.connect_material_expressions(deep, "RGB", custom, "DeepColor")
    assert mel.connect_material_expressions(mid, "RGB", custom, "MidColor")
    assert mel.connect_material_expressions(hot, "RGB", custom, "HotColor")
    assert mel.connect_material_expressions(rim, "RGB", custom, "RimColor")
    assert mel.connect_material_property(custom, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

    _save(mat, mat_pkg, uasset_path)


def build_halo_material() -> None:
    """Corona + flare billboard material (unlit, additive, vertex-shader billboard)."""
    mat, mat_pkg, uasset_path = _open_material("M_OrbitalCorona")
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("two_sided", True)

    mel = ue.MaterialEditingLibrary

    # --- vertex stage: face the camera -------------------------------------------------
    wpo = _custom(
        mat, -420, 320, HALO_VERTEX_CODE, "Camera Facing Halo Billboard",
        ue.CustomMaterialOutputType.CMOT_FLOAT3, ("UV", "CamPos", "SunCenter", "HalfSize", "WorldPos"),
    )
    uv_v = _node(mat, ue.MaterialExpressionTextureCoordinate, -820, 240)
    cam_v = _node(mat, ue.MaterialExpressionCameraPositionWS, -820, 340)
    centre_v = _node(mat, ue.MaterialExpressionActorPositionWS, -820, 440)
    half_v = _scalar_param(mat, -820, 540, "HalfSize", HALO_SCALARS["HalfSize"])
    # The offset must be computed from the pre-offset vertex position.
    wpos_v = _node(
        mat, ue.MaterialExpressionWorldPosition, -820, 640,
        world_position_shader_offset=ue.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS,
    )
    assert mel.connect_material_expressions(uv_v, "", wpo, "UV")
    assert mel.connect_material_expressions(cam_v, "", wpo, "CamPos")
    assert mel.connect_material_expressions(centre_v, "", wpo, "SunCenter")
    assert mel.connect_material_expressions(half_v, "", wpo, "HalfSize")
    assert mel.connect_material_expressions(wpos_v, "", wpo, "WorldPos")
    assert mel.connect_material_property(wpo, "", ue.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    # --- pixel stage: analytic corona + flares ------------------------------------------
    inputs = ("WorldPos", "CamPos", "SunCenter", "UV", "Time", "FlowSpeed", "EmissiveScale",
              "SunRadius", "HaloRadius", "FlareScale",
              "InnerColor", "CoronaColor", "OuterColor", "FlareColor")
    custom = _custom(
        mat, -420, -160, HALO_SHADER_CODE, "Solar Corona And Flares",
        ue.CustomMaterialOutputType.CMOT_FLOAT3, inputs,
    )
    wpos_p = _node(mat, ue.MaterialExpressionWorldPosition, -860, -520)
    cam_p = _node(mat, ue.MaterialExpressionCameraPositionWS, -860, -420)
    centre_p = _node(mat, ue.MaterialExpressionActorPositionWS, -860, -320)
    uv_p = _node(mat, ue.MaterialExpressionTextureCoordinate, -860, -220)
    time_node = _node(mat, ue.MaterialExpressionTime, -860, -120)
    flow = _scalar_param(mat, -860, -20, "FlowSpeed", HALO_SCALARS["FlowSpeed"])
    em_scale = _scalar_param(mat, -860, 80, "EmissiveScale", HALO_SCALARS["EmissiveScale"])
    sun_r = _scalar_param(mat, -860, 180, "SunRadius", HALO_SCALARS["SunRadius"])
    halo_r = _scalar_param(mat, -860, 280, "HaloRadius", HALO_SCALARS["HaloRadius"])
    flare_s = _scalar_param(mat, -860, 380, "FlareScale", HALO_SCALARS["FlareScale"])
    inner_c = _vector_param(mat, -860, 480, "InnerColor", HALO_COLORS["InnerColor"])
    corona_c = _vector_param(mat, -860, 640, "CoronaColor", HALO_COLORS["CoronaColor"])
    outer_c = _vector_param(mat, -860, 800, "OuterColor", HALO_COLORS["OuterColor"])
    flare_c = _vector_param(mat, -860, 960, "FlareColor", HALO_COLORS["FlareColor"])

    assert mel.connect_material_expressions(wpos_p, "", custom, "WorldPos")
    assert mel.connect_material_expressions(cam_p, "", custom, "CamPos")
    assert mel.connect_material_expressions(centre_p, "", custom, "SunCenter")
    assert mel.connect_material_expressions(uv_p, "", custom, "UV")
    assert mel.connect_material_expressions(time_node, "", custom, "Time")
    assert mel.connect_material_expressions(flow, "", custom, "FlowSpeed")
    assert mel.connect_material_expressions(em_scale, "", custom, "EmissiveScale")
    assert mel.connect_material_expressions(sun_r, "", custom, "SunRadius")
    assert mel.connect_material_expressions(halo_r, "", custom, "HaloRadius")
    assert mel.connect_material_expressions(flare_s, "", custom, "FlareScale")
    assert mel.connect_material_expressions(inner_c, "RGB", custom, "InnerColor")
    assert mel.connect_material_expressions(corona_c, "RGB", custom, "CoronaColor")
    assert mel.connect_material_expressions(outer_c, "RGB", custom, "OuterColor")
    assert mel.connect_material_expressions(flare_c, "RGB", custom, "FlareColor")
    assert mel.connect_material_property(custom, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

    _save(mat, mat_pkg, uasset_path)


def build_material_instances() -> None:
    """Author the two Material Instances that own every tunable value of the star.

    ``MI_OrbitalSun`` / ``MI_OrbitalCorona`` are what the level assigns to the sun components, so
    the whole look is editable in the Details panel.  Duplicate them (e.g. ``MI_PlanetAtmosphere``)
    to reuse the corona billboard for another body.
    """
    for name, parent_name, scalars, colors in (
        ("MI_OrbitalSun", "M_OrbitalSun", SUN_SCALARS, SUN_COLORS),
        ("MI_OrbitalCorona", "M_OrbitalCorona", HALO_SCALARS, HALO_COLORS),
    ):
        assets = ue.EditorAssetLibrary
        mel = ue.MaterialEditingLibrary
        mi_pkg = f"{MATERIAL_FOLDER}/{name}"
        uasset_path = PROJECT_ROOT / "Content" / "Orbital" / "Materials" / f"{name}.uasset"
        _clear_readonly(uasset_path)

        if assets.does_asset_exist(mi_pkg):
            mi = ue.load_asset(mi_pkg)
        else:
            mi = ue.AssetToolsHelpers.get_asset_tools().create_asset(
                name, MATERIAL_FOLDER, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
        assert mi, f"Failed to create/load {mi_pkg}"

        parent = ue.load_asset(f"{MATERIAL_FOLDER}/{parent_name}")
        assert parent, f"Missing parent material {parent_name}"
        mel.set_material_instance_parent(mi, parent)
        for param, value in scalars.items():
            mel.set_material_instance_scalar_parameter_value(mi, param, float(value))
        for param, rgba in colors.items():
            mel.set_material_instance_vector_parameter_value(mi, param, ue.LinearColor(*rgba))
        mel.update_material_instance(mi)

        _clear_readonly(uasset_path)
        assert assets.save_loaded_asset(mi, only_if_is_dirty=False), f"Failed to save {mi_pkg}"
        ue.log(f"[Orbital] Saved solar material instance: {mi_pkg}")


def assign_sun_materials(sun_actor) -> None:
    """Bind the Material Instances to the placed sun actor (call with Lvl_Cosmos loaded)."""
    comps = {c.get_name(): c for c in sun_actor.get_components_by_class(ue.StaticMeshComponent)}
    for comp_name, mi_name in (("PhotosphereMesh", "MI_OrbitalSun"), ("CoronaMesh", "MI_OrbitalCorona")):
        comp = comps.get(comp_name)
        mi = ue.load_asset(f"{MATERIAL_FOLDER}/{mi_name}")
        assert comp and mi, f"Cannot assign {mi_name} to {comp_name}"
        comp.set_material(0, mi)
    ue.log("[Orbital] Assigned MI_OrbitalSun / MI_OrbitalCorona to the sun actor")


def main() -> None:
    build_sun_material()
    build_halo_material()
    build_material_instances()


if __name__ == "__main__":
    main()
