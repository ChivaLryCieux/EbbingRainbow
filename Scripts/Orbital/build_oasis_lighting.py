"""Build the Oasis solar light function and truss surface, without saving Lvl_Cosmos."""
from pathlib import Path
import sys
import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / 'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
from import_meridian import lib, mel, tools, writable

PKG = '/Game/Orbital/Oasis'
HULL = PKG + '/SM_Oasis'
SLOTS = ('IceLight', 'Beacon')

# Position and Centre are world cm. The rows convert offsets to hull metres.
# The positive ray root is the SUNWARD wall, not the ground under the receiver.
WINDOWS = """
float3 delta = Position - Centre;
float3 p = float3(dot(delta,RowX),dot(delta,RowY),dot(delta,RowZ));
float r2 = dot(p.yz,p.yz);
bool bInOasis = (dot(RowX,RowX) > 1.e-8) && (r2 <= 450.*450. && abs(p.x) <= 880.);
// LocalMode > 0.5: LocalSolarSun (near-field VSM clipmap), < -0.5: SolarKey (far-field complement), 0: disabled.
float localFactor = 1.;
if (LocalRadius > 1. && abs(LocalMode) > .5)
{
    float dist = length(Position - LocalCenter);
    float fade = max(1000., LocalRadius * .14);
    float insideLocal = 1. - smoothstep(LocalRadius - fade, LocalRadius, dist);
    localFactor = LocalMode > 0. ? insideLocal : (1. - insideLocal);
}
// SunPass -1 is exterior only, +1 is the shadowed interior, 0 is the distant combined pass.
if (!bInOasis) return SunPass > .5 ? 0. : localFactor;
if (SunPass < -.5) return 0.;
float3 d = normalize(SunLocal - p);
float a = max(1.e-7,dot(d.yz,d.yz));
float b = dot(p.yz,d.yz);
float t = (sqrt(max(0.,b*b+a*(450.*450.-r2)))-b)/a;
float3 hit = p + t*d;
// Three land sectors centred on 0/120/240 degrees from -Z, glass between.
// Soften the terminator with the apparent angular radius of Languen V.
float c = clamp(-hit.z/450.,-1.,1.);
float sector = c*(4.*c*c-3.);
float blur = max(1.5,t*SunSlope);
float w = min(.94,3.*blur/450.);
float pane = 1.-smoothstep(-w,w,sector);
pane *= 1.-smoothstep(880.-blur,880.+blur,abs(hit.x));
// The opaque axial spine casts a narrow penumbra when it lies in front.
float along = clamp(-b/a,0.,t);
float miss = length(p.yz + along*d.yz);
float spread = max(1.,along*SunSlope);
float spine = smoothstep(12.-spread,12.+spread,miss);
// Leave the deep penumbra alone. Even at high gain the hull cannot admit more than open space.
float direct = pane * spine;
float oasisMask = saturate(direct * Transmission * lerp(1., SunlitGain, smoothstep(.08,.82,direct)));
return oasisMask * localFactor;
"""

# Only the six long bars and the five radial collars follow the dimmer.
# IceLight/Beacon are also used by external navigational markings.
STRIP = """
float r = length(LocalCm.yz)*.01;
float x = LocalCm.x*.01;
float3 cool = float3(.76,.90,1.);
if (r < 48. && x > -706. && x < 958.)
    return cool * max(0.,Power) * (r < 22. ? 6. : 3.4);
return cool * .48;
"""


def material(name, code, light_function):
    path = PKG + '/' + name
    writable(path)
    mat = ue.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        name, PKG, ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    if light_function:
        mat.set_editor_property('material_domain', ue.MaterialDomain.MD_LIGHT_FUNCTION)
    else:
        mat.set_editor_property('used_with_nanite', True)

    def node(cls, x, y, **kwargs):
        expr = mel.create_material_expression(mat, cls, x, y)
        for k, v in kwargs.items():
            expr.set_editor_property(k, v)
        return expr

    mp = ue.MaterialProperty
    if light_function:
        sources = {'Position': node(ue.MaterialExpressionWorldPosition, -940, -500)}
        for i, key in enumerate(('Centre', 'RowX', 'RowY', 'RowZ', 'SunLocal')):
            sources[key] = node(ue.MaterialExpressionVectorParameter, -940, -360+i*180,
                                parameter_name=key, default_value=ue.LinearColor(0., 0., 0., 0.))
        sources['Transmission'] = node(ue.MaterialExpressionScalarParameter, -940, 570,
                                       parameter_name='Transmission', default_value=.52)
        sources['SunSlope'] = node(ue.MaterialExpressionScalarParameter, -940, 720,
                                   parameter_name='SunSlope', default_value=.145)
        sources['SunlitGain'] = node(ue.MaterialExpressionScalarParameter, -940, 870,
                                     parameter_name='SunlitGain', default_value=1.65)
        sources['SunPass'] = node(ue.MaterialExpressionScalarParameter, -940, 1020,
                                  parameter_name='SunPass', default_value=0.)
        sources['LocalCenter'] = node(ue.MaterialExpressionVectorParameter, -940, 1170,
                                      parameter_name='LocalCenter', default_value=ue.LinearColor(0., 0., 0., 0.))
        sources['LocalRadius'] = node(ue.MaterialExpressionScalarParameter, -940, 1350,
                                      parameter_name='LocalRadius', default_value=0.)
        sources['LocalMode'] = node(ue.MaterialExpressionScalarParameter, -940, 1500,
                                    parameter_name='LocalMode', default_value=0.)
    else:
        sources = {
            'LocalCm': node(ue.MaterialExpressionLocalPosition, -940, 100,
                            local_origin=ue.LocalPositionOrigin.PRIMITIVE),
            'Power': node(ue.MaterialExpressionScalarParameter, -940, 320, parameter_name='AxialPower',
                          use_custom_primitive_data=True, primitive_data_index=0, default_value=1.),
        }
        panel = node(ue.MaterialExpressionConstant3Vector, -350, -220, constant=ue.LinearColor(.13,.16,.19,1.))
        assert mel.connect_material_property(panel, '', mp.MP_BASE_COLOR)
    pins = []
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', key)
        pins.append(pin)
    output = ue.CustomMaterialOutputType
    expr = node(ue.MaterialExpressionCustom, -450, 60, code=code, inputs=pins, description=name,
                output_type=output.CMOT_FLOAT1 if light_function else output.CMOT_FLOAT3)
    for key, src in sources.items():
        assert mel.connect_material_expressions(src, '', expr, key), key
    assert mel.connect_material_property(expr, '', mp.MP_EMISSIVE_COLOR)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    return mat


