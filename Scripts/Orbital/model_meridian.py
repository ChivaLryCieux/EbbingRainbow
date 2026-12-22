"""Blender --background --factory-startup --python Scripts/Orbital/model_meridian.py
X is the axle. All lengths are metres. Save editable groups and one UE mesh.
"""
from math import cos, sin, pi, tau, radians
from pathlib import Path
import sys

import bpy
import bmesh
from mathutils import Vector as V

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / "Common"), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
from meridian_palette import FINISHES

ART = PROJECT_ROOT / "Art/Orbital"
OUT = PROJECT_ROOT / "Saved/Meridian"
X = V((1, 0, 0))
UP = pi / 2
SIGNS = (-1, 1)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
materials = []


def finish(name, gray, metal, rough, emission):
    rgb = (gray,)*3
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, 1)
    if not m.node_tree:
        m.use_nodes = True
    shader = m.node_tree.nodes.get('Principled BSDF')
    for key, value in [('Base Color', (*rgb, 1)), ('Metallic', metal), ('Roughness', rough),
                       ('Emission Color', (*rgb, 1)), ('Emission Strength', emission)]:
        shader.inputs[key].default_value = value
    if name == 'Glazing':
        shader.inputs['Alpha'].default_value = .075
        m.diffuse_color = (*rgb, .075)
    elif emission < 1:
        tree = m.node_tree
        uv = tree.nodes.new("ShaderNodeTexCoord")
        noise = tree.nodes.new("ShaderNodeTexNoise")
        noise.inputs['Scale'].default_value = 46
        bump = tree.nodes.new("ShaderNodeBump")
        bump.inputs['Strength'].default_value = .18
        bump.inputs['Distance'].default_value = .024
        uv.location, noise.location, bump.location = (-1040, 0), (-820, 0), (-540, 0)
        tree.links.new(uv.outputs['UV'], noise.inputs['Vector'])
        tree.links.new(noise.outputs['Fac'], bump.inputs['Height'])
        tree.links.new(bump.outputs['Normal'], shader.inputs['Normal'])
    materials.append(m)
    return len(materials) - 1


WHITE, PEARL, STEEL, IRON, DARK, TRIM, CELL, STRIP, SIGNAL, CABIN, GLASS = [
    finish(k, *v) for k, v in FINISHES.items()]


def radial(a):
    return V((0, cos(a), sin(a)))


def point(a, r, x=0, offset=0):
    return X*x + radial(a)*r + radial(a + UP)*offset


class Assembly:
    def __init__(self, name):
        self.name = name
        self.verts, self.faces, self.indices = [], [], []

    def loft(self, mat, sections):
        start = len(self.verts)
        n = len(sections[0])
        self.faces.append(tuple(range(start, start+n)))
        self.verts.extend(sections[0])
        for row in sections[1:]:
            self.verts.extend(row)
            for i in range(n):
                a, b = start+i, start+(i+1) % n
                self.faces.append((b, a, a+n, b+n))
            start += n
        self.faces.append(tuple(reversed(range(start, start+n))))
        self.indices.extend([mat] * (len(self.faces)-len(self.indices)))

    def complete(self, surface_uv=None):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.verts, [], self.faces)
        for m in materials:
            mesh.materials.append(m)
        mesh.polygons.foreach_set('material_index', self.indices)
        assert not mesh.validate(verbose=True)
        bm = bmesh.new()
        bm.from_mesh(mesh)
        assert all(e.is_manifold for e in bm.edges)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bmesh.ops.triangulate(bm, faces=list(bm.faces))
        assert min(f.calc_area() for f in bm.faces) > 1.e-5
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        # Tile the station's structural finish every 16 m. Rebase each triangle
        # by a whole tile to preserve fine UVs when packed as half floats.
        uv = mesh.uv_layers.new(name="Structure").data
        for f in mesh.polygons:
            k = max(range(3), key=lambda j: abs(f.normal[j]))
            a, b = (k+1) % 3, (k+2) % 3
            sign = 1 if f.normal[k] > 0 else -1
            u0, v0 = round(f.center[a]/16), round(f.center[b]/16)
            for i in f.loop_indices:
                p = mesh.vertices[mesh.loops[i].vertex_index].co
                uv[i].uv = (surface_uv[mesh.loops[i].vertex_index] if surface_uv is not None and f.material_index == len(materials)-1
                            else (sign*(p[a]/16-u0), p[b]/16-v0))
        obj = bpy.data.objects.new(self.name, mesh)
        scene.collection.objects.link(obj)
        print('[Meridian]', self.name, len(mesh.polygons), 'triangles', flush=True)


