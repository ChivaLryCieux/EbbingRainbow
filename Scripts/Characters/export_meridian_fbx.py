"""Export UE5-compatible FBX files (LOD0, LOD1, LOD2) from Meridian_15 assets in Blender.

Fixes the two UE5 skeleton-merge incompatibilities in the raw Meridian_15 exports:
1. Renames the armature object/data from `Rig_<ID>` to `Armature` so UE strips the wrapper node
   and keeps `root` as bone 0 (matching `/Game/Characters/Mannequins/Meshes/SK_Mannequin`).
2. Converts Blender scene units to UE centimeters (`scale_length = 0.01`, `transform_apply`)
   and exports with `primary_bone_axis='Z', secondary_bone_axis='X'` and `FBX_SCALE_NONE`
   so `root` has unit scale `(1, 1, 1)`, Skeleton sockets keep native centimeter offsets,
   and bone orientations match UE5 Mannequin animations without 90-degree joint twist.

Usage (Blender background):
    blender --background --python Scripts/Characters/export_meridian_fbx.py -- SK_C3_Paradox
    blender --background --python Scripts/Characters/export_meridian_fbx.py -- --all
"""
from __future__ import annotations

from pathlib import Path
import sys
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

MERIDIAN_CHARS_DIR = PROJECT_ROOT / "Meridian_15" / "Meridian" / "Characters"
OUT_ROOT = PROJECT_ROOT / "Saved" / "Meridian"

EXPORT_KWARGS = dict(
    use_selection=True,
    object_types={"ARMATURE", "MESH"},
    use_mesh_modifiers=True,
    mesh_smooth_type="FACE",
    add_leaf_bones=False,
    primary_bone_axis="Z",
    secondary_bone_axis="X",
    bake_anim=False,
    axis_forward="-Y",
    axis_up="Z",
    apply_unit_scale=True,
    apply_scale_options="FBX_SCALE_NONE",
)


def _export_active_rig_and_meshes(out_fbx: Path) -> None:
    arms = [o for o in bpy.data.objects if o.type == "ARMATURE"]
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    if len(arms) != 1 or not meshes:
        raise RuntimeError(f"Expected 1 armature and >=1 mesh, got arms={len(arms)} meshes={len(meshes)}")

    arm = arms[0]
    arm.name = "Armature"
    if arm.data:
        arm.data.name = "Armature"

    # Normalize scene units to UE centimeters (1 BU = 1 cm) and bake scale into bone/vertex data
    # so UE imports root bone scale = (1, 1, 1) and Skeleton sockets (HandGrip_R/L) are not scaled 100x.
    scene = bpy.context.scene
    prev_unit_scale = scene.unit_settings.scale_length or 1.0
    unit_mul = prev_unit_scale / 0.01
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01

    targets = [arm, *meshes]
    target_set = set(targets)
    if abs(unit_mul - 1.0) > 1e-4:
        for obj in targets:
            if obj.parent not in target_set:
                obj.scale = (obj.scale.x * unit_mul, obj.scale.y * unit_mul, obj.scale.z * unit_mul)
        bpy.context.view_layer.update()

    bpy.ops.object.select_all(action="DESELECT")
    for obj in targets:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    out_fbx.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=str(out_fbx), **EXPORT_KWARGS)
    print(f"[MeridianExport] Wrote {out_fbx}")


def export_character(char_name: str) -> None:
    char_dir = MERIDIAN_CHARS_DIR / char_name
    blend_path = char_dir / f"{char_name}.blend"
    if not blend_path.is_file():
        raise FileNotFoundError(f"Missing character blend: {blend_path}")

    out_dir = OUT_ROOT / char_name

    # LOD0 from authored .blend
    bpy.ops.wm.open_mainfile(filepath=str(blend_path))
    _export_active_rig_and_meshes(out_dir / f"{char_name}.fbx")

    # LOD1 / LOD2 from LODs/*.fbx
    for lod_idx in (1, 2):
        lod_src = char_dir / "LODs" / f"{char_name}_LOD{lod_idx}.fbx"
        if not lod_src.is_file():
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(lod_src))
        _export_active_rig_and_meshes(out_dir / f"{char_name}_LOD{lod_idx}.fbx")


def main() -> None:
    argv = sys.argv
    args = argv[argv.index("--") + 1 :] if "--" in argv else []
    if not args:
        targets = ["SK_C3_Paradox"]
    elif "--all" in args:
        targets = sorted(p.name for p in MERIDIAN_CHARS_DIR.iterdir() if p.is_dir())
    else:
        targets = args

    for name in targets:
        export_character(name)


if __name__ == "__main__":
    main()
