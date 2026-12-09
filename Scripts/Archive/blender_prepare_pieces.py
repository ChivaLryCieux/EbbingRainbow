"""Optimize, normalize, rig, animate, and export the 4 tactics chess pieces from <PROJECT_ROOT>/blend/.

Preserves original 1号..4号.blend untouched.
Outputs:
  - <PROJECT_ROOT>/blend/optimized/Unit{1..4}_{Name}.blend
  - <PROJECT_ROOT>/blend/export/SKM_Unit{1..4}_{Name}.fbx
  - <PROJECT_ROOT>/blend/export/AS_Unit{1..4}_{Name}_{Idle,Move,Attack}.fbx
  - Preview PNGs (mid-Move pose) in ER_PREVIEW_DIR or Saved/BlenderPreviews.

Run headless:
  blender.exe --background --factory-startup --python Scripts/Archive/blender_prepare_pieces.py
"""

import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
import mathutils

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Common"))
from _project_paths import proj_path

SRC_DIR = proj_path("blend")
OPT_DIR = proj_path("blend", "optimized")
EXP_DIR = proj_path("blend", "export")
PREVIEW_DIR = os.environ.get("ER_PREVIEW_DIR") or proj_path("Saved", "BlenderPreviews")

os.makedirs(OPT_DIR, exist_ok=True)
os.makedirs(EXP_DIR, exist_ok=True)
os.makedirs(PREVIEW_DIR, exist_ok=True)


def clear_cameras_and_lights():
    for obj in list(bpy.data.objects):
        if obj.type in ("CAMERA", "LIGHT"):
            bpy.data.objects.remove(obj, do_unlink=True)


def apply_all_transforms(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def clean_mesh_object(obj, smooth=False, merge_dist=0.0015):
    apply_all_transforms(obj)
    me = obj.data
    bm = bmesh.new()
    bm.from_mesh(me)

    # Remove loose vertices
    loose = [v for v in bm.verts if not v.link_edges]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")

    # Merge by distance
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=merge_dist)

    # Triangulate n-gons (>4 verts) to avoid concave triangulation artifacts in UE
    ngons = [f for f in bm.faces if len(f.verts) > 4]
    if ngons:
        bmesh.ops.triangulate(bm, faces=ngons)

    # Recalculate normals outward
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    for f in bm.faces:
        f.smooth = smooth

    bm.to_mesh(me)
    bm.free()
    me.update()

    # Generate UV layer if missing
    if len(me.uv_layers) == 0:
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.02)
        bpy.ops.object.mode_set(mode="OBJECT")


def world_bbox(objs):
    bpy.context.view_layer.update()
    pts = []
    for o in objs:
        mw = o.matrix_world
        for v in o.data.vertices:
            pts.append(mw @ v.co)
    if not pts:
        return mathutils.Vector((0, 0, 0)), mathutils.Vector((0, 0, 0))
    mins = mathutils.Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    maxs = mathutils.Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mins, maxs


def obj_world_center(o):
    mins, maxs = world_bbox([o])
    return (mins + maxs) * 0.5


def make_material(name, base_color, metallic, roughness, emission_color=None, emission_strength=0.0):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*base_color, 1.0)
        bsdf.inputs["Metallic"].default_value = metallic
        bsdf.inputs["Roughness"].default_value = roughness
        if emission_color and "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*emission_color, 1.0)
            bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


def assign_material(obj, mat):
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    for poly in obj.data.polygons:
        poly.material_index = 0


def assign_unit_materials(accent_idx):
    obs = make_material("M_Piece_Obsidian", (0.055, 0.060, 0.072), 0.35, 0.42)
    trim = make_material("M_Piece_Trim", (0.76, 0.78, 0.80), 0.30, 0.34)
    accents = {
        1: ("M_Piece_Accent_1", (0.15, 0.14, 0.12), (0.95, 0.65, 0.14), 2.2),
        2: ("M_Piece_Accent_2", (0.18, 0.12, 0.08), (1.00, 0.38, 0.06), 2.6),
        3: ("M_Piece_Accent_3", (0.08, 0.14, 0.18), (0.08, 0.78, 1.00), 2.6),
        4: ("M_Piece_Accent_4", (0.08, 0.16, 0.13), (0.14, 0.88, 0.56), 2.4),
    }
    aname, abc, aem, astr = accents[accent_idx]
    acc = make_material(aname, abc, 0.25, 0.24, aem, astr)
    return obs, trim, acc


