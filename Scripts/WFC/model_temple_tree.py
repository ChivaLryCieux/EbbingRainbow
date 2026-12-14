"""Build the wind-shaped silver tree. Blender background, no rendering."""
from math import sin, cos, tau
from pathlib import Path
import random
import sys
import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

out = PROJECT_ROOT / 'Saved/Temple'
out.mkdir(exist_ok=True, parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = 'METRIC'
rng = random.Random(618)
u = rng.uniform
verts, faces, slots = [], [], []
up = Vector((0, 0, 1))
wind = Vector((.68, -.21, .03))


def face(points, mat):
    faces.append(points)
    slots.append(mat)


def tube(path, thickness, n):
    # Transport a consistent frame along each tapered limb.
    normal = (path[1]-path[0]).normalized().orthogonal().normalized()
    for k, p in enumerate(path):
        tangent = (path[min(k+1, len(path)-1)]-path[max(k-1, 0)]).normalized()
        v = tangent.cross(normal).normalized()
        normal = v.cross(tangent)
        ix = len(verts)
        for j in range(n):
            angle = tau*j/n
            verts.append(p+thickness[k]*(normal*cos(angle)+v*sin(angle)))
        if k:
            for j in range(n):
                a, b = ix+j, ix+(j+1)%n
                face((a-n, b-n, b, a), 0)
        else:
            face(tuple(reversed(range(ix, ix+n))), 0)
    face(tuple(range(ix, ix+n)), 0)


def blossom(p, heading):
    # Folded tapered leaves with silver undersides, open air between sprays.
    for j in range(11):
        a = j*2.39996+u(-.15, .15)
        axis = Vector((cos(a), sin(a), u(-.45, .9)))
        root = p + heading*u(-.22, .08)
        side = up.cross(axis)*u(.029, .064)
        length = u(.12, .27)
        mid = root+axis*length*.53
        tip = root+axis*length+up*u(-.075, .015)
        ix = len(verts)
        verts.extend((root, mid+side, mid+up*.039, mid-side, tip))
        mat = 1 if rng.random() < .78 else 2
        for a0, b0, c0 in [(0,2,1), (0,3,2), (2,4,1), (2,3,4)]:
            face((ix+a0, ix+b0, ix+c0), mat)


def branch(base, direction, length, radius, depth):
    path = [base]
    heading = direction.normalized()
    for k in range(4):
        bend = Vector((u(-.34, .34), u(-.34, .34), u(-.16, .36)))
        heading = (heading + bend + wind*.125).normalized()
        path.append(path[-1]+heading*(length/4))
    tube(path, [radius*r for r in (1, .89, .76, .6, .39)], 5 if depth < 2 else 8)
    if not depth:
        blossom(path[-1], heading)
        if rng.random() < .72:
            blossom(path[2], heading)
        return
    theta = u(0, tau)
    for j, k in enumerate([2,3,4]):
        a = theta + j*2.39996
        new_dir = heading*.68+Vector((cos(a),sin(a),u(-.4,.7))) + wind*.21
        branch(path[k], new_dir, length*u(.52,.74), radius*(.49 if k == 4 else .41), depth-1)


trunk = [Vector(p) for p in [(0,0,-.08),(-.08,0,.3),(-.26,.12,1.12),(-.11,.24,1.74),
                             (.25,.06,2.29),(.21,-.15,2.96),(.54,-.24,3.46),(.92,.11,3.89)]]
tube(trunk,[.43,.29,.24,.222,.19,.151,.114,.081],14)
for j in range(9):
    a = j*tau/9
    v = Vector((cos(a),sin(a),0))
    tube([trunk[1],v*.36+up*.13,v*.67+up*.055,v*u(.83,1.13)-up*.033],
         [.14,.1,.057,.018],7)
for i, k in enumerate([3,3,4,4,5,5,6,6,7,7,7]):
    a = i*2.39996
    branch(trunk[k],Vector((cos(a),sin(a),.09*k+u(-.34,.49))),u(1.26,1.94),.161-.011*k,3)

mesh = bpy.data.meshes.new('SilverTree')
mesh.from_pydata(verts, [], faces)
for slot in ['Bark','Silver','Pearl']:
    mesh.materials.append(bpy.data.materials.new(slot))
for f, slot in zip(mesh.polygons, slots):
    f.material_index = slot
    f.use_smooth = slot == 0
mesh.update()
obj = bpy.data.objects.new('SM_TempleSilverTree', mesh)
bpy.context.collection.objects.link(obj)
bpy.context.view_layer.objects.active = obj
obj.select_set(True)
# Independent face islands supply valid tangents. Shading is in world space.
uv = mesh.uv_layers.new()
for f in mesh.polygons:
    for i, index in enumerate(f.loop_indices):
        a = tau*i/len(f.loop_indices)
        uv.data[index].uv = (.5+.48*cos(a), .5+.48*sin(a))
print('Temple tree', obj.dimensions, len(faces), 'faces')
bpy.ops.export_scene.fbx(filepath=str(out/'SM_TempleSilverTree.fbx'), use_selection=True,
                         object_types={'MESH'}, axis_forward='-Y', axis_up='Z',
                         bake_anim=False, use_triangles=True, use_tspace=True,
                         apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS', mesh_smooth_type='FACE')
