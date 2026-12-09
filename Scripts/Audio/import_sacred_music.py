r"""Headless UE 5.8 Python importer for procedural sacred music WAV stems.

Imports all 10 WAV files from Content/Audio/Music/Source/ into /Game/Audio/Music/
and configures looping + virtualization properties on continuous loop assets.

Usage:
    & "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\EbbingRainbow.uproject" `
        -ExecutePythonScript="$PWD\Scripts\Audio\import_sacred_music.py" -nop4 -unattended -nosplash
"""

import os
import unreal


def _project_root():
    try:
        return os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    except Exception:
        return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


SRC_DIR = os.path.join(_project_root(), "Content", "Audio", "Music", "Source").replace("\\", "/")
DEST_DIR = "/Game/Audio/Music"

# (asset_name, is_loop)
STEMS = [
    ("SW_Sacred_Drone_Base", True),
    ("SW_Sacred_Wind_North", True),
    ("SW_Sacred_Choir_Phrase_01", False),
    ("SW_Sacred_Choir_Phrase_02", False),
    ("SW_Sacred_Choir_Phrase_03", False),
    ("SW_Sacred_Choir_Phrase_04", False),
    ("SW_Sacred_Harmonics_01", False),
    ("SW_Sacred_Harmonics_02", False),
    ("SW_Sacred_Threat_Layer", True),
    ("SW_Sacred_Extract_Pulse", True),
]


def set_prop_safe(obj, names, value, label):
    for prop in names:
        try:
            obj.set_editor_property(prop, value)
            return prop
        except Exception:
            continue
    unreal.log_warning(f"[ImportSacredMusic] Could not set {label} on {obj.get_name()} (tried {names})")
    return None


def main():
    EAL = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()

    if not EAL.does_directory_exist(DEST_DIR):
        EAL.make_directory(DEST_DIR)

    tasks = []
    for asset_name, _ in STEMS:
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
    for asset_name, is_loop in STEMS:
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

        unreal.log(f"[ImportSacredMusic] Saved {asset_path} (expected_loop={is_loop}, actual_loop={actual_loop})")
        verified += 1

    if verified != len(STEMS):
        raise RuntimeError(f"Expected {len(STEMS)} assets, verified {verified}")

    unreal.log(f"[ImportSacredMusic] ALL {verified} SACRED MUSIC ASSETS IMPORTED AND SAVED")


if __name__ == "__main__":
    main()
