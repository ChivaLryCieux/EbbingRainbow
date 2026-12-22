"""Import T_SanctumMural_01..04.png into /Game/Sanctum/Art/Murals/."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT


SRC_DIR = PROJECT_ROOT / "Content" / "Sanctum" / "Art" / "Murals" / "Source"
DEST_PKG = "/Game/Sanctum/Art/Murals"
DEST_DIR = PROJECT_ROOT / "Content" / "Sanctum" / "Art" / "Murals"
NAMES = [f"T_SanctumMural_{i:02d}" for i in range(1, 5)]


def clear_readonly(path: Path) -> None:
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def main() -> None:
    eal = ue.EditorAssetLibrary
    if not eal.does_directory_exist(DEST_PKG):
        eal.make_directory(DEST_PKG)

    tasks = []
    for name in NAMES:
        src_png = SRC_DIR / f"{name}.png"
        if not src_png.is_file():
            raise FileNotFoundError(f"Missing mural PNG: {src_png}")
        clear_readonly(DEST_DIR / f"{name}.uasset")

        task = ue.AssetImportTask()
        task.set_editor_property("filename", src_png.as_posix())
        task.set_editor_property("destination_path", DEST_PKG)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)

    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    for name in NAMES:
        obj_path = f"{DEST_PKG}/{name}"
        tex = eal.load_asset(obj_path)
        if not tex:
            raise RuntimeError(f"Failed to import/load {obj_path}")

        tex.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("never_stream", True)

        clear_readonly(DEST_DIR / f"{name}.uasset")
        if not eal.save_asset(obj_path, only_if_is_dirty=False):
            raise RuntimeError(f"Failed to save {obj_path}")

        size_x = tex.blueprint_get_size_x()
        size_y = tex.blueprint_get_size_y()
        assert size_x > 0 and size_y > 0, f"Invalid texture dimensions for {name}: {size_x}x{size_y}"
        ue.log(f"[Sanctum] Imported {tex.get_path_name()} ({size_x}x{size_y})")


if __name__ == "__main__":
    main()
