r"""Headless UE 5.8 Python importer for procedural Recycle soundscape & mechanical SFX WAV stems.

Imports WAV files from Content/Audio/Recycle/Source/ into /Game/Audio/Recycle/
and configures looping + virtualization properties on continuous loop assets.

Usage:
    & "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\EbbingRainbow.uproject" `
        -ExecutePythonScript="$PWD\Scripts\Recycle\import_recycle_sfx.py" -nop4 -unattended -nosplash
"""

import os
import stat
import sys
from pathlib import Path
import unreal

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

SRC_DIR = (PROJECT_ROOT / "Content/Audio/Recycle/Source").as_posix()
DEST_DIR = "/Game/Audio/Recycle"
FIELD_STEMS = [("SW_Field_" + name, False) for name in ("Vane", "Relay", "Reel", "Arc")]

# (asset_name, is_loop)
STEMS = [
    ("SW_Recycle_Wind_Bed", True),
    ("SW_Recycle_Wind_Gust", True),
    ("SW_Recycle_Distant_Mech", False),
    ("SW_Recycle_Command_Confirm", False),
    ("SW_Recycle_Command_Reject", False),
    ("SW_Recycle_Drone_Rotor", True),
    ("SW_Recycle_Winch_Spool", True),
    ("SW_Recycle_Hook_Latch", False),
    ("SW_Recycle_Hook_Release", False),
    ("SW_Recycle_Cargo_Impact", False),
    ("SW_Recycle_Beacon_Pulse", True),
    ("SW_Recycle_Scan_Pulse", False),
    ("SW_Recycle_Enemy_Lock", False),
    ("SW_Recycle_Enemy_Fire", False),
    ("SW_Recycle_Enemy_Explode", False),
    ("SW_Recycle_Extract_Alarm", False),
    ("SW_Recycle_BGM_Desolation", True),
    ("SW_Recycle_BGM_Dread", True),
    ("SW_Recycle_BGM_Elegy", False),
    ("SW_Recycle_Portal_Hum", True),
    ("SW_Recycle_Enemy_Hum", True),
    ("SW_Recycle_Spotted_Sting", False),
]


def set_prop_safe(obj, names, value, label):
    for prop in names:
        try:
            obj.set_editor_property(prop, value)
            return prop
        except Exception:
            continue
    unreal.log_warning(f"[ImportRecycleSFX] Could not set {label} on {obj.get_name()} (tried {names})")
    return None


def main():
    stems = FIELD_STEMS if "-FieldSoundsOnly" in unreal.SystemLibrary.get_command_line() else STEMS + FIELD_STEMS
    EAL = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()

    if not EAL.does_directory_exist(DEST_DIR):
        EAL.make_directory(DEST_DIR)

    tasks = []
    for asset_name, _ in stems:
        existing = Path(SRC_DIR).parent / (asset_name + ".uasset")
        if existing.exists():
            existing.chmod(existing.stat().st_mode | stat.S_IWRITE)
        src_path = os.path.join(SRC_DIR, f"{asset_name}.wav").replace("\\", "/")
        if not os.path.isfile(src_path):
            raise RuntimeError(f"Missing source WAV: {src_path}")

        task = unreal.AssetImportTask()
        task.set_editor_property("filename", src_path)
        task.set_editor_property("destination_path", DEST_DIR)
        task.set_editor_property("destination_name", asset_name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", False)
        tasks.append(task)

    tools.import_asset_tasks(tasks)

    verified = 0
    for asset_name, is_loop in stems:
        asset_path = f"{DEST_DIR}/{asset_name}"
        sw = EAL.load_asset(asset_path)
        if not sw:
            raise RuntimeError(f"Failed to load imported SoundWave: {asset_path}")

        set_prop_safe(sw, ["looping", "bLooping"], is_loop, "looping")
        if is_loop:
            if hasattr(unreal, "SoundVirtualizationMode") and hasattr(unreal.SoundVirtualizationMode, "PLAY_WHEN_SILENT"):
                set_prop_safe(
                    sw,
                    ["virtualization_mode", "VirtualizationMode"],
                    unreal.SoundVirtualizationMode.PLAY_WHEN_SILENT,
                    "virtualization_mode",
                )

        if not EAL.save_asset(asset_path, False):
            raise RuntimeError(f"Failed to save SoundWave: {asset_path}")

        actual_loop = None
        for prop in ["looping", "bLooping"]:
            try:
                actual_loop = sw.get_editor_property(prop)
                break
            except Exception:
                continue

        unreal.log(f"[ImportRecycleSFX] Saved {asset_path} (expected_loop={is_loop}, actual_loop={actual_loop})")
        verified += 1

    if verified != len(stems):
        raise RuntimeError(f"Expected {len(stems)} assets, verified {verified}")

    unreal.log(f"[ImportRecycleSFX] ALL {verified} RECYCLE SFX ASSETS IMPORTED AND SAVED")


if __name__ == "__main__":
    main()
