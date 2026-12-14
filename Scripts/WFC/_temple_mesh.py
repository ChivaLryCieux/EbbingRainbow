"""Shared Blender profile mesher for the runtime temple kit."""
from math import sin, cos, pi
from pathlib import Path
import sys
import bpy
import bmesh

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

out = PROJECT_ROOT / "Saved/Temple"
out.mkdir(exist_ok=True, parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = 'METRIC'
materials = [bpy.data.materials.new(k) for k in ('Stone', 'Graphite')]


class Assembly:
    def __init__(self):
        self.verts, self.faces, self.slots = [], [], []

    def profile(self, points, y, width, slot=0):
        # Sweep a closed XZ profile through the width. All shells are closed.
        n, start = len(points), len(self.verts)
        for side in [-1, 1]:
            self.verts.extend((x,y+side*width*.5,z) for x,z in points)
        for i in range(n):
            j = (i+1) % n
            self.faces.append((start+i,start+j,start+n+j,start+n+i))
        self.faces.extend([tuple(range(start,start+n)),tuple(reversed(range(start+n,start+2*n)))])
        self.slots.extend([slot]*(n+2))

    def export(self, name):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts, [], self.faces)
        for material in materials:
            mesh.materials.append(material)
        for poly, index in zip(mesh.polygons, self.slots):
            poly.material_index = index
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts)>4])
        assert all(e.is_manifold for e in bm.edges)
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        # World-projected concrete needs a valid tangent frame, not a texture atlas.
        uv = mesh.uv_layers.new()
        for f in mesh.polygons:
            for i, index in enumerate(f.loop_indices):
                a = 2*pi*i/len(f.loop_indices)
                uv.data[index].uv = (.5+.48*cos(a),.5+.48*sin(a))
        mod = obj.modifiers.new('Edge chamfer','BEVEL')
        mod.width = .027
        mod.segments = 2
        mod.limit_method = 'ANGLE'
        mod.angle_limit = .43
        bpy.ops.object.modifier_apply(modifier=mod.name)
        bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,
                                 object_types={'MESH'},axis_forward='-Y',axis_up='Z',bake_anim=False,
                                 use_triangles=True,use_tspace=True,apply_unit_scale=True,
                                 apply_scale_options='FBX_SCALE_UNITS',mesh_smooth_type='FACE')
        print(name,obj.dimensions,len(obj.data.polygons))
        bpy.data.objects.remove(obj,do_unlink=True)
