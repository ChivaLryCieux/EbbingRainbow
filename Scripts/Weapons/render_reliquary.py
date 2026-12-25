"""Blender --background --factory-startup --python Scripts/Weapons/render_reliquary.py
Render the three editable builds in isolation. No game world or editor state is used.
"""
import json
from math import exp, radians
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

OUT = PROJECT_ROOT / "Art/Weapons"
# Name, horizontal centre, vertical placement, display scale, turn angle.
DISPLAY = [
    ("Vesper", .094, .367, 1.03, 27),
    ("Gnomon", .170, .007, .93, 25),
    ("Censer", .083, -.392, 1.30, 31),
]
# Close views use true metres, with the lens focused on the front end.
DETAILS = {
    "Vesper": ((.681, -.675, .420), (.312, 0, .088), 52),
    "Gnomon": ((.925, -.830, .430), (.404, 0, .105), 53),
    "Censer": ((.432, -.430, .217), (.106, 0, .062), 45),
}


def studio():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 5
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.010, .014, .022, 1)
    scene.world = world
    for loc, energy, size, color in [
        ((-.5, -.65, 1.2), 26, .9, (1, .9, .8)),
        ((.5, .55, 1), 53, .6, (.68, .79, 1)),
        ((.75, -.7, .1), 13, .65, (.83, .9, 1)),
        ((-.7, .3, 0), 9, .55, (1, .76, .6)),
        ((-.24, -.47, -.61), 8, .42, (.9, .94, 1)),
    ]:
        light = bpy.data.lights.new("Softbox", "AREA")
        light.energy, light.color = energy, color
        light.shape, light.size, light.size_y = "RECTANGLE", size, .26
        obj = bpy.data.objects.new("Softbox", light)
        scene.collection.objects.link(obj)
        obj.location = loc
        obj.rotation_euler = Vector(loc).to_track_quat("Z", "Y").to_euler()
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Studio"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.clip_start = .01
    return scene


def ion_wave(material, fps, end):
    """Approximate the UE local-space emissive pulse in the offline motion study."""
    graph = material.node_tree
    xyz = graph.nodes.new("ShaderNodeSeparateXYZ")
    graph.links.new(graph.nodes.new("ShaderNodeTexCoord").outputs["Object"], xyz.inputs[0])
    phase = graph.nodes.new("ShaderNodeMath")
    phase.operation = "MULTIPLY_ADD"
    graph.links.new(xyz.outputs[0], phase.inputs[0])
    phase.inputs[1].default_value = -1 / .42
    for frame in range(1, end+1):
        phase.inputs[2].default_value = 1.25*(frame-1)/fps
        phase.inputs[2].keyframe_insert(data_path="default_value", frame=frame)
    wrap = graph.nodes.new("ShaderNodeMath")
    wrap.operation = "FRACT"
    graph.links.new(phase.outputs[0], wrap.inputs[0])
    ramp = graph.nodes.new("ShaderNodeValToRGB")
    graph.links.new(wrap.outputs[0], ramp.inputs[0])
    points = ramp.color_ramp.elements
    points[0].color = points[1].color = (.014, .56, .85, 1)
    for phase, rgb in ((.08, (.1, 1.6, 2.3)), (.18, (8, 18, 17)), (.26, (.14, 5, 7)),
                       (.37, (.1, 4, 5)), (.60, (.014, .56, .85))):
        points.new(phase).color = (*rgb, 1)
    inputs = graph.nodes["Principled BSDF"].inputs
    inputs["Emission Strength"].default_value = 1
    graph.links.new(ramp.outputs[0], inputs["Emission Color"])


