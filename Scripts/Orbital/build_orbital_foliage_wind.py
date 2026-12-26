"""UE commandlet: build station-local wind variants of the Oasis foliage materials.

The stock foliage wind (SimpleGrassWind / MF_Tree_Wind / MWAM cover foliage) samples its wind
field at absolute world position. Orbiting habitats travel ~57 m/s, so that field is re-sampled
every frame and leaves/grass jitter. This script duplicates the wind chain into
/Game/Orbital/Foliage and replaces the wind's WorldPosition sampling with LocalPosition
(Primitive origin = station-local space), then reparents duplicate material instances.
AOrbitalHabitat assigns the two new instances to the PCG woodland ISM components at runtime.

Run:
  UnrealEditor-Cmd.exe EbbingRainbow.uproject -run=pythonscript
      -script=Scripts/Orbital/build_orbital_foliage_wind.py -AgentMode -nop4 -nosound
      -NoSourceControl -ExitTimeout=300 -unattended -nosplash -nopause
Report: Saved/OrbitalFoliageBuild.txt
"""
from pathlib import Path
import stat
import sys
import traceback
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'Common'))
from _project_paths import PROJECT_ROOT

REPORT = PROJECT_ROOT / 'Saved' / 'OrbitalFoliageBuild.txt'
DEST = '/Game/Orbital/Foliage'
MEGA_DEST = DEST + '/Megaplant'

SRC = {
    'wind': '/Engine/Functions/Engine_MaterialFunctions01/WorldPositionOffset/SimpleGrassWind',
    'treewind': '/Game/Fishermans_Cabin/Materials/Material_Functions/MF_Tree_Wind',
    'foliage': '/Game/Fishermans_Cabin/Materials/Material_Masters/M_Foliage',
    'leaves': '/Game/Fishermans_Cabin/Materials/Material_Instances/Foliage/MI_Tree_Leaves',
    'bushleaves': '/Game/Fishermans_Cabin/Materials/Material_Instances/Foliage/MI_Bush_Leaves',
    'groundcover': '/Game/Fishermans_Cabin/Materials/Material_Instances/Foliage/MI_Ground_Cover',
    'cover': '/Game/MWLandscapeAutoMaterial/Materials/MASTER/MTL_MWAM_CoverFoliage_MASTER',
    'grass': '/Game/MWLandscapeAutoMaterial/Materials/Plants/MTL_MWAM_PlantsGrass',
}
DST = {
    'wind': DEST + '/MF_OrbitalGrassWind',
    'treewind': DEST + '/MF_OrbitalTreeWind',
    'foliage': DEST + '/M_OrbitalFoliage',
    'leaves': DEST + '/MI_OrbitalTreeLeaves',
    'bushleaves': DEST + '/MI_OrbitalBushLeaves',
    'groundcover': DEST + '/MI_OrbitalGroundCover',
    'cover': DEST + '/MTL_OrbitalCoverFoliage',
    'grass': DEST + '/MI_OrbitalGrass',
}

MEGA_SRC = {
    'noise': '/ProceduralVegetationEditor/SampleAssets/Materials/MaterialFunctions/MF_NoiseMask',
    'inst_rand': '/ProceduralVegetationEditor/SampleAssets/Materials/MaterialFunctions/MF_PerInstanceActorRandom',
    'attrs': '/ProceduralVegetationEditor/SampleAssets/Materials/MaterialFunctions/MF_MegaPlantAttributes',
    'disp': '/ProceduralVegetationEditor/SampleAssets/Materials/MaterialFunctions/MF_Displacement',
    'trunk': '/ProceduralVegetationEditor/SampleAssets/Materials/MaterialFunctions/MF_DefaultLit_Trunk',
    'base_color': '/ProceduralVegetationEditor/SampleAssets/Materials/MaterialFunctions/MF_adjustTwoSidedBaseColor',
    'health': '/ProceduralVegetationEditor/SampleAssets/Materials/MaterialFunctions/MF_HealthSeason',
    'leaves': '/ProceduralVegetationEditor/SampleAssets/Materials/MaterialFunctions/MF_TwoSided_Leaves',
    'master': '/ProceduralVegetationEditor/SampleAssets/Materials/MasterMaterials/MA_Foliage_Trees',
}
MEGA_DST = {
    'noise': MEGA_DEST + '/MF_OrbitalMegaNoiseMask',
    'inst_rand': MEGA_DEST + '/MF_OrbitalMegaInstanceRandom',
    'attrs': MEGA_DEST + '/MF_OrbitalMegaPlantAttributes',
    'disp': MEGA_DEST + '/MF_OrbitalMegaDisplacement',
    'trunk': MEGA_DEST + '/MF_OrbitalMegaTrunk',
    'base_color': MEGA_DEST + '/MF_OrbitalMegaBaseColor',
    'health': MEGA_DEST + '/MF_OrbitalMegaHealthSeason',
    'leaves': MEGA_DEST + '/MF_OrbitalMegaLeaves',
    'master': MEGA_DEST + '/MA_OrbitalMegaTrees',
}

# (src_path, dst_name, enable_canopy_wind, amplitude_cm, fade_end_cm)
MEGA_MIS = [
    ('/Game/Megaplant_Library/Tree_Himalayan_Cedar/Materials/MI_Himalayan_Cedar_01_Bark',
     'MI_Orbital_Himalayan_Cedar_01_Bark', False, 0.0, 2600.0),
    ('/Game/Megaplant_Library/Tree_Himalayan_Cedar/Materials/MI_Himalayan_Cedar_01_Foliage',
     'MI_Orbital_Himalayan_Cedar_01_Foliage', True, 1.25, 2600.0),
    ('/Game/Megaplant_Library/Tree_Japanese_Cypress/Materials/MI_Japanese_Cypress_Bark_01',
     'MI_Orbital_Japanese_Cypress_Bark_01', False, 0.0, 2600.0),
    ('/Game/Megaplant_Library/Tree_Japanese_Cypress/Materials/MI_Japanese_Cypress_Decorations_01',
     'MI_Orbital_Japanese_Cypress_Decorations_01', False, 0.0, 2600.0),
    ('/Game/Megaplant_Library/Tree_Japanese_Cypress/Materials/MI_Japanese_Cypress_Foliage_01',
     'MI_Orbital_Japanese_Cypress_Foliage_01', True, 1.15, 2600.0),
    ('/Game/Megaplant_Library/Tree_Black_Alder/Materials/MI_Black_Alder_Bark_01',
     'MI_Orbital_Black_Alder_Bark_01', False, 0.0, 2600.0),
    ('/Game/Megaplant_Library/Tree_Black_Alder/Materials/MI_Black_Alder_Foliage_01',
     'MI_Orbital_Black_Alder_Foliage_01', True, 1.35, 2600.0),
    ('/Game/Megaplant_Library/Tree_Ginkgo/Materials/MI_Ginkgo_Bark_01',
     'MI_Orbital_Ginkgo_Bark_01', False, 0.0, 2600.0),
    ('/Game/Megaplant_Library/Tree_Ginkgo/Materials/MI_Ginkgo_Foliage_01',
     'MI_Orbital_Ginkgo_Foliage_01', True, 1.35, 2600.0),
    ('/Game/Megaplant_Library/Tree_Yoshino_Cherry/Materials/MI_Yoshino_Cherry_01_Bark',
     'MI_Orbital_Yoshino_Cherry_01_Bark', False, 0.0, 2600.0),
    ('/Game/Megaplant_Library/Tree_Yoshino_Cherry/Materials/MI_Yoshino_Cherry_01_Foliage',
     'MI_Orbital_Yoshino_Cherry_01_Foliage', True, 1.40, 2600.0),
    ('/Game/Megaplant_Library/Shrub_Japanese_Knotweed/Materials/MI_Japanese_Knotweed_01_Foliage',
     'MI_Orbital_Japanese_Knotweed_01_Foliage', True, 0.85, 2200.0),
]