def build():
    material('M_OasisSunWindows', WINDOWS, True)
    strip = material('M_OasisStrip', STRIP, False)
    mesh = ue.load_asset(HULL)
    slots = [str(s.material_slot_name) for s in mesh.get_editor_property('static_materials')]
    changed = False
    for name in SLOTS:
        index = slots.index(name)
        current = mesh.get_material(index)
        if current != strip:
            assert current.get_name() == 'MI_Meridian_' + name, current
            mesh.set_material(index, strip)
            changed = True
    if changed:
        writable(HULL)
        assert lib.save_loaded_asset(mesh, only_if_is_dirty=False)


def verify():
    window = ue.load_asset(PKG + '/M_OasisSunWindows')
    assert window.get_editor_property('material_domain') == ue.MaterialDomain.MD_LIGHT_FUNCTION
    mesh = ue.load_asset(HULL)
    slots = {str(s.material_slot_name): s.material_interface for s in mesh.get_editor_property('static_materials')}
    for name in SLOTS:
        assert slots[name].get_name() == 'M_OasisStrip'
    for mat in (window, slots['IceLight']):
        assert not mel.get_material_error_expressions(mat)
    print('[OasisLighting] PASS solar function and truss slots')


def verify_dimmer():
    # Exercise the Details property in an isolated commandlet. Never save the test level.
    assert '-run=pythonscript' in ue.SystemLibrary.get_command_line().lower()
    from orbital_lighting_rig import verify_orbital_lighting, HABITAT_AXIAL_CANDELAS
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert ue.get_editor_subsystem(ue.LevelEditorSubsystem).load_level('/Game/Battle/Maps/Lvl_Cosmos')
    verify_orbital_lighting(actors)
    habitat, = [a for a in actors.get_all_level_actors() if isinstance(a, ue.OrbitalHabitat)]
    initial = habitat.get_editor_property('axial_strip_brightness')
    for value in (0., .25, 1., initial):
        habitat.set_editor_property('axial_strip_brightness', value)
        lights = [l for l in habitat.get_components_by_class(ue.PointLightComponent)
                  if l.get_name().startswith('AxialLight')]
        assert len(lights) == 5
        levels = [l.get_editor_property('intensity') for l in lights]
        assert all(abs(cd - HABITAT_AXIAL_CANDELAS * value) < 1. for cd in levels), levels
        ue.log(f'[OasisLighting] PASS brightness={value} cd={levels}')
    initial_haze = habitat.get_editor_property('interior_haze')
    for haze in (0., .5, 2., initial_haze):
        habitat.set_editor_property('interior_haze', haze)
        volumes = habitat.get_components_by_class(ue.LocalFogVolumeComponent)
        assert len(volumes) == 18
        assert all(v.get_editor_property('visible') == (haze > 0.) for v in volumes)
        if haze > 0.:
            # In the editor there is no runtime window projection, only the shade contribution.
            expected = .016 * (.23 * haze)**.5
            assert all(abs(v.get_editor_property('radial_fog_extinction') - expected) < .00001 for v in volumes)
        ue.log(f'[OasisLighting] PASS haze={haze} volumes={len(volumes)}')


if __name__ == '__main__':
    flags = ue.SystemLibrary.get_command_line()
    if '-OasisLightingVerifyOnly' not in flags:
        if '-OasisWindowsOnly' in flags:
            material('M_OasisSunWindows', WINDOWS, True)
        else:
            build()
    verify()
    if '-OasisLightingVerifyOnly' in flags and '-run=pythonscript' in flags.lower():
        verify_dimmer()
