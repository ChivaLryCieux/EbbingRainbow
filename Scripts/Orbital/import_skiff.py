"""Run with UnrealEditor-Cmd -run=pythonscript -AllowCommandletRendering after model_skiff.py."""
from pathlib import Path
import sys
import unreal as ue
sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
from import_meridian import PKG, FINISHES, import_hull, writable, lib, mel, tools

package = '/Game/Orbital/Skiff'
source = PROJECT_ROOT/'Saved/Skiff'
slots = set(FINISHES)-{'Glazing'}
frame = {'Gunmetal','Pearl','Carbon','Copper','Cabin'}


def palette():
    materials = {name: ue.load_asset(PKG+'/MI_Meridian_'+name) for name in slots}
    assert all(materials.values())
    return materials


def canopy_palette():
    name = 'M_SkiffCanopy'
    path = package+'/'+name
    # A mesh reimport can already hold the material via the placed ship's
    # class defaults. Preserve that graph and any edits made in the editor.
    if lib.does_asset_exist(path):
        mat = ue.load_asset(path)
        assert mat.get_editor_property('two_sided')
        assert mat.get_editor_property('blend_mode') == ue.BlendMode.BLEND_TRANSLUCENT
        return dict(palette(), Glazing=mat)
    mat = tools.create_asset(name, package, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)

    def node(cls, x, y, **params):
        expr = mel.create_material_expression(mat, cls, x, y)
        for key, value in params.items():
            expr.set_editor_property(key, value)
        return expr

    def wire(src, dest, pin):
        assert mel.connect_material_expressions(src, '', dest, pin), pin

    # A smoked exterior and a very clear interior, even against a black sky.
    # Only the grazing edges catch the blue-green coating. No scene refraction.
    rim = node(ue.MaterialExpressionFresnel, -900, 0, exponent=3.4, base_reflect_fraction=0.)
    tint = node(ue.MaterialExpressionLinearInterpolate, -350, -300)
    wire(node(ue.MaterialExpressionConstant3Vector, -910, -470,
              constant=ue.LinearColor(.016,.053,.074,1)), tint, 'A')
    wire(node(ue.MaterialExpressionConstant3Vector, -910, -265,
              constant=ue.LinearColor(.24,.54,.61,1)), tint, 'B')
    wire(rim, tint, 'Alpha')
    assert mel.connect_material_property(tint, '', ue.MaterialProperty.MP_EMISSIVE_COLOR)
    outside = node(ue.MaterialExpressionSaturate, -560, 535)
    wire(node(ue.MaterialExpressionTwoSidedSign, -910, 535), outside, 'Input')
    opacity = node(ue.MaterialExpressionLinearInterpolate, -300, 185)
    for pin, y, low, high in [('A', 80, .035, .19), ('B', 295, .46, .84)]:
        amount = node(ue.MaterialExpressionLinearInterpolate, -610, y, const_a=low, const_b=high)
        wire(rim, amount, 'Alpha')
        wire(amount, opacity, pin)
    wire(outside, opacity, 'Alpha')
    assert mel.connect_material_property(opacity, '', ue.MaterialProperty.MP_OPACITY)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    return dict(palette(), Glazing=mat)


pane = import_hull(package, 'SM_SkiffCanopy', source/'SM_SkiffCanopy.fbx',
                   frame|{'Glazing'}, 186.8, canopy_palette)
bounds = pane.get_bounding_box()
assert abs(bounds.max.z-92.5)<1 and abs(bounds.min.x+71.4)<1
import_hull(package, 'SM_Skiff', source/'SM_Skiff.fbx', slots, 751.4, palette)
ue.log('[Skiff] hull and sliding canopy import PASS')
