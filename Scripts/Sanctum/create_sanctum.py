"""Create the empty runtime host once. Never replace an artist's saved map."""
from pathlib import Path
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'Common'))
from _project_paths import PROJECT_ROOT

path = '/Game/Battle/Maps/Lvl_Sanctum'
target = PROJECT_ROOT/'Content/Battle/Maps/Lvl_Sanctum.umap'
if target.exists() or ue.EditorAssetLibrary.does_asset_exist(path):
    raise RuntimeError('Existing Sanctum map left untouched')

levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
assert levels.new_level(path)
world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property('default_game_mode', ue.SanctumGameMode)
start = actors.spawn_actor_from_class(ue.PlayerStart, ue.Vector(-1800,0,112))
assert start
volume = actors.spawn_actor_from_class(ue.NavMeshBoundsVolume,ue.Vector(18400,0,0))
assert volume
origin,extent = volume.get_actor_bounds(False)
ue.log(f'[Sanctum] Navigation brush {origin} {extent}')
if min(extent.x,extent.y,extent.z)>0:
    volume.set_actor_scale3d(ue.Vector(24000/extent.x,24000/extent.y,2200/extent.z))
else:
    raise RuntimeError('Missing navigation brush')
assert levels.save_current_level() and target.exists()
ue.log('[Sanctum] Created Lvl_Sanctum')
