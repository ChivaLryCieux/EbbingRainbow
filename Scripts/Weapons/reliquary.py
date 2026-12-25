"""Fifth-orbit arms. Dimensions below are mm in grip space. No runtime generation."""
from math import sin, cos, tau

from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
import weapon_lib as w

SIDES = (-1, 1)
DARK, STEEL, GLASS = "Seal", "Graphite", "Prism"


def m(p):
    return Vector(p) * .001


def block(mat, x, y, z, length, width, height, bevel=0, tilt=0):
    """Chamfer all twelve edges on the large castings. Keep small relief sharp."""
    if not bevel or min(length, width, height) < 7:
        w.box(mat, m((x, y, z)), m((length, width, height)), rot=(0, tilt, 0))
        return
    b = min(bevel, min(length, width, height) * .25)
    f = w._xform(m((x, y, z)), (0, tilt, 0))
    rings = []
    for side, inset in ((-1, b), (-1, 0), (1, 0), (1, b)):
        prof = w.profile(width - 2*inset, height - 2*inset, b * (1.28 if not inset else .68))
        rings.append([f(m((side*(length/2-inset), u, v))) for u, v in prof])
    w.part.loft(mat, rings)


def portal(mat, x, z, span, rail, depth, turn=0):
    """Continuous square annulus with a through aperture and bevelled corners."""
    def ring(dx, size):
        return [m((x + dx, y*cos(turn)-h*sin(turn), z+y*sin(turn)+h*cos(turn)))
                for y, h in w.profile(size, size, min(3, size*.12))]
    hole = span - 2*rail
    w.part.loft(mat, [ring(-depth/2, hole), ring(-depth/2, span),
                      ring(depth/2, span), ring(depth/2, hole)], wrap=True)


def seal(p, x, y, z, size, side):
    """Recessed reliquary hallmark. The four terraces step down into the light."""
    unit = size / 24
    block(DARK, x, y, z, size, 3, size)
    for i, mat in enumerate((p["trim"], STEEL, p["body"], p["glow"])):
        a = (11 - 2.5*i)*unit
        t = unit*(1 if i == 3 else 1.8)
        for s in SIDES:
            block(mat, x, y+side*(3-i*.55), z+s*a, 2*a+t, 3, t)
            block(mat, x+s*a, y+side*(3-i*.55), z, t, 3, 2*a-t)
    block(p["glow"], x, y+side*2, z, unit*2.4, 2, unit*2.4)


def ribbon(mat, path, width, depth, samples, *, start=0, end=1, closed=False, offset=0):
    """Sweep a band along a space curve. path supplies a centre, radial and binormal.
    A non-zero offset follows the same ribbon edge through every twist.
    """
    sections = []
    for i in range(samples if closed else samples+1):
        f = start + (end-start)*i/samples
        centre, radial, normal = path(f)
        a = width(f) if callable(width) else width
        b = depth(f) if callable(depth) else depth
        sections.append([m(centre + radial*(offset+u*a) + normal*(v*b))
                         for u, v in ((-.5, -.5), (.5, -.5), (.5, .5), (-.5, .5))])
    w.part.loft(mat, sections, wrap=closed)


def arc_path(center, radii, yaw=0, ripple=0, twist=0, phase=0):
    """An oblique, saddle-shaped orbit. Angles are in radians."""
    origin = Vector(center)
    axis = Vector((cos(yaw), sin(yaw), 0))
    pole = Vector((-sin(yaw), cos(yaw), 0))
    up = Vector((0, 0, 1))

    def frame(f):
        a = tau*f
        pos = (origin + axis*(radii[0]*cos(a)) + up*(radii[1]*sin(a))
               + pole*(ripple*sin(2*a+phase)))
        tangent = (axis*(-radii[0]*sin(a)) + up*(radii[1]*cos(a))
                   + pole*(2*ripple*cos(2*a+phase))).normalized()
        normal = tangent.cross(pos-origin).normalized()
        radial = normal.cross(tangent)
        t = twist*sin(2*a+phase)
        return pos, radial*cos(t)+normal*sin(t), normal*cos(t)-radial*sin(t)
    return frame