def create_armature_and_skin(unit_name, bone_specs, part_to_bone, meshes):
    """Create Armature named 'Armature' (so UE strips container and leaves 'root' as root bone),
    skin each mesh object rigidly to its assigned bone, and join into a single skeletal mesh."""
    arm_data = bpy.data.armatures.new(unit_name + "_Armature")
    arm_obj = bpy.data.objects.new("Armature", arm_data)
    bpy.context.scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj

    bpy.ops.object.mode_set(mode="EDIT")
    ebones = arm_data.edit_bones
    created = {}
    for bname, parent_name, head, tail in bone_specs:
        eb = ebones.new(bname)
        eb.head = mathutils.Vector(head)
        eb.tail = mathutils.Vector(tail)
        if parent_name and parent_name in created:
            eb.parent = created[parent_name]
        created[bname] = eb
    bpy.ops.object.mode_set(mode="OBJECT")

    # Assign 100% vertex group per part
    for obj in meshes:
        bname = part_to_bone[obj]
        obj.vertex_groups.clear()
        vg = obj.vertex_groups.new(name=bname)
        vg.add([v.index for v in obj.data.vertices], 1.0, "REPLACE")

    # Join all meshes into one SKM object
    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    skm_obj = bpy.context.view_layer.objects.active
    skm_obj.name = f"SKM_{unit_name}"
    skm_obj.data.name = f"SKM_{unit_name}_Mesh"

    # Bind to Armature
    skm_obj.parent = arm_obj
    mod = skm_obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_obj
    mod.use_vertex_groups = True

    return arm_obj, skm_obj


def reset_pose(arm_obj):
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "XYZ"
        pb.location = (0.0, 0.0, 0.0)
        pb.rotation_euler = (0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)


def create_action(arm_obj, act_name, frame_end, keyframe_fn):
    """Build an Action using pose_bone.keyframe_insert (Blender 5.3 safe)."""
    arm_obj.animation_data_create()
    act = bpy.data.actions.new(act_name)
    arm_obj.animation_data.action = act
    reset_pose(arm_obj)

    for f in range(1, frame_end + 1):
        bpy.context.scene.frame_set(f)
        keyframe_fn(arm_obj, f, frame_end)
        for pb in arm_obj.pose.bones:
            pb.keyframe_insert(data_path="location", frame=f)
            pb.keyframe_insert(data_path="rotation_euler", frame=f)

    reset_pose(arm_obj)
    return act


def set_action_active(arm_obj, act):
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    if hasattr(act, "slots") and len(act.slots) > 0:
        try:
            arm_obj.animation_data.action_slot = act.slots[0]
        except Exception:
            pass


def export_unit_fbx(unit_name, arm_obj, skm_obj, actions_with_ranges):
    # 1. SkeletalMesh bind pose
    set_action_active(arm_obj, actions_with_ranges[0][0])
    reset_pose(arm_obj)
    bpy.context.scene.frame_set(1)
    arm_obj.animation_data.action = None

    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    skm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj

    skm_fbx = os.path.join(EXP_DIR, f"SKM_{unit_name}.fbx")
    bpy.ops.export_scene.fbx(
        filepath=skm_fbx,
        use_selection=True,
        object_types={"ARMATURE", "MESH"},
        apply_scale_options="FBX_SCALE_ALL",
        axis_forward="-Y",
        axis_up="Z",
        bake_space_transform=False,
        mesh_smooth_type="FACE",
        add_leaf_bones=False,
        bake_anim=False,
    )
    print("EXPORTED SKM:", skm_fbx)

    # 2. Each animation FBX
    for act, suffix, f_end in actions_with_ranges:
        set_action_active(arm_obj, act)
        bpy.context.scene.render.fps = 30
        bpy.context.scene.frame_start = 1
        bpy.context.scene.frame_end = f_end
        bpy.context.scene.frame_set(1)

        bpy.ops.object.select_all(action="DESELECT")
        arm_obj.select_set(True)
        bpy.context.view_layer.objects.active = arm_obj

        anim_fbx = os.path.join(EXP_DIR, f"AS_{unit_name}_{suffix}.fbx")
        bpy.ops.export_scene.fbx(
            filepath=anim_fbx,
            use_selection=True,
            object_types={"ARMATURE"},
            apply_scale_options="FBX_SCALE_ALL",
            axis_forward="-Y",
            axis_up="Z",
            bake_space_transform=False,
            add_leaf_bones=False,
            bake_anim=True,
            bake_anim_use_all_actions=False,
            bake_anim_use_nla_strips=False,
            bake_anim_force_startend_keying=True,
            bake_anim_step=1.0,
            bake_anim_simplify_factor=0.0,
        )
        print("EXPORTED ANIM:", anim_fbx)