lib = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
LINES = []


def log(text=''):
    LINES.append(str(text))
    ue.log('[OrbitalFoliage] ' + str(text))


def flush():
    REPORT.write_text('\n'.join(LINES), encoding='utf-8')


def enum_member(type_name, *names):
    typ = getattr(ue, type_name, None)
    if typ is None:
        return None
    for name in names:
        if hasattr(typ, name):
            return getattr(typ, name)
    return None


def clean_assets(paths):
    for p in paths:
        if lib.does_asset_exist(p):
            lib.delete_asset(p)
    ue.SystemLibrary.collect_garbage()


def duplicate_asset_path(src, dst):
    if lib.does_asset_exist(dst):
        lib.delete_asset(dst)
        ue.SystemLibrary.collect_garbage()
    src_obj = ue.load_asset(src)
    if not src_obj:
        raise RuntimeError(f'cannot load source {src}')
    created = tools.duplicate_asset(dst.rsplit('/', 1)[1], dst.rsplit('/', 1)[0], src_obj)
    if not created:
        raise RuntimeError(f'duplicate failed: {src} -> {dst}')
    obj = ue.load_asset(dst)
    if not obj:
        raise RuntimeError(f'load failed: {dst}')
    log(f'duplicate {src} -> {dst}')
    return obj


def duplicate(key):
    return duplicate_asset_path(SRC[key], DST[key])


def call_targets(owner, is_func):
    getter = mel.get_material_function_expressions if is_func else mel.get_material_expressions
    out = []
    for e in getter(owner):
        if e.get_class().get_name() != 'MaterialExpressionMaterialFunctionCall':
            continue
        try:
            fn = e.get_editor_property('material_function')
        except Exception:
            fn = None
        out.append((e, fn))
    return out


def swap_function_calls(owner, is_func, old_name, new_fn):
    getter = mel.get_material_function_expressions if is_func else mel.get_material_expressions
    read_inputs = (mel.get_inputs_for_material_function_expression if is_func
                   else mel.get_inputs_for_material_expression)
    exprs = list(getter(owner))

    def snapshot_links(e):
        incoming, outgoing = [], []
        ins = list(read_inputs(owner, e))
        in_names = [str(x) for x in mel.get_material_expression_input_names(e)]
        in_outs = [str(x) for x in mel.get_input_node_output_names_for_material_expression(e)]
        for i, src in enumerate(ins):
            if src is not None and i < len(in_names):
                incoming.append((in_names[i], src, in_outs[i] if i < len(in_outs) else ''))
        for consumer in exprs:
            if consumer == e:
                continue
            try:
                cins = list(read_inputs(owner, consumer))
                cnames = [str(x) for x in mel.get_material_expression_input_names(consumer)]
                couts = [str(x) for x in mel.get_input_node_output_names_for_material_expression(consumer)]
            except Exception:
                continue
            for i, src in enumerate(cins):
                if src == e and i < len(cnames):
                    outgoing.append((consumer, cnames[i], couts[i] if i < len(couts) else ''))
        return incoming, outgoing

    changed = 0
    for e, fn in call_targets(owner, is_func):
        if not (fn and fn.get_name() == old_name):
            continue
        # Must go through SetMaterialFunction(): direct property assignment leaves the cached
        # FunctionInputs/FunctionOutputs unbound, which only surfaces on the next full load as
        # "Missing function input ..." during shader compile. A duplicated call node may still lack
        # its transient bindings at this point, so snapshot and restore every link by pin name.
        incoming, outgoing = snapshot_links(e)
        if not e.set_material_function(new_fn):
            raise RuntimeError(f'SetMaterialFunction failed on {e.get_name()}: {old_name} -> {new_fn.get_name()}')
        for pin, src, out_name in incoming:
            mel.disconnect_material_expressions(e, pin)
            if not mel.connect_material_expressions(src, out_name, e, pin):
                raise RuntimeError(f'restore input failed {owner.get_name()}.{e.get_name()}.{pin} <- {src.get_name()}.{out_name}')
        new_outs = [str(x) for x in mel.get_material_expression_output_names(e)]
        for consumer, pin, old_out in outgoing:
            mel.disconnect_material_expressions(consumer, pin)
            preferred = old_out if (old_out and old_out in new_outs) else (
                'Result' if 'Result' in new_outs else (new_outs[0] if new_outs else ''))
            if not mel.connect_material_expressions(e, preferred, consumer, pin):
                if not (old_out and mel.connect_material_expressions(e, old_out, consumer, pin)):
                    raise RuntimeError(f'restore output failed {owner.get_name()}.{e.get_name()}.{preferred} -> {consumer.get_name()}.{pin} (outs={new_outs})')
        changed += 1
        log(f'  swapped {e.get_name()}: {old_name} -> {new_fn.get_name()} inputs={len(incoming)} outputs={len(outgoing)}')
    log(f'swap calls in {owner.get_name()}: {old_name} -> {new_fn.get_name()} x{changed}')
    if changed == 0:
        raise RuntimeError(f'no call to {old_name} found in {owner.get_name()}')
    return changed


def call_pin_report(owner, is_func):
    getter = mel.get_material_function_expressions if is_func else mel.get_material_expressions
    report = []
    for e, fn in call_targets(owner, is_func):
        try:
            ins = list(mel.get_inputs_for_material_function_expression(owner, e) if is_func
                       else mel.get_inputs_for_material_expression(owner, e))
            names = [str(x) for x in mel.get_material_expression_input_names(e)]
        except Exception as exc:
            report.append(f'{e.get_name()} pins read failed: {exc}')
            continue
        pins = [(names[i] if i < len(names) else str(i), s.get_name() if s else None)
                for i, s in enumerate(ins)]
        report.append(f'{e.get_name()}->{fn.get_name() if fn else None} pins={pins}')
    return report


