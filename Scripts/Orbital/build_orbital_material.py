"""Pin orbital projections to each moving primitive.

This covers both the orbital architecture finishes and the shared temple /
foliage materials used by the reliquary interior. Run with
-OrbitalVerifyMaterial for read-only checks.
"""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'Common'))
from _project_paths import PROJECT_ROOT

lib = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
mp = ue.MaterialProperty
folder = '/Game/Orbital/Materials'
sources = {
    'Precast': '/Game/WFC/Temple/M_TemplePrecast',
    'Ashlar': '/Game/Sanctum/Art/M_SanctumAshlar',
    'Inlay': '/Game/WFC/Temple/M_TempleInlay',
    'Glow': '/Game/Voxel/Materials/M_Voxel_Glow',
    'TempleBark': '/Game/WFC/Temple/M_TempleBark',
    'TempleSilver': '/Game/WFC/Temple/M_TempleSilver',
    'TemplePearl': '/Game/WFC/Temple/M_TemplePearl',
    'TempleOrbit': '/Game/WFC/Temple/M_TempleOrbit',
    'TempleSpectrum': '/Game/WFC/Temple/M_TempleSpectrum',
    'Strata': None,  # The existing material is exclusive to both orbital planets.
}


def inputs(mat, expr):
    names = mel.get_material_expression_input_names(expr)
    return dict(zip(map(str, names), mel.get_inputs_for_material_expression(mat, expr)))


def connect(src, dest, pin=''):
    assert mel.connect_material_expressions(src, '', dest, pin), (src, dest, pin)


def transform(mat, expr, src, dst, x, y):
    node = mel.create_material_expression(mat, ue.MaterialExpressionTransform, x, y)
    node.set_editor_property('transform_source_type', getattr(ue.MaterialVectorCoordTransformSource, 'TRANSFORMSOURCE_' + src))
    node.set_editor_property('transform_type', getattr(ue.MaterialVectorCoordTransform, 'TRANSFORM_' + dst))
    connect(expr, node)
    return node