def render_move_preview(unit_name, arm_obj, skm_obj, move_act, preview_frame=8):
    set_action_active(arm_obj, move_act)
    scene = bpy.context.scene
    scene.frame_set(preview_frame)
    bpy.context.view_layer.update()

    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = False
    scene.render.resolution_x = 640
    scene.render.resolution_y = 480
    scene.render.image_settings.file_format = "PNG"

    if not scene.world:
        scene.world = bpy.data.worlds.new("World")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.05, 0.06, 0.08, 1.0)
        bg.inputs["Strength"].default_value = 1.0

    l1 = bpy.data.lights.new("Key", type="SUN")
    l1.energy = 3.2
    o1 = bpy.data.objects.new("Key", l1)
    scene.collection.objects.link(o1)
    o1.rotation_euler = (math.radians(48), 0, math.radians(38))

    l2 = bpy.data.lights.new("Fill", type="SUN")
    l2.energy = 1.0
    o2 = bpy.data.objects.new("Fill", l2)
    scene.collection.objects.link(o2)
    o2.rotation_euler = (math.radians(65), 0, math.radians(-145))

    center = mathutils.Vector((0.0, 0.0, 1.05))
    cam_d = bpy.data.cameras.new("Cam")
    cam_o = bpy.data.objects.new("Cam", cam_d)
    scene.collection.objects.link(cam_o)
    cam_pos = mathutils.Vector((3.2, -3.0, 2.10))
    cam_o.location = cam_pos
    cam_o.rotation_euler = (center - cam_pos).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_o

    out_png = os.path.join(PREVIEW_DIR, f"piece_rigged_{unit_name}.png")
    scene.render.filepath = out_png
    bpy.ops.render.render(write_still=True)

    # Remove preview lights/cam before saving .blend
    for tmp in (o1, o2, cam_o):
        bpy.data.objects.remove(tmp, do_unlink=True)
    print("PREVIEW:", out_png)


