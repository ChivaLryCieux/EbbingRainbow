"""Original Queen-class spider mech for the EbbingRainbow Arena boss.

    blender --background --factory-startup --python Scripts/Arena/model_queen.py -- [--no-render]

Blender metres, +X forward, +Y left, +Z up, root origin on the ground under the
thorax. Parts are exported in assembly space (identity object transforms) and
UE's ArenaQueen rig re-pivots them from report.json. All design, shapes and
materials are original to this project.
"""
from __future__ import annotations

import json
import sys
from math import cos, sin, tau, radians
from pathlib import Path

import bpy
from mathutils import Vector

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / "Common"),
                str(Path(__file__).resolve().parents[1] / "Weapons")]
from _project_paths import PROJECT_ROOT
import weapon_lib as w

ART = PROJECT_ROOT / "Art/Arena/Queen"
OUT = PROJECT_ROOT / "Saved/Arena/Queen"
PALETTE = json.loads((ART / "queen_palette.json").read_text(encoding="utf-8"))["materials"]
SIGNS = (-1, 1)
PI = 3.141592653589793

# Leg geometry in Blender metres: id -> (hip xyz, knee xyz, foot xyz, armor material)
LEGS = {
    "LegFrontL":  ((1.25, 1.48, 2.95), (1.95, 3.05, 4.35), (2.95, 4.20, 0.06), "Plate"),
    "LegFrontR":  ((1.25, -1.48, 2.95), (1.95, -3.05, 4.35), (2.95, -4.20, 0.06), "Plate"),
    "LegMidFL":   ((0.35, 1.66, 2.92), (0.75, 3.65, 4.50), (1.00, 4.75, 0.06), "PlateDark"),
    "LegMidFR":   ((0.35, -1.66, 2.92), (0.75, -3.65, 4.50), (1.00, -4.75, 0.06), "PlateDark"),
    "LegMidRL":   ((-0.65, 1.65, 2.95), (-0.85, 3.60, 4.40), (-1.45, 4.65, 0.06), "PlateDark"),
    "LegMidRR":   ((-0.65, -1.65, 2.95), (-0.85, -3.60, 4.40), (-1.45, -4.65, 0.06), "PlateDark"),
    "LegRearL":   ((-1.75, 1.46, 3.02), (-1.95, 3.10, 4.15), (-2.95, 4.05, 0.06), "Plate"),
    "LegRearR":   ((-1.75, -1.46, 3.02), (-1.95, -3.10, 4.15), (-2.95, -4.05, 0.06), "Plate"),
}
SILO_X = (-1.86, -2.31, -2.76, -3.21)


# ---------------------------------------------------------------- utilities
def load_materials():
    w.MATERIALS.clear()
    w.MAT_INDEX.clear()
    for i, (name, f) in enumerate(PALETTE.items()):
        # weapon_lib.reset_scene() pre-creates a shared weapon palette; reuse any
        # same-named datablock so Blender does not rename ours to "Armor.001".
        m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        m.use_nodes = True
        bsdf = m.node_tree.nodes.get("Principled BSDF")
        bsdf.inputs["Base Color"].default_value = (*f["color"], 1)
        bsdf.inputs["Metallic"].default_value = f["metallic"]
        bsdf.inputs["Roughness"].default_value = f["roughness"]
        bsdf.inputs["Emission Color"].default_value = (*f["emission"], 1)
        bsdf.inputs["Emission Strength"].default_value = f["emission_strength"]
        m.diffuse_color = (*f["color"], 1)
        w.MATERIALS[name] = m
        w.MAT_INDEX[name] = i


def ue_cm(p):
    """Blender metres (+Y = robot left) -> UE centimetres (+X fwd, +Z up, Y mirrored)."""
    return [round(p[0] * 100, 2), round(-p[1] * 100, 2), round(p[2] * 100, 2)]


def box(mat, center, size, cut=0.06, rot=(0, 0, 0)):
    c = min(cut, 0.30 * min(size))
    w.box(mat, center, size, c, rot)


