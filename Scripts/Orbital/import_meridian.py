"""UE Python commandlet. Run with -AllowCommandletRendering after Blender.
Use -MeridianVerify -nullrhi for a read-only check of the saved level.
"""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / 'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
from meridian_palette import FINISHES

PKG = '/Game/Orbital/Meridian'
LEVEL = '/Game/Battle/Maps/Lvl_Cosmos'
NAME = 'SM_Meridian'
TAG = 'Orbital_Meridian'
FBX = PROJECT_ROOT / 'Saved/Meridian/SM_Meridian.fbx'
lib = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()


def writable(path, ext='.uasset'):
    local = PROJECT_ROOT / 'Content' / (path.removeprefix('/Game/')+ext)
    if local.exists():
        local.chmod(local.stat().st_mode | stat.S_IWRITE)


def asset(name, cls, factory):
    path = PKG+'/'+name
    writable(path)
    obj = ue.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(name, PKG, cls, factory)
    assert isinstance(obj, cls), path
    return obj


def palette():
    base = asset('M_Meridian', ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(base)
    mp, st = ue.MaterialProperty, ue.MaterialSamplerType

    def node(cls, x, y, **params):
        expr = mel.create_material_expression(base, cls, x, y)
        for key, value in params.items():
            expr.set_editor_property(key, value)
        return expr

    def texture(suffix, sampler, y):
        tex = ue.load_asset('/Game/Futuristic/T_Wall_DarkStructuralMetal_'+suffix)
        assert tex and not tex.get_editor_property('virtual_texture_streaming')
        return node(ue.MaterialExpressionTextureSample, -1250, y, texture=tex, sampler_type=sampler)

    def scalar(label, value, y):
        return node(ue.MaterialExpressionScalarParameter, -840, y, parameter_name=label, default_value=value)

    def wire(src, dest, pin, channel=''):
        assert mel.connect_material_expressions(src, channel, dest, pin), (dest, pin)

    def output(src, prop, channel=''):
        assert mel.connect_material_property(src, channel, prop), prop

    # Keep structural texture contrast low on sunlit ceramic and reserve
    # the deepest values for the open joints between pressure modules.
    color = texture('BC', st.SAMPLERTYPE_COLOR, -530)
    packed = texture('ORM', st.SAMPLERTYPE_MASKS, 30)
    normal = texture('N', st.SAMPLERTYPE_NORMAL, 480)
    bias = node(ue.MaterialExpressionAdd, -835, -520, const_b=.86)
    wire(color, bias, 'A', 'G')
    tint = node(ue.MaterialExpressionVectorParameter, -835, -355, parameter_name='Coating',
                default_value=ue.LinearColor(.6, .6, .6, 1))
    albedo = node(ue.MaterialExpressionMultiply, -505, -345)
    wire(tint, albedo, 'A', 'RGB')
    wire(bias, albedo, 'B')
    output(albedo, mp.MP_BASE_COLOR)
    output(scalar('Metallic', .3, -105), mp.MP_METALLIC)
    roughness = node(ue.MaterialExpressionLinearInterpolate, -495, 70, const_alpha=.23)
    wire(scalar('Roughness', .36, 55), roughness, 'A')
    wire(packed, roughness, 'B', 'G')
    output(roughness, mp.MP_ROUGHNESS)
    output(packed, mp.MP_AMBIENT_OCCLUSION, 'R')
    output(normal, mp.MP_NORMAL, 'RGB')
    glow = node(ue.MaterialExpressionMultiply, -480, 315)
    wire(tint, glow, 'A', 'RGB')
    wire(scalar('Radiance', .04, 325), glow, 'B')
    output(glow, mp.MP_EMISSIVE_COLOR)
    errors = mel.recompile_material(base)
    assert not errors, errors
    assert lib.save_loaded_asset(base, only_if_is_dirty=False)

    # The low-opacity pane is real geometry. Keep the center clear while
    # raising reflectance at glancing angles on both sides of the shell.
    pane = asset('M_MeridianWindow', ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(pane)
    pane.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    pane.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
    value = mel.create_material_expression(pane, ue.MaterialExpressionConstant3Vector, -405, 0)
    value.set_editor_property('constant', ue.LinearColor(.32, .32, .32, 1))
    output(value, mp.MP_EMISSIVE_COLOR)
    rim = mel.create_material_expression(pane, ue.MaterialExpressionFresnel, -650, 245)
    rim.set_editor_property('exponent', 3.5)
    rim.set_editor_property('base_reflect_fraction', .15)
    alpha = mel.create_material_expression(pane, ue.MaterialExpressionMultiply, -320, 245)
    alpha.set_editor_property('const_b', .32)
    wire(rim, alpha, 'A')
    output(alpha, mp.MP_OPACITY)
    errors = mel.recompile_material(pane)
    assert not errors, errors
    assert lib.save_loaded_asset(pane, only_if_is_dirty=False)
    result = {'Glazing': pane}
    for key, (gray, metal, rough, emission) in FINISHES.items():
        if key == 'Glazing':
            continue
        mi = asset('MI_Meridian_'+key, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, base)
        assert mel.set_material_instance_vector_parameter_value(mi, 'Coating', ue.LinearColor(gray, gray, gray, 1))
        for param, value in [('Roughness', rough), ('Metallic', metal), ('Radiance', emission)]:
            assert mel.set_material_instance_scalar_parameter_value(mi, param, value)
        mel.update_material_instance(mi)
        assert lib.save_loaded_asset(mi, only_if_is_dirty=False)
        result[key] = mi
    return result


def import_hull(package, name, fbx, finishes, length_cm, build_palette):
    writable(package+'/'+name)
    task = ue.AssetImportTask()
    task.filename = str(fbx)
    task.destination_path, task.destination_name = package, name
    task.automated = task.replace_existing = task.replace_existing_settings = True
    task.save = False
    ui = ue.FbxImportUI()
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
    ui.import_mesh = True
    ui.import_as_skeletal = ui.import_animations = ui.import_materials = ui.import_textures = False
    data = ui.static_mesh_import_data
    data.combine_meshes = data.convert_scene = data.convert_scene_unit = True
    data.generate_lightmap_u_vs = data.auto_generate_collision = False
    data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    task.options = ui
    # As in the valley importer, retain the authored split normals and slot names.
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    flag = 'Interchange.FeatureFlags.Import.FBX'
    old = ue.SystemLibrary.get_console_variable_bool_value(flag)
    ue.SystemLibrary.execute_console_command(world, flag+' 0')
    try:
        tools.import_asset_tasks([task])
    finally:
        ue.SystemLibrary.execute_console_command(world, flag+(' 1' if old else ' 0'))
    mesh, = [o for o in task.get_objects() if isinstance(o, ue.StaticMesh)]
    assert mesh.get_name() == name
    bounds = mesh.get_bounding_box()
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    ue.log(f'[{name}] bounds {bounds.min} {bounds.max} materials {slots}')
    assert len(slots) == len(finishes) and set(slots) == set(finishes)
    assert abs(bounds.max.x-bounds.min.x-length_cm) < 5
    mats = build_palette()
    for i, slot in enumerate(slots):
        if mesh.get_material(i) != mats[slot]:
            mesh.set_material(i, mats[slot])
        assert mesh.get_material(i) == mats[slot]
    # A convex hull would fill both tubes, cover every portal and seal the hub.
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert lib.save_loaded_asset(mesh, only_if_is_dirty=False)
    return mesh


def existing_palette():
    pane = ue.load_asset(PKG+'/M_MeridianWindow')
    assert pane, 'Missing M_MeridianWindow'
    result = {'Glazing': pane}
    for key in FINISHES:
        if key == 'Glazing':
            continue
        mi = ue.load_asset(PKG+'/MI_Meridian_'+key)
        assert mi, f'Missing MI_Meridian_{key}'
        result[key] = mi
    return result


def import_station():
    reuse = '-MeridianReusePalette' in ue.SystemLibrary.get_command_line()
    return import_hull(PKG, NAME, FBX, FINISHES, 281400, existing_palette if reuse else palette)


def install(mesh, verify_only):
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.load_level(LEVEL)
    existing = [a for a in actors.get_all_level_actors() if TAG in map(str, a.get_editor_property('tags'))]
    assert len(existing) <= 1
    if existing:
        actor, = existing
    else:
        assert not verify_only, 'Missing Meridian station'
        # The player's up direction is tilted by the starting centrifuge.
        # Put the long end of the axle to camera left above the glacier.
        actor = actors.spawn_actor_from_class(ue.StaticMeshActor, ue.Vector(104000, 40000, -11700),
                                             ue.Rotator(roll=21, pitch=-11, yaw=34))
        actor.set_actor_label('Meridian | 子午环站')
        actor.set_folder_path('Orbital')
        actor.set_editor_property('tags', [ue.Name(TAG)])
    comp = actor.get_component_by_class(ue.StaticMeshComponent)
    if not verify_only:
        comp.set_static_mesh(mesh)
        comp.set_collision_profile_name('BlockAll')
        comp.set_editor_property('generate_overlap_events', False)
        actor.set_actor_enable_collision(True)
    assert comp.get_editor_property('static_mesh') == mesh
    assert comp.get_collision_enabled() == ue.CollisionEnabled.QUERY_AND_PHYSICS
    assert mesh.get_editor_property('body_setup').get_editor_property('collision_trace_flag') == ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
    assert comp.get_num_materials() == len(FINISHES)
    for i, slot in enumerate(mesh.get_editor_property('static_materials')):
        key = str(slot.get_editor_property('material_slot_name'))
        mi = comp.get_material(i)
        if key == 'Glazing':
            assert mi.get_name() == 'M_MeridianWindow'
            continue
        assert mi.get_name() == 'MI_Meridian_'+key
        assert mi.get_editor_property('parent').get_name() == 'M_Meridian'
        tint = mel.get_material_instance_vector_parameter_value(mi, 'Coating')
        assert tint.r == tint.g == tint.b
        assert abs(mel.get_material_instance_scalar_parameter_value(mi, 'Radiance')-FINISHES[key][3]) < .001
    if not verify_only:
        writable(LEVEL, '.umap')
        assert levels.save_current_level()
    ue.log(f'[Meridian] PASS {actor.get_actor_label()} {actor.get_actor_location()} {actor.get_actor_rotation()}')


if __name__ == '__main__':
    args = ue.SystemLibrary.get_command_line()
    verify = '-MeridianVerify' in args
    if verify or '-MeridianPlaceOnly' in args:
        station = ue.load_asset(PKG+'/'+NAME)
    else:
        assert FBX.is_file()
        station = import_station()
    assert station
    install(station, verify)


