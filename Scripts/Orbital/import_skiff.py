"""Skiff FBX and finishes. Run with -AllowCommandletRendering after model_skiff.py."""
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
mp = ue.MaterialProperty


def material(name):
    path = package+'/'+name
    writable(path)
    if lib.does_asset_exist(path):
        return ue.load_asset(path)
    return tools.create_asset(name, package, ue.Material, ue.MaterialFactoryNew())


def node(mat, cls, x, y, **params):
    expr = mel.create_material_expression(mat, cls, x, y)
    for key, value in params.items():
        expr.set_editor_property(key, value)
    return expr


def wire(src, dest, pin, channel=''):
    assert mel.connect_material_expressions(src, channel, dest, pin), pin


def output(expr, pin):
    assert mel.connect_material_property(expr, '', pin), pin


def constant(mat, pin, value, y):
    # Update the original graph in place: loaded Skiff defaults may root its nodes.
    expr = mel.get_material_property_input_node(mat, pin)
    if isinstance(value, tuple):
        expr = expr or node(mat, ue.MaterialExpressionConstant3Vector, -430, y)
        expr.set_editor_property('constant', ue.LinearColor(*value, 1))
    else:
        expr = expr or node(mat, ue.MaterialExpressionConstant, -430, y)
        expr.set_editor_property('r', value)
    output(expr, pin)


def save_surface(mat, *, backlit=False):
    if not backlit and mel.get_material_property_input_node(mat, mp.MP_EMISSIVE_COLOR):
        assert mel.disconnect_material_property(mat, mp.MP_EMISSIVE_COLOR)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert bool(mel.get_material_property_input_node(mat, mp.MP_EMISSIVE_COLOR)) == backlit
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    return mat


def ceramic():
    mat = material('M_SkiffWhite')
    bias = mel.get_material_property_input_node(mat, mp.MP_BASE_COLOR)
    if not bias:
        precast = ue.load_asset('/Game/Orbital/Materials/M_OrbitalPrecast')
        sample = next(e for e in mel.get_material_expressions(precast)
                      if isinstance(e, ue.MaterialExpressionTextureSample))
        grain = node(mat, ue.MaterialExpressionTextureSample, -1040, -180)
        for prop in ('texture', 'sampler_type'):
            grain.set_editor_property(prop, sample.get_editor_property(prop))
        scale = node(mat, ue.MaterialExpressionMultiply, -720, -180, const_b=.48)
        bias = node(mat, ue.MaterialExpressionAdd, -480, -180)
        wire(grain, scale, 'A', 'G')
        wire(scale, bias, 'A')
        output(bias, mp.MP_BASE_COLOR)
    bias.set_editor_property('const_b', .49)
    constant(mat, mp.MP_ROUGHNESS, .54, 120)
    constant(mat, mp.MP_METALLIC, .075, 260)
    return save_surface(mat)


def display_glass():
    mat = material('M_SkiffDisplayGlass')
    # The smoked surface still reflects the world. Keep the backlight
    # legible in shadow and compensate only partly for bright exteriors.
    constant(mat, mp.MP_BASE_COLOR, (.026,.029,.032), -250)
    constant(mat, mp.MP_SPECULAR, .31, 0)
    constant(mat, mp.MP_ROUGHNESS, .24, 150)
    light = mel.get_material_property_input_node(mat, mp.MP_EMISSIVE_COLOR)
    if not light:
        exposure = node(mat, ue.MaterialExpressionEyeAdaptation, -1270, 390)
        safe = node(mat, ue.MaterialExpressionMax, -1030, 390, const_b=.001)
        response = node(mat, ue.MaterialExpressionDivide, -810, 390, const_a=.009)
        floor = node(mat, ue.MaterialExpressionAdd, -610, 390, const_b=.035)
        light = node(mat, ue.MaterialExpressionClamp, -400, 390, min_default=.045, max_default=.18)
        wire(exposure, safe, 'A')
        wire(safe, response, 'B')
        wire(response, floor, 'A')
        wire(floor, light, 'Input')
        output(light, mp.MP_EMISSIVE_COLOR)
    assert isinstance(light, ue.MaterialExpressionClamp)
    return save_surface(mat, backlit=True)


