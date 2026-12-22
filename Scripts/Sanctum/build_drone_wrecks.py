"""UE Python. Cut both Sanctum drone meshes into six collision-ready pieces in body space."""
from pathlib import Path
import stat
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

FOLDER = "/Game/Sanctum/Art/Wrecks"
X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
T = ue.GeometryScript_MeshTransforms


def cut(mesh, axis, offset, positive):
    normal = ue.Vector(*axis)
    frame = ue.Transform(location=normal * offset, rotation=ue.MathLibrary.make_rot_from_z(normal))
    options = ue.GeometryScriptMeshPlaneCutOptions()
    options.flip_cut_side = positive
    options.hole_fill_material_id = 0
    options.uv_world_dimension = 90
    ue.GeometryScript_MeshBooleans.apply_mesh_plane_cut(mesh, frame, options)


def save(mesh, name, material):
    path = FOLDER + "/" + name
    package = PROJECT_ROOT / "Content/Sanctum/Art/Wrecks" / (name + ".uasset")
    assert mesh.get_triangle_count() > 0, name
    # Tiny UV islands at cut edges need a local basis instead of seam averaging.
    tangent_options = ue.GeometryScriptTangentsOptions()
    tangent_options.type = ue.GeometryScriptTangentTypes.PER_TRIANGLE
    mesh.compute_tangents(tangent_options)
    if package.exists():
        package.chmod(package.stat().st_mode | stat.S_IWRITE)
        asset = ue.load_asset(path)
        options = ue.GeometryScriptCopyMeshToAssetOptions()
        options.enable_recompute_tangents = False
        options.enable_remove_degenerates = True
        _, result = ue.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(
            mesh, asset, options, ue.GeometryScriptMeshWriteLOD())
    else:
        options = ue.GeometryScriptCreateNewStaticMeshAssetOptions()
        options.enable_recompute_tangents = False
        asset, result = ue.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path, options)
    assert result == ue.GeometryScriptOutcomePins.SUCCESS, path
    asset.set_material(0, material)
    collision = ue.GeometryScriptCollisionFromMeshOptions()
    collision.method = ue.GeometryScriptCollisionGenerationMethod.CONVEX_HULLS
    collision.max_shape_count = 1
    ue.GeometryScript_Collision.set_static_mesh_collision_from_mesh(mesh, asset, collision)
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    build = editor.get_lod_build_settings(asset, 0)
    build.recompute_tangents = False
    build.use_mikk_t_space = False
    build.remove_degenerates = True
    editor.set_lod_build_settings(asset, 0, build)
    assert editor.get_convex_collision_count(asset) + editor.get_simple_collision_count(asset) > 0
    assert ue.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
    print(name, mesh.get_triangle_count(), asset.get_bounds().origin)


def split(kind, source, cuts):
    skeletal = kind == "Rod"
    original = ue.load_asset(source)
    material = original.materials[0].material_interface if skeletal else original.get_material(0)
    copy = (ue.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh if skeletal
            else ue.GeometryScript_AssetUtils.copy_mesh_from_static_mesh)
    mesh, outcome = copy(original, ue.DynamicMesh(), ue.GeometryScriptCopyMeshFromAssetOptions(),
                         ue.GeometryScriptMeshReadLOD())
    assert outcome == ue.GeometryScriptOutcomePins.SUCCESS
    bounds = original.get_bounds()
    scale = (105 if skeletal else 135) / max(bounds.box_extent.to_tuple())
    T.translate_mesh(mesh, bounds.origin * -1)
    T.scale_mesh(mesh, ue.Vector(scale, scale, scale))
    if skeletal:
        ue.GeometryScript_MeshSimplification.apply_simplify_to_triangle_count(
            mesh, 24000, ue.GeometryScriptSimplifyMeshOptions())
    else:
        T.rotate_mesh(mesh, ue.Rotator(yaw=90))
    for index, (axis, offset, positive) in enumerate(cuts, 1):
        fragment = ue.DynamicMesh()
        mesh.copy_mesh_to_mesh(fragment)
        cut(fragment, axis, offset, positive)
        cut(mesh, axis, offset, not positive)
        save(fragment, f"SM_{kind}_{index}", material)
    save(mesh, f"SM_{kind}_0", material)


split("Orb", "/Game/Fab/Sci_Fi_Drone/sci_fi_drone/StaticMeshes/sci_fi_drone",
      [(Y, -67, False), (Y, 67, True), (Z, 34, True), (Z, -36, False), (X, 36, True)])
split("Rod", "/Game/Fab/Drone_Concept/drone_concept_500_followers_celebration/SkeletalMeshes/Object_12",
      [(Z, 60, True), (Z, -63, False), (Z, -31, False), (Z, 23, True), (Y, 5, True)])
