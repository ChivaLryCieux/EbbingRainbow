"""UE Python commandlet. Generate the crisp procedural Outer-Wilds-style starfield skybox material."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

mel = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
name = "M_OrbitalSkybox"
folder = "/Game/Orbital/Materials"
path = f"{folder}/{name}"
out = ue.CustomMaterialOutputType


def build(mat: ue.Material) -> None:
    def node(cls, x: int, y: int, **props):
        expr = mel.create_material_expression(mat, cls, x, y)
        for key, value in props.items():
            expr.set_editor_property(key, value)
        return expr

    def scalar(param_name: str, y: int, default_val: float):
        return node(
            ue.MaterialExpressionScalarParameter,
            -900,
            y,
            parameter_name=param_name,
            default_value=default_val,
        )

    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    view_dir = node(ue.MaterialExpressionCameraVectorWS, -900, -240)
    emissive_scale = scalar("EmissiveScale", -40, 1.0)
    star_brightness = scalar("StarBrightness", 120, 1.0)
    star_density = scalar("StarDensity", 280, 1.0)

    hlsl_code = """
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
        baseProb = 0.19;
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
        baseProb = 0.15;
        rMinPx = 0.90;
        rMaxPx = 1.15;
        bMin = 0.28;
        bMax = 0.95;
        brightExp = 2.6;
        layerCluster = lerp(1.0, clusterMod, 0.55);
    }
    else if (layer == 2)
    {
        // Medium crisp white stars
        rotAxis = normalize(float3(-0.52, 0.31, 0.79));
        rotAng = 2.31;
        gridN = 32.0;
        baseProb = 0.13;
        rMinPx = 1.05;
        rMaxPx = 1.38;
        bMin = 0.65;
        bMax = 2.00;
        brightExp = 3.0;
        layerCluster = lerp(1.0, clusterMod, 0.25);
    }
    else
    {
        // Sparse bright anchor stars
        rotAxis = normalize(float3(0.29, -0.84, -0.45));
        rotAng = 1.05;
        gridN = 14.0;
        baseProb = 0.12;
        rMinPx = 1.22;
        rMaxPx = 1.65;
        bMin = 1.60;
        bMax = 4.60;
        brightExp = 2.6;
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

        h = h * 747796405u + 2891336453u;
        uint w2 = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        float rY = float((w2 ^ (w2 >> 22u)) & 0x00FFFFFFu) / 16777216.0;

        h = h * 747796405u + 2891336453u;
        uint w3 = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        float rSize = float((w3 ^ (w3 >> 22u)) & 0x00FFFFFFu) / 16777216.0;

        h = h * 747796405u + 2891336453u;
        uint w4 = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        float rBright = float((w4 ^ (w4 >> 22u)) & 0x00FFFFFFu) / 16777216.0;

        h = h * 747796405u + 2891336453u;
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
        float rAng = min(lerp(rMinPx, rMaxPx, rSize) * pxAng, cellMinRad * 0.48);

        float dNorm = angDist / max(rAng, 1e-5);
        if (dNorm < 2.0)
        {
            float starMask = exp(-2.2 * dNorm * dNorm) * (1.0 - smoothstep(1.35, 2.0, dNorm));
            float bright = lerp(bMin, bMax, pow(rBright, brightExp));

            // Predominantly crisp neutral white with subtle cool/warm starlight variation.
            float3 tint = float3(1.00, 0.99, 0.98);
            if (rTemp < 0.18) tint = float3(0.86, 0.92, 1.00);
            else if (rTemp > 0.88) tint = float3(1.00, 0.95, 0.87);

            skyColor += tint * (bright * starMask * StarBrightness);
        }
    }
}

return skyColor * EmissiveScale;
"""

    pins = []
    for key in ("ViewDir", "EmissiveScale", "StarBrightness", "StarDensity"):
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)

    custom_expr = node(
        ue.MaterialExpressionCustom,
        -350,
        0,
        inputs=pins,
        description="Procedural Crisp Outer-Wilds Starfield",
        output_type=out.CMOT_FLOAT3,
        code=hlsl_code,
    )
    assert mel.connect_material_expressions(view_dir, "", custom_expr, "ViewDir")
    assert mel.connect_material_expressions(emissive_scale, "", custom_expr, "EmissiveScale")
    assert mel.connect_material_expressions(star_brightness, "", custom_expr, "StarBrightness")
    assert mel.connect_material_expressions(star_density, "", custom_expr, "StarDensity")
    assert mel.connect_material_property(custom_expr, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)


def main() -> None:
    if "-OrbitalVerifyMaterial" in ue.SystemLibrary.get_command_line():
        mat = ue.load_asset(path)
        assert mat, f"Missing {path}"
        errors = mel.recompile_material(mat)
        assert not errors, errors
        ue.log("[Orbital] Verified " + path)
        return

    mat_file = PROJECT_ROOT / "Content/Orbital/Materials" / f"{name}.uasset"
    if assets.does_asset_exist(path):
        if mat_file.exists():
            mat_file.chmod(mat_file.stat().st_mode | stat.S_IWRITE)
        mat = ue.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, ue.Material, ue.MaterialFactoryNew()
        )
    build(mat)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    if mat_file.exists():
        mat_file.chmod(mat_file.stat().st_mode | stat.S_IWRITE)
    assert assets.save_loaded_asset(mat, only_if_is_dirty=False), f"Failed to save {path}"
    ue.log("[Orbital] Saved " + path)


if __name__ == "__main__":
    main()