def bough(mat, y, points, root, tip, depth, steps=12):
    """Cubic taper in the silhouette plane. Width follows the curve normal."""
    a, b, c, d = (Vector((x, y, z)) for x, z in points)

    def frame(f):
        t = 1-f
        pos = a*t**3 + b*(3*t*t*f) + c*(3*t*f*f) + d*f**3
        tangent = ((b-a)*t*t + (c-b)*(2*f*t) + (d-c)*f*f).normalized()
        return pos, Vector((-tangent.z, 0, tangent.x)), Vector((0, 1, 0))

    ribbon(mat, frame, lambda f: root+(tip-root)*f, depth, steps)
    return frame


def veins(p, y, points, span, forks=5):
    """A dark channel, a light filament, secondary branches and terminal crystals."""
    direction = 1 if y > 0 else -1
    light, trim = p["glow"], p["trim"]
    trunk = bough(DARK, y, points, 8, 2, 4, 22)
    bough(light, y+direction*2, points, 3.2, 1, 1.7, 22)
    for k in range(forks):
        f = .09 + k*.68/forks
        root, _, _ = trunk(f)
        end, _, _ = trunk(f+.21)
        length = span*(1-.37*f)*(-1)**k*(.87+.2*cos(k*2.7))
        dx = end.x-root.x
        branch = [(root.x, root.z), (root.x+dx*.53, root.z),
                  (end.x-dx*.33, end.z+length), (end.x, end.z+length)]
        stem = bough(trim, y, branch, 5, 1.6, 3.5)
        bough(light, y+direction*1.85, branch, 2.2, 1, 1.6)
        bud, _, _ = stem(.49)
        bough(light, y+direction*1.6, [(bud.x, bud.z), (bud.x+dx*.26, bud.z+length*.32),
              (bud.x+dx*.39, bud.z), (bud.x+dx*.64, bud.z+length*.16)], 1.7, 1, 1.5, 6)
        block(trim, end.x, y, end.z+length, 5, 5, 5, tilt=45)
        block(light, end.x, y+direction*2.6, end.z+length, 2.8, 1.6, 2.8, tilt=45)


def stock(p, slim):
    b, t, g = p["body"], p["trim"], p["glow"]
    # Open heel and angled return brace leave daylight between the two spars.
    block(DARK, -214, 0, 94, 259, 39, 42, 7)
    block(b, -238, 0, 108, 196, 47, 35, 5)
    block(STEEL, -330, 0, 62, 38, 48, 114, 7)
    block("Rubber", -350, 0, 60, 20, 51, 120, 4)
    if slim:
        bough(b, 0, [(-348, 82), (-270, 22), (-189, 52), (-92, 103)], 17, 35, 42, 24)
        bough(b, 0, [(-348, 17), (-278, 68), (-206, -16), (-111, 98)], 9, 18, 26, 24)
        bough(b, 0, [(-216, 94), (-261, 163), (-320, 96), (-359, 155)], 18, 1.6, 17, 24)
    else:
        block(STEEL, -222, 0, 35, 217, 29, 19, 4, -10)
        for s in SIDES:
            hoop = arc_path((-218, s*18, 71), (91, 49), .08, 9, .5)
            ribbon(STEEL, hoop, 11, 9, 60, closed=True)
            ribbon(g, hoop, 2, 7, 60, closed=True, offset=-5)
    block(DARK, -132, 0, 65, 42, 40, 52, 6, -10)
    if not slim:
        block(b, -282, 0, 61, 93, 46, 49, 5, -10)
    for s in SIDES:
        block(DARK, -253, s*23, 105, 146, 3, 8)
        block(t, -255, s*25, 105, 128, 2, 2)
        for i in range(8):
            block(STEEL, -350, s*25, 18+i*12, 12, 3, 4)
        block(g, -173, s*24, 105, 22, 2, 3)
        for i in range(3):
            block(t, -316+i*8, s*24, 78+i*1.5, 3, 3, 18, tilt=-10)


