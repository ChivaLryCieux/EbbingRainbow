"""Build the temple's bronze inlays and dark, shallow reflecting pool surface."""
from pathlib import Path
import stat
import sys
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

name = "M_TempleInlay"
folder = "/Game/WFC/Temple"
asset = PROJECT_ROOT / "Content/WFC/Temple" / (name + ".uasset")
mel = u.MaterialEditingLibrary
if asset.exists():
    asset.chmod(asset.stat().st_mode | stat.S_IWRITE)
    mat = u.load_asset(folder + "/" + name)
    mel.delete_all_material_expressions(mat)
else:
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, u.Material, u.MaterialFactoryNew())
mat.set_editor_property("used_with_instanced_static_meshes", True)


def node(cls, x, y, **properties):
    obj = mel.create_material_expression(mat, cls, x, y)
    for key, value in properties.items():
        obj.set_editor_property(key, value)
    return obj


mp = u.MaterialProperty
tint = node(u.MaterialExpressionVectorParameter, -430, -380,
            parameter_name="Tint", default_value=u.LinearColor(.44, .194, .062, 1))
assert mel.connect_material_property(tint, "", mp.MP_BASE_COLOR)
for index, (pin, key, default) in enumerate([
        (mp.MP_METALLIC, "Metal", .68), (mp.MP_ROUGHNESS, "Roughness", .34)]):
    expr = node(u.MaterialExpressionScalarParameter, -430, -160 + index * 150,
                parameter_name=key, default_value=default)
    assert mel.connect_material_property(expr, "", pin)

sources = {
    "Pos": node(u.MaterialExpressionWorldPosition, -890, 215),
    "Seconds": node(u.MaterialExpressionTime, -890, 405),
    "Ripple": node(u.MaterialExpressionScalarParameter, -890, 570,
                   parameter_name="Ripple", default_value=0.)
}
inputs = []
for key in sources:
    pin = u.CustomInput()
    pin.set_editor_property("input_name", key)
    inputs.append(pin)
wave = node(u.MaterialExpressionCustom, -450, 255,
            inputs=inputs, description="Shallow basin / filtered capillary waves",
            output_type=u.CustomMaterialOutputType.CMOT_FLOAT3, code="""
float2 p = Pos.xy;
float2 gradient = float2(.34, .94) * sin(dot(p,float2(.035,.096))+Seconds*.77)
                + float2(-.7,.2) * sin(dot(p,float2(-.067,.019))-Seconds*.53)
                + float2(.09,.38) * sin(dot(p,float2(.04,.184))+Seconds*1.12);
float atten = saturate(1.-length(fwidth(p))*.036);
return normalize(float3(gradient*Ripple*atten,1.));
""")
for key, src in sources.items():
    assert mel.connect_material_expressions(src, "", wave, key)
assert mel.connect_material_property(wave, "", mp.MP_NORMAL)
errors = mel.recompile_material(mat)
assert not errors, errors
assert u.EditorAssetLibrary.save_loaded_asset(mat, only_if_is_dirty=False)
u.log("[Temple] Saved " + mat.get_path_name())
