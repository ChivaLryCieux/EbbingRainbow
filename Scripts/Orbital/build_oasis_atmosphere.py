"""Build the bounded forest haze and attach one editable controller to Oasis."""
from pathlib import Path
import sys
import unreal as ue

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / 'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
from import_meridian import LEVEL, lib, mel, tools, writable

PKG = '/Game/Orbital/Oasis'
NAME = 'M_OasisAerialPerspective'

# Both endpoints must be inside the convex habitat. Rays through the glass to
# open space, including the skybox and other planets, retain the source colour.
CODE = """
float3 eye = (EyeCm - Centre) * .01;
float3 p = (HitCm - Centre) * .01;
float eyeX = dot(eye,Axis);
float x = dot(p,Axis);
if (abs(eyeX)>880. || length(eye-eyeX*Axis)>450. ||
    abs(x)>882. || length(p-x*Axis)>452.) return Scene.rgb;
float travel = max(0., length(p-eye) - Haze.y);
float opacity = Haze.z * (1. - exp(-travel * Haze.x * .001 / max(.001,Haze.z)));
return lerp(Scene.rgb, MistColor, saturate(opacity));
"""


def build_material():
    path = PKG + '/' + NAME
    writable(path)
    mat = ue.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        NAME, PKG, ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mat.set_editor_property('material_domain', ue.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property('blendable_location', ue.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    scene = mel.create_material_expression(mat, ue.MaterialExpressionSceneTexture, -920, -510)
    scene.set_editor_property('scene_texture_id', ue.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    sources = dict(Scene=scene,
                   HitCm=mel.create_material_expression(mat, ue.MaterialExpressionWorldPosition, -920, -300),
                   EyeCm=mel.create_material_expression(mat, ue.MaterialExpressionCameraPositionWS, -920, -145))
    for i, key in enumerate(('Centre', 'Axis', 'Haze', 'MistColor')):
        value = mel.create_material_expression(mat, ue.MaterialExpressionVectorParameter, -920, 35+i*200)
        value.set_editor_property('parameter_name', key)
        sources[key] = value
    pins = []
    for name in sources:
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    fog = mel.create_material_expression(mat, ue.MaterialExpressionCustom, -430, 0)
    fog.set_editor_property('code', CODE)
    fog.set_editor_property('inputs', pins)
    fog.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT3)
    for key, value in sources.items():
        assert mel.connect_material_expressions(value, '', fog, key), key
    assert mel.connect_material_property(fog, '', ue.MaterialProperty.MP_EMISSIVE_COLOR)
    errors = mel.recompile_material(mat)
    assert not errors, errors
    assert lib.save_loaded_asset(mat, only_if_is_dirty=False)
    ue.log('[Oasis] PASS bounded aerial perspective material')


def place_or_verify(verify):
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.load_level(LEVEL)
    all_actors = actors.get_all_level_actors()
    habitat, = [a for a in all_actors if isinstance(a, ue.OrbitalHabitat)]
    volumes = [a for a in all_actors if isinstance(a, ue.OrbitalOasisAtmosphere)]
    if not volumes and not verify:
        actor = actors.spawn_actor_from_class(ue.OrbitalOasisAtmosphere, habitat.get_actor_location(),
                                              habitat.get_actor_rotation())
        actor.set_actor_label('Oasis | 林间空气透视')
        actor.set_folder_path(habitat.get_folder_path())
        snap = ue.AttachmentRule.SNAP_TO_TARGET
        assert actor.attach_to_actor(habitat, 'None', snap, snap, snap, False)
        volumes.append(actor)
        writable(LEVEL, '.umap')
        assert levels.save_current_level()
    actor, = volumes
    assert actor.get_attach_parent_actor() == habitat
    pp, = actor.get_components_by_class(ue.PostProcessComponent)
    assert not pp.get_editor_property('unbound')
    assert all(c.get_editor_property('cast_shadows') for c in habitat.get_components_by_class(ue.PointLightComponent)
               if c.get_name().startswith('AxialLight'))
    if verify:
        assert '-run=pythonscript' in ue.SystemLibrary.get_command_line().lower()
        original = actor.get_editor_property('density')
        enabled = actor.get_editor_property('enabled')
        for density in (0., 1.6, original):
            actor.set_editor_property('density', density)
            effect, = actor.get_components_by_class(ue.PostProcessComponent)
            expected = enabled and density > 0. and actor.get_editor_property('max_opacity') > 0.
            assert effect.get_editor_property('enabled') == expected
            ue.log(f'[Oasis] PASS air density={density} enabled={expected}')
    ue.log('[Oasis] PASS local atmosphere actor ' + str(actor.get_actor_transform()))


if __name__ == '__main__':
    flags = ue.SystemLibrary.get_command_line()
    verify = '-OasisAtmosphereVerify' in flags
    if not verify:
        build_material()
    if '-OasisMistMaterialOnly' not in flags:
        place_or_verify(verify)