def translucent(name):
    mat = material(name)
    mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property('translucency_lighting_mode',
                            ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property('two_sided', True)
    return mat


def canopy():
    mat = translucent('M_SkiffCanopy')
    # The visor is a single outward-facing skin. Cull its back faces so
    # even grazing specular reflections never veil the pilot's sightline.
    mat.set_editor_property('two_sided', False)
    tint = (mel.get_material_property_input_node(mat, mp.MP_BASE_COLOR) or
            mel.get_material_property_input_node(mat, mp.MP_EMISSIVE_COLOR))
    opacity = mel.get_material_property_input_node(mat, mp.MP_OPACITY)
    if not tint:
        rim = node(mat, ue.MaterialExpressionFresnel, -900, 0, exponent=3.4, base_reflect_fraction=0.)
        tint = node(mat, ue.MaterialExpressionLinearInterpolate, -350, -300)
        for pin, y in [('A',-470), ('B',-265)]:
            wire(node(mat, ue.MaterialExpressionConstant3Vector, -910, y), tint, pin)
        wire(rim, tint, 'Alpha')
        opacity = node(mat, ue.MaterialExpressionLinearInterpolate, -300, 185)
        wire(rim, opacity, 'Alpha')
    # Migrate the old two-sided graph by reusing its exterior Fresnel curve.
    inputs = mel.get_inputs_for_material_expression(mat, opacity)
    if len(inputs) == 3 and isinstance(inputs[1], ue.MaterialExpressionLinearInterpolate):
        opacity = inputs[1]
    opacity.set_editor_property('const_a', .085)
    opacity.set_editor_property('const_b', .26)
    output(opacity, mp.MP_OPACITY)
    face, edge, _ = mel.get_inputs_for_material_expression(mat, tint)
    for color, level in [(face, .86), (edge, .98)]:
        color.set_editor_property('constant', ue.LinearColor(level,level,level,1))
    output(tint, mp.MP_BASE_COLOR)
    constant(mat, mp.MP_ROUGHNESS, .065, -640)
    constant(mat, mp.MP_SPECULAR, .18, -790)
    return save_surface(mat)


def instance(name, parent):
    path = package+'/'+name
    writable(path)
    mi = ue.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        name, package, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    return mi


def exhaust():
    # MI_SkiffBeacon is referenced by the four dynamic thrust cones. Keep
    # them translucent in flight without adding an emissive source to the hull.
    mat = translucent('M_SkiffWake')
    constant(mat, mp.MP_BASE_COLOR, (.44,.51,.57), -200)
    constant(mat, mp.MP_OPACITY, .17, 50)
    constant(mat, mp.MP_ROUGHNESS, .65, 200)
    constant(mat, mp.MP_SPECULAR, .04, 350)
    mi = instance('MI_SkiffBeacon', save_surface(mat))
    mel.clear_all_material_instance_parameters(mi)
    mel.update_material_instance(mi)
    assert lib.save_loaded_asset(mi, only_if_is_dirty=False)


def coating(slot, rgb, glow=0.):
    mi = instance('MI_Skiff'+slot, ue.load_asset(PKG+'/MI_Meridian_'+slot))
    assert mel.set_material_instance_vector_parameter_value(mi, 'Coating', ue.LinearColor(*rgb, 1))
    assert mel.set_material_instance_scalar_parameter_value(mi, 'Radiance', glow)
    mel.update_material_instance(mi)
    assert abs(mel.get_material_instance_scalar_parameter_value(mi, 'Radiance')-glow) < .001
    assert lib.save_loaded_asset(mi, only_if_is_dirty=False)
    return mi


def palette():
    # Override the station materials' constant ambient emission only on the ship.
    mats = {key: coating(key, (FINISHES[key][0],)*3) for key in
            ('Alloy','Pearl','Gunmetal','Carbon','Photovoltaic')}
    mats.update(Porcelain=ceramic(), Copper=coating('Copper', (.61,.43,.24)),
                IceLight=coating('IceLight', (.79,.81,.84), 1.1),
                DisplayGlass=display_glass(), Glazing=canopy())
    # Nozzle rings, console inserts and the canopy seal are reflective metal.
    mats['Beacon'] = mats['Cabin'] = mats['Alloy']
    exhaust()
    return mats


def contact_material():
    """Soft, local-UV falloff for both hot streaks and expanding dust."""
    mat = material('M_SkiffContact')
    mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    if not mel.get_material_property_input_node(mat, mp.MP_OPACITY):
        color = node(mat, ue.MaterialExpressionVertexColor, -850, -340)
        radiance = node(mat, ue.MaterialExpressionMultiply, -285, -330, const_b=12.)
        wire(color, radiance, 'A', 'RGB')
        uv = node(mat, ue.MaterialExpressionTextureCoordinate, -1360, 70)
        center = node(mat, ue.MaterialExpressionConstant2Vector, -1360, 260, r=.5, g=.5)
        delta = node(mat, ue.MaterialExpressionSubtract, -1130, 100)
        wire(uv, delta, 'A')
        wire(center, delta, 'B')
        radius2 = node(mat, ue.MaterialExpressionDotProduct, -925, 100)
        for pin in ('A', 'B'):
            wire(delta, radius2, pin)
        scaled = node(mat, ue.MaterialExpressionMultiply, -735, 100, const_b=4.)
        wire(radius2, scaled, 'A')
        falloff = node(mat, ue.MaterialExpressionSubtract, -535, 100, const_a=1.)
        wire(scaled, falloff, 'B')
        mask = node(mat, ue.MaterialExpressionSaturate, -360, 100)
        wire(falloff, mask, 'Input')
        soft = node(mat, ue.MaterialExpressionMultiply, -185, 100)
        for pin in ('A', 'B'):
            wire(mask, soft, pin)
        opacity = node(mat, ue.MaterialExpressionMultiply, 10, 0)
        wire(soft, opacity, 'A')
        wire(color, opacity, 'B', 'A')
        output(radiance, mp.MP_EMISSIVE_COLOR)
        output(opacity, mp.MP_OPACITY)
    return save_surface(mat, backlit=True)


contact_material()
finishes = palette()
pane = import_hull(package, 'SM_SkiffCanopy', source/'SM_SkiffCanopy.fbx',
                   frame|{'Glazing'}, 151.4, lambda: finishes)
bounds = pane.get_bounding_box()
assert abs(bounds.max.z-119)<3 and abs(bounds.min.y+117.9)<1
ship = import_hull(package, 'SM_Skiff', source/'SM_Skiff.fbx', slots|{'DisplayGlass'}, 737., lambda: finishes)
bounds = ship.get_bounding_box()
assert abs(bounds.max.y-462)<1 and abs(bounds.min.y+462)<1 and abs(bounds.min.z+142)<1
ue.log('[Skiff] hull and rotating canopy import PASS')