def magazine(p, slim):
    b, t, g = p["body"], p["trim"], p["glow"]
    base = -45 if slim else -87
    mid = (base+34)/2
    block(DARK, 136, 0, mid, 60, 40, 34-base, 6)
    block(STEEL, 136, 0, 34, 84, 56, 31, 4)
    block(b, 136, 0, base, 76, 52, 18, 3)
    for s in SIDES:
        for dx in (-25, 25):
            block(b, 136+dx, 21*s, mid, 11, 10, 32-base, 2)
        block(g, 136, s*21, mid, 4, 3, 9-base)
        block(GLASS, 136, s*24, mid, 35, 4, 22-base)
        if slim:
            for sign in SIDES:
                bough(b, s*27, [(136+sign*32, 31), (136+sign*41, -5),
                      (136, -12), (136+sign*11, -48)], 11, 2, 5)
            block(t, 136, s*27, -11, 10, 4, 10, tilt=45)
            block(g, 136, s*29, -11, 5, 2, 5, tilt=45)
        else:
            orbit = arc_path((136, s*29, -25), (26, 49), 0, 4, .55)
            ribbon(STEEL, orbit, 6, 6, 48, closed=True)
            ribbon(g, orbit, 2, 4, 48, closed=True, offset=-3)
            for k in range(6):
                ribbon(t, orbit, 7, 8, 5, start=k/6, end=k/6+.086)
        for i in range(4):
            block(t, 125, s*26, base+16+i*7, 9, 2, 2)
        block(DARK, 136, s*26, base, 48, 3, 7)
        block(g, 151, s*28, base, 12, 1.6, 3)


def core(p, x, z, size):
    # Eight separated facets expose a luminous cross inside a glass volume.
    g, t = p["glow"], p["trim"]
    block(GLASS, x, 0, z, size, size, size, 3)
    block(g, x, 0, z, size*.69, size*.69, size*.69, 3)
    for a in SIDES:
        for b in SIDES:
            for c in SIDES:
                block(STEEL, x+a*size*.26, b*size*.26, z+c*size*.26,
                      size*.37, size*.37, size*.37, 2)
        for c in SIDES:
            block(t, x, a*size*.49, z+c*size*.49, size*.96, 3, 3)
        block(g, x, a*size*.46, z, size*.26, 2, size*.26)


def receiver(p, short):
    b, t, g = p["body"], p["trim"], p["glow"]
    if short:
        block(STEEL, 40, 0, 37, 189, 41, 47, 7)
        block(DARK, 21, 0, 65, 168, 49, 49, 5)
        block(b, 19, 0, 89, 166, 48, 13, 2)
        block(b, -12, 0, -100, 60, 40, 18, 4, -13)
        rear, deck = -63, 95
    else:
        block(DARK, 17, 0, 88, 294, 57, 85, 8)
        block(STEEL, 42, 0, 49, 219, 54, 33, 5)
        block(STEEL, 3, 0, 129, 248, 54, 15, 3)
        block(b, 265, 0, 57, 189, 53, 39, 7)
        for i in range(11):
            block(DARK, 202+i*12, 0, 43, 6, 52, 12, 1.5)
        rear, deck = -122, 136
    # Rear notch, luminous witness marks and a recessed top channel.
    block(DARK, rear+23, 0, deck+3, 37, 40, 8, 1)
    for s in SIDES:
        block(b, rear+19, s*13, deck+10, 26, 10, 16, 2)
        block(g, rear+5.5, s*13, deck+13, 2, 5, 3)
        block(t, rear+66, s*17, deck+2, 52, 3, 4)
        block(STEEL, 1, s*17, -47, 30, 4, 88, tilt=14)
        block(DARK, 1, s*19, -47, 23, 2, 81, tilt=14)
        for i in range(15):
            block("Rubber", -7.6+i*1.25, s*20, -82+i*5, 20, 2, 3, tilt=14)
        for x, z in ((10, -11), (-8, -83)):
            w.beam(t, m((x, 19*s, z)), m((x, 22*s, z)), .003, sides=8)
            block(DARK, x, 22*s, z, 3, 1.4, 1.5, tilt=14)
    block(g, rear+65, 0, deck+1, 32, 2, 3)
    block(DARK, 15, 0, 14, 61, 35, 25, 5)
    block(STEEL, 48, 0, 20, 85, 23, 19, 3)
    block(t, 43, 0, 9, 10, 10, 21, 2, 13)
    if short:
        for s in SIDES:
            block(t, -12, s*20, -99, 32, 2, 3, tilt=-13)
            block(g, -22, s*21, -101, 6, 1.5, 3, tilt=-13)
    else:
        block(DARK, 40, 0, 32, 115, 37, 19, 3)
        for s in SIDES:
            for i in range(11):
                block(t, 198+i*12, 26*s, 54, 3, 2, 11, tilt=15)
            block(DARK, 39, 19*s, 30, 80, 2, 7)
            block(t, 18, 20*s, 30, 31, 2, 2)


