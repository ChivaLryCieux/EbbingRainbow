"""UE Python commandlet to rebuild the Sanctum drone smoke and sparks material."""
import stat
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

name = "M_DroneExhaust"
folder = "/Game/Sanctum/Art"
asset = PROJECT_ROOT / "Content/Sanctum/Art" / (name + ".uasset")
mel = ue.MaterialEditingLibrary
if asset.exists():
    asset.chmod(asset.stat().st_mode | stat.S_IWRITE)
    mat = ue.load_asset(folder + "/" + name)
    mel.delete_all_material_expressions(mat)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, ue.Material, ue.MaterialFactoryNew())
mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)

uv = mel.create_material_expression(mat, ue.MaterialExpressionTextureCoordinate, -900, -250)
color = mel.create_material_expression(mat, ue.MaterialExpressionVertexColor, -900, 100)


def output(label, y, code, kind, prop):
    expr = mel.create_material_expression(mat, ue.MaterialExpressionCustom, -450, y)
    pins = []
    sources = {"Coord": (uv, ""), "FX": (color, "RGB"), "Fade": (color, "A")}
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    expr.set_editor_property("inputs", pins)
    expr.set_editor_property("code", code)
    expr.set_editor_property("description", label)
    expr.set_editor_property("output_type", kind)
    for key, (src, channel) in sources.items():
        assert mel.connect_material_expressions(src, channel, expr, key)
    assert mel.connect_material_property(expr, "", prop)


# Vertex channels carry heat, spark flag, noise seed and lifetime envelope.
output("Cooling embers", -220, """
float2 p = Coord * 2 - 1;
float core = saturate(1 - dot(p,p));
float3 ash = lerp(float3(.016,.019,.025), float3(.14,.153,.165), FX.b*.55 + (1-Fade)*.45);
float3 hot = float3(3.4,.46,.05) * FX.r * FX.r * core;
return FX.g > .5 ? float3(14,3.8,.32) * (.2 + core) : ash + hot;
""", ue.CustomMaterialOutputType.CMOT_FLOAT3, ue.MaterialProperty.MP_EMISSIVE_COLOR)

output("Turbulent plume", 160, """
float2 p = Coord * 2 - 1;
if (FX.g > .5) return Fade * saturate(1-dot(p,p));
float2 q = p * 2.15 + FX.b * 89;
float sum = 0;
float amp = .57;
[unroll] for(int i=0; i<3; ++i) {
    float2 f = frac(q);
    f = f*f*(3-2*f);
    float h = dot(floor(q),float2(1,57));
    float4 n = frac(sin(h+float4(0,1,57,58))*43758.5453);
    sum += amp * lerp(lerp(n.x,n.y,f.x),lerp(n.z,n.w,f.x),f.y);
    q = mul(float2x2(1.66,1.25,-1.25,1.66),q)+3.1;
    amp *= .52;
}
float rim = saturate(1-dot(p,p));
return Fade * rim * smoothstep(.19,.88,sum + .28*rim);
""", ue.CustomMaterialOutputType.CMOT_FLOAT1, ue.MaterialProperty.MP_OPACITY)

mel.recompile_material(mat)
assert ue.EditorAssetLibrary.save_loaded_asset(mat, only_if_is_dirty=False)
ue.log("[Sanctum] Saved " + mat.get_path_name())