def motion(scene, groups):
    # A short burst in the middle, followed by free coast at the runtime rate.
    fps = scene.render.fps = 24
    scene.frame_end = 4*fps
    scene.render.resolution_x, scene.render.resolution_y = 864, 1080
    scene.render.image_settings.media_type = "VIDEO"
    scene.render.ffmpeg.format = "MPEG4"
    scene.render.ffmpeg.codec = "H264"
    scene.render.ffmpeg.constant_rate_factor = "HIGH"
    scene.cycles.samples = 9
    if "OPTIX" in sys.argv:
        scene.cycles.denoiser = "OPTIX"
    scene.cycles.max_bounces = 3
    scene.render.use_persistent_data = True
    scene.render.filepath = str(OUT / "ReliquaryMotion.mp4")
    scene.camera.data.ortho_scale = 1.04
    for name, x, z, scale, angle in (
            ("Vesper", .092, .344, .91, 29),
            ("Gnomon", .170, .035, .76, 22),
            ("Censer", .087, -.278, 1.24, 25)):
        path = PROJECT_ROOT / f"Saved/Weapons/Fifth_{name}/anchors.json"
        specs = json.loads(path.read_text(encoding="utf-8"))["moving_parts"]
        base = (Matrix.Translation((0, 0, z)) @ Matrix.Rotation(radians(-angle), 4, "Z")
                @ Matrix.Rotation(radians(13), 4, "X") @ Matrix.Scale(scale, 4)
                @ Matrix.Translation((-x, 0, -.103 if name != "Censer" else -.043)))
        if name == "Gnomon":
            ion_wave(next(mat for mat in groups[name][0].data.materials
                          if mat.name.split(".")[0] == "Ion"), fps, scene.frame_end)
        for obj in groups[name]:
            obj.matrix_world = base
            spec = specs.get(obj.name.split(".")[0])
            if not spec:
                continue
            px, py, pz = spec["pivot_ue_cm"]
            ax, ay, az = spec["axis_ue"]
            pivot = Vector((px, -py, pz))*.01
            axis = Vector((ax, -ay, az)).normalized()
            obj.rotation_mode = "QUATERNION"
            elapsed = boost = 0.0
            for frame in range(1, scene.frame_end+1):
                if name == "Vesper" and frame in range(27, 54, 2):
                    boost = min(7, boost+3.5)
                if frame > 1:
                    decay = boost*exp(-1/(fps*.32))
                    elapsed += 1/fps + (boost-decay)*.32
                    boost = decay
                rot = Matrix.Rotation(-radians(spec["idle_dps"])*elapsed, 4, axis)
                obj.matrix_world = base @ Matrix.Translation(pivot) @ rot @ Matrix.Translation(-pivot)
                obj.keyframe_insert(data_path="location", frame=frame)
                obj.keyframe_insert(data_path="rotation_quaternion", frame=frame)
    bpy.ops.render.render(animation=True)


def render():
    scene = studio()
    camera = scene.camera
    groups = {}
    for name, mid, z, scale, angle in DISPLAY:
        path = OUT / "Sources" / f"Fifth_{name}.blend"
        with bpy.data.libraries.load(str(path)) as (source, loaded):
            loaded.objects = source.objects
        groups[name] = loaded.objects
        for obj in loaded.objects:
            scene.collection.objects.link(obj)
            obj.matrix_world = (Matrix.Translation((0, 0, z))
                                @ Matrix.Rotation(radians(-angle), 4, "Z")
                                @ Matrix.Rotation(radians(17), 4, "X")
                                @ Matrix.Scale(scale, 4)
                                @ Matrix.Translation((-mid, 0, -.045 if name != "Censer" else 0)))
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 1.19
    camera.location = (0, -2, 0)
    camera.rotation_euler = (radians(90), 0, 0)
    if "--motion" in sys.argv:
        return motion(scene, groups)
    scene.render.resolution_x, scene.render.resolution_y = 1600, 1650
    scene.render.filepath = str(OUT / "Reliquary.png")
    bpy.ops.render.render(write_still=True)

    camera.data.type = "PERSP"
    scene.render.resolution_x, scene.render.resolution_y = 1680, 840
    for name, (position, target, lens) in DETAILS.items():
        for group, meshes in groups.items():
            for obj in meshes:
                obj.hide_render = group != name
                obj.matrix_world = Matrix.Identity(4)
        camera.data.lens = lens
        camera.location = position
        camera.rotation_euler = (Vector(target)-camera.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(OUT / f"Fifth_{name}_Detail.png")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    render()
