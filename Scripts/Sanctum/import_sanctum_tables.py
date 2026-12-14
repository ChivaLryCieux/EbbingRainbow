"""Import Sanctum CSV tables into /Game/Sanctum/Data DataTable assets."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT


TABLES = [
    ("DT_SanctumRooms.csv", "DT_SanctumRooms", ue.SanctumRoomRow),
    ("DT_SanctumRelics.csv", "DT_SanctumRelics", ue.SanctumRelicRow),
    ("DT_SanctumEnemies.csv", "DT_SanctumEnemies", ue.SanctumEnemyRow),
]

DATA_DIR = PROJECT_ROOT / "Content" / "Sanctum" / "Data"
PKG_PATH = "/Game/Sanctum/Data"


def clear_readonly(path: Path) -> None:
    if path.exists():
        path.chmod(path.stat().st_mode | stat.S_IWRITE)


def main() -> None:
    asset_tools = ue.AssetToolsHelpers.get_asset_tools()
    tasks = []
    for csv_name, asset_name, row_struct in TABLES:
        csv_path = DATA_DIR / csv_name
        if not csv_path.is_file():
            raise FileNotFoundError(f"Missing CSV table: {csv_path}")
        clear_readonly(DATA_DIR / f"{asset_name}.uasset")

        factory = ue.CSVImportFactory()
        settings = ue.CSVImportSettings()
        settings.import_row_struct = row_struct.static_struct()
        factory.automated_import_settings = settings

        task = ue.AssetImportTask()
        task.filename = str(csv_path)
        task.destination_path = PKG_PATH
        task.destination_name = asset_name
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.factory = factory
        tasks.append(task)

    asset_tools.import_asset_tasks(tasks)

    for _, asset_name, _ in TABLES:
        obj_path = f"{PKG_PATH}/{asset_name}"
        assert ue.EditorAssetLibrary.does_asset_exist(obj_path), f"Failed to import {obj_path}"
        asset = ue.EditorAssetLibrary.load_asset(obj_path)
        assert asset is not None, f"Failed to load {obj_path}"
        assert ue.EditorAssetLibrary.save_asset(obj_path, only_if_is_dirty=False), f"Failed to save {obj_path}"
        rows = list(ue.DataTableFunctionLibrary.get_data_table_row_names(asset))
        assert len(rows) > 0, f"Empty DataTable: {obj_path}"
        ue.log(f"[Sanctum] Imported {obj_path} rows={len(rows)} ({rows})")


if __name__ == "__main__":
    main()
