"""Import T_UI_SanctumDispatchPortrait.png into /Game/UI/Textures/T_UI_SanctumDispatchPortrait."""
from pathlib import Path
import os
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT


SRC_PNG = PROJECT_ROOT / "Content" / "UI" / "Textures" / "Source" / "T_UI_SanctumDispatchPortrait.png"
DEST_PKG = "/Game/UI/Textures"
ASSET_NAME = "T_UI_SanctumDispatchPortrait"
DEST_UASSET = PROJECT_ROOT / "Content" / "UI" / "Textures" / f"{ASSET_NAME}.uasset"


def clear_readonly(path: Path) -> None:
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def main() -> None:
    if not SRC_PNG.is_file():
        raise FileNotFoundError(f"Missing portrait PNG: {SRC_PNG}")

    eal = ue.EditorAssetLibrary
    if not eal.does_directory_exist(DEST_PKG):
        eal.make_directory(DEST_PKG)

    clear_readonly(DEST_UASSET)

    task = ue.AssetImportTask()
    task.set_editor_property("filename", SRC_PNG.as_posix())
    task.set_editor_property("destination_path", DEST_PKG)
    task.set_editor_property("destination_name", ASSET_NAME)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)

    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    obj_path = f"{DEST_PKG}/{ASSET_NAME}"
    tex = eal.load_asset(obj_path)
    if not tex:
        raise RuntimeError(f"Failed to import/load {obj_path}")

    tex.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_DEFAULT)
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("never_stream", True)

    clear_readonly(DEST_UASSET)
    if not eal.save_asset(obj_path, only_if_is_dirty=False):
        raise RuntimeError(f"Failed to save {obj_path}")

    size_x = tex.blueprint_get_size_x()
    size_y = tex.blueprint_get_size_y()
    assert size_x > 0 and size_y > 0, f"Invalid texture dimensions: {size_x}x{size_y}"
    ue.log(f"[Sanctum] Imported {tex.get_path_name()} ({size_x}x{size_y})")


if __name__ == "__main__":
    main()
