"""Shared Blender helpers for the EbbingRainbow weapon pipeline.

Extracted from the proven Orbital scripts (model_meridian.py Assembly/loft,
model_skiff.py split-part export) and rescaled for handheld props:
  - metres in Blender, +X muzzle forward, +Z up, +Y = gun's left side,
    origin at the right-hand grip point (UE import: +X fwd, +Z up, cm,
    Y mirrored -- see import_weapons.py axis verification).
  - UV tile is 0.10 m (the station scripts used 16 m).
  - smooth-by-angle (40 deg) sharp edges are authored so barrels shade
    round while machined edges stay hard after FBX export (EDGE smoothing).

No top-level scene reset on import: call reset_scene() explicitly so this
module can also be imported by tooling without side effects.
"""
from __future__ import annotations

import json
import math
from math import cos, degrees, pi, radians, sin, tau
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

UV_TILE = 0.10          # metres per texture tile for dominant-axis UVs
MIN_TRI_AREA = 2e-7     # m^2; smallest honest detail here is ~0.5 mm
SHARP_ANGLE = radians(40)

PALETTE_PATH = Path(__file__).resolve().parents[2] / "Art" / "Weapons" / "weapon_palette.json"

MATERIALS: dict[str, bpy.types.Material] = {}
MAT_INDEX: dict[str, int] = {}
part = None             # current Assembly (meridian-style module global)


def reset_scene(palette_path=PALETTE_PATH) -> bpy.context.scene:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    MATERIALS.clear()
    MAT_INDEX.clear()
    load_palette(palette_path)
    return scene


def load_palette(palette_path=PALETTE_PATH) -> None:
    spec = json.loads(palette_path.read_text(encoding="utf-8"))["materials"]
    for i, (name, f) in enumerate(spec.items()):
        if name in MATERIALS:
            continue
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        bsdf = m.node_tree.nodes.get("Principled BSDF")
        bsdf.inputs["Base Color"].default_value = (*f["color"], 1)
        bsdf.inputs["Metallic"].default_value = f["metallic"]
        bsdf.inputs["Roughness"].default_value = f["roughness"]
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*f["emission"], 1)
            bsdf.inputs["Emission Strength"].default_value = f["emission_strength"]
        if f["alpha"] < 1.0:
            bsdf.inputs["Alpha"].default_value = f["alpha"]
            m.diffuse_color = (*f["color"], f["alpha"])
            m.surface_render_method = "DITHERED" if hasattr(m, "surface_render_method") else m.surface_render_method
        else:
            m.diffuse_color = (*f["color"], 1)
        MATERIALS[name] = m
        MAT_INDEX[name] = i


def mat_idx(name: str) -> int:
    if not MATERIALS:
        load_palette()
    assert name in MAT_INDEX, f"unknown weapon material {name!r} (see Art/Weapons/weapon_palette.json)"
    return MAT_INDEX[name]


def profile(w: float, h: float, c: float = 0.0, corner_steps: int = 1):
    """Chamfered rectangle ring in (y, z), centred, CCW. corner_steps>1 rounds the chamfer."""
    w2, h2 = w / 2, h / 2
    if c and (min(w, h) < 0.004 or c > 0.35 * min(w, h)):
        c = 0.0  # thin insets read fine square; a near-full chamfer only makes sliver triangles
    if not c:
        return [(-w2, -h2), (w2, -h2), (w2, h2), (-w2, h2)]
    assert 0 < c < min(w2, h2)
    if corner_steps <= 1:
        return [(-w2 + c, -h2), (w2 - c, -h2), (w2, c - h2), (w2, h2 - c),
                (w2 - c, h2), (c - w2, h2), (-w2, h2 - c), (-w2, c - h2)]
    # rounded corners: arc of radius c centred c inside each corner
    pts = []
    corners = [(w2 - c, h2 - c, 0), (w2 - c, -h2 + c, -pi / 2), (-w2 + c, -h2 + c, pi),
               (-w2 + c, h2 - c, pi / 2)]
    # walk CCW starting bottom edge centre-left
    starts = [(-w2 + c, -h2), (w2, -h2 + c), (w2 - c, h2), (-w2, h2 - c)]
    ends = [(w2 - c, -h2), (w2, h2 - c), (-w2 + c, h2), (-w2, -h2 + c)]
    centres = [(w2 - c, -h2 + c), (w2 - c, h2 - c), (-w2 + c, h2 - c), (-w2 + c, -h2 + c)]
    a0s = [-pi / 2, 0.0, pi / 2, pi]
    for (sx, sy), (ex, ey), (cx, cy), a0 in zip(starts, ends, centres, a0s):
        pts.append((sx, sy))
        for k in range(1, corner_steps):
            a = a0 + (pi / 2) * k / corner_steps
            pts.append((cx + c * cos(a), cy + c * sin(a)))
        pts.append((ex, ey))
    return pts