def localize_wind_function(func):
    exprs = list(mel.get_material_function_expressions(func))
    world_nodes = [e for e in exprs if e.get_class().get_name() == 'MaterialExpressionWorldPosition']
    if not world_nodes:
        raise RuntimeError('wind copy has no WorldPosition node')

    local_pos = mel.create_material_expression_in_function(func, ue.MaterialExpressionLocalPosition, -560, 360)
    origin = enum_member('LocalPositionOrigin', 'PRIMITIVE')
    offsets = enum_member('PositionIncludedOffsets', 'EXCLUDE_OFFSETS')
    if origin is not None:
        local_pos.set_editor_property('local_origin', origin)
    if offsets is not None:
        local_pos.set_editor_property('included_offsets', offsets)
    local_pos.set_editor_property('desc', 'Station-local wind sample (orbital habitat)')
    got_origin = str(local_pos.get_editor_property('local_origin'))
    got_offsets = str(local_pos.get_editor_property('included_offsets'))
    log(f'local position node: origin={got_origin} offsets={got_offsets}')
    if 'PRIMITIVE' not in got_origin.upper():
        raise RuntimeError(f'LocalPosition origin is not Primitive: {got_origin}')
    outs = [str(x) for x in mel.get_material_expression_output_names(local_pos)]
    out_pin = next((x for x in outs if x), '')

    rewired = 0
    for e in exprs:
        if e == local_pos or e in world_nodes:
            continue
        try:
            srcs = list(mel.get_inputs_for_material_function_expression(func, e))
            names = list(mel.get_material_expression_input_names(e))
        except Exception:
            continue
        for idx, src in enumerate(srcs):
            if src in world_nodes and idx < len(names):
                pin = str(names[idx])
                if not mel.disconnect_material_expressions(e, pin):
                    raise RuntimeError(f'disconnect failed on {e.get_name()}.{pin}')
                if not mel.connect_material_expressions(local_pos, out_pin, e, pin):
                    raise RuntimeError(f'connect failed on {e.get_name()}.{pin}')
                rewired += 1

    for wp in world_nodes:
        mel.delete_material_expression_in_function(func, wp)
    mel.update_material_function(func)
    log(f'localize {func.get_name()}: rewired={rewired} removed_world_position={len(world_nodes)} out_pin="{out_pin}"')
    if rewired < len(world_nodes):
        raise RuntimeError(f'expected at least {len(world_nodes)} rewired pins, got {rewired}')
    return rewired


def ground_color_inputs(mat):
    call, = [node for node, fn in call_targets(mat, False) if fn and fn.get_name() == 'WorldAlignedTexture']
    pins = dict(zip(map(str, mel.get_material_expression_input_names(call)),
                    mel.get_inputs_for_material_expression(mat, call)))
    assert pins['TextureObject'] and pins['TextureSize']
    return call, pins['WorldPosition'], pins['World Space Normal']


def verify_ground_color(mat):
    _, pos, normal = ground_color_inputs(mat)
    assert isinstance(pos, ue.MaterialExpressionLocalPosition)
    assert pos.get_editor_property('local_origin') == ue.LocalPositionOrigin.PRIMITIVE
    assert pos.get_editor_property('included_offsets') == ue.PositionIncludedOffsets.EXCLUDE_OFFSETS
    assert isinstance(normal, ue.MaterialExpressionTransform)
    assert normal.get_editor_property('transform_source_type') == ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD
    assert normal.get_editor_property('transform_type') == ue.MaterialVectorCoordTransform.TRANSFORM_LOCAL
    interp, = mel.get_inputs_for_material_expression(mat, normal)
    assert isinstance(interp, ue.MaterialExpressionVertexInterpolator)
    vertex, = mel.get_inputs_for_material_expression(mat, interp)
    assert isinstance(vertex, ue.MaterialExpressionVertexNormalWS)
    log('ground cover colour projection PASS: primitive position without WPO + local normal')


