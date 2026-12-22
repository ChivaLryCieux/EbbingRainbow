"""Grayscale metal finish trial for the Oasis hull.

Run in the open editor (or a commandlet):
    python -m steeragents py Scripts/Orbital/build_oasis_metal.py
    UnrealEditor-Cmd.exe ... -run=pythonscript -script=Scripts/Orbital/build_oasis_metal.py -OasisMetalVerifyOnly
    UnrealEditor-Cmd.exe ... -run=pythonscript -script=Scripts/Orbital/build_oasis_metal.py -OasisMetalRevert

The four new instances are children of the MetalMat source instances, so the
source materials and the Meridian/Skiff palette stay untouched.  Saturation is
forced to zero and the gray Color Tint preserves the original dark-to-light
hierarchy of the Oasis hull.
"""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / 'Common')]
from _project_paths import PROJECT_ROOT

PKG = '/Game/Orbital/Oasis'
HULL = PKG + '/SM_Oasis'
SOURCE = '/Game/MetalMat/Materials/MI_MetallMat_Inst%d'

# Oasis slot -> (MetalMat instance number, new instance name, neutral gray tint)
TRIAL = {
    'Alloy': (6, 'MI_Oasis_Metal06', 1.0),
    'Gunmetal': (10, 'MI_Oasis_Metal10', 0.8),
    'Carbon': (7, 'MI_Oasis_Metal07', 0.3),
    'Copper': (9, 'MI_Oasis_Metal09', 0.7),
}

BASELINE = {
    'Alloy': '/Game/Orbital/Meridian/MI_Meridian_Alloy',
    'Gunmetal': '/Game/Orbital/Meridian/MI_Meridian_Gunmetal',
    'Carbon': '/Game/Orbital/Meridian/MI_Meridian_Carbon',
    'Copper': '/Game/Orbital/Meridian/MI_Meridian_Copper',
}

UNCHANGED = {
    'Porcelain': 'MI_Meridian_Porcelain',
    'Pearl': 'MI_Meridian_Pearl',
    'Photovoltaic': 'MI_Meridian_Photovoltaic',
    'IceLight': 'M_OasisStrip',
    'Beacon': 'M_OasisStrip',
    'Cabin': 'MI_Meridian_Cabin',
    'Glazing': 'M_MeridianWindow',
    'Meadow': 'M_OasisMeadow',
}

lib = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()


def writable(path):
    local = PROJECT_ROOT / 'Content' / (path.removeprefix('/Game/') + '.uasset')
    if local.exists():
        local.chmod(local.stat().st_mode | stat.S_IWRITE)


def slots_of(mesh):
    return [str(s.get_editor_property('material_slot_name'))
            for s in mesh.get_editor_property('static_materials')]


def make_instance(number, name, tint):
    path = PKG + '/' + name
    source = ue.load_asset(SOURCE % number)
    assert isinstance(source, ue.MaterialInstanceConstant), (number, source)
    writable(path)
    if lib.does_asset_exist(path):
        instance = ue.load_asset(path)
    else:
        instance = tools.create_asset(
            name, PKG, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    assert isinstance(instance, ue.MaterialInstanceConstant), name
    mel.set_material_instance_parent(instance, source)
    assert instance.get_editor_property('parent') == source, name
    assert mel.set_material_instance_scalar_parameter_value(instance, 'Saturation', 0.0), name
    assert mel.set_material_instance_vector_parameter_value(
        instance, 'Color Tint', ue.LinearColor(tint, tint, tint, 1.0)), name
    mel.update_material_instance(instance)
    assert lib.save_loaded_asset(instance, only_if_is_dirty=False), name
    return instance


def apply():
    mesh = ue.load_asset(HULL)
    slots = slots_of(mesh)
    for slot, (number, name, tint) in TRIAL.items():
        mesh.set_material(slots.index(slot), make_instance(number, name, tint))
    writable(HULL)
    assert lib.save_loaded_asset(mesh, only_if_is_dirty=False), HULL
    verify()
    print('[OasisMetal] APPLIED ' + ', '.join(
        '%s->%s(Metal%d, tint=%.2f)' % (slot, name, number, tint)
        for slot, (number, name, tint) in TRIAL.items()))


def verify():
    mesh = ue.load_asset(HULL)
    slots = slots_of(mesh)
    assert len(slots) == 12, slots
    for slot, (number, name, tint) in TRIAL.items():
        instance = mesh.get_material(slots.index(slot))
        assert isinstance(instance, ue.MaterialInstanceConstant), slot
        assert instance.get_name() == name, (slot, instance.get_name())
        parent = instance.get_editor_property('parent')
        assert parent and parent.get_name() == 'MI_MetallMat_Inst%d' % number, (slot, parent)
        assert abs(mel.get_material_instance_scalar_parameter_value(
            instance, 'Saturation')) < 1e-6, slot
        color = mel.get_material_instance_vector_parameter_value(instance, 'Color Tint')
        assert abs(color.r - tint) < 1e-4 and abs(color.g - tint) < 1e-4 and abs(color.b - tint) < 1e-4, (slot, color)
        assert mel.get_material_instance_texture_parameter_value(instance, 'BaseColor'), slot
    for slot, expected in UNCHANGED.items():
        actual = mesh.get_material(slots.index(slot))
        assert actual and actual.get_name() == expected, (slot, actual.get_name() if actual else None)
    print('[OasisMetal] PASS grayscale metal instances on Alloy/Gunmetal/Carbon/Copper')


def revert():
    mesh = ue.load_asset(HULL)
    slots = slots_of(mesh)
    for slot, path in BASELINE.items():
        material = ue.load_asset(path)
        assert material, path
        mesh.set_material(slots.index(slot), material)
    writable(HULL)
    assert lib.save_loaded_asset(mesh, only_if_is_dirty=False), HULL
    for slot, path in BASELINE.items():
        assert mesh.get_material(slots.index(slot)).get_name() == path.rsplit('/', 1)[1], slot
    print('[OasisMetal] REVERTED Alloy/Gunmetal/Carbon/Copper to the Meridian palette')


if __name__ == '__main__':
    flags = ue.SystemLibrary.get_command_line()
    if '-OasisMetalRevert' in flags:
        revert()
    elif '-OasisMetalVerifyOnly' in flags:
        verify()
    else:
        apply()
