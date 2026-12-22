"""Build the Oasis-only Hall mesh with -run=pythonscript -EnablePlugins=GeometryScripting."""
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import proj_path

SOURCE = "/Game/Fab/Sci-fi_Interior_20/Sci_fi_interior_20"
DEST = "/Game/Orbital/Oasis/SM_OasisHall"


def build():
    assets = ue.EditorAssetLibrary
    source = assets.load_asset(SOURCE)
    assert source and abs(source.get_bounding_box().min.y + 3601.4) < 1
    mesh = ue.DynamicMesh()
    read = ue.GeometryScriptCopyMeshFromAssetOptions()
    read.request_tangents = True
    _, outcome = ue.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(
        source, mesh, read, ue.GeometryScriptMeshReadLOD(), False)
    assert outcome == ue.GeometryScriptOutcomePins.SUCCESS

    # Only the two stacked passages extend past this plane. The builder closes
    # the upper cut with a lintel and joins the lower one to the vestibule.
    plane = ue.Transform(location=[0, -3480, 0], rotation=ue.Rotator(roll=-90))
    cut = ue.GeometryScriptMeshPlaneCutOptions()
    cut.fill_holes = False
    ue.GeometryScript_MeshBooleans.apply_mesh_plane_cut(mesh, plane, cut)
    bounds = ue.GeometryScript_MeshQueries.get_mesh_bounding_box(mesh)
    ue.log(f"Hall cut bounds {bounds}")
    assert abs(bounds.min.y + 3480) < 1 and bounds.max.y > 3600

    target = (assets.load_asset(DEST) if assets.does_asset_exist(DEST)
              else assets.duplicate_asset(SOURCE, DEST))
    write = ue.GeometryScriptCopyMeshToAssetOptions()
    write.enable_recompute_normals = False
    write.enable_recompute_tangents = True
    write.replace_materials = False
    _, outcome = ue.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(
        mesh, target, write, ue.GeometryScriptMeshWriteLOD(), False)
    assert outcome == ue.GeometryScriptOutcomePins.SUCCESS
    assert [m.material_interface for m in target.static_materials] == [
        m.material_interface for m in source.static_materials]
    assert abs(target.get_bounding_box().min.y + 3480) < 1
    assert assets.save_loaded_asset(target, False)
    assert Path(proj_path("Content", DEST.removeprefix("/Game/") + ".uasset")).is_file()
    ue.log("Hall mesh PASS " + target.get_path_name())


build()