# ---------------------------------------------------------------------------
# Unit 1: 磐 (1号.blend) - Quadruped armored mech
# ---------------------------------------------------------------------------
def build_unit1():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(SRC_DIR, "1号.blend"))
    clear_cameras_and_lights()
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1.0

    hull = bpy.data.objects["立方体"]
    legs = [bpy.data.objects[n] for n in ("立方体.001", "立方体.002", "立方体.003", "立方体.004")]
    meshes = [hull] + legs

    for o in meshes:
        clean_mesh_object(o, smooth=False)

    # Rotate 90 deg around Z so long axis faces +X, then normalize height = 1.85m, Z_min = 0
    rot90 = mathutils.Matrix.Rotation(math.radians(90.0), 4, "Z")
    for o in meshes:
        o.data.transform(rot90)
        o.data.update()

    mins, maxs = world_bbox(meshes)
    scale = 1.85 / max(maxs.z - mins.z, 0.001)
    cx = (mins.x + maxs.x) * 0.5
    cy = (mins.y + maxs.y) * 0.5
    z0 = mins.z
    xform = mathutils.Matrix.Scale(scale, 4) @ mathutils.Matrix.Translation((-cx, -cy, -z0))
    for o in meshes:
        o.data.transform(xform)
        o.data.update()

    obs, trim, acc = assign_unit_materials(1)
    assign_material(hull, obs)
    # Give top crown faces of hull warm gold accent for unmistakable Vanguard silhouette
    hull.data.materials.append(acc)
    for poly in hull.data.polygons:
        if poly.normal.z > 0.72 and poly.center.z > 1.55:
            poly.material_index = 1
    for l in legs:
        assign_material(l, trim)

    # Classify 4 legs by XY quadrant (+X = Front, +Y = Left)
    bone_specs = [("root", None, (0.0, 0.0, 0.0), (0.0, 0.0, 0.35))]
    h_min, h_max = world_bbox([hull])
    hull_center = (h_min + h_max) * 0.5
    bone_specs.append(("body", "root", (hull_center.x, hull_center.y, hull_center.z - 0.15), (hull_center.x, hull_center.y, hull_center.z + 0.30)))

    part_to_bone = {hull: "body"}
    for l in legs:
        lmin, lmax = world_bbox([l])
        lc = (lmin + lmax) * 0.5
        fb = "F" if lc.x >= 0.0 else "B"
        lr = "L" if lc.y >= 0.0 else "R"
        bname = f"leg_{fb}{lr}"
        # Hip joint near top of leg
        hip = (lc.x * 0.85, lc.y * 0.85, lmax.z - 0.10)
        foot = (lc.x, lc.y, lmin.z + 0.05)
        bone_specs.append((bname, "body", hip, foot))
        part_to_bone[l] = bname

    arm_obj, skm_obj = create_armature_and_skin("Unit1_Basalt", bone_specs, part_to_bone, meshes)

    def anim_idle(arm, f, fend):
        t = (f - 1) / float(fend)
        ang = 2.0 * math.pi * t
        bob = 0.032 * math.sin(ang)
        pb = arm.pose.bones["body"]
        pb.location = (0.0, 0.0, bob)
        pb.rotation_euler = (0.0, math.radians(1.6) * math.sin(ang), 0.0)
        # Keep feet planted
        for ln in ("leg_FL", "leg_FR", "leg_BL", "leg_BR"):
            arm.pose.bones[ln].location = (0.0, 0.0, -bob * 0.85)

    def anim_move(arm, f, fend):
        t = (f - 1) / float(fend)
        ang = 2.0 * math.pi * t
        body = arm.pose.bones["body"]
        body.location = (0.0, 0.0, 0.055 * abs(math.sin(ang)))
        body.rotation_euler = (math.radians(3.0) * math.sin(ang), math.radians(5.0), 0.0)
        phases = {"leg_FL": 0.0, "leg_BR": 0.0, "leg_FR": math.pi, "leg_BL": math.pi}
        for ln, ph in phases.items():
            p = ang + ph
            swing = math.radians(22.0) * math.sin(p)
            lift = math.radians(14.0) * max(0.0, math.cos(p))
            side = -1.0 if ln.endswith("L") else 1.0
            arm.pose.bones[ln].rotation_euler = (side * lift, swing, 0.0)

    def anim_attack(arm, f, fend):
        u = (f - 1) / float(fend - 1)
        if u < 0.30:
            s = math.sin((u / 0.30) * math.pi * 0.5)
            dx, dz, pitch = -0.10 * s, 0.02 * s, -math.radians(7.0) * s
        elif u < 0.50:
            s = (u - 0.30) / 0.20
            dx, dz, pitch = -0.10 + 0.34 * s, 0.02 - 0.05 * s, math.radians(-7.0 + 21.0 * s)
        else:
            s = (u - 0.50) / 0.50
            k = (1.0 - s) ** 2
            dx, dz, pitch = 0.24 * k, -0.03 * k, math.radians(14.0) * k
        body = arm.pose.bones["body"]
        body.location = (dx, 0.0, dz)
        body.rotation_euler = (0.0, pitch, 0.0)

    act_idle = create_action(arm_obj, "AS_Unit1_Basalt_Idle", 60, anim_idle)
    act_move = create_action(arm_obj, "AS_Unit1_Basalt_Move", 30, anim_move)
    act_atk = create_action(arm_obj, "AS_Unit1_Basalt_Attack", 24, anim_attack)

    actions = [(act_idle, "Idle", 60), (act_move, "Move", 30), (act_atk, "Attack", 24)]
    export_unit_fbx("Unit1_Basalt", arm_obj, skm_obj, actions)
    render_move_preview("Unit1_Basalt", arm_obj, skm_obj, act_move, preview_frame=8)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OPT_DIR, "Unit1_Basalt.blend"))


