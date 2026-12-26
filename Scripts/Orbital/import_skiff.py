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


def ceramic():
    # Fine precast grain only. No building panel grid or projected world coordinates.
    name = 'M_SkiffWhite'
    path = package+'/'+name
    # Never delete expressions held by a loaded hull class default.
    if lib.does_asset_exist(path):
        mat = ue.load_asset(path)
        assert mel.get_material_property_input_node(mat, ue.MaterialProperty.MP_BASE_COLOR)
        return mat
    mat = tools.create_asset(name, package, ue.Material, ue.MaterialFactoryNew())
    precast = ue.load_asset('/Game/Orbital/Materials/M_OrbitalPrecast')
    sample = next(e for e in mel.get_material_expressions(precast)
                  if isinstance(e, ue.MaterialExpressionTextureSample))
    grain = mel.create_material_expression(mat, ue.MaterialExpressionTextureSample, -1040, -180)
    for prop in ('texture', 'sampler_type'):
        grain.set_editor_property(prop, sample.get_editor_property(prop))
    scale = mel.create_material_expression(mat, ue.MaterialExpressionMultiply, -720, -180)
    scale.set_editor_property('const_b', .48)
    bias = mel.create_material_expression(mat, ue.MaterialExpressionAdd, -480, -180)
    bias.set_editor_property('const_b', .635)
    assert mel.connect_material_expressions(grain, 'G', scale, 'A')
    assert mel.connect_material_expressions(scale, '', bias, 'A')
    mp = ue.MaterialProperty
    assert mel.connect_material_property(bias, '', mp.MP_BASE_COLOR)
    for i, (pin, value) in enumerate([(mp.MP_ROUGHNESS, .395), (mp.MP_METALLIC, .13),
                                      (mp.MP_EMISSIVE_COLOR, .056)]):
        node = mel.create_material_expression(mat, ue.MaterialExpressionConstant, -480, 120+i*140)
        node.set_editor_property('r', value)
        assert mel.connect_material_property(node, '', pin)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    return mat


def display_glass():
    # A black backing makes the cover opaque. Keep the specular lobe soft
    # and leave emissive disconnected so it cannot compete with the HUD.
    name = 'M_SkiffDisplayGlass'
    path = package+'/'+name
    mp = ue.MaterialProperty
    if lib.does_asset_exist(path):
        mat = ue.load_asset(path)
        assert mel.get_material_property_input_node(mat, mp.MP_BASE_COLOR)
        assert not mel.get_material_property_input_node(mat, mp.MP_EMISSIVE_COLOR)
        return mat
    mat = tools.create_asset(name, package, ue.Material, ue.MaterialFactoryNew())
    color = mel.create_material_expression(mat, ue.MaterialExpressionConstant3Vector, -400, -250)
    color.set_editor_property('constant', ue.LinearColor(.007,.009,.012,1))
    assert mel.connect_material_property(color, '', mp.MP_BASE_COLOR)
    for pin, value, y in [(mp.MP_SPECULAR, .21, 0), (mp.MP_ROUGHNESS, .27, 150)]:
        node = mel.create_material_expression(mat, ue.MaterialExpressionConstant, -400, y)
        node.set_editor_property('r', value)
        assert mel.connect_material_property(node, '', pin)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    return mat


def accent(slot, rgb, glow):
    name = 'MI_Skiff'+slot
    path = package+'/'+name
    writable(path)
    mi = ue.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        name, package, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, ue.load_asset(PKG+'/MI_Meridian_'+slot))
    assert mel.set_material_instance_vector_parameter_value(mi, 'Coating', ue.LinearColor(*rgb, 1))
    assert mel.set_material_instance_scalar_parameter_value(mi, 'Radiance', glow)
    mel.update_material_instance(mi)
    assert lib.save_loaded_asset(mi, only_if_is_dirty=False)
    return mi


def palette():
    materials = {name: ue.load_asset(PKG+'/MI_Meridian_'+name) for name in slots}
    assert all(materials.values())
    silver = (.79,.81,.84)
    materials.update(Porcelain=ceramic(), Copper=accent('Copper', (.71,.48,.22), .075),
                     IceLight=accent('IceLight', silver, 2.0),
                     Beacon=accent('Beacon', silver, 3.0), DisplayGlass=display_glass())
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
        return dict(finishes, Glazing=mat)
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
    return dict(finishes, Glazing=mat)


finishes = palette()
pane = import_hull(package, 'SM_SkiffCanopy', source/'SM_SkiffCanopy.fbx',
                   frame|{'Glazing'}, 111.9, canopy_palette)
bounds = pane.get_bounding_box()
assert abs(bounds.max.z-119)<2 and abs(bounds.min.y+98.75)<1
ship = import_hull(package, 'SM_Skiff', source/'SM_Skiff.fbx', slots|{'DisplayGlass'}, 737., lambda: finishes)
bounds = ship.get_bounding_box()
assert abs(bounds.max.y-462)<1 and abs(bounds.min.y+462)<1 and abs(bounds.min.z+142)<1
ue.log('[Skiff] hull and rotating canopy import PASS')
