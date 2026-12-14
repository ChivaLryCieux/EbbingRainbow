"""Compile the silver foliage and the black suspended masonry, import the Blender tree."""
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


def surface(name, color, movement, glow, leaves=False):
    writable(name)
    path = folder + '/' + name
    mat = u.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        name, folder, u.Material, u.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("two_sided", leaves)

    def make(cls, x, y, **properties):
        obj = mel.create_material_expression(mat, cls, x, y)
        for k, v in properties.items():
            obj.set_editor_property(k, v)
        return obj

    base = make(u.MaterialExpressionConstant3Vector,-400,-220,constant=u.LinearColor(*color,1))
    rough = make(u.MaterialExpressionConstant,-390,-35,r=.53 if leaves else .78)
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


def import_tree():
    name = 'SM_TempleSilverTree'
    writable(name)
    surfaces = {'Bark': surface('M_TempleBark',(.025,.022,.023),0,0),
                'Silver': surface('M_TempleSilver',(.74,.754,.77),0,.14,True),
                'Pearl': surface('M_TemplePearl',(.38,.39,.41),0,.59,True)}
    surface('M_TempleOrbit',(.018,.019,.024),52.,0)
    surface('M_TempleSpectrum',(.18,.18,.18),0,2.3)
    task = u.AssetImportTask()
    task.filename = str(PROJECT_ROOT/'Saved/Temple'/ (name+'.fbx'))
    assert Path(task.filename).is_file()
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = task.replace_existing_settings = True
    task.save = False
    ui = u.FbxImportUI()
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = u.FBXImportType.FBXIT_STATIC_MESH
    ui.import_mesh = True
    ui.import_as_skeletal = ui.import_materials = ui.import_textures = False
    data = ui.static_mesh_import_data
    data.combine_meshes = True
    data.auto_generate_collision = False
    data.generate_lightmap_u_vs = False
    data.normal_import_method = u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    data.convert_scene = data.convert_scene_unit = True
    task.options = ui
    tools.import_asset_tasks([task])
    mesh, = [m for m in task.get_objects() if isinstance(m,u.StaticMesh)]
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    assert set(slots) == set(surfaces), slots
    for i, key in enumerate(slots):
        mesh.set_material(i, surfaces[key])
    bounds = mesh.get_bounding_box()
    assert 690 < bounds.max.z - bounds.min.z < 745, bounds
    assert lib.save_loaded_asset(mesh,only_if_is_dirty=False)
    u.log(f'[Temple] {mesh.get_name()} {bounds} {slots}')


world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
key = 'Interchange.FeatureFlags.Import.FBX'
previous = u.SystemLibrary.get_console_variable_bool_value(key)
u.SystemLibrary.execute_console_command(world,key+' 0')
try:
    import_tree()
finally:
    u.SystemLibrary.execute_console_command(world,key+' '+str(int(previous)))
# Rebuild the receiving concrete surface as part of this pass.
import runpy
runpy.run_path(str(PROJECT_ROOT/'Scripts/WFC/build_temple_surface.py'))