class Assembly:
    """Accumulates lofted solids into one manifold mesh with material slots."""

    def __init__(self, name: str):
        self.name = name
        self.verts: list[Vector] = []
        self.faces: list[tuple[int, ...]] = []
        self.indices: list[int] = []

    def loft(self, mat, sections, wrap=False):
        """sections: list of rings (equal length, Vector list). Caps both ends unless wrap."""
        start = len(self.verts)
        first_base = start
        n = len(sections[0])
        assert all(len(s) == n for s in sections)
        m = mat_idx(mat) if isinstance(mat, str) else mat
        if not wrap:
            self.faces.append(tuple(range(start, start + n)))
        self.indices.extend([m] * (len(self.faces) - len(self.indices)))
        for row in sections:
            base = len(self.verts)
            self.verts.extend(row)
            if base != start:
                p = base - n
                for i in range(n):
                    a, b = p + i, p + (i + 1) % n
                    self.faces.append((b, a, a + n, b + n))
                    self.indices.append(m)
            start = base
        if wrap:
            p = len(self.verts) - n
            for i in range(n):
                a, b = p + i, p + (i + 1) % n
                a2, b2 = first_base + i, first_base + (i + 1) % n  # wrap back to the first ring
                self.faces.append((b, a, a2, b2))
                self.indices.append(m)
        else:
            self.faces.append(tuple(reversed(range(start, start + n))))
            self.indices.append(m)
            # fix end-cap material index (loft body above already appended its own)
            self.indices[-1] = m
        assert len(self.indices) == len(self.faces), (len(self.indices), len(self.faces))

    def complete(self, sharp_angle=SHARP_ANGLE) -> bpy.types.Object:
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata([tuple(v) for v in self.verts], [], self.faces)
        for name in sorted(MATERIALS, key=lambda k: MAT_INDEX[k]):
            mesh.materials.append(MATERIALS[name])
        mesh.polygons.foreach_set("material_index", self.indices)
        assert not mesh.validate(verbose=True), self.name
        bm = bmesh.new()
        bm.from_mesh(mesh)
        assert all(e.is_manifold for e in bm.edges), f"{self.name}: non-manifold edges"
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bmesh.ops.triangulate(bm, faces=list(bm.faces))
        areas = [f.calc_area() for f in bm.faces]
        if min(areas) <= MIN_TRI_AREA:
            worst = sorted(zip(areas, bm.faces), key=lambda t: t[0])[:4]
            info = "; ".join(f"area={a:.2e} mat={f.material_index} c={tuple(round(v,4) for v in f.calc_center_median())}"
                             for a, f in worst)
            raise AssertionError(f"{self.name}: degenerate triangles: {info}")
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        # Dominant-axis planar UVs at weapon scale, rebased per triangle so
        # half-float packing in FBX stays precise (same trick as Meridian).
        uv = mesh.uv_layers.new(name="UVMap")
        for tri in mesh.loop_triangles:
            f = tri
            k = max(range(3), key=lambda j: abs(f.normal[j]))
            a, b = (k + 1) % 3, (k + 2) % 3
            sign = 1 if f.normal[k] > 0 else -1
            u0, v0 = round(f.center[a] / UV_TILE), round(f.center[b] / UV_TILE)
            for li in f.loops:
                p = mesh.vertices[mesh.loops[li].vertex_index].co
                uv.data[li].uv = (sign * (p[a] / UV_TILE - u0), p[b] / UV_TILE - v0)
        for p in mesh.polygons:
            p.use_smooth = True
        try:
            mesh.set_sharp_from_angle(angle=sharp_angle)
        except Exception as ex:  # older Blender: facets still export cleanly
            print(f"[weapons] set_sharp_from_angle unavailable for {self.name}: {ex}")
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        tris = len(mesh.loop_triangles)
        print(f"[weapons] {self.name}: {tris} tris, min_area={min(areas):.2e}")
        return obj


def _rings_x(stations, sides=16):
    """stations: (x, cy, cz, ry, rz). Elliptical rings along X."""
    out = []
    for (x, cy, cz, ry, rz) in stations:
        out.append([Vector((x, cy + ry * cos(tau * i / sides), cz + rz * sin(tau * i / sides)))
                    for i in range(sides)])
    return out


def loft_x(mat, stations, sides=16):
    part.loft(mat, _rings_x(stations, sides))


