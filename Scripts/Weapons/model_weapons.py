"""Blender batch build for EbbingRainbow weapons.

    blender --background --factory-startup --python Scripts/Weapons/model_weapons.py -- [--only Caldera_Fault] [--render]

Reads Art/Weapons/Recipes/<WeaponId>.json + Art/Weapons/weapon_palette.json.
Writes Saved/Weapons/<WeaponId>/{SM_*.fbx, anchors.json, report.json}
and editable sources Art/Weapons/Sources/<WeaponId>.blend.

Coordinates (Blender, metres): +X muzzle, +Z up, +Y gun-left, origin at the
right grip point. UE import is verified by import_weapons.py; the contract
there is +X forward, +Z up, centimetres, Y mirrored.
"""
from __future__ import annotations

import json
import random
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / "Common"),
                str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
import weapon_lib as w

RECIPES = PROJECT_ROOT / "Art/Weapons/Recipes"
SOURCES = PROJECT_ROOT / "Art/Weapons/Sources"
OUT_ROOT = PROJECT_ROOT / "Saved/Weapons"
SIGNS = (-1, 1)


# ---------------------------------------------------------------- helpers
def rect_loft(mat, stations, cut=0.007, steps=1):
    """stations: (x, cy, cz, width_y, height_z) chamfered-rect rings along X."""
    part = w.part
    part.loft(mat, [[Vector((x, cy + y, cz + z)) for y, z in w.profile(wd, ht, cut, steps)]
                    for (x, cy, cz, wd, ht) in stations])


def screw(mat, x, y, z, r=0.0032):
    w.beam(mat, (x, y - 0.0025, z), (x, y + 0.0025, z), r, sides=10)


def grip_spine(steep=False):
    if steep:   # pistol rake
        return [(0.022, 0, 0.030), (0.010, 0, -0.012), (-0.002, 0, -0.055), (-0.012, 0, -0.095)]
    return [(0.024, 0, 0.052), (0.014, 0, 0.010), (0.004, 0, -0.035),
            (-0.008, 0, -0.078), (-0.018, 0, -0.112)]


def _spine_x_at(spine, z):
    pts = sorted(spine, key=lambda p: -p[2])
    for a, b in zip(pts, pts[1:]):
        if a[2] >= z >= b[2]:
            f = 0.0 if a[2] == b[2] else (a[2] - z) / (a[2] - b[2])
            return a[0] + (b[0] - a[0]) * f
    return pts[-1][0]


def build_grip(r, steep=False):
    pal = r["palette"]
    spine = grip_spine(steep)
    w.prism_path(pal["grip"], spine, 0.034, 0.050, cut=0.010, corner_steps=2)
    # finger grooves: three dark bands seated on the grip's front flat only
    for z in (-0.042, -0.066, -0.090):
        x = _spine_x_at(spine, z) + 0.0242
        w.box("Seal", (x, 0, z), (0.0035, 0.013, 0.009), cut=0.001, rot=(0, -13, 0))
    if not steep:
        # palm swell at the back of the grip base (long guns only)
        w.box(pal["grip"], (-0.026, 0, -0.088), (0.022, 0.034, 0.045), cut=0.008, rot=(0, -13, 0))
    else:
        pass  # pistol grip keeps a clean backstrap; detail comes from the grooves


def trigger_group(r, x0, x1, zbot, top_z):
    w.box("Seal", ((x0 + x1) / 2, 0, zbot), (x1 - x0, 0.009, 0.011), cut=0.003)
    w.beam("Seal", (x1 - 0.003, 0, zbot + 0.004), (x1 + 0.002, 0, top_z), 0.0052, sides=8)
    w.prism_path("Seal", [(x0 + 0.014, 0, 0.014), (x0 + 0.020, 0, -0.016), (x0 + 0.026, 0, -0.032)],
                 0.008, 0.010, cut=0.002)


def build_cell(r, seat, rake_deg, length, width=0.032, depth=0.058):
    """Curved energy-cell magazine. Returns (pivot, axis_blender). Part of current assembly."""
    pal = r["palette"]
    a = w.radians(rake_deg)
    d = Vector((w.sin(a), 0, -w.cos(a)))
    t = [0.0, 0.30, 0.62, 0.88, 1.0]
    pts = [Vector(seat) + d * (length * f) for f in t]
    w.prism_path(pal["cell"], pts, width, depth, cut=0.006, corner_steps=2)
    mid = Vector(seat) + d * (length * 0.48)
    for s in SIGNS:  # glow window strip on both flanks, long axis along the cell
        w.box(pal["glow"], (mid.x, s * (width / 2 + 0.0012), mid.z),
              (length * 0.46, 0.0025, 0.012), cut=0.001, rot=(0, 90 - rake_deg, 0))
    base_c = Vector(seat) + d * (length + 0.004)
    w.box(pal["accent"], (base_c.x, 0, base_c.z), (depth + 0.010, width + 0.010, 0.020),
          cut=0.004, rot=(0, -rake_deg, 0))
    return Vector(seat), d