def vesper(p, z):
    b, t, g = p["body"], p["trim"], p["glow"]
    block(STEEL, 234, 0, z, 198, 54, 68, 7)
    block(b, 244, 0, z+34, 196, 66, 24, 4)
    # Three skew planes orbit a luminous suspended cube. Leave open air between
    # the two diverging jaws so the silhouette reads from the side as well.
    portal(STEEL, 338, z, 94, 18, 24)
    portal(t, 355, z, 85, 10, 8, .15)
    portal(g, 362, z, 69, 4, 4, .28)
    first = len(w.part.verts)
    core(p, 433, z, 54)
    pivot = Vector((433, 0, z))
    turn_core = w._xform(m(pivot), (16, 38, -12))
    for idx in range(first, len(w.part.verts)):
        w.part.verts[idx] = turn_core(w.part.verts[idx]-m(pivot))
    # A series of progressively rotated square diaphragms replaces a plain muzzle.
    for x, span, turn, depth, mat in ((505, 80, .76, 13, b), (516, 70, .56, 7, DARK),
                                     (523, 64, .4, 5, g), (532, 69, .23, 11, t),
                                     (543, 58, 0, 10, STEEL)):
        portal(mat, x, z, span, 8, depth, turn)
    for s in SIDES:
        bough(b, s*17, [(278, 137), (365, 148), (361, 225), (459, 196)], 24, 2, 14, 22)
        bough(b, s*17, [(275, 56), (354, 50), (365, -15), (465, 13)], 23, 2, 14, 22)
        bough(g, s*24, [(278, 137), (365, 148), (361, 225), (459, 196)], 4, 1.4, 2, 22)
        bough(g, s*24, [(275, 56), (354, 50), (365, -15), (465, 13)], 4, 1.4, 2, 22)


def orbits(p, z, parts, motions):
    # Leave separate radial bands for the moving ribbons. Break up the
    # rotational symmetry with unequal collars and a paired lead marker.
    b, t, g = p["body"], p["trim"], p["glow"]
    center = (433, 0, z)
    for i, (name, radius, yaw, ripple, width, axis, speed) in enumerate((
            ("OrbitOuter", 84, .99, 9, 9, (1, -.65, .12), 18),
            ("OrbitMiddle", 67, -.76, 7, 7, (-.85, -1, .21), 26),
            ("OrbitInner", 53, .26, 4, 4, (.27, -1, -.18), -36))):
        w.part = w.Assembly(name)
        orbit = arc_path(center, (radius, radius-1), yaw, ripple, .87, i*2.4+.35)
        ribbon(STEEL, orbit, width, width*.74, 96, closed=True)
        ribbon(g, orbit, 2, width*.61, 96, closed=True, offset=-width*.5)
        ribbon(t, orbit, 1.6, width*.56, 96, closed=True, offset=width*.5)
        for k, (f, length) in enumerate(((0, .17), (.24, .07), (.41, .13), (.64, .09), (.81, .055))):
            start = f+i*.114
            ribbon(t if k == 0 else b, orbit, width, width*1.12,
                   16, start=start, end=start+length)
            ribbon(g, orbit, width+1, width*1.14, 3, start=start-.021, end=start-.006)
            if k == 0:
                ribbon(g, orbit, width+1, width*1.14, 2, start=start-.042, end=start-.032)
        parts[name] = w.part.complete()
        motions[name] = {"pivot": m(center), "axis_blender": axis, "kind": "spin", "idle_dps": speed}