def taper(mat, a, b, ra, rb, sides=8, roll=0.0):
    """Capped tapered prism between a and b. roll rotates the section around its axis."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    u = d.orthogonal().normalized()
    v = d.cross(u).normalized()
    ring_a, ring_b = [], []
    for i in range(sides):
        ang = tau * i / sides + roll
        off = u * cos(ang) + v * sin(ang)
        ring_a.append(a + off * ra)
        ring_b.append(b + off * rb)
    w.part.loft(mat, [ring_a, ring_b])


def annulus(mat, cx, cy, z, r_in, r_out, thick, n=64):
    """Closed planar annulus (axis Z) with radial-width sections."""
    sections = []
    for i in range(n):
        ang = tau * i / n
        u = Vector((cos(ang), sin(ang), 0.0))
        c = Vector((cx, cy, z))
        sections.append([
            c + u * r_in + Vector((0, 0, -thick / 2)),
            c + u * r_out + Vector((0, 0, -thick / 2)),
            c + u * r_out + Vector((0, 0, thick / 2)),
            c + u * r_in + Vector((0, 0, thick / 2)),
        ])
    w.part.loft(mat, sections, wrap=True)


def eye(x, y, z, r, mat="Eye"):
    w.loft_x("Carbon", [(x - 0.12, y, z, r * 1.42, r * 1.42), (x + 0.015, y, z, r * 1.32, r * 1.32)], sides=12)
    w.loft_x("Brass", [(x - 0.02, y, z, r * 1.44, r * 1.44), (x + 0.022, y, z, r * 1.44, r * 1.44)], sides=12)
    w.loft_x(mat, [(x + 0.015, y, z, r, r), (x + 0.062, y, z, r * 0.82, r * 0.82)], sides=12)
    w.loft_x("Core", [(x + 0.06, y, z, r * 0.36, r * 0.36), (x + 0.076, y, z, r * 0.26, r * 0.26)], sides=10)


# ---------------------------------------------------------------- thorax / body
def build_body():
    w.part = w.Assembly("Body")
    # Faceted thorax hull.
    w.loft_x("Armor", [
        (-2.25, 0, 3.02, 0.95, 0.55), (-1.65, 0, 3.00, 1.52, 0.94),
        (-0.55, 0, 3.02, 1.72, 1.12), (0.65, 0, 2.98, 1.68, 1.04),
        (1.65, 0, 2.80, 1.20, 0.80), (2.25, 0, 2.69, 0.62, 0.50),
    ], sides=12)

    # Belly keel and reactor spine.
    box("Carbon", (0.10, 0, 2.02), (2.55, 1.52, 0.58), 0.15)
    box("Armor", (0.20, 0, 2.10), (1.55, 2.16, 0.42), 0.10)
    box("Carbon", (0.50, 0, 1.86), (1.15, 1.15, 0.24), 0.07)
    box("Brass", (-0.20, 0, 1.96), (0.14, 1.55, 0.12), 0.04)
    for i in range(4):
        box("Carbon", (0.04 + i * 0.31, 0, 1.735), (0.12, 0.75, 0.05), 0.02)
        box("Ember", (0.04 + i * 0.31, 0, 1.70), (0.06, 0.46, 0.03), 0.012)

    for s in SIGNS:
        # Under-slung reactor vents on each flank.
        box("Carbon", (0.34, s * 0.90, 2.14), (1.36, 0.11, 0.32), 0.055)
        for i in range(3):
            box("Ember", (-0.02 + i * 0.34, s * 0.962, 2.14), (0.18, 0.032, 0.145), 0.02)

        # Layered side skirts: ivory upper, graphite lower, brass separators.
        box("Plate", (1.03, s * 1.50, 3.13), (1.66, 0.21, 0.60), 0.075, rot=(0, 6, s * 6))
        box("PlateDark", (-0.79, s * 1.57, 2.98), (1.33, 0.23, 0.72), 0.08, rot=(0, -3, -s * 4))
        box("Carbon", (1.03, s * 1.615, 3.13), (1.15, 0.05, 0.115), 0.025, rot=(0, 6, s * 6))
        box("Ember", (1.03, s * 1.648, 3.13), (0.86, 0.028, 0.046), 0.012, rot=(0, 6, s * 6))
        box("Brass", (-0.07, s * 1.65, 3.12), (0.105, 0.075, 0.56), 0.035, rot=(0, 0, -s * 3))
        for i in range(3):
            box("Carbon", (-0.73 + i * 0.36, s * 1.71, 2.97), (0.075, 0.055, 0.49), 0.024)
        box("Brass", (1.83, s * 1.33, 3.34), (0.15, 0.34, 0.20), 0.05, rot=(0, 8, s * 7))

        # Tucked hydraulic run.
        taper("Alloy", (1.45, s * 0.84, 2.36), (-1.55, s * 0.80, 2.50), 0.065, 0.075, 8)
        taper("Carbon", (1.42, s * 0.99, 2.26), (-1.90, s * 0.92, 2.38), 0.085, 0.09, 8)
        for x in (0.8, -0.25, -1.15):
            taper("Brass", (x, s * 0.79, 2.41), (x + 0.11, s * 0.79, 2.41), 0.10, 0.10, 8)

        # Hip collars for the four legs on this side.
        for leg_id, (hip, _, _, _) in LEGS.items():
            if (hip[1] > 0) != (s > 0):
                continue
            hx, hy, hz = hip
            taper("Carbon", (hx, hy - s * 0.26, hz), (hx, hy + s * 0.24, hz), 0.25, 0.40, 8)
            taper("Brass", (hx, hy + s * 0.21, hz), (hx, hy + s * 0.32, hz), 0.42, 0.39, 10)
            taper("Armor", (hx, hy + s * 0.32, hz), (hx, hy + s * 0.48, hz), 0.33, 0.25, 8)

    # Dorsal load frame that carries the carapace.
    box("Carbon", (0.05, 0, 3.79), (4.25, 1.26, 0.34), 0.09)
    for i in range(5):
        x = -1.52 + i * 0.76
        box("Brass", (x, 0, 3.995), (0.11, 0.96, 0.10), 0.03)
    for s in SIGNS:
        box("Carbon", (-0.1, s * 1.15, 3.82), (1.48, 0.16, 0.24), 0.055)
        box("Ember", (-0.15, s * 1.245, 3.82), (0.82, 0.03, 0.055), 0.015)
    return w.part.complete()


def build_carapace():
    w.part = w.Assembly("Carapace")
    # Front and rear shield slabs overlapping the central crown.
    box("Plate", (0.82, 0, 4.20), (2.05, 2.04, 0.40), 0.105, rot=(0, 9, 0))
    box("PlateDark", (0.80, 0, 4.40), (1.28, 0.76, 0.13), 0.038, rot=(0, 9, 0))
    box("Brass", (0.82, 0, 4.468), (0.96, 0.55, 0.055), 0.018, rot=(0, 9, 0))
    box("Ember", (0.82, 0, 4.502), (0.62, 0.20, 0.032), 0.011, rot=(0, 9, 0))
    for s in SIGNS:
        box("Carbon", (0.88, s * 0.64, 4.405), (1.22, 0.14, 0.055), 0.018, rot=(0, 9, 0))
        box("Brass", (1.67, s * 0.54, 3.99), (0.19, 0.34, 0.23), 0.055, rot=(0, 14, 0))

    # Big bone-coloured crown.
    box("Plate", (-0.45, 0, 4.53), (1.98, 2.32, 0.57), 0.14, rot=(0, -3, 0))
    box("PlateDark", (-0.45, 0, 4.83), (1.42, 1.60, 0.115), 0.034, rot=(0, -3, 0))
    box("Brass", (-0.45, 0, 4.90), (1.04, 0.58, 0.065), 0.02, rot=(0, -3, 0))
    box("Carbon", (-0.45, 0, 4.94), (0.66, 0.30, 0.045), 0.014, rot=(0, -3, 0))
    box("Core", (-0.45, 0, 4.968), (0.40, 0.105, 0.032), 0.012, rot=(0, -3, 0))

    # Swept-back rear cowl.
    box("PlateDark", (-1.57, 0, 4.45), (1.04, 1.95, 0.34), 0.095, rot=(0, -15, 0))
    box("Carbon", (-1.58, 0, 4.635), (0.62, 1.30, 0.055), 0.018, rot=(0, -15, 0))
    for i in range(3):
        box("Brass", (-1.84 + i * 0.25, 0, 4.615 + i * 0.068), (0.08, 1.28, 0.08), 0.025, rot=(0, -15, 0))

    for s in SIGNS:
        # Shoulder blades / side fins flare over the leg roots.
        box("Plate", (-0.15, s * 1.48, 4.19), (1.80, 0.29, 0.36), 0.085, rot=(-s * 25, -3, s * 5))
        box("PlateDark", (-1.23, s * 1.23, 4.20), (1.10, 0.27, 0.32), 0.072, rot=(-s * 34, -10, -s * 4))
        box("Brass", (0.72, s * 1.27, 4.25), (0.17, 0.42, 0.14), 0.04, rot=(-s * 22, 0, 0))
        box("Carbon", (-0.18, s * 1.42, 4.395), (1.03, 0.055, 0.085), 0.02, rot=(-s * 25, 0, 0))
        box("Ember", (-0.18, s * 1.458, 4.390), (0.70, 0.028, 0.03), 0.012, rot=(-s * 25, 0, 0))
        box("Brass", (0.38, s * 1.50, 4.29), (0.085, 0.36, 0.23), 0.04, rot=(-s * 25, 0, 0))

        # Dorsal pipes and antenna stalk.
        taper("Alloy", (-0.82, s * 0.70, 4.86), (-1.30, s * 0.94, 4.62), 0.055, 0.055, 8)
        taper("Carbon", (-1.2, s * 0.62, 4.59), (-1.55, s * 0.90, 5.30), 0.04, 0.02, 8)
        box("Brass", (-1.15, s * 0.61, 4.59), (0.20, 0.21, 0.16), 0.05)
        box("Ember", (-1.555, s * 0.91, 5.33), (0.085, 0.085, 0.085), 0.022, rot=(0, 0, 45))
    return w.part.complete()


# ---------------------------------------------------------------- head / weak point
def build_head():
    w.part = w.Assembly("Head")
    w.loft_x("Armor", [
        (2.00, 0, 2.78, 0.80, 0.66), (2.45, 0, 2.75, 0.95, 0.72),
        (2.90, 0, 2.66, 0.78, 0.58), (3.22, 0, 2.58, 0.38, 0.30),
    ], sides=10)
    box("Carbon", (2.05, 0, 2.78), (0.30, 1.26, 0.88), 0.09)
    box("Plate", (2.58, 0, 3.11), (1.03, 1.45, 0.28), 0.08, rot=(0, 11, 0))
    box("PlateDark", (2.12, 0, 3.17), (0.55, 0.95, 0.26), 0.07, rot=(0, -5, 0))
    box("Brass", (2.20, 0, 3.33), (0.18, 0.60, 0.08), 0.028)
    box("Carbon", (2.64, 0, 3.275), (0.58, 0.96, 0.065), 0.02, rot=(0, 11, 0))
    box("Ember", (2.72, 0, 3.300), (0.33, 0.52, 0.026), 0.01, rot=(0, 11, 0))

    for s in SIGNS:
        # Cheek guards.
        box("Plate", (2.68, s * 0.72, 2.68), (1.05, 0.22, 0.58), 0.07, rot=(0, 4, s * 6))
        box("Carbon", (2.84, s * 0.845, 2.70), (0.64, 0.04, 0.115), 0.02, rot=(0, 4, s * 6))
        box("Ember", (2.85, s * 0.869, 2.70), (0.43, 0.025, 0.047), 0.012, rot=(0, 4, s * 6))
        box("Brass", (2.19, s * 0.76, 2.77), (0.17, 0.20, 0.49), 0.05, rot=(0, 4, s * 8))

        # Crown horns.
        taper("Brass", (2.52, s * 0.50, 3.17), (3.10, s * 0.59, 3.34), 0.105, 0.032, 6)
        taper("Carbon", (2.62, s * 0.53, 3.185), (2.95, s * 0.58, 3.29), 0.065, 0.035, 6)

        # Scythe mandibles.
        a = Vector((2.84, s * 0.65, 2.28))
        b = Vector((3.37, s * 0.53, 2.15))
        c = Vector((3.94, s * 0.29, 2.20))
        taper("PlateDark", a, b, 0.20, 0.145, 6)
        taper("Brass", a.lerp(b, -0.05), a.lerp(b, 0.20), 0.215, 0.20, 8)
        taper("Alloy", b, c, 0.12, 0.016, 6)
        box("Brass", (2.81, s * 0.68, 2.30), (0.36, 0.22, 0.34), 0.065, rot=(0, -10, s * 10))
        box("Ember", (2.82, s * 0.80, 2.30), (0.22, 0.028, 0.055), 0.012, rot=(0, -10, s * 10))

        # Laser conduit along the lower cheek.
        taper("Alloy", (2.50, s * 0.45, 2.38), (3.20, s * 0.25, 2.14), 0.052, 0.047, 8)
        taper("Brass", (3.05, s * 0.30, 2.19), (3.16, s * 0.27, 2.16), 0.072, 0.072, 8)

        # Secondary sensor cluster.
        eye(3.04, s * 0.58, 2.95, 0.155)
        eye(3.12, s * 0.50, 2.74, 0.105)
        eye(2.91, s * 0.75, 2.80, 0.082)

    # Cyclops weak-point eye: Carbon socket, brass reticle ring, red lens, hot pupil.
    w.loft_x("Carbon", [(3.02, 0, 2.72, 0.41, 0.41), (3.35, 0, 2.72, 0.36, 0.36)], sides=18)
    w.loft_x("Brass", [(3.29, 0, 2.72, 0.405, 0.405), (3.40, 0, 2.72, 0.405, 0.405)], sides=18)
    w.loft_x("Brass", [(3.385, 0, 2.72, 0.325, 0.325), (3.42, 0, 2.72, 0.30, 0.30)], sides=18)
    w.loft_x("Eye", [(3.405, 0, 2.72, 0.255, 0.255), (3.45, 0, 2.72, 0.235, 0.235)], sides=20)
    w.loft_x("Core", [(3.448, 0, 2.72, 0.108, 0.108), (3.478, 0, 2.72, 0.086, 0.086)], sides=16)
    # Reticle ticks around the eye ring.
    for i in range(4):
        ang = i * PI / 2
        c = Vector((3.405, cos(ang) * 0.365, 2.72 + sin(ang) * 0.365))
        box("Carbon", (3.415, c.y, c.z), (0.065, 0.095 if i % 2 else 0.18, 0.18 if i % 2 else 0.095), 0.025, rot=(i * 90, 0, 0))

    # Under-chin laser emitter.
    box("Armor", (2.85, 0, 2.22), (1.00, 0.56, 0.34), 0.09, rot=(0, 15, 0))
    box("Carbon", (3.14, 0, 2.11), (0.50, 0.72, 0.21), 0.055, rot=(0, 12, 0))
    w.loft_x("Carbon", [(3.22, 0, 2.08, 0.25, 0.25), (3.47, 0, 2.08, 0.25, 0.25)], sides=16)
    w.loft_x("Brass", [(3.43, 0, 2.08, 0.28, 0.28), (3.56, 0, 2.08, 0.28, 0.28)], sides=16)
    w.loft_x("Carbon", [(3.54, 0, 2.08, 0.21, 0.21), (3.575, 0, 2.08, 0.18, 0.18)], sides=16)
    w.loft_x("Ember", [(3.555, 0, 2.08, 0.135, 0.135), (3.60, 0, 2.08, 0.115, 0.115)], sides=16)
    return w.part.complete()


# ---------------------------------------------------------------- abdomen + missile deck
def build_abdomen():
    w.part = w.Assembly("Abdomen")
    w.loft_x("Armor", [
        (-1.32, 0, 3.50, 0.92, 0.58), (-1.90, 0, 3.64, 1.30, 0.88),
        (-2.65, 0, 3.68, 1.40, 0.96), (-3.30, 0, 3.60, 1.24, 0.88),
        (-3.80, 0, 3.45, 0.78, 0.65), (-4.12, 0, 3.34, 0.34, 0.32),
    ], sides=12)

    for s in SIGNS:
        for i, (x, cy, cz, sx, sy, sz, tilt) in enumerate([
            (-1.82, 0.96, 3.92, 0.80, 0.30, 0.60, 38),
            (-2.58, 1.07, 3.93, 0.87, 0.31, 0.64, 40),
            (-3.30, 0.93, 3.79, 0.72, 0.30, 0.56, 38),
        ]):
            mat = "Plate" if i != 1 else "PlateDark"
            box(mat, (x, s * cy, cz), (sx, sy, sz), 0.08, rot=(-s * tilt, 0, s * 3))
            box("Carbon", (x, s * (cy + 0.155), cz + 0.045), (sx * 0.72, 0.04, 0.11), 0.02, rot=(-s * tilt, 0, s * 3))
            box("Brass", (x, s * (cy + 0.176), cz + 0.045), (0.075, 0.055, 0.23), 0.025, rot=(-s * tilt, 0, s * 3))
            box("Ember", (x - sx * 0.20, s * (cy + 0.185), cz + 0.045), (sx * 0.20, 0.028, 0.038), 0.012, rot=(-s * tilt, 0, s * 3))
        box("Brass", (-1.55, s * 1.19, 3.66), (0.20, 0.20, 0.56), 0.055, rot=(-s * 24, 0, 0))

    # Missile deck bed.
    box("Carbon", (-2.48, 0, 4.50), (2.46, 1.76, 0.20), 0.085, rot=(0, -2, 0))
    for s in SIGNS:
        box("Brass", (-2.48, s * 0.99, 4.635), (2.38, 0.125, 0.135), 0.038)
        box("Carbon", (-2.48, s * 0.885, 4.60), (2.20, 0.045, 0.065), 0.018)
        box("Brass", (-1.46, s * 0.53, 4.65), (0.17, 0.92, 0.120), 0.035)
        box("Brass", (-3.54, s * 0.53, 4.55), (0.17, 0.92, 0.120), 0.035)

    # Eight loaded silos: brass collars around carbon tubes and glowing warheads.
    for x in SILO_X:
        for s in SIGNS:
            y = s * 0.48
            w.beam("Carbon", (x, y, 4.28), (x, y, 4.615), 0.205, sides=12)
            w.beam("Brass", (x, y, 4.575), (x, y, 4.71), 0.23, sides=12)
            w.beam("Carbon", (x, y, 4.70), (x, y, 4.735), 0.175, sides=12)
            w.beam("Ember", (x, y, 4.725), (x, y, 4.75), 0.115, sides=12)
            w.beam("Core", (x, y, 4.745), (x, y, 4.765), 0.053, sides=10)
            for a in (0, 90, 180, 270):
                box("Carbon", (x + 0.225 * cos(radians(a)), y + 0.225 * sin(radians(a)), 4.685),
                    (0.06, 0.06, 0.09) if a in (0, 180) else (0.06, 0.06, 0.09), 0.02)

    # Central seam cover and deck cross-spines.
    box("Carbon", (-2.49, 0, 4.63), (2.15, 0.15, 0.09), 0.035)
    box("Brass", (-2.49, 0, 4.69), (1.76, 0.055, 0.06), 0.02)
    for x in (-1.62, -2.12, -2.58, -3.05, -3.45):
        box("Brass", (x, 0, 4.615), (0.085, 1.71, 0.075), 0.024, rot=(0, -2, 0))

    # Rear exhaust block and raised tail crest.
    box("Carbon", (-4.10, 0, 3.24), (0.32, 1.30, 0.76), 0.085)
    for y in (-0.40, 0.0, 0.40):
        w.loft_x("Brass", [(-4.31, y, 3.24, 0.175, 0.175), (-4.23, y, 3.24, 0.175, 0.175)], sides=12)
        w.loft_x("Ember", [(-4.335, y, 3.24, 0.112, 0.112), (-4.305, y, 3.24, 0.112, 0.112)], sides=12)
    taper("Plate", (-3.78, 0, 4.04), (-4.36, 0, 3.74), 0.27, 0.10, 6)
    taper("Brass", (-3.92, 0, 4.34), (-4.58, 0, 3.88), 0.105, 0.024, 6)
    taper("Carbon", (-3.84, 0, 4.24), (-4.28, 0, 3.98), 0.075, 0.035, 6)

    # Brass ring marks on the flanks, readable as "loaded" even when hatches are closed.
    for s in SIGNS:
        box("Brass", (-2.36, s * 1.40, 3.60), (0.30, 0.08, 0.13), 0.03, rot=(-s * 30, 0, 0))
        box("Ember", (-2.36, s * 1.435, 3.60), (0.21, 0.03, 0.05), 0.012, rot=(-s * 30, 0, 0))
    return w.part.complete()


def build_hatch(side):
    name = "HatchL" if side > 0 else "HatchR"
    w.part = w.Assembly(name)
    box("Plate", (-2.53, side * 0.54, 4.84), (2.12, 0.93, 0.16), 0.055, rot=(0, -2, 0))
    box("PlateDark", (-2.53, side * 0.54, 4.932), (1.55, 0.60, 0.055), 0.022, rot=(0, -2, 0))
    box("Brass", (-2.53, side * 0.945, 4.865), (2.04, 0.08, 0.115), 0.03, rot=(0, -2, 0))
    box("Carbon", (-2.53, side * 0.115, 4.872), (1.78, 0.085, 0.105), 0.028, rot=(0, -2, 0))
    box("Ember", (-2.53, side * 0.072, 4.885), (1.18, 0.03, 0.036), 0.012, rot=(0, -2, 0))
    for x in (-3.27, -2.53, -1.80):
        box("Brass", (x, side * 0.54, 4.975), (0.07, 0.48, 0.036), 0.016, rot=(0, -2, 0))
        box("Brass", (x, side * 1.025, 4.735), (0.22, 0.20, 0.22), 0.06)
    w.beam("Brass", (-3.55, side * 1.035, 4.735), (-1.52, side * 1.035, 4.735), 0.085, sides=10)
    return w.part.complete()


# ---------------------------------------------------------------- legs
def build_leg(name, hip, knee, foot, side, armor_mat):
    w.part = w.Assembly(name)
    H, K, F = Vector(hip), Vector(knee), Vector(foot)
    HK = K - H
    KF = F - K
    # Hip collar + shoulder pauldron.
    taper("Brass", H, H + HK.normalized() * 0.24, 0.40, 0.37, 10)
    taper("Armor", H + HK.normalized() * 0.16, H.lerp(K, 0.28), 0.36, 0.30, 8)
    box("Plate", H.lerp(K, 0.27) + Vector((0, 0, 0.17)), (0.67, 0.69, 0.34), 0.085, rot=(0, 0, 16 * side))

    # Upper arm: dark core, faceted bone sleeve, brass compression rings.
    taper(armor_mat, H.lerp(K, 0.25), H.lerp(K, 0.80), 0.30, 0.235, 6)
    taper("Carbon", H.lerp(K, 0.70), H.lerp(K, 1.03), 0.195, 0.18, 8)
    taper("Brass", H.lerp(K, 0.215), H.lerp(K, 0.29), 0.325, 0.315, 6)
    taper("Brass", H.lerp(K, 0.76), H.lerp(K, 0.84), 0.26, 0.245, 6)
    taper("PlateDark", H.lerp(K, 0.31) + Vector((0, 0, 0.205)), H.lerp(K, 0.72) + Vector((0, 0, 0.16)), 0.08, 0.06, 6)
    # Hydraulic strut below the upper arm.
    pa = H.lerp(K, 0.33) + Vector((0, 0, -0.25))
    pb = H.lerp(K, 0.92) + Vector((0, 0, -0.20))
    taper("Alloy", pa, pb, 0.047, 0.038, 8)
    taper("Carbon", pa, pa.lerp(pb, 0.46), 0.066, 0.066, 8)
    taper("Brass", pa.lerp(pb, 0.43), pa.lerp(pb, 0.50), 0.075, 0.075, 8)

    # Faceted knee knuckle with an ember sensor eye.
    box("Brass", K, (0.62, 0.59, 0.54), 0.145)
    box("Plate", K + Vector((0, 0, 0.305)), (0.67, 0.62, 0.24), 0.072, rot=(0, 0, 8))
    box("Carbon", K + Vector((0.02, side * 0.30, -0.03)), (0.38, 0.045, 0.15), 0.02)
    box("Ember", K + Vector((0.02, side * 0.327, -0.03)), (0.25, 0.03, 0.075), 0.012)
    box("Brass", K + Vector((-0.03, 0, 0.44)), (0.23, 0.30, 0.09), 0.03, rot=(0, 0, 8))

    # Lower leg: long blade shin around a dark structural spine.
    taper("Carbon", K.lerp(F, 0.04), K.lerp(F, 0.97), 0.21, 0.105, 8)
    taper(armor_mat, K.lerp(F, 0.10), K.lerp(F, 0.44), 0.315, 0.25, 6)
    taper("PlateDark", K.lerp(F, 0.40), K.lerp(F, 0.69), 0.225, 0.155, 6)
    taper("Brass", K.lerp(F, 0.085), K.lerp(F, 0.13), 0.345, 0.325, 6)
    taper("Brass", K.lerp(F, 0.66), K.lerp(F, 0.72), 0.172, 0.155, 8)
    # Bright blade ridge along the outer/lower edge.
    out = Vector((0, side, 0))
    taper("Alloy", K.lerp(F, 0.23) + out * 0.175, K.lerp(F, 0.84) + out * 0.075, 0.075, 0.034, 6)
    taper("Brass", K.lerp(F, 0.19) + out * 0.19, K.lerp(F, 0.26) + out * 0.17, 0.087, 0.08, 6)
    # Piston on the inner shin face.
    taper("Alloy", K.lerp(F, 0.18) + Vector((0.16, 0, 0.10)), K.lerp(F, 0.63) + Vector((0.09, 0, 0.08)), 0.041, 0.033, 8)
    taper("Carbon", K.lerp(F, 0.16) + Vector((0.16, 0, 0.10)), K.lerp(F, 0.34) + Vector((0.13, 0, 0.09)), 0.058, 0.058, 8)
    # Needle foot and side talon.
    taper("Alloy", K.lerp(F, 0.80), F, 0.125, 0.021, 6)
    taper("PlateDark", K.lerp(F, 0.78) + out * 0.09, K.lerp(F, 0.96) + out * 0.22, 0.075, 0.025, 5)
    return w.part.complete()


# ---------------------------------------------------------------- cheap projectile/ring meshes
def build_missile():
    w.part = w.Assembly("Missile")
    w.loft_x("Armor", [(-0.72, 0, 0, 0.12, 0.12), (-0.45, 0, 0, 0.155, 0.155),
                       (0.35, 0, 0, 0.155, 0.155), (0.65, 0, 0, 0.115, 0.115),
                       (0.92, 0, 0, 0.018, 0.018)], sides=12)
    w.loft_x("Plate", [(0.33, 0, 0, 0.17, 0.17), (0.55, 0, 0, 0.15, 0.15)], sides=12)
    w.loft_x("Brass", [(-0.51, 0, 0, 0.17, 0.17), (-0.40, 0, 0, 0.17, 0.17)], sides=12)
    w.loft_x("Brass", [(-0.83, 0, 0, 0.105, 0.105), (-0.72, 0, 0, 0.135, 0.135)], sides=12)
    w.loft_x("Ember", [(-0.855, 0, 0, 0.086, 0.086), (-0.835, 0, 0, 0.09, 0.09)], sides=12)
    for a in (0, 90, 180, 270):
        ang = radians(a)
        box("PlateDark", (-0.58, 0.205 * cos(ang), 0.205 * sin(ang)), (0.34, 0.25, 0.036), 0.016, rot=(a, 0, 0))
    box("Carbon", (-0.2, 0, 0.15), (0.56, 0.12, 0.055), 0.02)
    return w.part.complete()


def build_marker_ring():
    w.part = w.Assembly("MarkerRing")
    annulus("Hazard", 0, 0, 0.03, 0.94, 1.0, 0.055, 72)
    annulus("Brass", 0, 0, 0.03, 0.865, 0.888, 0.035, 64)
    annulus("Hazard", 0, 0, 0.03, 0.57, 0.59, 0.035, 56)
    for i in range(8):
        ang = tau * i / 8
        long = i % 2 == 0
        box("Hazard", (0.772 * cos(ang), 0.772 * sin(ang), 0.035),
            (0.20 if long else 0.09, 0.028 if long else 0.028, 0.03), 0.010, rot=(0, 0, i * 45))
    for i in range(4):
        ang = tau * i / 4
        box("Hazard", (0.42 * cos(ang), 0.42 * sin(ang), 0.035), (0.09, 0.028, 0.03), 0.01, rot=(0, 0, i * 45 + 45))
    return w.part.complete()


# ---------------------------------------------------------------- studio presentation
def studio_material(name, color, metallic=0.0, roughness=0.5):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Metallic"].default_value = metallic
    b.inputs["Roughness"].default_value = roughness
    return m


def setup_studio():
    scene = bpy.context.scene
    # Projectile and HUD marker meshes were exported above; keep them out of the hero render.
    for hidden_name in ("Missile", "MarkerRing"):
        ob = bpy.data.objects.get(hidden_name)
        if ob:
            ob.hide_render = True
            ob.hide_set(True)
    # Dark matte deck with a thin brass inlay, strictly for the preview render.
    deck = studio_material("Studio_Deck", (0.018, 0.022, 0.028), 0.15, 0.52)
    inlay = studio_material("Studio_Inlay", (0.30, 0.16, 0.045), 0.75, 0.34)
    mesh = bpy.data.meshes.new("Studio Floor")
    mesh.from_pydata([(-30, -30, 0), (30, -30, 0), (30, 30, 0), (-30, 30, 0)], [], [(0, 1, 2, 3)])
    mesh.materials.append(deck)
    floor = bpy.data.objects.new("Studio Floor", mesh)
    scene.collection.objects.link(floor)

    for radius, width in ((5.6, 0.075), (4.35, 0.035), (2.9, 0.028)):
        w.part = w.Assembly("Studio Ring")
        annulus("Hazard", 0, 0, 0.015, radius - width / 2, radius + width / 2, 0.032, 96)
        ring = w.part.complete()
        ring.data.materials.clear()
        ring.data.materials.append(inlay)
        for p in ring.data.polygons:
            p.material_index = 0

    world = bpy.data.worlds.new("Queen Studio")
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs[0].default_value = (0.008, 0.011, 0.017, 1)
    bg.inputs[1].default_value = 0.7
    scene.world = world

    def area(name, pos, energy, color, size):
        data = bpy.data.lights.new(name, "AREA")
        data.energy = energy
        data.color = color
        data.shape = "DISK"
        data.size = size
        ob = bpy.data.objects.new(name, data)
        scene.collection.objects.link(ob)
        ob.location = pos
        ob.rotation_euler = (Vector((0, 0, 2.6)) - Vector(pos)).to_track_quat("-Z", "Y").to_euler()
        return ob

    area("Key | warm softbox", (7.5, -6.5, 10.5), 3000, (1.0, 0.82, 0.64), 6.0)
    area("Fill | cool softbox", (2.5, 10.0, 6.0), 1400, (0.45, 0.66, 1.0), 7.0)
    area("Rim | ember edge", (-8.0, -3.0, 7.0), 2300, (1.0, 0.42, 0.20), 4.5)
    area("Front | low bounce", (9.0, 3.5, 2.0), 480, (0.62, 0.72, 1.0), 5.0)

    cam_data = bpy.data.cameras.new("Queen Camera")
    cam_data.lens = 46
    cam_data.sensor_width = 36
    cam_data.clip_start = 0.1
    cam_data.clip_end = 200
    cam = bpy.data.objects.new("Queen Camera", cam_data)
    scene.collection.objects.link(cam)
    cam.location = (13.0, -15.5, 8.2)
    target = Vector((0.10, 0.0, 2.45))
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam

    scene.render.engine = "CYCLES"
    scene.cycles.samples = 28
    scene.cycles.use_denoising = True
    scene.cycles.device = "CPU"
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 800
    scene.render.resolution_percentage = 100
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.render.image_settings.file_format = "PNG"
    scene.render.filepath = str(ART / "queen_preview.png")


def main():
    do_render = "--no-render" not in sys.argv
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    w.load_palette()
    w.reset_scene()
    load_materials()
    OUT.mkdir(parents=True, exist_ok=True)
    ART.mkdir(parents=True, exist_ok=True)

    parts = {}
    pivots = {
        "Head": (2.00, 0.0, 2.75),
        "Abdomen": (-1.35, 0.0, 3.70),
        "HatchL": (-2.53, 1.035, 4.735),
        "HatchR": (-2.53, -1.035, 4.735),
    }
    parts["Body"] = build_body()
    parts["Carapace"] = build_carapace()
    parts["Head"] = build_head()
    parts["Abdomen"] = build_abdomen()
    parts["HatchL"] = build_hatch(1)
    parts["HatchR"] = build_hatch(-1)
    for leg_id, (hip, knee, foot, armor_mat) in LEGS.items():
        parts[leg_id] = build_leg(leg_id, hip, knee, foot, 1 if hip[1] > 0 else -1, armor_mat)
        pivots[leg_id] = hip
    parts["Missile"] = build_missile()
    parts["MarkerRing"] = build_marker_ring()

    bpy.context.view_layer.update()
    report = {
        "asset": "Queen",
        "convention": "Blender metres (+X fwd, +Y left, +Z up) -> UE cm (+X fwd, +Z up, Y = -Y). "
                      "Part geometry is exported in assembly space at identity transforms.",
        "pivots_ue_cm": {k: ue_cm(v) for k, v in pivots.items()},
        "anchors_ue_cm": {
            "Core": ue_cm((3.42, 0.0, 2.72)),
            "LaserMuzzle": ue_cm((3.60, 0.0, 2.08)),
            "StompCenter": ue_cm((0.75, 0.0, 0.0)),
            "MissileSilo0": ue_cm((SILO_X[0], 0.48, 4.76)),
            "MissileSilo1": ue_cm((SILO_X[0], -0.48, 4.76)),
        },
        "silo_x_ue_cm": [round(x * 100, 2) for x in SILO_X],
        "silo_y_ue_cm": [-48.0, 48.0],
        "silo_z_ue_cm": 476.0,
        "parts": {},
    }

    total_tris = 0
    all_lo = Vector((1e9, 1e9, 1e9))
    all_hi = Vector((-1e9, -1e9, -1e9))
    for name, obj in parts.items():
        lo, hi = w.bounds_of(obj)
        tris = len(obj.data.loop_triangles)
        used = sorted({obj.data.materials[p.material_index].name for p in obj.data.polygons})
        fbx_name = f"SM_Queen_{name}.fbx"
        report["parts"][name] = {
            "fbx": fbx_name,
            "triangles": tris,
            "bounds_blender_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]},
            "bounds_ue_cm_expected": {"min": ue_cm((lo.x, hi.y, lo.z)), "max": ue_cm((hi.x, lo.y, hi.z))},
            "materials": used,
        }
        w.export_fbx(obj, OUT / fbx_name)
        total_tris += tris
        if name not in ("Missile", "MarkerRing"):
            all_lo = Vector((min(all_lo.x, lo.x), min(all_lo.y, lo.y), min(all_lo.z, lo.z)))
            all_hi = Vector((max(all_hi.x, hi.x), max(all_hi.y, hi.y), max(all_hi.z, hi.z)))
        print(f"[queen] {name}: {tris} tris, {len(used)} materials")

    report["total_triangles"] = total_tris
    report["bounds_blender_m"] = {"min": [round(v, 3) for v in all_lo], "max": [round(v, 3) for v in all_hi]}
    report["overall_size_m"] = [round(all_hi.x - all_lo.x, 3), round(all_hi.y - all_lo.y, 3), round(all_hi.z - all_lo.z, 3)]
    assert 5_000 < total_tris < 90_000, total_tris
    assert 7.5 < report["overall_size_m"][0] < 10.5
    assert 8.5 < report["overall_size_m"][1] < 11.0
    assert 4.5 < report["overall_size_m"][2] < 6.0
    (OUT / "report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"[queen] PASS total_tris={total_tris} size_m={report['overall_size_m']}")

    setup_studio()
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(ART / "Queen_Source.blend"), compress=True)
    if do_render:
        bpy.ops.render.render(write_still=True)
        print(f"[queen] rendered {bpy.context.scene.render.filepath}")
    print("[queen] ALL PASS")


if __name__ == "__main__":
    main()