# ---------------------------------------------------------------------------
# Unit 2: 燧 (2号.blend) - Gyroscope Twin-Spear
# ---------------------------------------------------------------------------
def build_unit2():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(SRC_DIR, "2号.blend"))
    clear_cameras_and_lights()
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1.0

    spindle_names = ["柱体", "柱体.001", "柱体.002", "立方体", "立方体.001", "立方体.002", "立方体.003"]
    accent_names = ["棱角球", "棱角球.001", "环体.002"]
    ring_outer = bpy.data.objects["环体.001"]
    ring_mid = bpy.data.objects["环体"]
    ring_inner = bpy.data.objects["环体.002"]
    spindle_objs = [bpy.data.objects[n] for n in spindle_names]
    orbs = [bpy.data.objects["棱角球"], bpy.data.objects["棱角球.001"]]
    meshes = spindle_objs + orbs + [ring_outer, ring_mid, ring_inner]

    for o in meshes:
        is_smooth = o in (ring_outer, ring_mid, ring_inner) or o.name.startswith("柱体")
        clean_mesh_object(o, smooth=is_smooth)

    # Rotate +90 around Z so spear points along +X
    rot90 = mathutils.Matrix.Rotation(math.radians(90.0), 4, "Z")
    for o in meshes:
        o.data.transform(rot90)
        o.data.update()

    mins, maxs = world_bbox(meshes)
    scale = 2.10 / max(maxs.x - mins.x, 0.001)
    cx = (mins.x + maxs.x) * 0.5
    cy = (mins.y + maxs.y) * 0.5
    z0 = mins.z
    # Hover bottom of outer ring at Z = 0.42m
    xform = mathutils.Matrix.Translation((0.0, 0.0, 0.42)) @ mathutils.Matrix.Scale(scale, 4) @ mathutils.Matrix.Translation((-cx, -cy, -z0))
    for o in meshes:
        o.data.transform(xform)
        o.data.update()

    obs, trim, acc = assign_unit_materials(2)
    for o in spindle_objs:
        assign_material(o, obs)
    assign_material(ring_outer, trim)
    assign_material(ring_mid, trim)
    for o in [ring_inner] + orbs:
        assign_material(o, acc)

    c_core = obj_world_center(ring_outer)
    c_mid = obj_world_center(ring_mid)
    c_in = obj_world_center(ring_inner)

    bone_specs = [
        ("root", None, (0.0, 0.0, 0.0), (0.0, 0.0, 0.35)),
        ("core", "root", (c_core.x, c_core.y, c_core.z), (c_core.x + 0.4, c_core.y, c_core.z)),
        ("ring_outer", "core", (c_core.x, c_core.y, c_core.z), (c_core.x, c_core.y, c_core.z + 0.35)),
        ("ring_mid", "core", (c_mid.x, c_mid.y, c_mid.z), (c_mid.x, c_mid.y, c_mid.z + 0.30)),
        ("ring_inner", "core", (c_in.x, c_in.y, c_in.z), (c_in.x, c_in.y, c_in.z + 0.25)),
    ]
    part_to_bone = {}
    for o in spindle_objs + orbs:
        part_to_bone[o] = "core"
    part_to_bone[ring_outer] = "ring_outer"
    part_to_bone[ring_mid] = "ring_mid"
    part_to_bone[ring_inner] = "ring_inner"

    arm_obj, skm_obj = create_armature_and_skin("Unit2_Flint", bone_specs, part_to_bone, meshes)

    def anim_idle(arm, f, fend):
        t = (f - 1) / float(fend)
        ang = 2.0 * math.pi * t
        core = arm.pose.bones["core"]
        core.location = (0.0, 0.0, 0.06 * math.sin(ang))
        core.rotation_euler = (0.0, math.radians(2.5) * math.cos(ang), 0.0)
        arm.pose.bones["ring_outer"].rotation_euler = (ang, 0.0, 0.0)
        arm.pose.bones["ring_mid"].rotation_euler = (0.0, -ang, math.radians(15.0) * math.sin(ang))
        arm.pose.bones["ring_inner"].rotation_euler = (0.0, 0.0, ang)

    def anim_move(arm, f, fend):
        t = (f - 1) / float(fend)
        ang = 2.0 * math.pi * t
        core = arm.pose.bones["core"]
        core.location = (0.0, 0.0, 0.045 * math.sin(ang))
        core.rotation_euler = (0.0, math.radians(15.0), 0.0)
        arm.pose.bones["ring_outer"].rotation_euler = (2.0 * ang, 0.0, math.radians(10.0) * math.sin(ang))
        arm.pose.bones["ring_mid"].rotation_euler = (math.radians(20.0) * math.cos(ang), -2.0 * ang, 0.0)
        arm.pose.bones["ring_inner"].rotation_euler = (0.0, 0.0, 2.0 * ang)

    def anim_attack(arm, f, fend):
        u = (f - 1) / float(fend - 1)
        if u < 0.25:
            s = math.sin((u / 0.25) * math.pi * 0.5)
            dx = -0.20 * s
            spin = math.radians(60.0) * s
        elif u < 0.45:
            s = (u - 0.25) / 0.20
            dx = -0.20 + 0.62 * s
            spin = math.radians(60.0 + 300.0 * s)
        else:
            s = (u - 0.45) / 0.55
            k = (1.0 - s) ** 2
            dx = 0.42 * k
            spin = math.radians(360.0 + 180.0 * s)
        arm.pose.bones["core"].location = (dx, 0.0, 0.0)
        arm.pose.bones["ring_outer"].rotation_euler = (spin, 0.0, 0.0)
        arm.pose.bones["ring_mid"].rotation_euler = (0.0, -spin, 0.0)
        arm.pose.bones["ring_inner"].rotation_euler = (0.0, 0.0, spin * 1.5)

    act_idle = create_action(arm_obj, "AS_Unit2_Flint_Idle", 60, anim_idle)
    act_move = create_action(arm_obj, "AS_Unit2_Flint_Move", 30, anim_move)
    act_atk = create_action(arm_obj, "AS_Unit2_Flint_Attack", 24, anim_attack)

    actions = [(act_idle, "Idle", 60), (act_move, "Move", 30), (act_atk, "Attack", 24)]
    export_unit_fbx("Unit2_Flint", arm_obj, skm_obj, actions)
    render_move_preview("Unit2_Flint", arm_obj, skm_obj, act_move, preview_frame=8)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OPT_DIR, "Unit2_Flint.blend"))


