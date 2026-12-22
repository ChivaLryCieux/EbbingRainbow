"""Rebuild the opaque white electromagnetic sphere with a view-dependent ink rim."""
import stat
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

name = "M_DronePulse"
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
mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)

expr = mel.create_material_expression(mat, ue.MaterialExpressionCustom, -370, 0)
inputs = {"Surface": ue.MaterialExpressionPixelNormalWS,
          "Eye": ue.MaterialExpressionCameraVectorWS, "Seconds": ue.MaterialExpressionTime}
pins = []
for key in inputs:
    pin = ue.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
expr.set_editor_property("inputs", pins)
expr.set_editor_property("description", "White plasma / ink silhouette")
expr.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
expr.set_editor_property("code", """
float3 n = normalize(Surface);
float facing = saturate(dot(n, normalize(Eye)));
float rim = smoothstep(.435, .49, facing);
float wave = n.z + .36*n.x + .21*sin(Seconds*6 + 3*n.y);
wave += .027*sin(n.x*36 + Seconds*13) + .012*sin(n.y*74 - Seconds*20);
float filament = 1-smoothstep(.006,.033,abs(wave));
float3 core = float3(1.9,1.93,2.0) * (.94+.06*sin(Seconds*10));
core = lerp(core, float3(.12,.31,.55), filament);
return lerp(float3(.001,.001,.002),core,rim);
""")
for i, (key, cls) in enumerate(inputs.items()):
    node = mel.create_material_expression(mat, cls, -790, -240 + 220*i)
    assert mel.connect_material_expressions(node, "", expr, key)
assert mel.connect_material_property(expr, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(mat)
assert ue.EditorAssetLibrary.save_loaded_asset(mat, only_if_is_dirty=False)
ue.log("[Sanctum] Saved " + mat.get_path_name())
