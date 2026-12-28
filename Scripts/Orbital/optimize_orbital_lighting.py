"""Author / verify Lvl_Cosmos's editor-persistent physical lighting rig.

Run with UnrealEditor-Cmd:

    UnrealEditor-Cmd.exe EbbingRainbow.uproject -run=pythonscript
        -script=Scripts/Orbital/optimize_orbital_lighting.py -AgentMode -nullrhi
        -unattended -nosplash -nopause

Add ``-OrbitalLightingVerifyOnly`` to load the saved map and assert the rig without saving.
"""
from __future__ import annotations

import sys
from pathlib import Path

import unreal as ue

_SCRIPT_DIR = Path(__file__).resolve().parent
if str(_SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(_SCRIPT_DIR))
from orbital_lighting_rig import (  # noqa: E402
    SOLAR_KEY_SOURCE_RADIUS,
    configure_orbital_lighting,
    save_orbital_level,
    verify_orbital_lighting,
)

MAP_PACKAGE = "/Game/Battle/Maps/Lvl_Cosmos"


def main() -> None:
    verify_only = "-OrbitalLightingVerifyOnly" in ue.SystemLibrary.get_command_line()
    levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()

    if not levels.load_level(MAP_PACKAGE):
        raise RuntimeError(f"Failed to load {MAP_PACKAGE}")

    if verify_only:
        verify_orbital_lighting(actors)
        ue.log("[OrbitalLighting] Verify-only load completed; map was not modified")
        return

    if "-SolarSourceOnly" in ue.SystemLibrary.get_command_line():
        key, = [a for a in actors.get_all_level_actors() if isinstance(a, ue.OrbitalSolarPointLight)]
        light = key.point_light_component
        if abs(light.get_editor_property("source_radius") - SOLAR_KEY_SOURCE_RADIUS) > 1.0:
            light.set_editor_property("source_radius", SOLAR_KEY_SOURCE_RADIUS)
            verify_orbital_lighting(actors)
            save_orbital_level(levels)
            ue.log("[OrbitalLighting] Saved solar emitter radius only")
        else:
            verify_orbital_lighting(actors)
        return

    configure_orbital_lighting(actors, world)
    verify_orbital_lighting(actors)
    save_orbital_level(levels)
    ue.log("[OrbitalLighting] Saved editor-authored lighting rig to /Game/Battle/Maps/Lvl_Cosmos")


if __name__ == "__main__":
    main()