def gnomon(p, z):
    b, t, g = p["body"], p["trim"], p["glow"]
    block(STEEL, 217, 0, z, 171, 48, 66, 5)
    block(b, 221, 0, z+29, 172, 60, 17, 3)
    # A needle suspended between two long, recurved antlers. The smaller
    # branches leave the spine at its actual spline coordinates.
    w.annulus_x(DARK, .49, .38, 0, z*.001, .006, .011, 32)
    for i in range(15):
        w.annulus_x(g if i%3 == 0 else t, .316+i*.025, .003, 0, z*.001, .010, .013)
    for sign in SIDES:
        tip = 700 if sign == 1 else 628
        profile = [(274, z+sign*23), (436, z+sign*103),
                   (tip-138, z+sign*9), (tip, z+sign*48)]
        spine = bough(b, 0, profile, 35, 2, 21, 36)
        for s in SIDES:
            bough(STEEL, s*11, profile, 18, 2, 4, 36)
            bough(g, s*13, profile, 4.3, 1, 2, 36)
        for index, f in enumerate((.08, .32, .57)):
            root = spine(f)[0]
            length = (151, 78, 111)[index] if sign > 0 else (89, 136, 76)[index]
            end = (root.x+length, root.z+sign*((50, 63, 30) if sign > 0 else (36, 72, 33))[index])
            fork = [(root.x, root.z), (root.x+length*.54, root.z),
                    (root.x+length*.36, end[1]-sign*4), end]
            branch = bough(b, 0, fork, 18, 1.5, 11, 20)
            for s in SIDES:
                bough(g, s*5.6, fork, 2.8, 1.2, 2, 20)
            bud = branch(.48)[0]
            twig = [(bud.x, bud.z), (bud.x+22, bud.z+sign*30),
                    (bud.x+10, bud.z+sign*32), (bud.x+52, bud.z+sign*40)]
            bough(t, 0, twig, 8, 1.4, 7)
            for k in range(4):
                pos, _, _ = branch(.15+k*.08)
                block(t if k == 0 else STEEL, *pos, 4, 15, 13-k*1.6, tilt=sign*18)
            block(t, end[0], 0, end[1], 8, 8, 8, tilt=45)
            for s in SIDES:
                block(g, end[0], 4*s, end[1], 4, 2, 4, tilt=45)
    # Axial leaves coil around the negative space instead of filling the gaps.
    for i in range(3):
        def helix(f):
            a = tau*(f*.87+i/3)
            radial = Vector((0, cos(a), sin(a)))
            return (Vector((300+372*f, 0, z))+radial*(18+16*sin(f*tau*.5)),
                    radial, Vector((0, -sin(a), cos(a))))
        ribbon(t, helix, 4.5, lambda f: 11-8*f, 48)
        ribbon(g, helix, 2, 3, 48, offset=2.4)
    for x, size in ((314, 75), (649, 46)):
        portal(STEEL, x, z, size, 8, 12, tau/8)
        portal(g, x+9, z, size-6, 3, 4, tau/8)
    w.annulus_x(t, .68, .042, 0, z*.001, .006, .014)
    w.annulus_x(g, .699, .003, 0, z*.001, .008, .015)
    # Cut-out, staggered optical crowns.
    for x in (-54, 66):
        block(STEEL, x, 0, 147, 34, 32, 25, 4)
        portal(b, x, 170, 45, 6, 23, .785)
        portal(t, x-14, 170, 42, 4, 4, .785)
        block(GLASS, x, 0, 170, 4, 32, 32, 0)
    for s in SIDES:
        bough(b, s*16, [(-92, 139), (-23, 189), (20, 141), (115, 198)], 12, 2, 8, 20)
        bough(g, s*20, [(-92, 139), (-23, 189), (20, 141), (115, 198)], 2.5, 1, 2, 20)
        block(g, 63, s*10, 170, 2, 11, 1.5)
    block(g, 63, 0, 170, 2, 2, 2)