def sights(r, rear_x, front_x, sight_z, front_base_z):
    pal = r["palette"]
    body = pal["body"]
    # rear aperture sight
    w.box(body, (rear_x, 0, sight_z - 0.012), (0.022, 0.020, 0.012), cut=0.003)
    for s in SIGNS:
        w.box(body, (rear_x, s * 0.0095, sight_z - 0.001), (0.006, 0.004, 0.018), cut=0.001)
    w.annulus_x(body, rear_x, 0.0035, 0, sight_z, 0.0052, 0.0105, sides=20)
    w.box("DarkGlass", (rear_x + 0.003, 0, sight_z), (0.003, 0.007, 0.007), cut=0.001)
    # front post + ring, post rooted on the barrel/shroud surface
    ph = sight_z - front_base_z
    w.box(body, (front_x, 0, front_base_z + ph / 2), (0.008, 0.006, ph + 0.006), cut=0.001)
    w.annulus_x(body, front_x, 0.0035, 0, sight_z, 0.0068, 0.0110, sides=20)
    w.box(pal["glow"], (front_x + 0.002, 0, sight_z + 0.0095), (0.003, 0.004, 0.003), cut=0.0005)


# ---------------------------------------------------------------- long guns
def build_longgun(r):
    pal = r["palette"]
    body, accent, glow, seal = pal["body"], pal["accent"], pal["glow"], pal["seal"]
    B, br = r["bore_h"], r["barrel_r"]
    L = r["length_m"]
    k = L / 0.98
    muzzle_x = 0.55 * k
    sig = r["signature"]
    anchors = {}

    # ---- Body ------------------------------------------------------
    w.part = w.Assembly("Body")
    rect_loft(body, [(-0.185 * k, 0, B - 0.014, 0.046, 0.062),
                     (-0.100 * k, 0, B - 0.010, 0.052, 0.082),
                     (0.080 * k, 0, B - 0.012, 0.052, 0.084),
                     (0.200 * k, 0, B - 0.014, 0.050, 0.078),
                     (0.270 * k, 0, B - 0.016, 0.046, 0.066)], cut=0.008, steps=3)
    # magwell housing under the receiver + stiffening ribs
    w.box(body, (0.135 * k, 0, B - 0.056), (0.078 * k, 0.040, 0.036), cut=0.006)
    for s in SIGNS:
        for rx in (0.112, 0.158):
            w.box(seal, (rx * k, s * 0.0208, B - 0.056), (0.006, 0.0016, 0.030), cut=0.0005)
    # stock or stub
    if r["stock"]:
        rect_loft(body, [(-0.170 * k, 0, B - 0.016, 0.044, 0.070),
                         (-0.300 * k, 0, B - 0.022, 0.038, 0.078),
                         (-0.420 * k, 0, B - 0.030, 0.034, 0.112)], cut=0.008, steps=3)
        w.box("Rubber", (-0.330 * k, 0, B + 0.022), (0.170 * k, 0.042, 0.018), cut=0.006)
        w.box(seal, (-0.432 * k, 0, B - 0.030), (0.018, 0.046, 0.130), cut=0.005)
    else:  # unfolded skeleton stock (SMG class keeps most of the longgun length)
        rect_loft(body, [(-0.170 * k, 0, B - 0.016, 0.044, 0.068),
                         (-0.370 * k, 0, B - 0.026, 0.036, 0.082)], cut=0.008, steps=3)
        w.box(seal, (-0.378 * k, 0, B - 0.026), (0.016, 0.046, 0.100), cut=0.005)
        for s in SIGNS:  # lightening slots
            for lx in (0.240, 0.320):
                w.box(seal, (-lx * k, s * 0.0205, B - 0.026), (0.055 * k, 0.002, 0.020), cut=0.001)
    # handguard / forend
    rect_loft(body, [(0.160 * k, 0, B - 0.018, 0.052, 0.070),
                     (0.300 * k, 0, B - 0.020, 0.056, 0.074),
                     (0.400 * k, 0, B - 0.022, 0.050, 0.068),
                     (0.455 * k, 0, B - 0.024, 0.044, 0.058)], cut=0.008, steps=3)
    # handguard cooling slots (dark insets, both flanks)
    for s in SIGNS:
        for i in range(4):
            w.box(seal, ((0.24 + i * 0.045) * k, s * 0.0285, B - 0.018),
                  (0.026 * k, 0.002, 0.030), cut=0.001)
    # round shroud sleeve over the barrel root + machined bands
    w.loft_x(body, [(0.240 * k, 0, B, br + 0.014, br + 0.014),
                    (0.340 * k, 0, B, br + 0.017, br + 0.017),
                    (0.420 * k, 0, B, br + 0.015, br + 0.015)], sides=24)
    for bx in (0.275, 0.340, 0.405):
        w.torus_x(accent, bx * k, 0, B, br + 0.0185, 0.0026, sides=32, tube_sides=8)
    # barrel
    forked = sig == "split_plates"
    barrel_end = muzzle_x - 0.070 if forked else muzzle_x - 0.058
    w.barrel_x("Alloy", 0.300 * k, barrel_end, 0, B, br, sides=28)
    if forked:
        # open-centre fork: two prongs, gold inner faces, bridge block
        w.box(body, (muzzle_x - 0.088, 0, B), (0.024, 0.048, 0.036), cut=0.004)
        for s in SIGNS:
            w.box(body, (muzzle_x - 0.040, s * 0.0175, B), (0.082, 0.012, 0.034), cut=0.004)
            w.box(accent, (muzzle_x - 0.040, s * 0.0108, B), (0.082, 0.002, 0.026), cut=0.001)
        w.barrel_x(seal, barrel_end - 0.004, barrel_end, 0, B, br * 0.55, sides=16)
    else:
        w.barrel_x(body, muzzle_x - 0.058, muzzle_x, 0, B, br + 0.0055, sides=24)
        for i in range(6):  # brake slots (thin radially, wide tangentially)
            a = w.tau * i / 6 + 0.26
            w.box(seal, (muzzle_x - 0.029, (br + 0.0058) * w.cos(a), B + (br + 0.0058) * w.sin(a)),
                  (0.030, 0.0022, 0.010), cut=0.0008, rot=(w.degrees(a), 0, 0))
        w.annulus_x(seal, muzzle_x - 0.001, 0.004, 0, B, br * 0.55, br + 0.0055, sides=20)
    # gold arc rail under the Fault plates / ribbed shroud bands (others)
    if forked:
        for gx in (0.26, 0.36, 0.46):
            w.torus_x(accent, gx * k, 0, B, br + 0.021, 0.0030, sides=36, tube_sides=8)
    # grip + trigger
    build_grip(r)
    trigger_group(r, 0.020 * k, 0.104 * k, -0.048, B - 0.052)
    # side panels, screws, ejection port, selector, charging handle
    for s in SIGNS:
        w.box(pal["side"], (0.020 * k, s * 0.0268, B - 0.014), (0.210 * k, 0.003, 0.048), cut=0.002)
        w.box(accent, (0.020 * k, s * 0.0289, B - 0.014), (0.170 * k, 0.0012, 0.004), cut=0.0005)
        w.box(seal, (-0.060 * k, s * 0.0286, B - 0.014), (0.004, 0.0016, 0.052), cut=0.0005)
        for sx, sz in ((-0.070 * k, B + 0.004), (0.110 * k, B + 0.004), (0.110 * k, B - 0.032), (-0.070 * k, B - 0.032)):
            screw("Steel", sx, s * 0.0284, sz)
    w.box(seal, (0.060 * k, -0.0286, B + 0.008), (0.058 * k, 0.002, 0.016), cut=0.001)   # ejection port (-Y = right)
    w.box("Alloy", (0.060 * k, -0.0292, B + 0.008), (0.040 * k, 0.0012, 0.010), cut=0.0005)
    w.beam("Steel", (-0.030 * k, -0.030, B - 0.020), (-0.030 * k, -0.036, B - 0.020), 0.0042, sides=10)
    w.box("Steel", (-0.024 * k, -0.039, B - 0.026), (0.020, 0.004, 0.006), cut=0.001, rot=(0, -18, 0))
    if sig != "ice_fins":  # Lacuna has its own moving Bolt instead
        w.box("Steel", (-0.125 * k, 0, B + 0.028), (0.020, 0.078, 0.012), cut=0.003)        # charging handle bar
        for s in SIGNS:
            w.beam("Carbon", (-0.125 * k, s * 0.039, B + 0.028), (-0.125 * k, s * 0.052, B + 0.028), 0.0055, sides=10)
    # top rail + datum ticks
    rail_top = B + 0.033
    w.box("Carbon", (0.100 * k, 0, rail_top), (0.300 * k, 0.018, 0.006), cut=0.001)
    n = int(0.28 * k / 0.018)
    for i in range(n):
        w.box("Steel" if i % 5 else accent, (-0.030 * k + i * 0.018, 0, rail_top + 0.004),
              (0.005, 0.020, 0.003), cut=0.0005)
    sight_z = B + 0.056
    front_sight_x = (muzzle_x - 0.062 - 0.038) if sig == "spoke_ring" else muzzle_x - 0.085 * k
    sights(r, -0.055 * k, front_sight_x, sight_z, B + br)
    # support-hand foregrip (skipped where signature hardware owns the flanks)
    if sig not in ("split_plates", "spoke_ring"):
        w.prism_path("Rubber", [(0.290 * k, 0, B - 0.052), (0.305 * k, 0, B - 0.082), (0.318 * k, 0, B - 0.112)],
                     0.030, 0.042, cut=0.008, corner_steps=2)
        anchors["Support_L"] = (0.308 * k, 0, B - 0.092)
    else:
        anchors["Support_L"] = (0.300 * k, 0, B - 0.062)

    parts = {"Body": w.part.complete()}

    # ---- Cell -------------------------------------------------------
    w.part = w.Assembly("Cell")
    if sig == "spoke_ring":
        dx, dz = 0.170 * k, B - 0.088
        w.beam(pal["cell"], (dx, -0.034, dz), (dx, 0.034, dz), 0.042, sides=28)
        for s in SIGNS:
            w.beam(seal, (dx, s * 0.034, dz), (dx, s * 0.039, dz), 0.036, sides=24)
            w.box(glow, (dx, s * 0.0405, dz), (0.020, 0.002, 0.050), cut=0.001)
        w.beam("Steel", (dx, -0.042, dz), (dx, 0.042, dz), 0.009, sides=12)
        w.box(pal["cell"], (dx, 0, B - 0.048), (0.050, 0.034, 0.040), cut=0.005)
        cell_pivot, cell_axis = Vector((dx, 0, B - 0.038)), Vector((0, 0, -1))
    else:
        cell_pivot, cell_axis = build_cell(r, (0.135 * k, 0, B - 0.046),
                                           r["cell"]["rake_deg"], r["cell"]["len"])
    parts["Cell"] = w.part.complete()
    anchors["CellSeat"] = tuple(cell_pivot)

    # ---- signature parts -------------------------------------------
    motions = {"Cell": {"axis_blender": list(cell_axis), "pivot": list(cell_pivot),
                        "kind": "slide",
                        "range_m": 0.055 if sig == "spoke_ring" else r["cell"]["len"] * 0.9}}
    if sig == "split_plates":
        py = br + 0.019  # plate centreline: inner face grazes the shroud (r = br+0.017)
        for name, s in (("Plate_L", 1), ("Plate_R", -1)):
            pal_plate = pal["plate"]
            w.part = w.Assembly(name)
            rect_loft(pal_plate, [(0.200 * k, s * py, B + 0.010, 0.0075, 0.054),
                                  (0.320 * k, s * py, B + 0.008, 0.0075, 0.046),
                                  (0.440 * k, s * py, B + 0.005, 0.0075, 0.038),
                                  (0.495 * k, s * py, B + 0.003, 0.0075, 0.032)], cut=0.003)
            rect_loft(accent, [(0.205 * k, s * py, B + 0.033, 0.0085, 0.005),
                               (0.320 * k, s * py, B + 0.027, 0.0085, 0.005),
                               (0.440 * k, s * py, B + 0.020, 0.0085, 0.005),
                               (0.490 * k, s * py, B + 0.016, 0.0085, 0.005)], cut=0.001)
            w.box(body, (0.192 * k, s * 0.0280, B + 0.002), (0.034, 0.018, 0.032), cut=0.004)
            for gx in (0.270, 0.360, 0.430):  # basalt crack grooves on the outer face
                w.box(seal, (gx * k, s * (py + 0.0042), B + 0.006), (0.005, 0.0016, 0.034), cut=0.0005, rot=(0, 8 * s, 0))
            parts[name] = w.part.complete()
            piv = Vector((0.200 * k, s * py, B + 0.001))
            motions[name] = {"axis_blender": [1, 0, 0], "pivot": list(piv),
                             "kind": "roll_x", "range_deg": 26}
    elif sig == "ice_fins":
        # translucent fins belong to Body finish, but Body is already built:
        # add them as their own static part so the glass slot stays isolated.
        w.part = w.Assembly("Fins")
        for s in SIGNS:  # three separated strata plates per flank, shrinking forward
            for (x0, x1, hh) in ((0.250, 0.315, 0.058), (0.330, 0.395, 0.052), (0.410, 0.465, 0.046)):
                rect_loft("GlassIce", [(x0 * k, s * (br + 0.019), B + 0.006, 0.0045, hh),
                                       (x1 * k, s * (br + 0.019), B + 0.005, 0.0045, hh - 0.004)], cut=0.0015)
                w.box("Steel", ((x0 + x1) / 2 * k, s * (br + 0.019), B + 0.004 + hh / 2 - 0.002),
                      ((x1 - x0) * k, 0.006, 0.0035), cut=0.0008)
        rect_loft("GlassIce", [(0.290 * k, 0, B + br + 0.016, 0.026, 0.0045),
                               (0.440 * k, 0, B + br + 0.014, 0.022, 0.0045)], cut=0.0015)
        for px in (0.330 * k, 0.435 * k):  # posts tying the top fin to the barrel
            w.box("Steel", (px, 0, B + br + 0.007), (0.008, 0.007, 0.020), cut=0.001)
        # meltwater datum ticks along the receiver flanks + tower-stock slit
        for s in SIGNS:
            i = 0
            tx = -0.120 * k
            while tx < 0.240 * k:
                if i % 5 != 4:
                    w.box(glow, (tx, s * 0.0292, B - 0.012), (0.009, 0.0016, 0.0035), cut=0.0005)
                tx += 0.017
                i += 1
            w.box(glow, (-0.300 * k, s * 0.0202, B - 0.018), (0.008, 0.002, 0.058), cut=0.001)
        parts["Fins"] = w.part.complete()
        w.part = w.Assembly("Bolt")
        rect_loft(body, [(-0.185 * k, 0, B + 0.020, 0.030, 0.028),
                         (-0.105 * k, 0, B + 0.020, 0.030, 0.028)], cut=0.006)
        w.beam("Steel", (-0.155 * k, -0.015, B + 0.020), (-0.155 * k, -0.040, B + 0.027), 0.0040, sides=10)
        w.beam("Carbon", (-0.155 * k, -0.040, B + 0.027), (-0.155 * k, -0.052, B + 0.027), 0.0060, sides=12)
        parts["Bolt"] = w.part.complete()
        motions["Bolt"] = {"axis_blender": [1, 0, 0], "pivot": [-0.145 * k, 0, B + 0.020],
                           "kind": "slide", "range_m": 0.035}
    elif sig == "spoke_ring":
        w.part = w.Assembly("Ring")
        fx = muzzle_x - 0.062  # ring station, just ahead of the handguard
        w.torus_x("Alloy", fx, 0, B, 0.056, 0.0072, sides=48, tube_sides=10)
        w.torus_x("Copper", fx - 0.011, 0, B, 0.0485, 0.0028, sides=48, tube_sides=8)
        w.barrel_x("Alloy", fx - 0.017, fx + 0.017, 0, B, br + 0.009, sides=20)
        for i in range(6):
            a = w.radians(15 + 60 * i)
            p1 = (fx, (br + 0.010) * w.cos(a), B + (br + 0.010) * w.sin(a))
            p2 = (fx, 0.052 * w.cos(a), B + 0.052 * w.sin(a))
            w.beam("Alloy", p1, p2, 0.0034, sides=8)
        for i in range(24):
            a = w.tau * i / 24
            long_tick = i % 6 == 0
            w.box("Steel", (fx, 0.0645 * w.cos(a), B + 0.0645 * w.sin(a)),
                  (0.011 if long_tick else 0.006, 0.0032, 0.0045), cut=0.0006,
                  rot=(w.degrees(a), 0, 0))
        parts["Ring"] = w.part.complete()
    elif sig == "echo_frames":
        def frame(fx, half, bar, mat):
            d = 0.016
            w.box(mat, (fx, 0, B + half - bar / 2), (d, 2 * half, bar), cut=0.003)
            w.box(mat, (fx, 0, B - half + bar / 2), (d, 2 * half, bar), cut=0.003)
            for s in SIGNS:
                w.box(mat, (fx, s * (half - bar / 2), B), (d, bar, 2 * half - 2 * bar), cut=0.003)
            w.barrel_x(mat, fx - 0.011, fx + 0.011, 0, B, br + 0.013, sides=20)  # hub on the barrel
            for sa in (1, -1):
                for sz in (1, -1):
                    w.beam("Steel", (fx, sa * (half - 0.012) * 0.7071, B + sz * (half - 0.012) * 0.7071),
                           (fx, sa * (br + 0.013) * 0.7071, B + sz * (br + 0.013) * 0.7071), 0.0032, sides=8)
        w.part = w.Assembly("Frames")  # static inner frames + stock relief
        frame(0.355 * k, 0.082, 0.014, body)
        frame(0.420 * k, 0.074, 0.013, pal["plate"])
        w.box(glow, (0.300 * k, 0, B + br + 0.0185), (0.170 * k, 0.007, 0.0025), cut=0.0008)  # iris strip on shroud
        for s in SIGNS:  # nested-square relief on the stock flanks
            for sq in (0.055, 0.040, 0.025):
                cx, cz = -0.300 * k, B - 0.022
                yy = s * (0.0195)
                w.box("Steel", (cx, yy, cz + sq / 2), (sq, 0.002, 0.004), cut=0.0006)
                w.box("Steel", (cx, yy, cz - sq / 2), (sq, 0.002, 0.004), cut=0.0006)
                w.box("Steel", (cx - sq / 2, yy, cz), (0.004, 0.002, sq), cut=0.0006)
                w.box("Steel", (cx + sq / 2, yy, cz), (0.004, 0.002, sq), cut=0.0006)
        parts["Frames"] = w.part.complete()
        w.part = w.Assembly("FrameOuter")
        frame(0.485 * k, 0.066, 0.013, body)
        w.box(glow, (0.485 * k, 0, B + 0.058), (0.017, 0.030, 0.003), cut=0.0008)
        parts["FrameOuter"] = w.part.complete()
        motions["FrameOuter"] = {"axis_blender": [1, 0, 0], "pivot": [0.485 * k, 0, B],
                                 "kind": "slide", "range_m": 0.030}
    anchors.update({
        "Grip_R": (0.004, 0, -0.010),
        "Muzzle": (muzzle_x, 0, B),
        "Sight": (front_sight_x, 0, B + 0.056),
    })
    return parts, anchors, motions