# ---------------------------------------------------------------------------
# Unit 3: 霆 (3号.blend) - Orb + Figure-8 Conduit + 4 Star Drones
# ---------------------------------------------------------------------------
def build_unit3():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(SRC_DIR, "3号.blend"))
    clear_cameras_and_lights()
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1.0

    # Evaluate Geometry Nodes on NURBS路径 into a real Mesh
    deps = bpy.context.evaluated_depsgraph_get()
    curve_obj = bpy.data.objects["NURBS路径"]
    eval_obj = curve_obj.evaluated_get(deps)
    rail_mesh = bpy.data.meshes.new_from_object(eval_obj, preserve_all_data_layers=False, depsgraph=deps)
    rail_obj = bpy.data.objects.new("RailMesh", rail_mesh)
    rail_obj.matrix_world = curve_obj.matrix_world.copy()
    bpy.context.scene.collection.objects.link(rail_obj)

    # Remove original curve and stray helper plane
    bpy.data.objects.remove(curve_obj, do_unlink=True)
    if "平面.001" in bpy.data.objects:
        bpy.data.objects.remove(bpy.data.objects["平面.001"], do_unlink=True)

    orb = bpy.data.objects["棱角球"]
    sats = [bpy.data.objects[n] for n in ("立方体", "立方体.001", "立方体.002", "立方体.003")]
    meshes = [orb, rail_obj] + sats

    for o in meshes:
        clean_mesh_object(o, smooth=(o == rail_obj))

    # Scale to Z height = 2.15m, center XY on central orb, hover lowest point at Z = 0.24m
    mins, maxs = world_bbox(meshes)
    scale = 2.15 / max(maxs.z - mins.z, 0.001)
    oc = obj_world_center(orb)
    z0 = mins.z
    xform = mathutils.Matrix.Translation((0.0, 0.0, 0.24)) @ mathutils.Matrix.Scale(scale, 4) @ mathutils.Matrix.Translation((-oc.x, -oc.y, -z0))
    for o in meshes:
        o.data.transform(xform)
        o.data.update()

    obs, trim, acc = assign_unit_materials(3)
    assign_material(orb, obs)
    assign_material(rail_obj, acc)
    for s in sats:
        assign_material(s, trim)

    hub_c = obj_world_center(orb)
    rail_c = obj_world_center(rail_obj)
    bone_specs = [
        ("root", None, (0.0, 0.0, 0.0), (0.0, 0.0, 0.35)),
        ("hub", "root", (hub_c.x, hub_c.y, hub_c.z), (hub_c.x, hub_c.y, hub_c.z + 0.35)),
        ("core_orb", "hub", (hub_c.x, hub_c.y, hub_c.z), (hub_c.x, hub_c.y, hub_c.z + 0.28)),
        ("rail", "hub", (rail_c.x, rail_c.y, rail_c.z), (rail_c.x, rail_c.y, rail_c.z + 0.25)),
    ]
    part_to_bone = {orb: "core_orb", rail_obj: "rail"}
    for i, s in enumerate(sats):
        sc = obj_world_center(s)
        bname = f"sat_{i}"
        bone_specs.append((bname, "hub", (sc.x, sc.y, sc.z), (sc.x, sc.y, sc.z + 0.22)))
        part_to_bone[s] = bname

    arm_obj, skm_obj = create_armature_and_skin("Unit3_Arc", bone_specs, part_to_bone, meshes)

    def anim_idle(arm, f, fend):
        t = (f - 1) / float(fend)
        ang = 2.0 * math.pi * t
        hub = arm.pose.bones["hub"]
        hub.location = (0.0, 0.0, 0.07 * math.sin(ang))
        arm.pose.bones["core_orb"].rotation_euler = (0.0, 0.0, ang)
        arm.pose.bones["rail"].rotation_euler = (math.radians(7.0) * math.sin(ang), math.radians(7.0) * math.cos(ang), 0.0)
        for i in range(4):
            sb = arm.pose.bones[f"sat_{i}"]
            sb.location = (0.0, 0.0, 0.045 * math.sin(ang + i * math.pi * 0.5))
            sb.rotation_euler = (0.0, 0.0, ang)

    def anim_move(arm, f, fend):
        t = (f - 1) / float(fend)
        ang = 2.0 * math.pi * t
        hub = arm.pose.bones["hub"]
        hub.location = (0.0, 0.0, 0.055 * math.sin(ang))
        hub.rotation_euler = (0.0, math.radians(13.0), 0.0)
        arm.pose.bones["core_orb"].rotation_euler = (0.0, 0.0, 2.0 * ang)
        arm.pose.bones["rail"].rotation_euler = (math.radians(14.0) * math.sin(ang), 0.0, math.radians(10.0) * math.cos(ang))
        for i in range(4):
            sb = arm.pose.bones[f"sat_{i}"]
            sb.location = (-0.06, 0.0, 0.06 * math.sin(ang + i * math.pi * 0.5))
            sb.rotation_euler = (0.0, 0.0, 2.0 * ang)

    def anim_attack(arm, f, fend):
        u = (f - 1) / float(fend - 1)
        if u < 0.28:
            s = math.sin((u / 0.28) * math.pi * 0.5)
            dx = -0.14 * s
            sat_dx = -0.18 * s
        elif u < 0.48:
            s = (u - 0.28) / 0.20
            dx = -0.14 + 0.38 * s
            sat_dx = -0.18 + 0.60 * s
        else:
            s = (u - 0.48) / 0.52
            k = (1.0 - s) ** 2
            dx = 0.24 * k
            sat_dx = 0.42 * k
        arm.pose.bones["hub"].location = (dx, 0.0, 0.0)
        for i in range(4):
            arm.pose.bones[f"sat_{i}"].location = (sat_dx, 0.0, 0.0)

    act_idle = create_action(arm_obj, "AS_Unit3_Arc_Idle", 60, anim_idle)
    act_move = create_action(arm_obj, "AS_Unit3_Arc_Move", 30, anim_move)
    act_atk = create_action(arm_obj, "AS_Unit3_Arc_Attack", 24, anim_attack)

    actions = [(act_idle, "Idle", 60), (act_move, "Move", 30), (act_atk, "Attack", 24)]
    export_unit_fbx("Unit3_Arc", arm_obj, skm_obj, actions)
    render_move_preview("Unit3_Arc", arm_obj, skm_obj, act_move, preview_frame=8)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OPT_DIR, "Unit3_Arc.blend"))