def censer(p, z):
    b, t, g = p["body"], p["trim"], p["glow"]
    # Five incandescent apertures and a faceted, open eclipse behind them.
    block(STEEL, 122, 0, z-31, 98, 39, 24, 4)
    portal(STEEL, 97, z, 73, 11, 12, .19)
    core(p, 143, z, 44)
    for s in SIDES:
        w.beam(DARK, m((144, s*18, z)), m((144, s*28, z)), .047, 48)
        ring = arc_path((144, s*30, z), (48, 48), 0, 5, .42)
        ribbon(t, ring, 7, 7, 64, closed=True)
        ribbon(g, ring, 2, 5, 64, closed=True, offset=-4)
        for i in range(10):
            a = i/10
            ribbon(b, ring, 9, 10, 6, start=a, end=a+.064, offset=2)
            ribbon(g, ring, 8, 9, 2, start=a+.072, end=a+.082)
        ring = arc_path((144, s*36, z), (35, 35), 0, 2, .4)
        ribbon(t, ring, 4, 6, 56, closed=True)
        ribbon(g, ring, 2, 3, 56, closed=True, offset=-2)
        w.beam(g, m((144, s*26, z)), m((144, s*39, z)), .014, 24)
        block(DARK, 144, s*40, z, 17, 4, 17, tilt=45)
        block(g, 144, s*43, z, 7, 3, 7, tilt=45)
        # Twin flame-shaped flanges flare backwards past the receiver.
        for sign in SIDES:
            sweep = [(197, z+sign*18), (163, z+sign*111),
                     (79, z+sign*31), (25 if sign > 0 else 80, z+sign*83)]
            bough(b, s*18, sweep, 28, 1.8, 16, 26)
            bough(t, s*26, sweep, 14, 1.5, 4, 26)
            bough(g, s*28, sweep, 3, 1, 2, 26)
        guard = [(161, 7), (145, -88), (35, -40), (-8, -101)]
        bough(b, s*11, guard, 18, 8, 9, 28)
        bough(g, s*16, guard, 2.5, 1.1, 2, 28)
        bough(t, s*11, [(144, -10), (90, -86), (55, -75), (-8, -101)], 10, 3, 6, 18)
    portal(b, 195, z, 83, 16, 17, .38)
    portal(t, 207, z, 75, 9, 6, .22)
    portal(g, 212, z, 67, 4, 3, .15)
    portal(STEEL, 222, z, 71, 9, 15)
    rim = arc_path((198, 0, z), (61, 59), tau/4, 13, .68, -.4)
    ribbon(t, rim, 6, 7, 68, closed=True)
    ribbon(g, rim, 2.5, 5, 68, closed=True, offset=-3.5)
    for i in range(10):
        ribbon(STEEL, rim, 10, 11, 5, start=i/10, end=i/10+.066)
        ribbon(t, rim, 5, 8, 2, start=i/10+.015, end=i/10+.038, offset=6)
    for y, h in ((0, 0), (14, 14), (-14, 14), (14, -14), (-14, -14)):
        w.annulus_x(t, .208, .030, y*.001, (z+h)*.001, .006, .009, 16)
        w.annulus_x(g, .217, .003, y*.001, (z+h)*.001, .004, .0065, 16)


def turbine(p, z, parts, motions):
    t, g = p["trim"], p["glow"]
    w.part = w.Assembly("Turbine")
    for s in SIDES:
        # Counter-curving vanes surround a dark pupil with a glowing ember.
        for i in range(9):
            def vane(f):
                a = tau*(i/9 + f*.10)
                radial = Vector((cos(a), 0, sin(a)))
                return (Vector((144, s*(34+f*5), z))+radial*(14.8+f*15.7),
                        Vector((-sin(a), 0, cos(a))), Vector((0, 1, 0)))
            ribbon(t if i%3 == 0 else STEEL, vane, lambda f: 3+10*f, 6, 10)
            ribbon(g, vane, 1.5, 6.3, 10, offset=-1)
    parts["Turbine"] = w.part.complete()
    motions["Turbine"] = {"pivot": m((144, 0, z)), "axis_blender": (0, -1, 0),
                          "kind": "spin", "idle_dps": 96}


def flank(p, form, s):
    b, t, g = p["body"], p["trim"], p["glow"]
    if form == "drum":
        block(b, 8, s*25, 61, 144, 11, 54, 2)
        for sgn in SIDES:
            sweep = [(-19, 62+sgn*7), (14, 65+sgn*35), (53, 40+sgn*8), (92, 73+sgn*13)]
            bough(t, s*31, sweep, 6, 1, 3, 20)
            bough(g, s*32.5, sweep, 2, 1, 1.5, 20)
        seal(p, -37, s*31, 62, 36, s)
        veins(p, s*31, [(-55, 35), (-6, 21), (39, 48), (99, 31)], 10, 4)
        for i in range(5):
            angle = .66+i*.35
            block(t, 144+54*cos(angle), s*30, 61+54*sin(angle),
                  12, 13, 10, 2, -angle*360/tau)
        return

    # Paired cheek plates supporting the seal and filaments.
    block(STEEL, -62, s*29, 91, 128, 12, 72, 2)
    block(STEEL, 77, s*29, 87, 160, 12, 75, 2)
    block(DARK, -4, s*30, 86, 9, 8, 70)
    for i in range(7):
        block(t, -4, s*35, 59+i*9, 7, 3, 3)
    if form == "split":
        sweep = [(-120, 118), (-22, 68), (50, 155), (153, 107)]
        bough(b, s*36, sweep, 19, 4, 5, 30)
        bough(t, s*39, sweep, 3, 1, 2, 30)
        orbit = arc_path((14, s*45, 96), (55, 56), 0, 8, .75, .8)
        ribbon(t, orbit, 8, 9, 56, closed=True)
        ribbon(g, orbit, 2.8, 6, 56, closed=True, offset=-4.3)
        for i in range(8):
            ribbon(b, orbit, 11, 13, 6, start=i/8, end=i/8+.077, offset=3)
        w.beam(DARK, m((14, s*33, 96)), m((14, s*43, 96)), .041, 32)
        seal(p, 14, s*44, 96, 53, s)
        block(b, 235, s*29, 101, 164, 12, 62, 3)
        veins(p, s*37, [(142, 63), (185, 93), (253, 47), (324, 83)], 14)
        veins(p, s*36, [(-193, 88), (-115, 52), (-79, 45), (-34, 83)], 12, 4)
    else:
        # A dark, curved channel cuts diagonally across the white architecture.
        block(STEEL, 226, s*26, 106, 158, 13, 62, 2)
        stem = [(-181, 108), (-66, 30), (43, 129), (180, 100)]
        bough(DARK, s*39, stem, 12, 9, 11, 30)
        block(t, -181, s*32, 108, 22, 24, 22, 3, tilt=45)
        block(STEEL, -181, s*44, 108, 16, 5, 16, tilt=45)
        block(g, -181, s*47, 108, 8, 2, 8, tilt=45)
        veins(p, s*45, stem, 27, 8)
        veins(p, s*38, [(119, 112), (157, 136), (241, 42), (342, 76)], 18, 6)
        veins(p, s*25, [(-111, 92), (-193, 57), (-276, 34), (-348, 82)], 16, 6)