def localize(mat, kind):
    nodes = list(mel.get_material_expressions(mat))
    if not any(isinstance(n, ue.MaterialExpressionWorldPosition) for n in nodes):
        return False
    # The optional Sanctum prism and water ripple have zero strength in orbit.
    # Remove their output branches instead of mixing camera and body coordinates.
    if kind in ('Precast', 'Inlay'):
        prop = mp.MP_EMISSIVE_COLOR if kind == 'Precast' else mp.MP_NORMAL
        effect = mel.get_material_property_input_node(mat, prop)
        if effect:
            assert 'Seconds' in inputs(mat, effect)
            mel.delete_material_expression(mat, effect)
            nodes.remove(effect)

    # Primitive = common moving ISM batch, not the unit cube of each instance.
    # This preserves physical tile size and continuity across stepped relief.
    if kind != 'Inlay':
        pos = mel.create_material_expression(mat, ue.MaterialExpressionLocalPosition, -1990, -440)
        pos.set_editor_property('local_origin', ue.LocalPositionOrigin.PRIMITIVE)
        pos.set_editor_property('included_offsets', ue.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    for src in nodes:
        if isinstance(src, ue.MaterialExpressionWorldPosition):
            dest = pos if kind != 'Inlay' else None
        elif isinstance(src, (ue.MaterialExpressionPixelNormalWS, ue.MaterialExpressionVertexNormalWS)):
            dest = transform(mat, src, 'WORLD', 'LOCAL', -1580, -30)
        else:
            continue
        for consumer in nodes:
            for pin, value in inputs(mat, consumer).items():
                if value == src:
                    assert dest, (kind, consumer, pin)
                    assert mel.disconnect_material_expressions(consumer, pin)
                    connect(dest, consumer, pin)

    for src in nodes:
        if isinstance(src, ue.MaterialExpressionWorldPosition):
            mel.delete_material_expression(mat, src)
    if kind == 'Strata':
        # Both colour and bump use local triplanar axes. MP_NORMAL expects world space.
        bump = mel.get_material_property_input_node(mat, mp.MP_NORMAL)
        assert 'Bump' in inputs(mat, bump) and not mat.get_editor_property('tangent_space_normal')
        world = transform(mat, bump, 'LOCAL', 'WORLD', -310, 240)
        assert mel.connect_material_property(world, '', mp.MP_NORMAL)
    return True


def verify(mat, kind):
    nodes = list(mel.get_material_expressions(mat))
    assert not any(isinstance(n, ue.MaterialExpressionWorldPosition) for n in nodes), kind
    if kind != 'Strata':
        assert mat.get_editor_property('used_with_instanced_static_meshes')
    if kind == 'Inlay':
        assert mel.get_material_property_input_node(mat, mp.MP_NORMAL) is None
        return
    if kind == 'TempleBark':
        # This material only has an unconnected WorldPosition node upstream.
        return
    pos, = [n for n in nodes if isinstance(n, ue.MaterialExpressionLocalPosition)]
    assert pos.get_editor_property('local_origin') == ue.LocalPositionOrigin.PRIMITIVE
    assert pos.get_editor_property('included_offsets') == ue.PositionIncludedOffsets.EXCLUDE_OFFSETS
    if kind == 'Glow':
        assert any(pos in inputs(mat, n).values() for n in nodes)
        return
    if kind in ('TempleSilver', 'TemplePearl', 'TempleSpectrum'):
        effect = mel.get_material_property_input_node(mat, mp.MP_EMISSIVE_COLOR)
        assert effect and inputs(mat, effect).get('P') == pos, kind
        return
    if kind == 'TempleOrbit':
        effect = mel.get_material_property_input_node(mat, mp.MP_WORLD_POSITION_OFFSET)
        assert effect and inputs(mat, effect).get('P') == pos, kind
        return
    base = mel.get_material_property_input_node(mat, mp.MP_BASE_COLOR)
    if kind == 'Strata':
        world = mel.get_material_property_input_node(mat, mp.MP_NORMAL)
        assert world.get_editor_property('transform_type') == ue.MaterialVectorCoordTransform.TRANSFORM_WORLD
        bump, = mel.get_inputs_for_material_expression(mat, world)
        assert inputs(mat, bump)['P'] == inputs(mat, base)['P'] == pos
        assert inputs(mat, bump)['N'] == inputs(mat, base)['N']
        normal, = mel.get_inputs_for_material_expression(mat, inputs(mat, base)['N'])
    else:
        plane = inputs(mat, base)['U']
        assert inputs(mat, plane)['P'] == pos
        normal = inputs(mat, plane)['N']
    assert normal.get_editor_property('transform_type') == ue.MaterialVectorCoordTransform.TRANSFORM_LOCAL
    assert normal.get_editor_property('transform_source_type') == ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD


def run(read_only=False):
    for kind, source in sources.items():
        path = folder + '/M_Orbital' + kind
        if not lib.does_asset_exist(path):
            assert source and not read_only, path
            mat = lib.duplicate_asset(source, path)
        else:
            mat = ue.load_asset(path)
        assert mat and mat.get_path_name().split('.')[0] == path
        if not read_only and localize(mat, kind):
            verify(mat, kind)
            errors = mel.recompile_material(mat)
            assert not errors, errors
            disk = PROJECT_ROOT / 'Content' / (path.removeprefix('/Game/') + '.uasset')
            if disk.exists():
                disk.chmod(disk.stat().st_mode | stat.S_IWRITE)
            assert lib.save_loaded_asset(mat, only_if_is_dirty=False), path
        verify(mat, kind)
        print('[OrbitalProjection] PASS ' + path)


if __name__ == '__main__':
    run('-OrbitalVerifyMaterial' in ue.SystemLibrary.get_command_line())