def localize_ground_color(mat):
    # The XYZ noise projection has independent defaults for both position and
    # normal. Anchor them to the whole hull, not each individual clump.
    call, pos, normal = ground_color_inputs(mat)
    if pos or normal:
        verify_ground_color(mat)
        return False
    x = call.get_editor_property('material_expression_editor_x')
    y = call.get_editor_property('material_expression_editor_y')
    def node(cls, dx, dy):
        return mel.create_material_expression(mat, cls, x + dx, y + dy)
    pos = node(ue.MaterialExpressionLocalPosition, -390, 250)
    pos.set_editor_property('local_origin', ue.LocalPositionOrigin.PRIMITIVE)
    pos.set_editor_property('included_offsets', ue.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    vertex = node(ue.MaterialExpressionVertexNormalWS, -820, 440)
    interp = node(ue.MaterialExpressionVertexInterpolator, -610, 440)
    normal = node(ue.MaterialExpressionTransform, -390, 440)
    normal.set_editor_property('transform_source_type', ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    normal.set_editor_property('transform_type', ue.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    assert mel.connect_material_expressions(vertex, '', interp, 'VS')
    assert mel.connect_material_expressions(interp, '', normal, '')
    assert mel.connect_material_expressions(pos, '', call, 'WorldPosition')
    assert mel.connect_material_expressions(normal, '', call, 'World Space Normal')
    verify_ground_color(mat)
    return True


def meadow_fade(mat):
    """CPD 4..7 are populated only by the meadow streamer. Trees use the original mask.

    Enter..Full fade the layer in. FadeStart..FadeEnd fade it out when FadeEnd > 0; the far
    layers leave FadeEnd at 0 because they cover the whole habitat and must not fade out.
    """
    prop = ue.MaterialProperty.MP_OPACITY_MASK
    src = mel.get_material_property_input_node(mat, prop)
    label = 'Oasis meadow layer transition'
    code = """
if (FadeEnd <= 0. && Enter <= 0. && Full <= 0.) return Mask;
float d = DistanceCm * .01;
float enter = saturate((d - Enter) / max(.01, Full - Enter));
float leave = FadeEnd > 0. ? saturate((FadeEnd - d) / max(.01, FadeEnd - FadeStart)) : 1.;
float amount = min(Full > 0. ? enter : 1., leave);
// Stagger the transition across leaf clusters in the rigid station frame.
// Instance indices can change during streaming, and camera-space noise would shimmer.
float3 p = LocalCm * .01;
float threshold = .5 + .26*sin(dot(p,float3(3.1,5.2,1.3))) + .19*cos(dot(p,float3(7.3,-4.2,3.7)));
return Mask * smoothstep(threshold-.05,threshold+.05,amount);
"""
    if isinstance(src, ue.MaterialExpressionCustom) and src.get_editor_property('desc') == label:
        src.set_editor_property('code', code)
        return
    out = str(mel.get_material_property_input_node_output_name(mat, prop))
    x = src.get_editor_property('material_expression_editor_x')
    y = src.get_editor_property('material_expression_editor_y')
    def node(cls, dx, dy, **props):
        e = mel.create_material_expression(mat, cls, x+dx, y+dy)
        for key, val in props.items():
            e.set_editor_property(key, val)
        return e
    pos = node(ue.MaterialExpressionLocalPosition, 230, 150,
               local_origin=ue.LocalPositionOrigin.PRIMITIVE,
               included_offsets=ue.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    dist = node(ue.MaterialExpressionDistance, 240, 360)
    assert mel.connect_material_expressions(node(ue.MaterialExpressionWorldPosition, 0, 320), '', dist, 'A')
    assert mel.connect_material_expressions(node(ue.MaterialExpressionCameraPositionWS, 0, 480), '', dist, 'B')
    sources = {'Mask': src, 'LocalCm': pos, 'DistanceCm': dist}
    for i, name in enumerate(('Enter','Full','FadeStart','FadeEnd')):
        sources[name] = node(ue.MaterialExpressionScalarParameter, 200, 610+i*155,
                             parameter_name='Oasis'+name, use_custom_primitive_data=True,
                             primitive_data_index=4+i, default_value=0.)
    pins = []
    for name in sources:
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    fade = node(ue.MaterialExpressionCustom, 590, 0, desc=label, description=label, code=code,
                inputs=pins, output_type=ue.CustomMaterialOutputType.CMOT_FLOAT1)
    for name, expr in sources.items():
        assert mel.connect_material_expressions(expr, out if name == 'Mask' else '', fade, name), name
    assert mel.connect_material_property(fade, '', prop)


def verify_meadow_fade(mat):
    fade = mel.get_material_property_input_node(mat, ue.MaterialProperty.MP_OPACITY_MASK)
    assert isinstance(fade, ue.MaterialExpressionCustom)
    assert fade.get_editor_property('desc') == 'Oasis meadow layer transition'
    pins = list(mel.get_inputs_for_material_expression(mat, fade))
    assert len(pins) == 7 and all(pins)
    for index, knob in enumerate(pins[3:], start=4):
        assert knob.get_editor_property('use_custom_primitive_data')
        assert knob.get_editor_property('primitive_data_index') == index
    ue.log('[Oasis] PASS meadow mask CPD 4..7 ' + mat.get_name())


CANOPY_SWITCH = 'Oasis Gentle Canopy'
CANOPY_WIND_CODE = """
float f = 1. - smoothstep(600., FadeEndCm, RangeCm);
float3 p = HullCm * .01;
float phase = dot(p, float3(.41, .33, .27));
float uvFlutter = sin(ClockSec * 2.15 + dot(UV0, float2(6.283185, 4.712389)) + phase * 1.3);
float sway = .68 * sin(ClockSec * .86 + phase)
           + .22 * sin(ClockSec * 1.71 + dot(p, float3(2.2, -1.3, 1.7)))
           + .10 * uvFlutter;
float crossSway = .24 * sin(ClockSec * 1.29 - phase) + .08 * uvFlutter;
return f * AmplitudeCm * float3(sway, crossSway, .10 * sway);
"""


def build_gentle_canopy_expr(mat, x, y, default_amplitude=1.0, default_fade_end=2200.0):
    """Build station-local + local-UV0 gentle canopy breeze transformed from Local to World space."""
    def node(cls, dx, dy, **props):
        e = mel.create_material_expression(mat, cls, x + dx, y + dy)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    local = node(ue.MaterialExpressionLocalPosition, 0, -720,
                 local_origin=ue.LocalPositionOrigin.PRIMITIVE,
                 included_offsets=ue.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    uv0 = node(ue.MaterialExpressionTextureCoordinate, 0, -580, coordinate_index=0)
    distance = node(ue.MaterialExpressionDistance, 220, -450)
    assert mel.connect_material_expressions(
        node(ue.MaterialExpressionWorldPosition, -40, -490,
             world_position_shader_offset=ue.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS),
        '', distance, 'A')
    assert mel.connect_material_expressions(
        node(ue.MaterialExpressionCameraPositionWS, -40, -320),
        '', distance, 'B')
    sources = dict(
        HullCm=local,
        UV0=uv0,
        RangeCm=distance,
        ClockSec=node(ue.MaterialExpressionTime, 200, -280),
        AmplitudeCm=node(ue.MaterialExpressionScalarParameter, 200, -140,
                         parameter_name='CanopyAmplitudeCm', default_value=default_amplitude),
        FadeEndCm=node(ue.MaterialExpressionScalarParameter, 200, -10,
                       parameter_name='CanopyFadeEndCm', default_value=default_fade_end),
    )
    pins = []
    for name in sources:
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    wind = node(ue.MaterialExpressionCustom, 520, -420, code=CANOPY_WIND_CODE, inputs=pins,
                description=CANOPY_SWITCH, output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3)
    for name, expr in sources.items():
        assert mel.connect_material_expressions(expr, '', wind, name), name
    # Transform the habitat-local breeze vector into World Space so sway rotates rigidly with Oasis.
    to_world = node(ue.MaterialExpressionTransform, 760, -420,
                    transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                    transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    assert mel.connect_material_expressions(wind, '', to_world, '')
    return to_world


def canopy_wind(mat):
    """Bypass the stock tree Wind function entirely, including its world-space sway."""
    prop = ue.MaterialProperty.MP_WORLD_POSITION_OFFSET
    original = mel.get_material_property_input_node(mat, prop)
    old_switch = None
    if isinstance(original, ue.MaterialExpressionStaticSwitchParameter) and str(original.get_editor_property('parameter_name')) == CANOPY_SWITCH:
        old_switch = original
        ins = list(mel.get_inputs_for_material_expression(mat, original))
        original = ins[1] if len(ins) > 1 and ins[1] else original
    x = original.get_editor_property('material_expression_editor_x')
    y = original.get_editor_property('material_expression_editor_y')
    wind_ws = build_gentle_canopy_expr(mat, x + 200, y, default_amplitude=1.0, default_fade_end=2200.0)
    switch = mel.create_material_expression(mat, ue.MaterialExpressionStaticSwitchParameter, x + 1150, y - 150)
    switch.set_editor_property('parameter_name', CANOPY_SWITCH)
    switch.set_editor_property('default_value', False)
    names = list(map(str, mel.get_material_expression_input_names(switch)))
    assert mel.connect_material_expressions(wind_ws, '', switch, names[0]), names
    assert mel.connect_material_expressions(original, '', switch, names[1]), names
    assert mel.connect_material_property(switch, '', prop)
    if old_switch is not None:
        mel.delete_material_expression(mat, old_switch)


def localize_mega_instance_random(func):
    """Replace ObjectPositionWS/ObjectPivotPoint in MF_PerInstanceActorRandom with rigid station-local instance origin."""
    exprs = list(mel.get_material_function_expressions(func))
    obj_pos_nodes = [e for e in exprs if e.get_class().get_name() == 'MaterialExpressionObjectPositionWS']
    pivot_calls = [e for e, fn in call_targets(func, True) if fn and fn.get_name() == 'ObjectPivotPoint']
    if not obj_pos_nodes:
        raise RuntimeError('MF_OrbitalMegaInstanceRandom copy has no ObjectPositionWS node')

    # Instance origin (0,0,0) in INSTANCE space transformed to LOCAL (Primitive/Habitat) space:
    # constant across all vertices of a given tree, unique per tree, and 100% invariant to orbit!
    zero = mel.create_material_expression_in_function(func, ue.MaterialExpressionConstant3Vector, -1400, -120)
    zero.set_editor_property('constant', ue.LinearColor(0.0, 0.0, 0.0, 1.0))
    inst_origin_local = mel.create_material_expression_in_function(func, ue.MaterialExpressionTransformPosition, -1140, -120)
    inst_origin_local.set_editor_property('transform_source_type', ue.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE)
    inst_origin_local.set_editor_property('transform_type', ue.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    inst_origin_local.set_editor_property('desc', 'Station-local tree instance pivot (orbit invariant)')
    assert mel.connect_material_expressions(zero, '', inst_origin_local, '')

    rewired = 0
    for e in exprs:
        if e in obj_pos_nodes or e in pivot_calls:
            continue
        try:
            srcs = list(mel.get_inputs_for_material_function_expression(func, e))
            names = list(mel.get_material_expression_input_names(e))
        except Exception:
            continue
        for idx, src in enumerate(srcs):
            if (src in obj_pos_nodes or src in pivot_calls) and idx < len(names):
                pin = str(names[idx])
                assert mel.disconnect_material_expressions(e, pin), (e.get_name(), pin)
                assert mel.connect_material_expressions(inst_origin_local, '', e, pin), (e.get_name(), pin)
                rewired += 1

    for dead in obj_pos_nodes + pivot_calls:
        mel.delete_material_expression_in_function(func, dead)
    mel.update_material_function(func)
    log(f'localize {func.get_name()}: rewired={rewired} removed_obj_pos={len(obj_pos_nodes)} removed_pivot={len(pivot_calls)}')
    assert rewired >= 1, 'no ObjectPositionWS consumer rewired in MF_OrbitalMegaInstanceRandom'
    return rewired


def build_megaplant_materials():
    """Build orbit-safe local-space copies of the PVE Megaplant shader chain with gentle local-UV canopy wind."""
    log('=== build orbital megaplant materials ===')
    # Delete leaves-to-roots so no in-memory reference blocks re-duplication.
    clean_assets(
        [MEGA_DEST + '/' + row[1] for row in MEGA_MIS]
        + [MEGA_DST[k] for k in ('master', 'leaves', 'health', 'base_color', 'trunk', 'disp', 'attrs', 'inst_rand', 'noise')]
    )

    noise = duplicate_asset_path(MEGA_SRC['noise'], MEGA_DST['noise'])
    localize_wind_function(noise)
    save(noise)

    inst_rand = duplicate_asset_path(MEGA_SRC['inst_rand'], MEGA_DST['inst_rand'])
    localize_mega_instance_random(inst_rand)
    save(inst_rand)

    attrs = duplicate_asset_path(MEGA_SRC['attrs'], MEGA_DST['attrs'])
    swap_function_calls(attrs, True, 'MF_NoiseMask', noise)
    mel.update_material_function(attrs)
    save(attrs)

    disp = duplicate_asset_path(MEGA_SRC['disp'], MEGA_DST['disp'])
    swap_function_calls(disp, True, 'MF_MegaPlantAttributes', attrs)
    mel.update_material_function(disp)
    save(disp)

    trunk = duplicate_asset_path(MEGA_SRC['trunk'], MEGA_DST['trunk'])
    swap_function_calls(trunk, True, 'MF_Displacement', disp)
    mel.update_material_function(trunk)
    save(trunk)

    base_color = duplicate_asset_path(MEGA_SRC['base_color'], MEGA_DST['base_color'])
    swap_function_calls(base_color, True, 'MF_NoiseMask', noise)
    mel.update_material_function(base_color)
    save(base_color)

    health = duplicate_asset_path(MEGA_SRC['health'], MEGA_DST['health'])
    swap_function_calls(health, True, 'MF_PerInstanceActorRandom', inst_rand)
    mel.update_material_function(health)
    save(health)

    leaves = duplicate_asset_path(MEGA_SRC['leaves'], MEGA_DST['leaves'])
    swap_function_calls(leaves, True, 'MF_adjustTwoSidedBaseColor', base_color)
    swap_function_calls(leaves, True, 'MF_HealthSeason', health)
    mel.update_material_function(leaves)
    save(leaves)

    master = duplicate_asset_path(MEGA_SRC['master'], MEGA_DST['master'])
    swap_function_calls(master, False, 'MF_DefaultLit_Trunk', trunk)
    swap_function_calls(master, False, 'MF_TwoSided_Leaves', leaves)

    # Wire gentle station-local + local-UV0 canopy wind into the Leaves branch only (trunks stay rigid).
    trunk_switch = mel.get_material_property_input_node(master, ue.MaterialProperty.MP_MATERIAL_ATTRIBUTES)
    assert isinstance(trunk_switch, ue.MaterialExpressionStaticSwitchParameter), f'unexpected root {trunk_switch}'
    sw_names = [str(n) for n in mel.get_material_expression_input_names(trunk_switch)]
    sw_ins = list(mel.get_inputs_for_material_expression(master, trunk_switch))
    leaves_call = sw_ins[1]
    assert leaves_call is not None, 'missing Leaves branch input on DefaultLit Trunk switch'

    lx = leaves_call.get_editor_property('material_expression_editor_x')
    ly = leaves_call.get_editor_property('material_expression_editor_y')

    wind_ws = build_gentle_canopy_expr(master, lx - 100, ly + 420, default_amplitude=1.25, default_fade_end=2600.0)
    set_ma = mel.create_material_expression(master, ue.MaterialExpressionSetMaterialAttributes, lx + 380, ly + 120)
    # MP_WorldPositionOffset attribute GUID from MaterialAttributeDefinitionMap.cpp (32-digit EGuidFormats::Digits)
    wpo_guid = ue.Guid()
    wpo_guid.import_text('F905F895D5814314916D24348C40CE9E')
    set_ma.set_editor_property('attribute_set_types', [wpo_guid])
    set_in_names = [str(n) for n in mel.get_material_expression_input_names(set_ma)]
    log(f'  SetMaterialAttributes pins: {set_in_names}')
    assert len(set_in_names) >= 2 and set_in_names[1] not in ('Missing', '丢失', ''), \
        f'SetMaterialAttributes WPO GUID did not resolve: {set_in_names}'
    assert mel.connect_material_expressions(leaves_call, 'Material Attributes', set_ma, set_in_names[0])
    assert mel.connect_material_expressions(wind_ws, '', set_ma, set_in_names[1])

    canopy_sw = mel.create_material_expression(master, ue.MaterialExpressionStaticSwitchParameter, lx + 640, ly + 80)
    canopy_sw.set_editor_property('parameter_name', CANOPY_SWITCH)
    canopy_sw.set_editor_property('default_value', False)
    csw_names = [str(n) for n in mel.get_material_expression_input_names(canopy_sw)]
    assert mel.connect_material_expressions(set_ma, '', canopy_sw, csw_names[0])
    assert mel.connect_material_expressions(leaves_call, 'Material Attributes', canopy_sw, csw_names[1])

    mel.disconnect_material_expressions(trunk_switch, sw_names[1])
    assert mel.connect_material_expressions(canopy_sw, '', trunk_switch, sw_names[1])

    for flag in ('used_with_nanite', 'used_with_voxels', 'used_with_skeletal_mesh', 'used_with_instanced_static_meshes'):
        try:
            master.set_editor_property(flag, True)
        except Exception as exc:
            log(f'  skip flag {flag} on MA_OrbitalMegaTrees: {exc}')
    try:
        master.set_editor_property('max_world_position_offset_displacement', 4.0)
    except Exception as exc:
        log(f'  skip max_world_position_offset_displacement: {exc}')
    recompile(master)
    save(master)

    for src_mi, dst_name, enable_wind, amp_cm, fade_end_cm in MEGA_MIS:
        dst_path = MEGA_DEST + '/' + dst_name
        mi = duplicate_asset_path(src_mi, dst_path)
        reparent(mi, master)
        if enable_wind:
            activate_canopy(mi)
            set_scalar(mi, 'CanopyAmplitudeCm', amp_cm)
            set_scalar(mi, 'CanopyFadeEndCm', fade_end_cm)
        else:
            mel.set_material_instance_static_switch_parameter_value(mi, CANOPY_SWITCH, False)
            mel.update_material_instance(mi)
        save(mi)


def verify_megaplant_materials():
    log('=== verify orbital megaplant materials ===')
    noise = ue.load_asset(MEGA_DST['noise'])
    n_exprs = list(mel.get_material_function_expressions(noise))
    assert not any(e.get_class().get_name() == 'MaterialExpressionWorldPosition' for e in n_exprs), 'MF_OrbitalMegaNoiseMask still has WorldPosition'
    assert any(e.get_class().get_name() == 'MaterialExpressionLocalPosition' for e in n_exprs), 'MF_OrbitalMegaNoiseMask missing LocalPosition'

    inst_rand = ue.load_asset(MEGA_DST['inst_rand'])
    r_exprs = list(mel.get_material_function_expressions(inst_rand))
    assert not any(e.get_class().get_name() == 'MaterialExpressionObjectPositionWS' for e in r_exprs), 'MF_OrbitalMegaInstanceRandom still has ObjectPositionWS'
    assert not any(fn and fn.get_name() == 'ObjectPivotPoint' for _, fn in call_targets(inst_rand, True)), 'MF_OrbitalMegaInstanceRandom still calls ObjectPivotPoint'
    tp_nodes = [e for e in r_exprs if isinstance(e, ue.MaterialExpressionTransformPosition)]
    assert tp_nodes, 'MF_OrbitalMegaInstanceRandom missing TransformPosition'
    assert tp_nodes[0].get_editor_property('transform_source_type') == ue.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE
    assert tp_nodes[0].get_editor_property('transform_type') == ue.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL

    for key, forbidden in (
        ('attrs', ('MF_NoiseMask',)),
        ('disp', ('MF_MegaPlantAttributes',)),
        ('trunk', ('MF_Displacement',)),
        ('base_color', ('MF_NoiseMask',)),
        ('health', ('MF_PerInstanceActorRandom',)),
        ('leaves', ('MF_adjustTwoSidedBaseColor', 'MF_HealthSeason')),
    ):
        fn = ue.load_asset(MEGA_DST[key])
        for _, sub in call_targets(fn, True):
            assert not (sub and sub.get_name() in forbidden), f'{key} still calls stock {sub.get_name()}'

    master = ue.load_asset(MEGA_DST['master'])
    for _, sub in call_targets(master, False):
        assert not (sub and sub.get_name() in ('MF_DefaultLit_Trunk', 'MF_TwoSided_Leaves')), f'MA_OrbitalMegaTrees still calls stock {sub.get_name()}'
    set_mas = [e for e in mel.get_material_expressions(master) if isinstance(e, ue.MaterialExpressionSetMaterialAttributes)]
    assert len(set_mas) == 1, f'expected 1 SetMaterialAttributes on MA_OrbitalMegaTrees, got {len(set_mas)}'
    set_pins = [str(n) for n in mel.get_material_expression_input_names(set_mas[0])]
    set_ins = list(mel.get_inputs_for_material_expression(master, set_mas[0]))
    assert len(set_pins) == 2 and set_pins[1] not in ('Missing', '丢失', '') and all(set_ins), \
        f'MA_OrbitalMegaTrees SetMaterialAttributes invalid pins={set_pins} ins={set_ins}'
    log(f'  MA_OrbitalMegaTrees SetMaterialAttributes verified: pins={set_pins}')
    recompile(master)

    for _, dst_name, enable_wind, amp_cm, fade_end_cm in MEGA_MIS:
        mi = ue.load_asset(MEGA_DEST + '/' + dst_name)
        assert mi, f'missing {dst_name}'
        parent = mi.get_editor_property('parent')
        assert parent and parent.get_name() == 'MA_OrbitalMegaTrees', f'{dst_name} wrong parent {parent}'
        assert bool(switch_value(mi, CANOPY_SWITCH)) == enable_wind, f'{dst_name} canopy switch mismatch'
        if enable_wind:
            got_amp = mel.get_material_instance_scalar_parameter_value(mi, 'CanopyAmplitudeCm')
            assert 0. < got_amp <= 2.5, f'{dst_name} unexpected amp {got_amp}'
    log('PASS orbital megaplant materials (zero WorldPosition/ObjectPositionWS, local-UV canopy wind)')


def activate_canopy(mi):
    assert mel.set_material_instance_static_switch_parameter_value(mi, CANOPY_SWITCH, True)
    mel.update_material_instance(mi)
    assert switch_value(mi, CANOPY_SWITCH)


def reparent(mi, new_parent):
    old = mi.get_editor_property('parent')
    mel.set_material_instance_parent(mi, new_parent)
    mel.update_material_instance(mi)
    log(f'reparent {mi.get_name()}: {old.get_name() if old else "?"} -> {new_parent.get_name()}')


def recompile(mat):
    errors = [str(x) for x in mel.recompile_material(mat)]
    log(f'recompile {mat.get_name()}: errors={len(errors)}')
    for err in errors[:8]:
        log('  ERR ' + err)
    if errors:
        raise RuntimeError(f'{mat.get_name()} failed to compile: {errors[:4]}')


def switch_value(mi, name):
    try:
        return bool(mel.get_material_instance_static_switch_parameter_value(mi, name))
    except Exception:
        return None


def set_scalar(mi, name, value):
    if not mel.set_material_instance_scalar_parameter_value(mi, name, value):
        raise RuntimeError(f'failed to set scalar {name} on {mi.get_name()}')
    mel.update_material_instance(mi)
    log(f'  scalar override {mi.get_name()}.{name} = {value}')


def save(obj):
    path = obj.get_path_name().split('.')[0]
    disk = PROJECT_ROOT / 'Content' / (path.removeprefix('/Game/') + '.uasset')
    if disk.exists():
        disk.chmod(disk.stat().st_mode | stat.S_IWRITE)
    if not lib.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError(f'save failed: {path}')
    log(f'saved {path}')


def build():
    log('=== build orbital foliage wind ===')
    clean_assets([DST[k] for k in ('grass', 'cover', 'bushleaves', 'groundcover', 'leaves', 'foliage', 'treewind', 'wind')])

    wind = duplicate('wind')
    localize_wind_function(wind)
    save(wind)

    treewind = duplicate('treewind')
    swap_function_calls(treewind, True, 'SimpleGrassWind', wind)
    mel.update_material_function(treewind)
    save(treewind)

    foliage = duplicate('foliage')
    swap_function_calls(foliage, False, 'SimpleGrassWind', wind)
    swap_function_calls(foliage, False, 'MF_Tree_Wind', treewind)
    localize_ground_color(foliage)
    meadow_fade(foliage)
    canopy_wind(foliage)
    for flag in ('used_with_nanite', 'used_with_voxels', 'used_with_instanced_static_meshes'):
        try:
            foliage.set_editor_property(flag, True)
        except Exception as exc:
            log(f'  skip flag {flag} on M_OrbitalFoliage: {exc}')
    recompile(foliage)
    save(foliage)

    leaves = duplicate('leaves')
    reparent(leaves, foliage)
    activate_canopy(leaves)
    set_scalar(leaves, 'CanopyAmplitudeCm', 1.0)
    set_scalar(leaves, 'CanopyFadeEndCm', 2200.0)
    save(leaves)

    # Level 2's LandscapeGrassType (LGT_MWAM_Grass) scatters Fisherman's Cabin SM_Grass_01..07 and
    # SM_Flower_01..03 through MI_Ground_Cover (parent M_Foliage, Enable Wind? = True). Duplicate that instance,
    # reparent it to M_OrbitalFoliage and keep the original grass wind settings so
    # Oasis' level-2-style grass clumps and flowers do not resample the world-space wind field while orbiting.
    groundcover = duplicate('groundcover')
    reparent(groundcover, foliage)
    set_scalar(groundcover, 'WindWeight (S)', 0.4)
    set_scalar(groundcover, 'Leaf Wind Speed', 0.8)
    save(groundcover)

    bush_src = ue.load_asset(SRC['bushleaves'])
    if bush_src:
        bush_parent = bush_src.get_editor_property('parent')
        bush_parent_name = bush_parent.get_name() if bush_parent else ''
        log(f'MI_Bush_Leaves source parent = {bush_parent_name}')
        bushleaves = duplicate('bushleaves')
        if bush_parent_name == 'M_Foliage':
            reparent(bushleaves, foliage)
            activate_canopy(bushleaves)
            set_scalar(bushleaves, 'CanopyAmplitudeCm', 0.8)
            set_scalar(bushleaves, 'CanopyFadeEndCm', 2200.0)
        save(bushleaves)
    else:
        log('WARNING: MI_Bush_Leaves source missing, skipping MI_OrbitalBushLeaves')

    cover = duplicate('cover')
    swap_function_calls(cover, False, 'SimpleGrassWind', wind)
    meadow_fade(cover)
    recompile(cover)
    save(cover)

    grass = duplicate('grass')
    reparent(grass, cover)
    # Grass displacement = 20 cm * sin(pi * angle) * PivotMask * (MW_WindIntensity * PivotMask).
    # (0.7, 1.2) -> tips sway several cm with an ~1.7 s period.
    set_scalar(grass, 'MW_WindIntensity', 0.7)
    set_scalar(grass, 'MW_WindSpeed', 1.2)
    save(grass)

    build_megaplant_materials()


def verify():
    """Checks the saved assets as loaded from disk (run in a fresh process with -FoliageVerifyOnly)."""
    log('=== verify ===')
    for key in ('wind', 'treewind'):
        fn = ue.load_asset(DST[key])
        exprs = list(mel.get_material_function_expressions(fn))
        wp = sum(1 for e in exprs if e.get_class().get_name() == 'MaterialExpressionWorldPosition')
        lp = sum(1 for e in exprs if e.get_class().get_name() == 'MaterialExpressionLocalPosition')
        log(f'{key}: {DST[key]} WorldPosition={wp} LocalPosition={lp}')
        if key == 'wind':
            assert wp == 0 and lp > 0, 'wind function still samples world position'
        for e, fn2 in call_targets(fn, True):
            assert not (fn2 and fn2.get_name() in ('SimpleGrassWind', 'MF_Tree_Wind')), \
                f'{key} still calls stock world-space wind {fn2.get_path_name()}'
        for line in call_pin_report(fn, True):
            log('  ' + line)

    foliage = ue.load_asset(DST['foliage'])
    verify_ground_color(foliage)
    output = mel.get_material_property_input_node(foliage, ue.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    assert str(output.get_editor_property('parameter_name')) == CANOPY_SWITCH
    gentle_ws, grass = mel.get_inputs_for_material_expression(foliage, output)
    assert isinstance(gentle_ws, ue.MaterialExpressionTransform) and grass
    gentle, = mel.get_inputs_for_material_expression(foliage, gentle_ws)
    assert isinstance(gentle, ue.MaterialExpressionCustom)
    phase, uv0, distance, clock, amplitude, fade_end = mel.get_inputs_for_material_expression(foliage, gentle)
    assert phase.get_editor_property('local_origin') == ue.LocalPositionOrigin.PRIMITIVE
    assert phase.get_editor_property('included_offsets') == ue.PositionIncludedOffsets.EXCLUDE_OFFSETS
    assert isinstance(uv0, ue.MaterialExpressionTextureCoordinate)
    assert isinstance(distance, ue.MaterialExpressionDistance) and isinstance(clock, ue.MaterialExpressionTime)
    assert str(amplitude.get_editor_property('parameter_name')) == 'CanopyAmplitudeCm'
    assert str(fade_end.get_editor_property('parameter_name')) == 'CanopyFadeEndCm'
    assert not switch_value(ue.load_asset(DST['groundcover']), CANOPY_SWITCH)
    ue.log('[Oasis] PASS canopy phase anchored to primitive + UV0, separate ground cover path')
    cover = ue.load_asset(DST['cover'])
    for e, fn2 in call_targets(foliage, False):
        assert not (fn2 and fn2.get_name() in ('SimpleGrassWind', 'MF_Tree_Wind')), \
            f'M_OrbitalFoliage still calls stock wind {fn2.get_path_name()}'
    for e, fn2 in call_targets(cover, False):
        assert not (fn2 and fn2.get_name() in ('SimpleGrassWind', 'MF_Tree_Wind')), \
            f'MTL_OrbitalCoverFoliage still calls stock wind {fn2.get_path_name()}'
    for key, mat in (('foliage', foliage), ('cover', cover)):
        verify_meadow_fade(mat)
        log(f'{key}: {DST[key]}')
        for line in call_pin_report(mat, False):
            log('  ' + line)
        # Fresh-load compile is what catches unbound FunctionInputs ("Missing function input ...").
        recompile(mat)

    for key in ('leaves', 'bushleaves', 'grass', 'groundcover'):
        if not lib.does_asset_exist(DST[key]):
            log(f'{key}: {DST[key]} not present (skipped)')
            continue
        mi = ue.load_asset(DST[key])
        parent = mi.get_editor_property('parent')
        log(f'{key}: {DST[key]} parent={parent.get_path_name() if parent else None}')
        for sw in ('Use Tree Wind?', 'Enable Leaf Wind?', 'Enable Sway Wind?', 'Enable Wind?', 'MW_[x]_UseWind'):
            v = switch_value(mi, sw)
            if v is not None:
                log(f'  switch {sw} = {v}')
        if key in ('leaves', 'bushleaves'):
            assert switch_value(mi, CANOPY_SWITCH)
            assert 0. < mel.get_material_instance_scalar_parameter_value(mi, 'CanopyAmplitudeCm') <= 2.0
        elif key == 'grass':
            assert switch_value(mi, 'MW_[x]_UseWind') is True
            intensity = mel.get_material_instance_scalar_parameter_value(mi, 'MW_WindIntensity')
            speed = mel.get_material_instance_scalar_parameter_value(mi, 'MW_WindSpeed')
            log(f'  wind: MW_WindIntensity={intensity} MW_WindSpeed={speed}')
            assert intensity >= 0.5 and speed >= 0.9, 'grass wind amplitude/speed not boosted'
        else:
            assert switch_value(mi, 'Enable Wind?') is True, 'ground cover wind switch is off'
            assert switch_value(mi, 'Use Tree Wind?') is False, 'ground cover should use the leaf wind, not tree wind'
            weight = mel.get_material_instance_scalar_parameter_value(mi, 'WindWeight (S)')
            speed = mel.get_material_instance_scalar_parameter_value(mi, 'Leaf Wind Speed')
            log(f'  wind: WindWeight (S)={weight} Leaf Wind Speed={speed}')
            assert weight >= 0.35 and speed >= 0.6, 'ground cover wind amplitude/speed not boosted'

    verify_megaplant_materials()
    log('=== DONE ===')


def dump_graph(path):
    """Read-only: list every expression of a material function with parameters and pin-accurate links."""
    fn = ue.load_asset(path)
    log(f'==== {path} -> {fn}')
    if not fn:
        return
    exprs = list(mel.get_material_function_expressions(fn))
    for e in exprs:
        cls = e.get_class().get_name()
        info = ''
        for prop in ('parameter_name', 'default_value', 'constant', 'r', 'const_a', 'const_b', 'input_name',
                     'output_name', 'local_origin', 'included_offsets', 'desc', 'transform_source_type',
                     'transform_type', 'material_function'):
            try:
                v = e.get_editor_property(prop)
            except Exception:
                continue
            if prop in ('parameter_name', 'desc') and not str(v):
                continue
            info += f' {prop}={v}'
        links = []
        try:
            ins = list(mel.get_inputs_for_material_function_expression(fn, e))
            names = [str(x) for x in mel.get_material_expression_input_names(e)]
            outs = [str(x) for x in mel.get_input_node_output_names_for_material_expression(e)]
            for i, src in enumerate(ins):
                if src is None:
                    continue
                pin = names[i] if i < len(names) else str(i)
                op = outs[i] if i < len(outs) else '?'
                links.append(f'{pin}<-{src.get_name()}.{op}')
        except Exception as exc:
            links.append(f'ERR {exc}')
        log(f'  {e.get_name()} [{cls}]{info}' + (' IN: ' + ', '.join(links) if links else ''))
    try:
        outs = [str(x) for x in mel.get_material_expression_output_names(next(e for e in exprs if e.get_class().get_name() == 'MaterialExpressionFunctionOutput'))]
        log(f'  (FunctionOutput names: {outs})')
    except Exception:
        pass


def dump_wind_params():
    for path in ('/Game/Orbital/Foliage/MI_OrbitalTreeLeaves', '/Game/Orbital/Foliage/MI_OrbitalGrass'):
        mi = ue.load_asset(path)
        log(f'==== MI {path}')
        for name in ('Leaf Wind Intensity', 'Leaf Wind Speed', 'WindWeight (S)', 'WindIntensity', 'WindWeight', 'WindSpeed',
                     'MW_WindIntensity', 'MW_WindSpeed', 'MW_HeightFade', 'MW_WindFade'):
            try:
                v = mel.get_material_instance_scalar_parameter_value(mi, name)
            except Exception as exc:
                v = None
            try:
                dv = mel.get_material_default_scalar_parameter_value(mi.get_editor_property('parent'), name)
            except Exception:
                dv = None
            log(f'  {name}: mi={v} default={dv}')


if '-FoliageVerifyOnly' in ue.SystemLibrary.get_command_line():
    REPORT = REPORT.with_name('OrbitalFoliageVerify.txt')
elif '-FoliageDumpGraph' in ue.SystemLibrary.get_command_line():
    REPORT = REPORT.with_name('OrbitalFoliageGraph.txt')

def patch_ground_color():
    foliage = ue.load_asset(DST['foliage'])
    if localize_ground_color(foliage):
        recompile(foliage)
        save(foliage)
    verify_ground_color(foliage)


def main():
    flags = ue.SystemLibrary.get_command_line()
    if '-OasisMegaOnly' in flags:
        build_megaplant_materials()
        verify_megaplant_materials()
        ue.log('[Oasis] PASS megaplant orbital materials')
    elif '-OasisCanopyOnly' in flags:
        mat = ue.load_asset(DST['foliage'])
        canopy_wind(mat)
        recompile(mat)
        save(mat)
        for key, amp in (('leaves', 1.0), ('bushleaves', 0.8)):
            mi = ue.load_asset(DST[key])
            activate_canopy(mi)
            set_scalar(mi, 'CanopyAmplitudeCm', amp)
            set_scalar(mi, 'CanopyFadeEndCm', 2200.0)
            save(mi)
        ue.log('[Oasis] PASS gentle canopy wind')
    elif '-OasisFadeOnly' in flags:
        for key in ('foliage', 'cover'):
            mat = ue.load_asset(DST[key])
            meadow_fade(mat)
            verify_meadow_fade(mat)
            recompile(mat)
            save(mat)
            ue.log('[Oasis] Transition mask saved ' + mat.get_name())
    elif '-FoliageColorOnly' in flags:
        patch_ground_color()
    elif '-FoliageDumpGraph' in flags:
        dump_wind_params()
        dump_graph(DST['wind'])
        dump_graph(DST['treewind'])
    elif '-FoliageVerifyOnly' in flags:
        verify()
    else:
        build()
        verify()


if __name__ == '__main__':
    try:
        main()
    except Exception:
        log('FAILED:\n' + traceback.format_exc())
        raise
    finally:
        flush()