# ---------------------------------------------------------------------------
# Unit 4: 蚀 (4号.blend) - Twin Spiked Orbs (Binary Companion)
# ---------------------------------------------------------------------------
def build_unit4():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(SRC_DIR, "4号.blend"))
    clear_cameras_and_lights()
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1.0

    main_orb = bpy.data.objects["立方体"]
    star_orb = bpy.data.objects["立方体.001"]
    meshes = [main_orb, star_orb]

    for o in meshes:
        clean_mesh_object(o, smooth=False)

    # Normalize main_orb height = 1.35m centered at (0, 0, 1.02)
    mmin, mmax = world_bbox([main_orb])
    mc = (mmin + mmax) * 0.5
    mscale = 1.35 / max(mmax.z - mmin.z, 0.001)
    main_orb.data.transform(
        mathutils.Matrix.Translation((0.0, 0.0, 1.02))
        @ mathutils.Matrix.Scale(mscale, 4)
        @ mathutils.Matrix.Translation(-mc)
    )
    main_orb.data.update()

    # Normalize star_orb height = 1.02m in tight binary orbit at (+0.52, +0.64, 1.48)
    smin, smax = world_bbox([star_orb])
    sc = (smin + smax) * 0.5
    sscale = 1.02 / max(smax.z - smin.z, 0.001)
    star_orb.data.transform(
        mathutils.Matrix.Translation((0.52, 0.64, 1.48))
        @ mathutils.Matrix.Scale(sscale, 4)
        @ mathutils.Matrix.Translation(-sc)
    )
    star_orb.data.update()

    obs, trim, acc = assign_unit_materials(4)
    assign_material(main_orb, obs)
    # Assign trim only to main_orb's outer spike tips (distance from center > 0.72m)
    main_orb.data.materials.append(trim)
    for poly in main_orb.data.polygons:
        if (poly.center - mathutils.Vector((0.0, 0.0, 1.02))).length > 0.72:
            poly.material_index = 1
    assign_material(star_orb, acc)

    mc2 = obj_world_center(main_orb)
    sc2 = obj_world_center(star_orb)
    bone_specs = [
        ("root", None, (0.0, 0.0, 0.0), (0.0, 0.0, 0.35)),
        ("hub", "root", (mc2.x, mc2.y, mc2.z), (mc2.x, mc2.y, mc2.z + 0.35)),
        ("core_orb", "hub", (mc2.x, mc2.y, mc2.z), (mc2.x, mc2.y, mc2.z + 0.28)),
        ("sat_star", "hub", (sc2.x, sc2.y, sc2.z), (sc2.x, sc2.y, sc2.z + 0.25)),
    ]
    part_to_bone = {main_orb: "core_orb", star_orb: "sat_star"}

    arm_obj, skm_obj = create_armature_and_skin("Unit4_Verdigris", bone_specs, part_to_bone, meshes)

    def anim_idle(arm, f, fend):
        t = (f - 1) / float(fend)
        ang = 2.0 * math.pi * t
        arm.pose.bones["hub"].location = (0.0, 0.0, 0.06 * math.sin(ang))
        arm.pose.bones["core_orb"].rotation_euler = (math.radians(6.0) * math.sin(ang), math.radians(6.0) * math.cos(ang), ang)
        sat = arm.pose.bones["sat_star"]
        sat.location = (0.14 * math.sin(ang), 0.14 * math.cos(ang), 0.09 * math.sin(2.0 * ang))
        sat.rotation_euler = (0.0, 0.0, 2.0 * ang)

    def anim_move(arm, f, fend):
        t = (f - 1) / float(fend)
        ang = 2.0 * math.pi * t
        hub = arm.pose.bones["hub"]
        hub.location = (0.0, 0.0, 0.055 * math.sin(ang))
        hub.rotation_euler = (0.0, math.radians(15.0), 0.0)
        arm.pose.bones["core_orb"].rotation_euler = (0.0, 0.0, 2.0 * ang)
        sat = arm.pose.bones["sat_star"]
        sat.location = (0.20 * math.sin(ang), 0.20 * math.cos(ang) - 0.12, 0.12 * math.cos(ang))
        sat.rotation_euler = (ang, 0.0, 3.0 * ang)

    def anim_attack(arm, f, fend):
        u = (f - 1) / float(fend - 1)
        if u < 0.26:
            s = math.sin((u / 0.26) * math.pi * 0.5)
            dx = -0.14 * s
            sdx = -0.22 * s
        elif u < 0.46:
            s = (u - 0.26) / 0.20
            dx = -0.14 + 0.38 * s
            sdx = -0.22 + 0.72 * s
        else:
            s = (u - 0.46) / 0.54
            k = (1.0 - s) ** 2
            dx = 0.24 * k
            sdx = 0.50 * k
        arm.pose.bones["hub"].location = (dx, 0.0, 0.0)
        arm.pose.bones["sat_star"].location = (sdx, -sdx * 0.45, 0.0)
        arm.pose.bones["sat_star"].rotation_euler = (0.0, 0.0, u * 4.0 * math.pi)

    act_idle = create_action(arm_obj, "AS_Unit4_Verdigris_Idle", 60, anim_idle)
    act_move = create_action(arm_obj, "AS_Unit4_Verdigris_Move", 30, anim_move)
    act_atk = create_action(arm_obj, "AS_Unit4_Verdigris_Attack", 24, anim_attack)

    actions = [(act_idle, "Idle", 60), (act_move, "Move", 30), (act_atk, "Attack", 24)]
    export_unit_fbx("Unit4_Verdigris", arm_obj, skm_obj, actions)
    render_move_preview("Unit4_Verdigris", arm_obj, skm_obj, act_move, preview_frame=8)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OPT_DIR, "Unit4_Verdigris.blend"))


if __name__ == "__main__":
    build_unit1()
    build_unit2()
    build_unit3()
    build_unit4()
    print("\nALL 4 UNITS OPTIMIZED, RIGGED, ANIMATED & EXPORTED.")
