"""Create the Arena host map once (never overwrite an existing map).

The saved map contains only:
  - WorldSettings default game mode: AArenaGameMode
  - PlayerStart at (-3140, 0, 98)
  - AArenaPreviewRig (editor-only actor; builds transient RF_* preview components)
All runtime geometry, lighting, weapon terminal and the Queen are spawned by
AArenaGameMode/AArenaChamber, so the .umap stays tiny and deterministic.
"""
from pathlib import Path
import sys

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

PATH = "/Game/Battle/Maps/Lvl_Arena"
TARGET = PROJECT_ROOT / "Content/Battle/Maps/Lvl_Arena.umap"

if TARGET.exists() or ue.EditorAssetLibrary.does_asset_exist(PATH):
    ue.log("[ArenaMap] Existing Lvl_Arena left untouched")
else:
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    assert levels.new_level(PATH), "new_level failed"
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("default_game_mode", ue.ArenaGameMode)
    start = actors.spawn_actor_from_class(ue.PlayerStart, ue.Vector(-3140.0, 0.0, 98.0), ue.Rotator(0.0, 0.0, 0.0))
    assert start, "PlayerStart spawn failed"
    start.set_actor_label("Arena_PlayerStart")
    preview_class = getattr(ue, "ArenaPreviewRig", None)
    assert preview_class is not None, "ArenaPreviewRig class not reflected - compile the C++ module first"
    preview = actors.spawn_actor_from_class(preview_class, ue.Vector(0.0, 0.0, 0.0), ue.Rotator(0.0, 0.0, 0.0))
    assert preview, "ArenaPreviewRig spawn failed"
    preview.set_actor_label("Arena_EditorPreview")
    assert levels.save_current_level() and TARGET.exists(), "save_current_level failed"
    ue.log(f"[ArenaMap] Created {PATH} bytes={TARGET.stat().st_size}")