def check_clearance(parts, motions):
    """Sample full revolutions against the housing, independent of firing cadence."""
    if not motions:
        return
    fixed = [BVHTree.FromPolygons([v.co for v in obj.data.vertices],
                                  [p.vertices[:] for p in obj.data.polygons], all_triangles=True)
             for name, obj in parts.items() if name not in motions]
    bands = []
    for name, motion in motions.items():
        mesh = parts[name].data
        pivot = motion["pivot"]
        axis = Vector(motion["axis_blender"]).normalized()
        offsets = [v.co - pivot for v in mesh.vertices]
        faces = [p.vertices[:] for p in mesh.polygons]
        if name.startswith("Orbit"):
            # Distance to the nearest triangle gives the inner sphere. The
            # outermost point of any triangle is always one of its vertices.
            tree = BVHTree.FromPolygons(offsets, faces, all_triangles=True)
            inner = tree.find_nearest(Vector((0, 0, 0)))[3]
            bands.append((inner, max(v.length for v in offsets)))
        for angle in range(0, 360, 5):
            rot = Matrix.Rotation(tau*angle/360, 3, axis)
            sweep = BVHTree.FromPolygons([pivot + rot @ v for v in offsets], faces, all_triangles=True)
            assert not any(sweep.overlap(body) for body in fixed), f"{name} clips housing at {angle}°"
    bands.sort()
    for a, b in zip(bands, bands[1:]):
        assert b[0] - a[1] > .001, "orbit bands require at least 1 mm clearance"
    print(f"[weapons] spin clearance PASS {list(motions)}")


def build(r, grip, trigger):
    p, form = r["palette"], r["form"]
    short = form == "drum"
    z = r["muzzle_mm"][2]
    w.part = w.Assembly("Body")
    grip(r, steep=short)
    trigger(r, .023, .091, -.038, .026)
    receiver(p, short)
    if not short:
        stock(p, form == "lance")
        magazine(p, form == "lance")
    {"split": vesper, "lance": gnomon, "drum": censer}[form](p, z)
    parts = {"Body": w.part.complete()}
    for side, name in ((1, "Relief_L"), (-1, "Relief_R")):
        w.part = w.Assembly(name)
        flank(p, form, side)
        parts[name] = w.part.complete()
    motions = {}
    if form == "split":
        orbits(p, z, parts, motions)
    elif form == "drum":
        turbine(p, z, parts, motions)
    check_clearance(parts, motions)
    anchors = {"Grip_R": (.004, 0, -.01), "Muzzle": m(r["muzzle_mm"]),
               "Support_L": m((55, 0, 9) if short else (265, 0, 37)),
               "Sight": m({"split": (505, 0, 159), "lance": (63, 0, 170),
                           "drum": (195, 0, 115)}[form])}
    assert abs(max(w.bounds_of(obj)[1].x for obj in parts.values()) - anchors["Muzzle"].x) < .008
    return parts, anchors, motions