def barrel_x(mat, x0, x1, cy, cz, r0, r1=None, sides=24):
    loft_x(mat, [(x0, cy, cz, r0, r0), (x1, cy, cz, r1 or r0, r1 or r0)], sides)


def beam(mat, a, b, radius, sides=12):
    """Capped cylinder strut between Vector points a..b."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    u = d.orthogonal().normalized() * radius
    v = d.cross(u)
    ring = [u * cos(tau * i / sides) + v * sin(tau * i / sides) for i in range(sides)]
    part.loft(mat, [[a + w for w in ring], [b + w for w in ring]])


def torus_x(mat, x, cy, cz, R, tube, sides=36, tube_sides=10):
    sections = []
    for i in range(sides):
        a = tau * i / sides
        c = Vector((x, cy + R * cos(a), cz + R * sin(a)))
        radial = Vector((0, cos(a), sin(a)))
        sections.append([c + Vector((tube * sin(tau * j / tube_sides), 0, 0)) + radial * (tube * cos(tau * j / tube_sides))
                         for j in range(tube_sides)])
    part.loft(mat, sections, wrap=True)


def annulus_x(mat, x, thick, cy, cz, r_in, r_out, sides=28):
    """Flat ring plate with a real hole, axis along X."""
    def ring(r, xx):
        return [Vector((xx, cy + r * cos(tau * i / sides), cz + r * sin(tau * i / sides))) for i in range(sides)]
    part.loft(mat, [ring(r_in, x - thick / 2), ring(r_out, x - thick / 2),
                    ring(r_out, x + thick / 2), ring(r_in, x + thick / 2)], wrap=True)


def _xform(center, rot_deg):
    R = Euler(tuple(radians(a) for a in rot_deg), "XYZ").to_matrix()
    c = Vector(center)
    return lambda p: c + R @ Vector(p)


def box(mat, center, size, cut=0.0, rot=(0, 0, 0), corner_steps=1):
    """Chamfered box. size=(lx, ly, lz); rot Euler degrees applied about centre."""
    lx, ly, lz = size
    f = _xform(center, rot)
    prof = profile(ly, lz, cut, corner_steps)
    part.loft(mat, [[f((sx, sy, sz)) for sy, sz in prof] for sx in (-lx / 2, lx / 2)])


def prism_path(mat, points, width_y, depth, cut=0.0, corner_steps=1, depth_taper=None):
    """Extrude a chamfered profile along a centreline.
    Ring axes: side = horizontal perpendicular (tracks +Y for XZ-planer paths),
    face = side x direction. points: Vector list (the spine)."""
    pts = [Vector(p) for p in points]
    prof = profile(width_y, depth, cut, corner_steps)
    sections = []
    for i, c in enumerate(pts):
        if i == 0:
            d = (pts[1] - pts[0]).normalized()
        elif i == len(pts) - 1:
            d = (pts[-1] - pts[-2]).normalized()
        else:
            d = (pts[i + 1] - pts[i - 1]).normalized()
        side = d.cross(Vector((0, 0, 1)))
        if side.length < 1e-4:
            side = Vector((0, 1, 0))
        side.normalize()
        face = side.cross(d).normalized()
        ringscale = 1.0
        sections.append([c + side * (sy * ringscale) + face * (sz * ringscale) for sy, sz in prof])
    part.loft(mat, sections)


def set_pivot(obj: bpy.types.Object, pivot) -> None:
    """Move a part's geometry so the object origin sits at `pivot` (world, metres)."""
    p = Vector(pivot)
    obj.data.transform(Matrix.Translation(-p))
    obj.location = p


def bounds_of(obj) -> tuple[Vector, Vector]:
    corners = [obj.matrix_world @ Vector(c) for c in obj.bound_box] if obj.matrix_world else \
              [Vector(c) for c in obj.bound_box]
    # bound_box is local; parts are unrotated so local == world offset by origin
    lo = Vector((min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)))
    hi = Vector((max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)))
    return lo, hi


def export_fbx(obj: bpy.types.Object, filepath: Path) -> None:
    """Same export basis as Scripts/Orbital/model_skiff.py (proven UE path).
    EDGE smoothing writes the split-by-angle data authored in complete()."""
    filepath.parent.mkdir(parents=True, exist_ok=True)
    for o in bpy.context.scene.objects:
        o.select_set(o is obj)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=str(filepath), use_selection=True, object_types={"MESH"},
        axis_forward="-Y", axis_up="Z", bake_anim=False, use_triangles=True,
        use_tspace=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
        mesh_smooth_type="EDGE")
    print(f"[weapons] exported {filepath} ({len(obj.data.loop_triangles)} tris)")
