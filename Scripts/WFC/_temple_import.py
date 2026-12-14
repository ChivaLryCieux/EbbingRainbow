"""Shared UE import for the parametric temple kit."""
from pathlib import Path
import stat
import sys
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

folder = '/Game/WFC/Temple'
materials = {'Stone': u.load_asset(folder+'/M_TemplePrecast'),
             'Graphite': u.load_asset(folder+'/M_TempleBark')}
assert all(materials.values())


def install(name, bounds_check):
    file = PROJECT_ROOT/'Content/WFC/Temple'/(name+'.uasset')
    if file.exists():
        file.chmod(file.stat().st_mode | stat.S_IWRITE)
    task = u.AssetImportTask()
    task.filename = str(PROJECT_ROOT/'Saved/Temple'/(name+'.fbx'))
    assert Path(task.filename).exists()
    task.destination_path = folder
    task.destination_name = name
    task.automated = task.replace_existing = task.replace_existing_settings = True
    task.save = False
    options = u.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = u.FBXImportType.FBXIT_STATIC_MESH
    options.import_mesh = True
    options.import_as_skeletal = options.import_materials = options.import_textures = False
    data = options.static_mesh_import_data
    data.combine_meshes = data.convert_scene = data.convert_scene_unit = True
    data.auto_generate_collision = data.generate_lightmap_u_vs = False
    data.normal_import_method = u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    task.options = options
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh, = [obj for obj in task.get_objects() if isinstance(obj,u.StaticMesh)]
    bounds = mesh.get_bounding_box()
    slots = [str(m.get_editor_property('material_slot_name')) for m in mesh.get_editor_property('static_materials')]
    u.log(f'[Temple] {name} {bounds} {slots}')
    assert set(slots) == set(materials)
    bounds_check(bounds)
    for i, slot in enumerate(slots):
        mesh.set_material(i,materials[slot])
    assert u.EditorAssetLibrary.save_loaded_asset(mesh,only_if_is_dirty=False)


def install_group(variants, check):
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    key = 'Interchange.FeatureFlags.Import.FBX'
    value = u.SystemLibrary.get_console_variable_bool_value(key)
    u.SystemLibrary.execute_console_command(world,key+' 0')
    try:
        for variant in variants:
            install('SM_Temple'+variant,lambda bounds: check(variant,bounds))
    finally:
        u.SystemLibrary.execute_console_command(world,key+' '+str(int(value)))
