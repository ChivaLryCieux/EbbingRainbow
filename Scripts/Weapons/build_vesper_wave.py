"""Build the double-sided Vesper projectile material on the UE basic plane."""
import stat
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

folder = "/Game/Weapons/Generated/Fifth_Vesper"
name = "M_VesperWave"
path = PROJECT_ROOT / "Content" / folder.removeprefix("/Game/") / (name + ".uasset")
mel = ue.MaterialEditingLibrary
if path.exists():
    path.chmod(path.stat().st_mode | stat.S_IWRITE)
    mat = ue.load_asset(folder + "/" + name)
    mel.delete_all_material_expressions(mat)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, ue.Material, ue.MaterialFactoryNew())

mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
pos = mel.create_material_expression(mat, ue.MaterialExpressionLocalPosition, -850, 0)
pos.set_editor_property("local_origin", ue.LocalPositionOrigin.PRIMITIVE)
time = mel.create_material_expression(mat, ue.MaterialExpressionTime, -850, 200)
wave = mel.create_material_expression(mat, ue.MaterialExpressionCustom, -440, 0)
wave.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
wave.set_editor_property("description", "Vesper crescent / violet wake")
wave.set_editor_property("code", """
// Local +X is the leading edge. The two arcs meet at the wing tips.
float x = LocalCm.x / 50.0;
float y = LocalCm.y / 46.0;
float wing = abs(y);
float taper = saturate(1.0 - y*y);
float front = 0.23 - 0.82 * (1.0 - sqrt(saturate(1.0 - 0.97*y*y)));
float d = front - x;
float aa = clamp(fwidth(d) * 0.5, 0.003, 0.095);
float width = 0.25*taper;
float blade = smoothstep(-aa, aa, d) * (1.0-smoothstep(width-aa, width+aa, d));
float edge = 0.033*sqrt(taper);
float core = (1.0-smoothstep(edge-aa, edge+aa, abs(d-edge))) * edge/max(edge, aa);
float glow = exp2(-9.0*abs(d)) * taper;

// A thin second arc breaks up as the energy streams out toward both tips.
float ripple = sin(wing*23.0 - Seconds*16.0);
float trail = d - (0.39 + 0.025*ripple)*taper;
float thread = (1.0-smoothstep(0.0, 0.022+aa, abs(trail))) * (0.6+0.4*ripple)*taper;
float3 violet = lerp(float3(1.25, 0.05, 4.8), float3(0.30, 0.01, 1.4), saturate(d*4.0));
float3 light = violet*blade + float3(3.5, 1.45, 5.8)*core;
light += float3(0.50, 0.015, 1.65)*glow + float3(1.55, 0.08, 3.3)*thread;
return light * (1.0-smoothstep(0.94, 1.0, wing)) * (1.0-smoothstep(0.86, 1.0, abs(x)));
""")
inputs = {"LocalCm": pos, "Seconds": time}
pins = []
for key in inputs:
    pin = ue.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
wave.set_editor_property("inputs", pins)
for key, node in inputs.items():
    assert mel.connect_material_expressions(node, "", wave, key)
assert mel.connect_material_property(wave, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
errors = mel.recompile_material(mat)
assert not errors, errors
assert ue.EditorAssetLibrary.save_loaded_asset(mat, only_if_is_dirty=False)
assert path.is_file()
ue.log("[Vesper] Material PASS " + mat.get_path_name())