# ---------------------------------------------------------------- pistols
def build_pistol(r):
    pal = r["palette"]
    body, accent, glow, seal = pal["body"], pal["accent"], pal["glow"], pal["seal"]
    B, br = r["bore_h"], r["barrel_r"]
    muzzle_x = 0.183
    anchors = {"Grip_R": (0.004, 0, -0.010), "Muzzle": (muzzle_x, 0, B), "Sight": (0.150, 0, B + 0.030),
               "Support_L": (0.055, 0, B - 0.052)}

    w.part = w.Assembly("Body")
    rect_loft(body, [(-0.032, 0, B - 0.006, 0.034, 0.052),
                     (0.060, 0, B - 0.008, 0.036, 0.056),
                     (0.122, 0, B - 0.010, 0.034, 0.050)], cut=0.006, steps=3)
    build_grip(r, steep=True)
    trigger_group(r, 0.020, 0.088, -0.042, B - 0.034)
    for s in SIGNS:
        w.box(seal, (0.045, s * 0.0188, B - 0.022), (0.070, 0.002, 0.012), cut=0.001)
        screw("Steel", -0.012, s * 0.0185, B - 0.014, r=0.0028)
        screw("Steel", 0.100, s * 0.0185, B - 0.014, r=0.0028)
    w.beam(accent, (-0.020, -0.020, B - 0.004), (-0.020, -0.027, B - 0.004), 0.004, sides=10)  # slide stop
    parts = {"Body": w.part.complete()}

    # Slide (moving)
    w.part = w.Assembly("Slide")
    rect_loft(body, [(-0.062, 0, B + 0.004, 0.037, 0.036),
                     (0.060, 0, B + 0.004, 0.038, 0.038),
                     (0.158, 0, B + 0.002, 0.035, 0.034)], cut=0.006, steps=3)
    w.box(pal["plate"], (0.045, 0, B + 0.0245), (0.170, 0.016, 0.005), cut=0.001)  # top rib
    for i in range(5):  # rear serrations
        w.box(seal, (-0.048 + i * 0.009, 0, B + 0.020), (0.004, 0.040, 0.004), cut=0.0008, rot=(0, 20, 0))
    for s in SIGNS:     # sluice-gate light slits + slide seam line
        for gx in (0.082, 0.100, 0.118):
            w.box(glow, (gx, s * 0.0198, B + 0.002), (0.007, 0.0025, 0.022), cut=0.001)
        w.box(seal, (0.030, s * 0.0193, B - 0.011), (0.130, 0.0016, 0.004), cut=0.0005)
    w.box(body, (0.150, 0, B + 0.0245), (0.010, 0.020, 0.012), cut=0.002)           # front sight post
    w.box(body, (-0.056, 0, B + 0.0245), (0.010, 0.022, 0.012), cut=0.002)          # rear sight
    w.box(seal, (-0.056, 0, B + 0.030), (0.012, 0.008, 0.005), cut=0.001)           # rear notch shadow
    w.barrel_x("Alloy", 0.130, muzzle_x, 0, B, br, sides=20)
    w.annulus_x(seal, muzzle_x - 0.001, 0.004, 0, B, br * 0.5, br + 0.002, sides=16)
    parts["Slide"] = w.part.complete()

    # Cell: magazine fully nested inside the grip; only the baseplate shows
    w.part = w.Assembly("Cell")
    pts = [(0.008, 0, -0.016), (-0.001, 0, -0.050), (-0.009, 0, -0.088)]
    w.prism_path(pal["cell"], pts, 0.030, 0.044, cut=0.005, corner_steps=2)
    w.box(accent, (-0.010, 0, -0.100), (0.052, 0.038, 0.014), cut=0.003, rot=(0, -13, 0))
    cell_pivot = Vector((0.008, 0, -0.016))
    cell_axis = Vector((pts[-1][0] - pts[0][0], 0, pts[-1][2] - pts[0][2])).normalized()
    parts["Cell"] = w.part.complete()
    anchors["CellSeat"] = tuple(cell_pivot)
    motions = {"Slide": {"axis_blender": [1, 0, 0], "pivot": [0.0, 0, B], "kind": "slide", "range_m": 0.028},
               "Cell": {"axis_blender": list(cell_axis), "pivot": list(cell_pivot),
                        "kind": "slide", "range_m": 0.070}}
    return parts, anchors, motions