def profile(w, h, c):
    w, h = w/2, h/2
    if not c:
        return [(-w, -h), (w, -h), (w, h), (-w, h)]
    assert 0 < c < min(w, h)
    return [(-w+c, -h), (w-c, -h), (w, c-h), (w, h-c),
            (w-c, h), (c-w, h), (-w, h-c), (-w, c-h)]


def arc(mat, a, span, x, r, width, height, cut=0, steps=1):
    section = profile(width, height, cut)
    part.loft(mat, [[point(a+span*(i/steps-.5), r+v, x+u) for u, v in section]
                    for i in range(steps+1)])


def band(mat, x, r, width, height, cut=0, n=72):
    for i in range(4):
        arc(mat, i*UP, UP, x, r, width, height, cut, n//4)


def box(mat, a, x, r, y, length, height, width, cut=0):
    section = profile(height, width, cut)
    part.loft(mat, [[point(a, r+u, x+s*length/2, y+v) for u, v in section] for s in SIGNS])


def strut(mat, p, q, radius, sides=5):
    d = (q-p).normalized()
    u = d.orthogonal().normalized()*radius
    v = d.cross(u)
    ring = [u*cos(tau*i/sides)+v*sin(tau*i/sides) for i in range(sides)]
    part.loft(mat, [[end+w for w in ring] for end in (p, q)])


def barrel(mat, stations, sides=24, r=0, a=0):
    part.loft(mat, [[point(a, r, x) + radial(tau*(i+.5)/sides)*size for i in range(sides)]
                    for x, size in stations])


def deck(r, half, n):
    # Swept closed section, no internal end caps to catch a capsule at seams.
    first = len(part.verts)
    section = profile(half*2, 2, 0)
    for i in range(n):
        part.verts.extend(point(tau*i/n, r+1+dr, x) for x, dr in section)
    for i in range(n):
        a, b = first+4*i, first+4*((i+1) % n)
        for j in range(4):
            k = (j+1) % 4
            part.faces.append((a+j, a+k, b+k, b+j))
            part.indices.append(IRON if j == 0 else DARK)


def gallery(outer):
    # The inward face of the deck is the walking surface. The two rings
    # share an angular velocity, and all hatches open flush onto that face.
    floor, roof, half, count = (686, 664, 20, 120) if outer else (353, 341, 12, 72)
    step = tau/count
    mid, height = (floor+roof)/2, floor-roof
    deck(floor, half+4, count*8)
    for i in range(count):
        a = UP+(i+.5)*step
        hatch = i % 8 == 4
        skylight = i % 2 == 0
        skin = WHITE if outer and i % 5 != 1 else PEARL if i % 2 == 0 else STEEL
        # All boundaries use the same angular grid, including the panes.
        def tile(mat, x, r, w, h, start=0, stop=8, cut=0):
            arc(mat, a+step*((start+stop)/16-.5), step*(stop-start)/8,
                x, r, w, h, cut, max(1, round(stop-start)))

        # Recessed roof glass, opaque ledges to either side and deep light wells.
        lightwell = half*.56
        if skylight:
            for s in SIGNS:
                tile(skin, s*(half+lightwell)/2, roof-1, half-lightwell, 2)
                tile(DARK, s*(lightwell+.25), roof-.9, .52, 2.4, 1, 7)
                tile(STEEL, s*(lightwell-.09), roof-.88, .22, .4, 1, 7)
            for start in (0, 7):
                tile(PEARL, 0, roof-1, 2*lightwell, 2, start, start+1)
            tile(GLASS, 0, roof-.9, 2*lightwell, .08, 1, 7)
            for b in (2.5, 5.5):
                tile(IRON, 0, roof-.9, 2*lightwell, .55, b-.04, b+.04)
        else:
            tile(PEARL, 0, roof-1, 2*half, 2)
            tile(IRON, 0, roof, 4, .28)
            tile(STRIP, 0, roof+.15, .72, .1, 1, 7)
        for s in SIGNS:
            # Increasing Blender angle maps to UE (+Y at the top). With
            # gravity pointing outward the left wall is local -X.
            window = (i % 4 == 1 and s == -1) or (i % 4 == 3 and s == 1)
            x = s*(half+1.6)
            if hatch or window:
                for start in (0, 6):
                    tile(skin, x, mid, 3.2, height, start, start+2)
                sill = 0 if hatch else .9
                opening = height*.71
                header = height-opening-sill
                tile(skin, x, roof+header/2, 3.2, header, 2, 6)
                if window:
                    tile(IRON, x, floor-sill/2, 3.2, sill, 2, 6)
                    tile(GLASS, x, floor-sill-opening/2, .08, opening, 2, 6)
                    for b in (3, 5):
                        tile(DARK, x, floor-sill-opening/2, .64, opening, b-.04, b+.04)
                    tile(STEEL, x, floor-sill, 3.55, .16, 2, 6)
                # Large luminous perimeter distinguishes open portals from glass.
                for b in (1.85, 6.15):
                    tile(DARK, x, mid, 3.8, height, b-.14, b+.14)
                    tile(SIGNAL if hatch else STEEL, x, floor-(opening+sill)/2, 4,
                         opening+sill, b-.064, b+.064)
                tile(SIGNAL if hatch else DARK, x, roof+header-.27, 4, .54, 2, 6)
                if hatch:
                    for b in (1.3, 6.7):
                        tile(WHITE, s*(half+4.5), mid, 3.4, height+3, b-.24, b+.24, .45)
                        tile(STRIP, s*(half+6.23), mid, .31, height, b-.15, b+.15)
            else:
                tile(skin, x, mid, 3.2, height)
                tile(IRON, s*(half+3.2), mid, .45, height*.58, .5, 7.5)
                for j in range(6):
                    tile(CABIN if (j+i) % 4 else DARK, s*(half+3.45), mid, .34,
                         1.15, 1+j, 1.59+j)
                tile(DARK, s*(half-.09), mid, .23, height*.52, 1, 7)
                tile(STEEL, s*(half-.24), mid, .16, height*.43, 1.1, 6.9)
            # Continuous illuminated rails at shoulder and ceiling. Keep floor
            # clear of decorations across the entire width of every doorway.
            tile(IRON, s*(half-.52), roof+.39, 1.24, .88)
            tile(CABIN, s*(half-.67), roof+.84, .36, .085, .2, 7.8)
            if not hatch:
                tile(DARK, s*(half-.12), floor-.39, .38, .8)
                tile(STRIP, s*(half-.31), floor-.59, .09, .15)
            tile(DARK, s*(half+1), roof-1.38, 4, 3.1)
            tile(STEEL, s*(half+2), roof-3.2, 2, .91)
            # External armor and expansion clamps stay outside the pressure volume.
            tile(skin, s*(half+2), floor+2.1, 5, 4.2, 0, 8, .88)
            tile(DARK, s*(half+3.4), mid, 1.1, height+5, 0, .36)
            tile(WHITE, s*(half+3.9), mid, 1.2, height+6, .085, .277)
            tile(STRIP if i % 3 else STEEL, s*(half+4.5), floor+1.6, .32, .53, .5, 7.5)
        tile(IRON, 0, roof+.26, 2*half, .69, 0, .29)
        tile(STEEL, 0, roof-2.3, 2*half+7, 1.2, 0, .37)
        tile(skin, 0, floor+3.5, 2*half, 4, .26, 7.8, 1.25)
        tile(DARK, 0, floor+5.45, half*1.58, .51, 1, 7)
        if i % 4 == 2:
            for j in range(8):
                tile(STEEL, 0, floor+5.83, half*1.44, .52, 1.2+j*.73, 1.46+j*.73)
        else:
            tile(skin, 0, floor+5.8, half*1.4, .6, 1.35, 6.65)
        if hatch:
            tile(WHITE, 0, floor+6.6, 2*half+9, 3.4, 1, 7, 1.3)
            tile(DARK, 0, floor+8.5, 2*half, .71, 3, 5)
            tile(SIGNAL, 0, floor+9, 2*half-2, .43, 3.55, 4.45)
        if i % 20 == 10 and outer:
            box(IRON, a, 0, 698, 0, 22, 15, 10, 3)
            strut(STEEL, point(a, 702), point(a, 751), 1.45)
            box(SIGNAL, a, 0, 751, 0, 3, 4, 3)
        if not outer and i % 12 == 6:
            for s in SIGNS:
                box(TRIM, a, s*29, 358, 0, 32, 4, 5)
                for k in range(3):
                    box(CELL, a, s*(48+k*11), 358, 0, 10, 2, 24)
                    box(STEEL, a, s*(48+k*11), 358, 0, 11.3, 2.8, 1.5)


def web():
    # (radial station, half-span, half-depth). Four chord lines flare into
    # a broad saddle over each bearing and again at the outer anchorages.
    joints = [(55, 62, 39), (83, 47, 33), (114, 35, 26), (144, 28, 22),
              (173, 23, 19), (201, 19, 16), (228, 16, 14), (253, 14, 12),
              (276, 12, 11), (297, 10, 10), (317, 9, 9), (339, 9, 9),
              (357, 8, 8), (394, 8, 8), (418, 8, 8), (442, 8, 8),
              (466, 8, 8), (490, 8, 8), (514, 8, 8), (538, 9, 9),
              (561, 10, 10), (583, 13, 11), (602, 18, 13), (620, 26, 15),
              (634, 38, 17), (645, 54, 19), (658, 78, 21)]
    for arm in range(3):
        a = UP + arm*tau/3
        prev = None
        for i, (r, y, x) in enumerate(joints):
            corners = [point(a, r, sx*x, sy*y) for sx, sy in [(-1,-1),(-1,1),(1,1),(1,-1)]]
            if i == 12:  # leave the full bore of the induction ring clear
                prev = None
            for j, p in enumerate(corners):
                k = (j+1) % 4
                strut(STEEL, p, corners[k], 1.15 if r < 230 else .9)
                if prev:
                    strut(WHITE if j % 2 else STEEL, p, prev[j], 2.35 if r < 230 else 1.66, 6)
                    if (i+j) % 2:
                        strut(PEARL, p, prev[k], 1.25)
                    else:
                        strut(PEARL, corners[k], prev[j], 1.25)
                    if (i < 9 or i > 21) and j % 2 == 0:
                        strut(STEEL, corners[k] if i % 2 else p, prev[j] if i % 2 else prev[k], .61)
            prev = corners
            if i in (3, 8, 15, 21):
                box(IRON, a, 0, r, 0, 2*x+6, 5, 2*y+6, 1.4)
                box(TRIM, a, 0, r, 0, 2*x+7, 2, 2*y+7)
        for s in SIGNS:
            # Paired tension fans. Each cable ends at a truss joint or deck shoe.
            for t in SIGNS:
                for j in range(5):
                    r, y, x = joints[2+j]
                    strut(STEEL, point(a, r, t*x, s*y), point(a, 58, t*37, s*(85-j*8)), .73)
                    r, y, x = joints[18+j]
                    b = a+s*(.178-.023*j)
                    strut(STEEL, point(a, r, t*x, s*y), point(b, 662, t*16), .72)
                    box(IRON, b, t*16, 657, 0, 6, 10, 5)
                for j in range(3):
                    r, y, x = joints[8-j]
                    strut(PEARL, point(a, r, t*x, s*y), point(a+s*(.08+.04*j), 340, t*10), .64)
        # Close the three-sided bridle around the central spindle once.
        b = a + tau/3
        strut(PEARL, point(a, 114, 0, 35), point(b, 114, 0, -35), 1.05)
        for start, end in ((61, 339), (356, 661)):
            strut(IRON, point(a, start), point(a, end), 3.1, 8)
            strut(TRIM, point(a, start, -3), point(a, end, -3), 1.2)
        for t in SIGNS:
            strut(WHITE, point(a, 645, 19*t), point(a, 662, 19*t), 2.4)
        for t in SIGNS:
            box(IRON, a, 0, 60, t*70, 79, 12, 35, 4)
            strut(WHITE, point(a, 60, 0, t*83), point(a, 76), 3.4)


def bearing():
    barrel(IRON, [(-123, 17), (-78, 32), (-46, 48), (46, 48), (78, 32), (123, 17)], 40)
    band(DARK, 0, 55, 68, 23, 6)
    for i in range(24):
        a = i*tau/24
        arc(WHITE if i % 3 else PEARL, a, .226, 0, 67, 67, 13, 4, 3)
        box(IRON, a, 0, 74, 0, 50, 6, 8, 2)
        box(TRIM, a, 0, 77, 0, 25, 2, 5)
    for s in SIGNS:
        band(STEEL, s*36, 64, 9, 24, 3)
        band(TRIM, s*41, 65, 3, 17)
        band(DARK, s*45, 52, 13, 23, 3)
        band(STRIP, s*52, 55, 2, 2.4)
        band(WHITE, s*60, 40, 14, 12, 3)
        band(IRON, s*82, 30, 10, 13, 3)
        band(TRIM, s*88, 29, 3, 11)
        band(PEARL, s*110, 20, 15, 12, 3)
        for i in range(18):
            a = tau*i/18
            box(WHITE if i % 3 else STEEL, a, s*52, 64, 0, 17, 26, 10, 3)
            strut(PEARL, point(a, 58, s*54), point(a, 20, s*116), 2.3)
            if i % 3 == 0:
                box(SIGNAL, a, s*61, 69, 0, 2, 6, 5)


def wings(x, angle, count):
    # Split graphite solar blankets with bright silver bus bars.
    band(PEARL, x, 14, 17, 9, 2, 32)
    for a in (angle, angle+pi):
        box(IRON, a, x, 19, 0, 12, 21, 12, 3)
        strut(TRIM, point(a, 24, x), point(a, 33+count*13, x), 1.65)
        for i in range(count):
            r = 38+i*13
            for s in SIGNS:
                box(CELL, a, x+s*10, r, 0, 18.5, 12, 1.1)
                box(STEEL, a, x+s*19, r, 0, .65, 13.1, 1.35)
                box(IRON, a, x+s*10, r-6, 0, 19, .65, 1.44)
                box(STEEL, a, x+s*10, r, 0, .39, 12, 1.32)
        box(SIGNAL, a, x, 33+count*13, 0, 2.8, 3.2, 3)


def spindle(s, bays):
    span = 25
    end = 112 + bays*span
    barrel(DARK, [(s*110, 4), (s*(end+339), 4)], 12)
    for i in range(bays+1):
        x = s*(112+i*span)
        radius = 10.5+6*max(0, 1-i/7)+3*max(0, 1-(bays-i)/4)
        ring = [point(UP*.5+j*UP, radius, x) for j in range(4)]
        for j, p in enumerate(ring):
            k = (j+1) % 4
            strut(IRON, p, ring[k], 1.4)
            if i:
                strut(STEEL, prev[j], p, 1.9, 6)
                if (j+i) % 2:
                    strut(PEARL, prev[j], ring[k], 1.14)
                else:
                    strut(PEARL, prev[k], p, 1.14)
        prev = ring
        if i % 6 == 2:
            barrel(IRON, [(x-9, 12), (x-5, 17), (x+5, 17), (x+9, 12)], 12)
            band(TRIM, x, 17, 4, 3, n=24)
        if i % 7 == 4:
            for a in (0, pi):
                box(PEARL, a, x, 9, 0, 44, 5, 13, 1)
                box(STRIP, a, x, 12, 0, 24, 1.1, 2)
    for i in range(6, bays-1, 12):
        wings(s*(112+i*span), radians(63 if i % 24 == 6 else 109), 5 if i == 6 else 4)
    # Axial train of docking cages with faceted pressure tanks.
    for i in range(6):
        x = s*(end+28+i*56)
        barrel(IRON, [(x-28, 14), (x-19, 19), (x+17, 19), (x+28, 14)], 16)
        for j in range(6):
            a = j*tau/6
            barrel(WHITE if (i+j) % 4 else PEARL,
                   [(x-21, 3), (x-17, 7), (x+15, 7), (x+21, 3)], 10, 21, a)
            box(IRON, a, x, 28, 0, 9, 2, 10)
            box(CABIN, a, x, 29, 0, 5, 1, 2)
        band(TRIM, x+21, 17, 3, 6, n=32)
    tip = s*(end+344)
    barrel(DARK, [(tip-s*14, 15), (tip, 23), (tip+s*7, 23)], 32)
    band(STEEL, tip+s*7, 21, 5, 6, n=32)
    band(STRIP, tip+s*10, 19, 2, 2, n=32)
    barrel(IRON, [(tip+s*7, 9), (tip+s*22, 5), (tip+s*49, 1)], 12)
    box(SIGNAL, 0, tip+s*49, 0, 0, 4, 3, 3)


def studio():
    # Keep the source file ready for inspection at kilometre scale.
    for name, direction, power, rgb in [
        ('Languen V', (-.42, .72, .55), 6.4, (1., 1., 1.)),
        ('Planet bounce', (.64, -.53, -.55), 1.85, (1., 1., 1.))]:
        data = bpy.data.lights.new(name, 'SUN')
        data.energy, data.color = power, rgb
        sun = bpy.data.objects.new(name, data)
        scene.collection.objects.link(sun)
        sun.rotation_euler = V(direction).to_track_quat('Z', 'Y').to_euler()
    scene.world = bpy.data.worlds.new("Vacuum")
    scene.world.color = (.001, .001, .001)
    camera = bpy.data.objects.new("Approach", bpy.data.cameras.new("Approach"))
    scene.collection.objects.link(camera)
    camera.location = (-2360, 1630, 220)
    camera.rotation_euler = (V((-275, 0, 0))-camera.location).to_track_quat('-Z', 'Y').to_euler()
    camera.data.clip_start, camera.data.clip_end, camera.data.lens = 1, 10000, 28
    scene.camera = camera
    for area in bpy.context.screen.areas:
        if area.type == 'VIEW_3D':
            view = area.spaces.active
            view.clip_start, view.clip_end = .2, 15000
            view.region_3d.view_distance = 3200
            view.region_3d.view_rotation = camera.rotation_euler.to_quaternion()
            view.overlay.show_overlays = False
            view.shading.color_type = 'MATERIAL'
            view.shading.show_cavity = True


def export_station(name, out):
    ART.mkdir(exist_ok=True, parents=True)
    out.mkdir(exist_ok=True, parents=True)
    studio()
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(ART / (name+'.blend')), compress=True)
    for obj in scene.objects:
        obj.select_set(obj.type == 'MESH')
    bpy.context.view_layer.objects.active = bpy.context.selected_objects[0]
    bpy.ops.object.join()
    station = bpy.context.object
    station.name = 'SM_'+name
    print(name, 'bounds', list(station.dimensions), len(station.data.polygons), flush=True)
    bpy.ops.export_scene.fbx(filepath=str(out / (station.name+'.fbx')), use_selection=True, object_types={'MESH'},
                             axis_forward='-Y', axis_up='Z', bake_anim=False, use_triangles=True, use_tspace=True,
                             apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS', mesh_smooth_type='FACE')


if __name__ == '__main__':
    for part_name, build in [('01 Habitat', lambda: gallery(True)), ('02 Induction', lambda: gallery(False)), ('03 Suspension', web),
                             ('04 Bearing', bearing), ('05 Approach', lambda: spindle(-1, 51)),
                             ('06 Counterboom', lambda: spindle(1, 21))]:
        part = Assembly(part_name)
        build()
        part.complete()
    export_station('Meridian', OUT)

