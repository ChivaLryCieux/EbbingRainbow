"""Duplicate/configure Lvl_Recycle for the drone recycling prototype."""

import unreal

SRC_PATH = "/Game/Battle/Maps/Lvl_Legion"
LEVEL_PATH = "/Game/Battle/Maps/Lvl_Recycle"


def log(msg):
    unreal.log("[RecycleLevel] " + str(msg))


def main():
    if unreal.EditorAssetLibrary.does_asset_exist(LEVEL_PATH):
        log("level already exists")
    else:
        ok = unreal.EditorAssetLibrary.duplicate_asset(SRC_PATH, LEVEL_PATH)
        log("duplicate_asset -> %s" % ok)
        if not ok:
            unreal.log_error("[RecycleLevel] duplicate failed")
            return

    unreal.EditorLevelLibrary.load_level(LEVEL_PATH)
    world = unreal.EditorLevelLibrary.get_editor_world()
    ws = world.get_world_settings() if world else None
    if not ws:
        unreal.log_error("[RecycleLevel] WorldSettings not found")
        return

    gm = unreal.load_class(None, "/Script/EbbingRainbow.RecycleGameMode")
    if gm is None:
        unreal.log_error("[RecycleLevel] cannot load /Script/EbbingRainbow.RecycleGameMode")
        return

    ws.set_editor_property("default_game_mode", gm)
    log("default_game_mode=%s" % ws.get_editor_property("default_game_mode"))

    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    les.save_current_level()
    log("saved")

    starts = [a for a in unreal.EditorLevelLibrary.get_all_level_actors() if isinstance(a, unreal.PlayerStart)]
    for s in starts[:4]:
        log("playerstart %s loc=%s rot=%s" % (s.get_actor_label(), s.get_actor_location(), s.get_actor_rotation()))
    log("actors=%d" % len(unreal.EditorLevelLibrary.get_all_level_actors()))


main()
