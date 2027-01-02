"""Compile graphite, suspended masonry and the temple concrete."""
import stat
import sys
from pathlib import Path
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

folder = '/Game/WFC/Temple'
tools = u.AssetToolsHelpers.get_asset_tools()
mel = u.MaterialEditingLibrary
lib = u.EditorAssetLibrary
mp = u.MaterialProperty


def writable(name):
    path = PROJECT_ROOT / 'Content/WFC/Temple' / (name + '.uasset')
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def surface(name, color, movement, glow):
    writable(name)
    path = folder + '/' + name
    mat = u.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        name, folder, u.Material, u.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("two_sided", False)

    def make(cls, x, y, **properties):
        obj = mel.create_material_expression(mat, cls, x, y)
        for k, v in properties.items():
            obj.set_editor_property(k, v)
        return obj

    base = make(u.MaterialExpressionConstant3Vector,-400,-220,constant=u.LinearColor(*color,1))
    rough = make(u.MaterialExpressionConstant,-390,-35,r=.78)
    assert mel.connect_material_property(base,'',mp.MP_BASE_COLOR)
    assert mel.connect_material_property(rough,'',mp.MP_ROUGHNESS)
    pos = make(u.MaterialExpressionWorldPosition,-1150,200)
    time = make(u.MaterialExpressionTime,-1150,425)

    def custom(label, y, code, prop):
        pins = []
        for key in ('P','Seconds'):
            pin = u.CustomInput()
            pin.set_editor_property('input_name',key)
            pins.append(pin)
        expr = make(u.MaterialExpressionCustom,-540,y,code=code,description=label,inputs=pins,
                    output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
        assert mel.connect_material_expressions(pos,'',expr,'P')
        assert mel.connect_material_expressions(time,'',expr,'Seconds')
        assert mel.connect_material_property(expr,'',prop)

    if glow:
        custom('Mother of pearl',215,"""
float t = dot(P.xyz, float3(.0023,-.0016,.0019)) + Seconds*.022;
float3 band = .5 + .5*cos(6.283185*(t-float3(0.,.3333,.6667)));
return (band*band + .17) * """ + str(glow) + ';',mp.MP_EMISSIVE_COLOR)
    if movement:
        custom('Slow levitation',460,"""
float phase = Seconds*.27 + dot(P.xy,float2(.00035,.00011));
return float3(0.,0.,sin(phase)) * """ + str(movement) + ';',mp.MP_WORLD_POSITION_OFFSET)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    return mat


surface('M_TempleBark',(.025,.022,.023),0,0)
surface('M_TempleOrbit',(.018,.019,.024),52.,0)
surface('M_TempleSpectrum',(.18,.18,.18),0,2.3)
# Rebuild the receiving concrete surface as part of this pass.
import runpy
runpy.run_path(str(PROJECT_ROOT/'Scripts/WFC/build_temple_surface.py'))
