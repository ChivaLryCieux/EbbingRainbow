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
    # The inward face of the floor (r = floor) is the flush walking surface.
    # Both rings share a 3-fold symmetric 4-phase enclosure (2 bays per block,
    # starting from phase 0 and advancing in +i):
    #   phase 0: all glass (except truss frame)  -- centered on 60/180/300 deg (ziplines)
    #   phase 1: left/right glass, top/bot opaque
    #   phase 2: all opaque                      -- centered on 0/120/240 deg (truss arms)
    #   phase 3: top/bot glass, left/right opaque
    if outer:
        floor, roof, half, count = 686, 664, 20, 120
        sector = 40
        chord = 1.8
        deck_t = 1.8
        wall_t = 2.4
        roof_t = 1.8
        bot_open_half_x, bot_open_u = 7.0, 1.5     # 14.0 m x 13.5 m at 0/120/240
        top_open_half_x, top_open_u = 8.0, 1.8     # 16.0 m x 15.7 m at 60/180/300
        side_open_u = 2.0                          # ~17.7 m wide x 17.2 m tall at 30/150/270 & 90/210/330
        inner_long_x = 8.0
    else:
        floor, roof, half, count = 353, 341, 12, 72
        sector = 24
        chord = 1.2
        deck_t = 1.2
        wall_t = 1.8
        roof_t = 1.2
        bot_open_half_x, bot_open_u = 4.5, 1.2     # 9.0 m x 9.2 m at 60/180/300 (zipline portal)
        top_open_half_x, top_open_u = 5.0, 1.6     # 10.0 m x 11.9 m at 60/180/300 (hub portal)
        side_open_u = 2.0                          # ~15.1 m wide x 9.4 m tall at 30/150/270 & 90/210/330
        inner_long_x = 5.0

    step = tau / count
    mid, height = (floor + roof) / 2, floor - roof
    glass_t = 0.14
    outer_masts = {4, 16, 24, 36, 44, 56}
    inner_fins = {4, 8, 16, 20, 28, 32}

    def trim_collar(tile_fn, x, r, w, h, start, stop, mat_glow, mat_dark):
        tile_fn(mat_dark, x, r, w, h, start, stop)
        tile_fn(mat_glow, x, r, max(0.18, w * 0.45), max(0.18, h * 0.45), start, stop)

    for i in range(count):
        a = UP + (i + 0.5) * step
        block = ((i + 1) % count) // 2
        phase = (block + 2) % 4
        sb = i % sector

        top_glass = phase in (0, 3)
        bot_glass = phase in (0, 3)
        side_glass = phase in (0, 1)

        skin = WHITE if (outer and block % 3 == 0) else (PEARL if i % 2 == 0 else STEEL)
        dark_trim = DARK

        # Opening windows are centered on the seam between the two bays of a phase block.
        # (left/right/top/bot use only u in [6..8] of first bay or [0..2] of second bay,
        # so bay center u = 4 is always pure panel/glass.)
        u_ranges_bot = None
        u_ranges_top = None
        u_range_left = None
        u_range_right = None
        if outer:
            if sb == sector - 1:
                u_ranges_bot = (8.0 - bot_open_u, 8.0)
            elif sb == 0:
                u_ranges_bot = (0.0, bot_open_u)
            if sb == 9:
                u_range_left = (8.0 - side_open_u, 8.0)
            elif sb == 10:
                u_range_left = (0.0, side_open_u)
            if sb == 19:
                u_ranges_top = (8.0 - top_open_u, 8.0)
            elif sb == 20:
                u_ranges_top = (0.0, top_open_u)
            if sb == 29:
                u_range_right = (8.0 - side_open_u, 8.0)
            elif sb == 30:
                u_range_right = (0.0, side_open_u)
        else:
            if sb == 5:
                u_range_left = (8.0 - side_open_u, 8.0)
            elif sb == 6:
                u_range_left = (0.0, side_open_u)
            if sb == 11:
                u_ranges_bot = (8.0 - bot_open_u, 8.0)
                u_ranges_top = (8.0 - top_open_u, 8.0)
            elif sb == 12:
                u_ranges_bot = (0.0, bot_open_u)
                u_ranges_top = (0.0, top_open_u)
            if sb == 17:
                u_range_right = (8.0 - side_open_u, 8.0)
            elif sb == 18:
                u_range_right = (0.0, side_open_u)

        def tile(mat, x, r, w, h, start=0.0, stop=8.0, cut=0.0):
            if stop - start <= 1e-4 or w <= 1e-4 or h <= 1e-4:
                return
            steps = max(1, int(round(stop - start)))
            arc(mat, a + step * ((start + stop) / 16.0 - 0.5), step * (stop - start) / 8.0,
                x, r, w, h, cut, steps)

        def solid_segments(open_u):
            if not open_u:
                return [(0.0, 8.0)]
            segs = []
            if open_u[0] > 0.01:
                segs.append((0.0, open_u[0]))
            if open_u[1] < 7.99:
                segs.append((open_u[1], 8.0))
            return segs

        # ------------------------------------------------------------------
        # 1. Four continuous corner space-frame truss chords (strictly outside bore)
        # ------------------------------------------------------------------
        for sx in SIGNS:
            tile(WHITE if sx > 0 else STEEL, sx * (half + chord * 0.5), roof - chord * 0.5, chord, chord, 0, 8, chord * 0.16)
            tile(IRON, sx * (half + chord * 0.5), floor + chord * 0.5, chord, chord, 0, 8, chord * 0.16)

        # Circumferential ring-truss ribs at bay start (u = 0..0.32), omitted where a portal crosses the seam.
        rib_u = 0.28
        rib_h = 0.55 if outer else 0.40
        has_top_seam_open = (u_ranges_top is not None and u_ranges_top[0] == 0.0)
        has_bot_seam_open = (u_ranges_bot is not None and u_ranges_bot[0] == 0.0)
        has_left_seam_open = (u_range_left is not None and u_range_left[0] == 0.0)
        has_right_seam_open = (u_range_right is not None and u_range_right[0] == 0.0)

        if not has_top_seam_open:
            tile(STEEL, 0, roof - roof_t - rib_h * 0.5 if not top_glass else roof - 0.55, 2 * half, rib_h, 0.0, rib_u)
        else:
            for sx in SIGNS:
                w = half - top_open_half_x
                tile(STEEL, sx * (half + top_open_half_x) * 0.5, roof - 0.55, w, rib_h, 0.0, rib_u)

        if not has_bot_seam_open:
            tile(IRON, 0, floor + (deck_t if not bot_glass else 0.30) + rib_h * 0.5, 2 * half, rib_h, 0.0, rib_u)
        else:
            for sx in SIGNS:
                w = half - bot_open_half_x
                tile(IRON, sx * (half + bot_open_half_x) * 0.5, floor + (deck_t if not bot_glass else 0.30) + rib_h * 0.5, w, rib_h, 0.0, rib_u)

        for sx, seam_open in ((-1, has_left_seam_open), (1, has_right_seam_open)):
            if not seam_open:
                tile(STEEL, sx * (half + (wall_t if not side_glass else 0.45) + rib_h * 0.5), mid, rib_h, height, 0.0, rib_u)
            else:
                header = height - height * 0.78
                tile(STEEL, sx * (half + 0.55), roof + header * 0.5, rib_h, header, 0.0, rib_u)

        # ------------------------------------------------------------------
        # 2. Floor (r = floor flush inward surface across entire width)
        # ------------------------------------------------------------------
        if u_ranges_bot:
            # Always leave continuous walkable catwalks on both -X and +X flanks.
            flank_w = half - bot_open_half_x
            for sx in SIGNS:
                if bot_glass:
                    tile(GLASS, sx * (half + bot_open_half_x) * 0.5, floor + glass_t * 0.5, flank_w, glass_t)
                    tile(STEEL, sx * (bot_open_half_x + 0.48), floor + 0.46, 0.36, 0.32, 0, 8)
                else:
                    tile(IRON, sx * (half + bot_open_half_x) * 0.5, floor + deck_t * 0.5, flank_w, deck_t)
                # Non-overlapping flush hazard border along opening edge (strictly at r >= floor).
                tile(SIGNAL, sx * (bot_open_half_x + 0.16), floor + 0.07, 0.32, 0.14, u_ranges_bot[0], u_ranges_bot[1])
                tile(DARK, sx * (bot_open_half_x + 0.16), floor + 0.66, 0.32, 1.00, u_ranges_bot[0], u_ranges_bot[1])
            for seg_a, seg_b in solid_segments(u_ranges_bot):
                if bot_glass:
                    tile(GLASS, 0, floor + glass_t * 0.5, 2 * bot_open_half_x, glass_t, seg_a, seg_b)
                    tile(IRON, 0, floor + 0.42, 2 * bot_open_half_x, 0.28, seg_a, min(seg_b, seg_a + 0.16))
                else:
                    tile(IRON, 0, floor + deck_t * 0.5, 2 * bot_open_half_x, deck_t, seg_a, seg_b)
            # Transverse end collar right on the opening aperture edge (outside aperture, non-overlapping).
            end_u = u_ranges_bot[0] if u_ranges_bot[1] == 8.0 else u_ranges_bot[1]
            c_a, c_b = (end_u - 0.18, end_u) if u_ranges_bot[1] == 8.0 else (end_u, end_u + 0.18)
            tile(SIGNAL, 0, floor + 0.07, 2 * bot_open_half_x, 0.14, c_a, c_b)
            tile(DARK, 0, floor + 0.66, 2 * bot_open_half_x, 1.00, c_a, c_b)
        elif bot_glass:
            # Walkable full-width glass floor with thin under-glass truss ribs at r >= floor + 0.30.
            tile(GLASS, 0, floor + glass_t * 0.5, 2 * half, glass_t, 0, 8)
            for sx in SIGNS:
                tile(STEEL, sx * inner_long_x, floor + 0.46, 0.36, 0.32, 0, 8)
                tile(STRIP, sx * inner_long_x, floor + 0.64, 0.14, 0.08, 0.25, 7.75)
            for mu in (2.0, 6.0):
                tile(IRON, 0, floor + 0.46, 2 * half, 0.32, mu - 0.08, mu + 0.08)
        else:
            tile(IRON, 0, floor + deck_t * 0.5, 2 * half, deck_t, 0, 8)
            for sx in SIGNS:
                tile(DARK, sx * inner_long_x, floor + deck_t + 0.45, 0.9, 0.9, 0, 8)
                tile(skin, sx * (half + inner_long_x) * 0.5, floor + deck_t + 0.55, half - inner_long_x - 0.8, 1.1, 0.3, 7.7)
            tile(STRIP if i % 4 == 2 else STEEL, 0, floor + deck_t + 0.25, 0.72, 0.50, 0.5, 7.5)

        # ------------------------------------------------------------------
        # 3. Roof / Top (r = roof flush inward surface across entire width)
        # ------------------------------------------------------------------
        if u_ranges_top:
            flank_w = half - top_open_half_x
            for sx in SIGNS:
                if top_glass:
                    tile(GLASS, sx * (half + top_open_half_x) * 0.5, roof - glass_t * 0.5, flank_w, glass_t, 0, 8)
                    tile(STEEL, sx * (top_open_half_x + 0.22), roof - 0.45, 0.44, 0.90, 0, 8)
                else:
                    tile(skin, sx * (half + top_open_half_x) * 0.5, roof - roof_t * 0.5, flank_w, roof_t, 0, 8)
                tile(SIGNAL, sx * (top_open_half_x + 0.22), roof - 0.07, 0.44, 0.14, u_ranges_top[0], u_ranges_top[1])
                tile(DARK, sx * (top_open_half_x + 0.22), roof - 0.66, 0.44, 1.00, u_ranges_top[0], u_ranges_top[1])
            for seg_a, seg_b in solid_segments(u_ranges_top):
                if top_glass:
                    tile(GLASS, 0, roof - glass_t * 0.5, 2 * top_open_half_x, glass_t, seg_a, seg_b)
                else:
                    tile(skin, 0, roof - roof_t * 0.5, 2 * top_open_half_x, roof_t, seg_a, seg_b)
            end_u = u_ranges_top[0] if u_ranges_top[1] == 8.0 else u_ranges_top[1]
            c_a, c_b = (end_u - 0.20, end_u) if u_ranges_top[1] == 8.0 else (end_u, end_u + 0.20)
            tile(SIGNAL, 0, roof - 0.07, 2 * top_open_half_x, 0.14, c_a, c_b)
            tile(DARK, 0, roof - 0.66, 2 * top_open_half_x, 1.00, c_a, c_b)
        elif top_glass:
            tile(GLASS, 0, roof - glass_t * 0.5, 2 * half, glass_t, 0, 8)
            for sx in SIGNS:
                tile(STEEL, sx * inner_long_x, roof - 0.42, 0.36, 0.28, 0, 8)
            for mu in (2.0, 6.0):
                tile(IRON, 0, roof - 0.42, 2 * half, 0.28, mu - 0.08, mu + 0.08)
        else:
            tile(skin, 0, roof - roof_t * 0.5, 2 * half, roof_t, 0, 8)
            tile(IRON, 0, roof - roof_t - 0.28, 2 * inner_long_x, 0.56, 0.3, 7.7)
            tile(STRIP, 0, roof - roof_t - 0.52, 0.68, 0.16, 1.0, 7.0)

        # ------------------------------------------------------------------
        # 4. Left (-X) and Right (+X) walls
        # ------------------------------------------------------------------
        for sx, open_u in ((-1, u_range_left), (1, u_range_right)):
            if open_u:
                opening = height * 0.78
                header = height - opening
                tile(skin, sx * (half + wall_t * 0.5), roof + header * 0.5, wall_t, header, open_u[0], open_u[1])
                for seg_a, seg_b in solid_segments(open_u):
                    if side_glass:
                        tile(GLASS, sx * (half + glass_t * 0.5), mid, glass_t, height, seg_a, seg_b)
                        tile(STEEL, sx * (half + 0.36), roof + 0.4, 0.28, 0.8, seg_a, seg_b)
                    else:
                        tile(skin, sx * (half + wall_t * 0.5), mid, wall_t, height, seg_a, seg_b)
                end_u = open_u[0] if open_u[1] == 8.0 else open_u[1]
                c_a, c_b = (end_u - 0.22, end_u) if open_u[1] == 8.0 else (end_u, end_u + 0.22)
                tile(DARK, sx * (half + wall_t * 0.5 + 0.16), roof + header + opening * 0.5, wall_t, opening, c_a, c_b)
                tile(SIGNAL, sx * (half + 0.05), roof + header + opening * 0.5, 0.14, opening, c_a, c_b)
                tile(SIGNAL, sx * (half + 0.05), roof + header - 0.14, 0.14, 0.28, open_u[0], open_u[1])
            elif side_glass:
                tile(GLASS, sx * (half + glass_t * 0.5), mid, glass_t, height, 0, 8)
                for mu in (2.0, 6.0):
                    tile(IRON, sx * (half + 0.42), mid, 0.30, height, mu - 0.08, mu + 0.08)
                tile(CABIN, sx * (half + 0.45), roof + 0.35, 0.16, 0.22, 0.4, 7.6)
            else:
                tile(skin, sx * (half + wall_t * 0.5), mid, wall_t, height, 0, 8)
                tile(IRON, sx * (half + wall_t + 0.22), mid, 0.44, height * 0.58, 0.5, 7.5)
                tile(CABIN if i % 2 == 0 else DARK, sx * (half + wall_t + 0.45), mid, 0.22, 0.90, 1.0, 7.0)

        # ------------------------------------------------------------------
        # 5. Physical Zipline anchors at 60 / 180 / 300 deg (seam between 19|20 or 11|12)
        # ------------------------------------------------------------------
        if outer and sb == 20:
            a_seam = UP + i * step
            # Sleek low-profile receiver pad on the Outer Wheel floor (r = 684.6..686.0)
            box(DARK, a_seam, 0, 685.3, 0, 2.8, 1.4, 2.8, 0.35)
            box(WHITE, a_seam, 0, 684.55, 0, 1.9, 0.35, 1.9, 0.08)
            box(SIGNAL, a_seam, 0, 684.3, 0, 1.35, 0.2, 1.35, 0.04)
        if not outer and sb == 12:
            a_seam = UP + i * step
            # Thin horizontal emitter crossbar across the Top opening at r = 343.6 m
            box(IRON, a_seam, 0, 343.6, 0, top_open_half_x * 2.0, 0.45, 0.45)
            for sx in SIGNS:
                box(STEEL, a_seam, sx * (top_open_half_x - 0.18), 342.3, 0, 0.36, 2.6, 0.42)
            box(DARK, a_seam, 0, 343.9, 0, 1.4, 0.65, 0.95, 0.18)
            box(SIGNAL, a_seam, 0, 344.28, 0, 1.05, 0.22, 0.72, 0.04)

        # ------------------------------------------------------------------
        # 6. External masts & solar fins (strictly on phase-2 opaque non-opening bays)
        # ------------------------------------------------------------------
        if outer and block in outer_masts and i % 2 == 0:
            box(IRON, a, 0, 698, 0, 22, 15, 10, 3)
            strut(STEEL, point(a, 702), point(a, 751), 1.45)
            box(SIGNAL, a, 0, 751, 0, 3, 4, 3)
        if not outer and block in inner_fins and i % 2 == 0:
            for sx in SIGNS:
                box(TRIM, a, sx * 29, 358, 0, 32, 4, 5)
                for k in range(3):
                    box(CELL, a, sx * (48 + k * 11), 358, 0, 10, 2, 24)
                    box(STEEL, a, sx * (48 + k * 11), 358, 0, 11.3, 2.8, 1.5)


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