# ---------------------------------------------------------------- outputs
def ue_cm(p):
    """Blender metres (+Y = gun left) -> UE centimetres (+X fwd, +Z up, Y mirrored)."""
    return [round(p[0] * 100, 2), round(-p[1] * 100, 2), round(p[2] * 100, 2)]


def build_weapon(recipe, do_render=False):
    random.seed(recipe.get("seed", 1))
    reliquary = recipe["template"] == "reliquary"
    w.reset_scene(RECIPES.parent / "reliquary_palette.json" if reliquary else w.PALETTE_PATH)
    if reliquary:
        from reliquary import build
        parts, anchors, motions = build(recipe, build_grip, trigger_group)
    elif recipe["template"] == "pistol":
        parts, anchors, motions = build_pistol(recipe)
    else:
        parts, anchors, motions = build_longgun(recipe)

    out = OUT_ROOT / recipe["id"]
    out.mkdir(parents=True, exist_ok=True)
    bpy.context.view_layer.update()

    report = {"weapon": recipe["id"], "display": recipe.get("display"), "template": recipe["template"],
              "recipe_length_m": recipe["length_m"], "parts": {}}
    lo_all, hi_all = None, None
    for name, obj in parts.items():
        lo, hi = w.bounds_of(obj)
        lo_all = lo.copy() if lo_all is None else Vector((min(lo_all.x, lo.x), min(lo_all.y, lo.y), min(lo_all.z, lo.z)))
        hi_all = hi.copy() if hi_all is None else Vector((max(hi_all.x, hi.x), max(hi_all.y, hi.y), max(hi_all.z, hi.z)))
        used = sorted({obj.data.materials[p.material_index].name for p in obj.data.polygons})
        report["parts"][name] = {
            "fbx": f"SM_{recipe['id']}_{name}.fbx",
            "triangles": len(obj.data.loop_triangles),
            "bounds_blender_m": {"min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi]},
            "bounds_ue_cm_expected": {"min": ue_cm((lo.x, hi.y, lo.z)), "max": ue_cm((hi.x, lo.y, hi.z))},
            "materials": used,
        }
        w.export_fbx(obj, out / report["parts"][name]["fbx"])

    length = hi_all.x - lo_all.x
    report["overall_length_m"] = round(length, 4)
    report["total_triangles"] = sum(p["triangles"] for p in report["parts"].values())
    if reliquary:
        # Pack the same casting mask for offline material previews after FBX export.
        grain = bpy.data.images.load(str(RECIPES.parent / "T_CastGrain.tga"))
        grain.colorspace_settings.name = "Non-Color"
        grain.pack()
        for material in w.MATERIALS.values():
            nodes, links = material.node_tree.nodes, material.node_tree.links
            shader = nodes.get("Principled BSDF")
            if shader.inputs["Alpha"].default_value < 1:
                continue
            tex = nodes.new("ShaderNodeTexImage")
            tex.image = grain
            tex.location = (-950, 200)
            factor = nodes.new("ShaderNodeMath")
            factor.operation = "MULTIPLY_ADD"
            factor.inputs[1].default_value = .64
            factor.inputs[2].default_value = .68
            factor.location = (-620, 200)
            links.new(tex.outputs[0], factor.inputs[0])
            for idx, key in enumerate(("Base Color", "Roughness")):
                mix = nodes.new("ShaderNodeVectorMath")
                mix.operation = "SCALE"
                value = shader.inputs[key].default_value
                mix.inputs[0].default_value = value[:3] if idx == 0 else (value,)*3
                mix.location = (-300, 240-idx*200)
                links.new(factor.outputs[0], mix.inputs["Scale"])
                links.new(mix.outputs[0], shader.inputs[key])
            bump = nodes.new("ShaderNodeBump")
            bump.location = (-300, -210)
            bump.inputs["Distance"].default_value = .00012
            links.new(tex.outputs[0], bump.inputs["Height"])
            links.new(bump.outputs[0], shader.inputs["Normal"])
    assert abs(length - recipe["length_m"]) < 0.06 * recipe["length_m"], \
        f"{recipe['id']}: length {length:.3f} vs recipe {recipe['length_m']}"
    assert report["parts"]["Body"]["triangles"] <= 30000, "Body tri budget exceeded"
    assert report["total_triangles"] <= 60000, "total tri budget exceeded"

    anchors_ue = {k: ue_cm(v) for k, v in anchors.items()}
    motions_ue = {}
    for name, mo in motions.items():
        ax = mo["axis_blender"]
        motions_ue[name] = {
            "pivot_ue_cm": ue_cm(mo["pivot"]),
            "axis_ue": [round(ax[0], 4), round(-ax[1], 4), round(ax[2], 4)],
            "kind": mo["kind"],
            **({"idle_dps": mo["idle_dps"]} if "idle_dps" in mo else {}),
            **({ "range_deg": mo["range_deg"]} if "range_deg" in mo else {}),
            **({ "range_m": mo["range_m"]} if "range_m" in mo else {}),
        }
    (out / "anchors.json").write_text(json.dumps({
        "weapon": recipe["id"],
        "convention": "UE cm, +X muzzle, +Z up, grip origin; Blender +Y (gun left) maps to UE -Y",
        "anchors_ue_cm": anchors_ue,
        "anchors_blender_m": {k: [round(v, 4) for v in val] for k, val in anchors.items()},
        "moving_parts": motions_ue,
        "note": "Exported geometry is in weapon space with identity object transforms (Skiff pattern). "
                "Rig moving parts in UE with a pivot SceneComponent at pivot_ue_cm and the mesh "
                "component counter-offset by -pivot.",
    }, indent=2, ensure_ascii=False), encoding="utf-8")
    (out / "report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")

    SOURCES.mkdir(parents=True, exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(SOURCES / f"{recipe['id']}.blend"), compress=True)
    print(f"[weapons] {recipe['id']}: PASS length={length:.3f}m tris={report['total_triangles']} "
          f"parts={list(parts)}")
    if do_render:
        render_previews(recipe, parts, lo_all, hi_all, out)
    return report


def render_previews(recipe, parts, lo, hi, out):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.cycles.denoiser = "OPENIMAGEDENOISE"
    scene.cycles.device = "CPU"
    scene.render.resolution_x, scene.render.resolution_y = 960, 540
    world = bpy.data.worlds.new("Studio")
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs[0].default_value = (0.010, 0.011, 0.014, 1)
    bg.inputs[1].default_value = 1.1
    scene.world = world
    for name, direction, power in [("Key", (-0.45, 0.75, 0.60), 7.5),
                                   ("Fill", (0.65, -0.55, -0.35), 2.6),
                                   ("Rim", (0.25, -0.85, 0.75), 4.5)]:
        data = bpy.data.lights.new(name, "SUN")
        data.energy = power
        ob = bpy.data.objects.new(name, data)
        scene.collection.objects.link(ob)
        ob.rotation_euler = Vector(direction).to_track_quat("Z", "Y").to_euler()
    cam_data = bpy.data.cameras.new("Preview")
    cam_data.lens = 42
    cam_data.clip_start, cam_data.clip_end = 0.05, 100
    cam = bpy.data.objects.new("Preview", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    center = (lo + hi) / 2
    span = max(hi.x - lo.x, (hi.z - lo.z) * 1.15, 0.2)
    dist = span * 1.9
    views = {
        "side": center + Vector((0, -dist, span * 0.10)),
        "top": center + Vector((0, -0.001, dist * 0.92)),
        "iso": center + Vector((dist * 0.52, -dist * 0.78, dist * 0.42)),
    }
    prev_dir = out / "preview"
    prev_dir.mkdir(exist_ok=True)
    for vname, pos in views.items():
        cam.location = pos
        cam.rotation_euler = (center - pos).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(prev_dir / f"{recipe['id']}_{vname}.png")
        bpy.ops.render.render(write_still=True)
        print(f"[weapons] rendered {scene.render.filepath}")


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = argv[argv.index("--only") + 1] if "--only" in argv else None
    do_render = "--render" in argv
    recipes = []
    for path in sorted(RECIPES.glob("*.json")):
        r = json.loads(path.read_text(encoding="utf-8"))
        if only is None or r["id"] == only:
            recipes.append(r)
    assert recipes, f"no recipe matched --only {only!r}"
    for r in recipes:
        build_weapon(r, do_render=do_render)
    print(f"[weapons] ALL PASS ({len(recipes)} weapons)")


if __name__ == "__main__":
    main()
