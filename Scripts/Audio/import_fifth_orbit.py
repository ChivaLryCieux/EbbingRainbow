"""Import only the in-game loop into the running Unreal editor."""
import stat
import sys
import wave
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Common"))
from _project_paths import PROJECT_ROOT


def main():
    source = PROJECT_ROOT / "Art/Audio/FifthOrbit/SW_FifthOrbit_Loop.wav"
    destination = "/Game/Audio/Music"
    package = f"{destination}/{source.stem}"
    asset_file = PROJECT_ROOT / "Content/Audio/Music" / (source.stem + ".uasset")
    with wave.open(str(source), "rb") as wav:
        assert (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) == (48000, 2, 2)
        duration = wav.getnframes() / wav.getframerate()
    if any(p.get_name() == package for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()):
        raise RuntimeError(f"Unsaved changes in {package}")
    if asset_file.exists():
        asset_file.chmod(asset_file.stat().st_mode | stat.S_IWRITE)

    task = unreal.AssetImportTask()
    task.filename = source.as_posix()
    task.destination_path = destination
    task.destination_name = source.stem
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    assert task.imported_object_paths == [f"{package}.{source.stem}"], task.imported_object_paths
    sound = unreal.EditorAssetLibrary.load_asset(package)
    assert isinstance(sound, unreal.SoundWave) and abs(sound.duration - duration) < .001
    sound.set_editor_property("looping", True)
    sound.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
    if not unreal.EditorAssetLibrary.save_loaded_asset(sound, False):
        raise RuntimeError(f"Could not save {package}")
    assert asset_file.is_file() and sound.get_editor_property("looping")
    assert sound.get_editor_property("virtualization_mode") == unreal.VirtualizationMode.PLAY_WHEN_SILENT
    print(f"[FifthOrbit] Import PASS {package} {sound.duration:.3f}s")


if __name__ == "__main__":
    main()
