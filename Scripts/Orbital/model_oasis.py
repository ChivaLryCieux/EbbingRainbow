"""Blender background build of the Oasis O'Neill cylinder. Local -X is the intake."""
from math import sin, cos, pi, tau
from pathlib import Path
import sys

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
import model_meridian as m
from model_meridian import (WHITE, PEARL, STEEL, IRON, DARK, TRIM, CELL, STRIP, SIGNAL, CABIN, GLASS,
                            SIGNS, UP, V, arc, band, box, strut, point, barrel)
from oasis_surface import HALF, RADIUS, SECTOR, NX, NA, DA, vertex, angle

SOIL = m.finish("Meadow", .32, 0, .89, .12)
m.materials[SOIL].diffuse_color = (.19, .36, .09, 1)
m.materials[SOIL].node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value = (.19, .36, .09, 1)


def landscape(strip):
    # Closed, varying-thickness earth bed with shared longitudinal and angular edges.
    bed = m.Assembly('Terrain %d' % (strip+1))
    uv = []
    for i in range(NX+1):
        for j in range(NA+1):
            bed.verts.append(V(vertex(strip, i, j)))
            uv.append((i/NX, 1-j/NA))
    # Divide the edge flanges into bays to keep tangents well conditioned.
    n = len(bed.verts)
    stride = 8
    for i in range(0, NX+1, stride):
        for j in range(NA+1):
            bed.verts.append(point(angle(strip, j), RADIUS+5, HALF*(2*i/NX-1)))
            uv.append((i/NX, 1-j/NA))

    def face(mat, *indices):
        bed.faces.append(indices)
        bed.indices.append(mat)

    w = NA+1
    for i in range(NX):
        for j in range(NA):
            k = i*w+j
            face(SOIL, k, k+w, k+w+1)
            face(SOIL, k, k+w+1, k+1)
    for i in range(0, NX, stride):
        back = n+(i//stride)*w
        for j in range(NA):
            b = back+j
            face(IRON, b, b+1, b+w+1, b+w)
        for j in (0, NA):
            b = back+j
            face(DARK, *[k*w+j for k in range(i,i+stride+1)], b+w, b)
    for j in range(NA):
        for end in (0, 1):
            a, b = end*NX*w+j, n+end*(NX//stride)*w+j
            face(DARK, a, a+1, b+1, b)
    bed.complete(uv)


def shell():
    for strip in range(3):
        a = angle(strip, NA/2)
        g = a+SECTOR
        arc(GLASS, g, SECTOR, 0, 450.6, 1760, 1.2, steps=NA)
        # External ribs arch over each light field, with cable stays on every other bay.
        for k in range(-11, 12):
            x = k*80
            arc(DARK, g, SECTOR, x, 452.2, 6, 2, steps=80)
            arc(PEARL, g, SECTOR, x, 455, 3.4, 5, steps=40)
            arc(STEEL, g, SECTOR, x, 466, 3.5, 3, steps=40)
            arc(CABIN, g, SECTOR, x, 450.15, 1.5, .49, steps=80)
            for j in range(40):
                a0 = g+SECTOR*(j/40-.5)
                a1 = a0+SECTOR/40
                strut(WHITE, point(a0, 455 if j%2 else 466, x), point(a1, 466 if j%2 else 455, x), .85)
            if k % 2 == 0:
                for s in SIGNS:
                    strut(STEEL, point(g, 466, x), point(g+s*.19, 467, x+s*70), 1.05)
        for j in range(-3, 4):
            b = g+j*SECTOR/8
            box(IRON, b, 0, 452, 0, 1760, 3.8, 2.4)
            box(STEEL, b, 0, 454, 0, 1760, 1.5, 1.2)
        for s in SIGNS:
            b = a+s*SECTOR/2
            # Flush quartz sill over the land / glass joint.
            arc(PEARL, b, .013, 0, 453, 1760, 6.18, steps=4)
            arc(STRIP, b, .0032, 0, 449.9, 1760, .14, steps=2)
            box(IRON, b, 0, 462, 0, 1762, 20, 29, 6)
            box(WHITE, b, 0, 472, 0, 1760, 6, 20, 2)
            for t in SIGNS:
                box(STEEL, b, 0, 471, t*15, 1770, 7, 4, 1)
            for k in range(22):
                x = -840+80*k
                box(PEARL if k%3 else WHITE, b, x, 477, 0, 71, 6, 21, 2)
                box(DARK, b, x, 480, 0, 56, 2, 11)
                box(CABIN, b, x, 481, 0, 30, 1, 2)
                box(TRIM, b, x-38, 469, 0, 6, 29, 38, 5)
        # Layered ceramic heat shields and recessed black service lanes.
        for j in range(7):
            b = a+(j-3)*SECTOR/7
            for k in range(11):
                x = -800+k*160
                skin = PEARL if (j+k*3)%5 == 0 else WHITE
                arc(skin, b, SECTOR/7-.004, x, 458, 157, 7, 2.5, 10)
                arc(DARK, b, .099, x, 461.6, 136, 1.8, steps=8)
                if (j+2*k)%5 == 0:
                    for p in range(9):
                        arc(TRIM, b, .092, x+14*(p-4), 463, 7, 3, steps=5)
                else:
                    arc(skin, b, .091, x, 463, 131, 2.4, steps=7)
                if j in (1, 5):
                    arc(CELL, b, .046, x, 464.3, 129, 2.2, steps=4)
                    for t in SIGNS:
                        arc(STEEL, b+t*.026, .003, x, 466, 159, 3)
    for x in (-867, -480, 0, 480, 867):
        band(DARK, x, 470, 22, 12, 4, 240)
        for s in SIGNS:
            band(WHITE, x+s*11, 475, 7, 16, 2, 240)
        band(STRIP, x, 476, 3, 3, n=240)
        for j in range(24):
            a = tau*j/24
            box(IRON, a, x, 481, 0, 42, 16, 22, 4)
            box(PEARL, a, x, 489, 0, 34, 4, 16, 1)
            box(SIGNAL, a, x, 491, 0, 4, 2, 9)


def continuous_band(mat, x, r, width, height, cut=0, n=240):
    # Revolve one closed profile. Quarter-arc end faces would remain visible
    # inside translucent glazing and coincide at the four seams.
    section = m.profile(width, height, cut)
    count = len(section)
    start = len(m.part.verts)
    for i in range(n):
        a = tau*i/n-pi/4
        m.part.verts.extend(point(a, r+v, x+u) for u, v in section)
    for i in range(n):
        row = start+i*count
        next_row = start+((i+1) % n)*count
        for j in range(count):
            k = (j+1) % count
            m.part.faces.append((row+j, row+k, next_row+k, next_row+j))
            m.part.indices.append(mat)


def ends():
    # One glazed pressure terrace per annulus, using the sidewall pane finish.
    # The former inner/outer skin panels stacked additional transparent layers.
    for s in SIGNS:
        for r0, r1, x, w in ((424,475,896,32),(374,430,919,32),
                             (310,380,941,30),(235,316,959,24),
                             (160,241,974,22),(88,168,986,24)):
            glass_inner = max(r0, 132)  # Stop within the 135 m solid central housing.
            continuous_band(GLASS, s*x, (glass_inner+r1)/2, w, r1-glass_inner)
            band(TRIM, s*(x+w/2), r1-6, 6, 10, n=240)
            band(CABIN, s*(x-w/2), r0+10, 1.2, 2.2, n=240)
            for k in range(0, 30, 5):
                a = tau*k/30
                box(DARK, a, s*(x+w/2+4), (r0+r1)/2, 0, 5, r1-r0-13, 14)
                box(STRIP, a, s*(x+w/2+7), (r0+r1)/2, 0, 2, r1-r0-20, 3)
        for j in range(12):
            a = j*tau/12
            box(WHITE, a, s*894, 469, 0, 51, 34, 36, 8)
            if j % 2:
                for t in SIGNS:
                    strut(STEEL, point(a, 481, s*885, 13*t), point(a, 138, s*1015, t*5), 1.9)
            else:
                # Suspended blade radiators just outside the aft and forward shoulders.
                box(IRON, a, s*883, 520, 0, 22, 84, 17, 5)
                for t in SIGNS:
                    for k in range(6):
                        box(CELL, a, s*882, 499+k*12, t*37, 4, 11, 58)
                        box(PEARL, a, s*882, 499+k*12, t*66, 6, 12, 2)
                    strut(STEEL, point(a, 562, s*882), point(a, 481, s*697, t*15), 1.35)
        continuous_band(DARK, s*992, 108, 66, 54, 9, 128)
        # Inner white collar sits 1.5 m ahead of the dark housing's end face.
        for x, r in ((963.5,96),(988,133),(1016,117)):
            continuous_band(WHITE, s*x, r, 12, 19, 3, 128)
        if s > 0:
            # Extend the plug beyond the housing at X=1025 to avoid coplanar faces.
            barrel(IRON, [(953, 96), (1026.5, 96)], 96)
            barrel(STEEL, [(1018, 89), (1038, 50), (1044, 28)], 64)
            band(STRIP, 952, 70, 3, 7, n=96)
        else:
            # Single 150 m clear axial mouth. The truss stops well behind the iris.
            for x in (-961, -979, -997, -1015):
                band(STRIP, x, 81, 4, 4, n=128)
            band(WHITE, -1026, 102, 9, 52, 3, 128)
            band(SIGNAL, -1031, 97, 2, 7, n=128)
            for j in range(24):
                a = j*tau/24
                box(IRON, a, -1033, 119, 0, 18, 25, 14, 4)
                box(CABIN, a, -1042, 119, 0, 3, 16, 5)


def axis():
    barrel(DARK, [(-709, 12), (957, 12)], 24)
    for j in range(6):
        a = j*SECTOR+pi/6
        strut(WHITE, point(a, 24, -690), point(a, 24, 956), 2.4, 8)
        strut(STRIP, point(a, 15, -690), point(a, 15, 956), 1.15)
        for i in range(48):
            x = -690+i*34
            b = a+SECTOR
            strut(STEEL, point(a, 24, x), point(b, 24, x), 1.35)
            strut(PEARL, point(a if i%2 else b, 24, x), point(b if i%2 else a, 24, x+34), 1.65)
    for x in (-680, -340, 0, 340, 680):
        barrel(IRON, [(x-28, 22), (x-19, 38), (x+19, 38), (x+28, 22)], 48)
        band(SIGNAL, x, 38, 22, 6, 2, 64)
        for s in SIGNS:
            band(WHITE, x+s*17, 38, 10, 12, 2, 64)
            band(STEEL, x+s*23, 59, 4, 4, n=96)
            for j in range(6):
                a = j*SECTOR
                strut(PEARL, point(a, 38, x+s*18), point(a, 59, x+s*23), 1.8)
        if abs(x)==680:
            for j in range(6):
                a = j*SECTOR
                # Anchor only at the six seams, away from the woodland trails.
                for s in SIGNS:
                    strut(STEEL, point(a, 57, x+s*23), point(a, 454, x+s*60), 1.75)
                for i in range(12):
                    r = 57+i*33
                    s = (-1)**i
                    strut(IRON, point(a, r, x+s*(23+i*3)), point(a, r+33, x-s*(26+i*3)), 1.12)
    band(WHITE, -708, 25, 17, 36, 6, 72)
    band(SIGNAL, -717, 27, 3, 5, n=72)


for i in range(3):
    landscape(i)
for name, fn in [('06 Window trusses and thermal cladding', shell),
                 ('07 Pressure heads and single iris', ends), ('08 Daylight spine', axis)]:
    m.part = m.Assembly(name)
    fn()
    m.part.complete()
m.export_station('Oasis', PROJECT_ROOT/'Saved/Oasis')
