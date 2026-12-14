"""Run via -ExecutePythonScript with -RenderOffscreen after a fresh editor start."""
from pathlib import Path
import sys
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

folder = '/Game/WFC/Temple/'
assert (PROJECT_ROOT/'Content/WFC/Temple/SM_TempleSilverTree.uasset').exists()
tree = u.load_asset(folder+'SM_TempleSilverTree')
assert tree and len(tree.get_editor_property('static_materials')) == 3
assert {tree.get_material(i).get_name() for i in range(3)} == {
    'M_TempleBark', 'M_TempleSilver', 'M_TemplePearl'}
sys.path.insert(0, str(Path(__file__).resolve().parent))
from _temple_bounds import ORDERS, check_order
for variant in ('Vault','Wing','Lattice',*ORDERS):
    mesh = u.load_asset(folder+'SM_Temple'+variant)
    bindings = {str(slot.get_editor_property('material_slot_name')): mesh.get_material(i).get_name()
                for i,slot in enumerate(mesh.get_editor_property('static_materials'))}
    assert bindings == {'Stone':'M_TemplePrecast','Graphite':'M_TempleBark'}, bindings
    bounds = mesh.get_bounding_box()
    if variant in ORDERS:
        check_order(variant,bounds)
        u.log(f'[Temple] {variant} bindings and bounds verified')
        continue
    assert abs(bounds.max.x-500)<1 and abs(bounds.min.x+500)<1
    assert abs(bounds.max.y-200)<1 and abs(bounds.min.y+200)<1
    assert abs(bounds.max.z)<1 and -420 < bounds.min.z < -240
    u.log(f'[Temple] {variant} bindings and bounds verified')
for name in ('Bark','Silver','Pearl','Orbit','Spectrum','Precast','Inlay'):
    mat = u.load_asset(folder+'M_Temple'+name)
    assert mat and mat.get_editor_property('used_with_instanced_static_meshes')
    errors = u.MaterialEditingLibrary.recompile_material(mat)
    assert not errors, (name,errors)
    stats = u.MaterialEditingLibrary.get_statistics(mat)
    count = stats.get_editor_property('num_pixel_shader_instructions')
    assert count > 0, name
    u.log(f'[Temple] {name} compiled, {count} pixel shader instructions')
u.log('[Temple] Asset verification PASS')
