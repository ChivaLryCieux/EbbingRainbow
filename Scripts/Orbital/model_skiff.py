"""Blender batch build of the four-wing Skiff. Metres, +X forward, origin at the visor axis."""
from pathlib import Path
from math import cos, pi, radians, sin, tan, tau
import sys
import bpy
import bmesh
from mathutils import Matrix
from mathutils.bvhtree import BVHTree

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'Common'), str(Path(__file__).resolve().parent)]
from _project_paths import PROJECT_ROOT
import model_meridian as m
from model_meridian import WHITE, PEARL, DARK, IRON, STEEL, TRIM, CELL, CABIN, SIGNAL, STRIP, SIGNS, V

glass = m.materials.pop()
scene = m.scene
for i, mat in enumerate(m.materials):
    mat.node_tree.nodes.get('Principled BSDF').inputs['Emission Strength'].default_value = 1.1 if i == STRIP else 0.
for slot, color in [(WHITE, (.60,.60,.60)), (TRIM, (.61,.43,.24)), (STRIP, (.79,.81,.84)),
                    (SIGNAL, (.34,.36,.38)), (CABIN, (.34,.36,.38))]:
    mat = m.materials[slot]
    mat.diffuse_color = (*color, 1.)
    shader = mat.node_tree.nodes.get('Principled BSDF')
    for name in ('Base Color', 'Emission Color'):
        shader.inputs[name].default_value = mat.diffuse_color


# Smooth opaque cover glass over a black backing. The suit HUD provides the graphics.
display = bpy.data.materials.new('DisplayGlass')
display.diffuse_color = (.026, .029, .032, 1.)
if not display.node_tree:
    display.use_nodes = True
shader = display.node_tree.nodes.get('Principled BSDF')
shader.inputs['Base Color'].default_value = display.diffuse_color
shader.inputs['Roughness'].default_value = .24
# Source-file preview at EV 2. UE varies the backlight with eye adaptation.
shader.inputs['Emission Color'].default_value = (1.,1.,1.,1.)
shader.inputs['Emission Strength'].default_value = .071
shader.inputs['Specular IOR Level'].default_value = .31
DISPLAY = len(m.materials)
m.materials.append(display)


def steps(n):
    return [i/n for i in range(n+1)]


def bezier(points, u):
    a, b, c, d = map(V, points)
    v = 1-u
    return a*v**3 + 3*b*u*v*v + 3*c*v*u*u + d*u**3


class Skin(m.Assembly):
    """Closed lofts with locally tiled UVs and smooth highlights across the ribs."""
    def complete(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.verts, [], self.faces)
        for mat in m.materials:
            mesh.materials.append(mat)
        mesh.polygons.foreach_set('material_index', self.indices)
        assert not mesh.validate(verbose=True)
        bm = bmesh.new()
        bm.from_mesh(mesh)
        assert all(e.is_manifold for e in bm.edges)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.normal_update()
        for face in bm.faces:
            face.smooth = True
        for edge in bm.edges:
            edge.smooth = edge.calc_face_angle() < radians(38)
        bmesh.ops.triangulate(bm, faces=list(bm.faces))
        assert min(f.calc_area() for f in bm.faces) > 1.e-9
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        uv = mesh.uv_layers.new(name='Structure').data
        for f in mesh.polygons:
            k = max(range(3), key=lambda j: abs(f.normal[j]))
            a, b = (k+1) % 3, (k+2) % 3
            for i in f.loop_indices:
                p = mesh.vertices[mesh.loops[i].vertex_index].co
                uv[i].uv = (p[a]/6, p[b]/6)
        obj = bpy.data.objects.new(self.name, mesh)
        scene.collection.objects.link(obj)


def piping(mat, points, radius, flatten=1., axis=(0, 0, 1)):
    rings = []
    for i, p in enumerate(points):
        tangent = (points[min(i+1, len(points)-1)] - points[max(0, i-1)]).normalized()
        u = tangent.cross(V(axis)).normalized()
        v = tangent.cross(u)
        r = radius(i/(len(points)-1)) if callable(radius) else radius
        rings.append([p+r*(u*cos(tau*j/8) + flatten*v*sin(tau*j/8)) for j in range(8)])
    m.part.loft(mat, rings)


# Matched cubic curves from the forward horn, around the recurved outer
# point, to the tail. The inner rail clears the glass and the access lane.
RAILS = [
    ([(3.54,.65),(2.92,.65),(2.45,.94),(1.93,1.08)],
     [(3.54,.69),(2.54,1.28),(2.29,1.01),(1.32,2.93)]),
    ([(1.93,1.08),(1.54,1.185),(1.29,1.22),(.97,1.23)],
     [(1.32,2.93),(.79,3.98),(.48,4.48),(-.94,4.62)]),
    ([(.97,1.23),(-.05,1.26),(-1.94,.86),(-3.83,.69)],
     [(-.94,4.62),(-.47,3.18),(-.65,1.32),(-3.83,.73)])
]


def wing(side, tier):
    def surface(t, w, face=1):
        i = min(int(t), 2)
        a, b = (bezier(curve, t-i) for curve in RAILS[i])
        x, y = a.lerp(b, w)
        # The leading shoulders rise to a crest, then thin out into the tips.
        arch = max(0., (4.65-y)/3.95)
        crest = sin(pi*(3.54-x)/7.37)
        z = .315 + arch**1.62*(.37 + .62*crest + .23*sin(pi*x/3.83))
        depth = .014 + .256*crest*(.20+.80*arch)
        z += face * depth * (.15 + .85*(4*w*(1-w))**.52)
        return V((x, side*y, tier*z))

    widths = [.5-.5*cos(pi*q) for q in steps(18)]
    rows = []
    for t in [3*q for q in steps(84)]:
        rows.append([surface(t,w) for w in widths] + [surface(t,w,-1) for w in reversed(widths)])
    for a, b in zip(rows, rows[1:]):
        for j in range(len(widths)-1):
            # Both triangles of every top quad must project without a fold.
            assert (b[j]-a[j]).cross(a[j+1]-a[j]).z*side < 0
            assert (b[j]-a[j+1]).cross(b[j+1]-a[j+1]).z*side < 0
    m.part.loft(WHITE, rows)
    # A slim dark reveal beneath the white shell, set back from both edges.
    for w in (.018, .982):
        piping(IRON, [surface(.22+2.56*q,w,-1) for q in steps(80)], .012)
    # Three concave fillets enclose a tiny silver lens at the wing root.
    def trace(mat, curve, r):
        piping(mat, [surface(*bezier(curve,q)) for q in steps(36)], r, .64)
    for curve in [
        [(.33,.62),(1.07,.75),(1.22,.80),(1.87,.92)],
        [(1.87,.92),(1.44,.41),(1.34,.26),(2.69,.38)],
        [(2.69,.38),(1.32,.027),(1.02,.045),(.33,.62)]]:
        trace(TRIM, curve, .015)
    for t, bend in [(.79,-.055),(1.76,.09),(2.37,-.12)]:
        trace(IRON, [(t,.01),(t+bend,.3),(t+bend,.7),(t,.99)], .006)
    # Layer the lens above its bezel so the smaller inserts remain visible.
    for radius, mat, lift in [(.122, TRIM, 0.), (.091, STEEL, .022), (.049, SIGNAL, .043)]:
        path = [surface(1.9+radius*(2*q-1),.30) + V((0,0,tier*lift)) for q in steps(16)]
        piping(mat, path, lambda q: radius*(.05+.51*sin(pi*q)), .59)

    # Tapered silver strip set in a graphite socket on the forward-facing edge.
    def slit(mat, start, end, offset, size):
        path = []
        for q in steps(32):
            t = start+(end-start)*q
            d = surface(t+.001,1.) - surface(t-.001,1.)
            outward = V((side*d.y,-side*d.x,0)).normalized()
            path.append(surface(t,1.) + offset*(.24+.76*sin(pi*q)**.55)*outward)
        piping(mat, path, lambda q: size*(.09+.91*sin(pi*q)**.7), 1.32)
    slit(IRON,.46,1.29,0,.086)
    slit(DARK,.51,1.23,.026,.068)
    slit(STRIP,.60,1.16,.096,.030)

    # Oval thrust pod and its load-bearing root. The four exhaust origins
    # are shared with AOrbitalSkiff::SetJets (metres here, cm in UE).
    def pod(mat, rings):
        m.part.loft(mat, [[V((x, side*(y+w*cos(a)), tier*(z+h*sin(a))))
                           for a in [tau*j/32 for j in range(32)]] for x,y,z,w,h in rings])
    pod(IRON, [(-1.50,.69,.37,.18,.17),(-1.14,1.14,.74,.44,.28),
               (-.47,1.27,.81,.31,.22),(-.30,1.31,.83,.14,.12)])
    pod(PEARL, [(-1.72,2.10,.66,.30,.22),(-1.26,2.12,.68,.41,.28),
                (-.45,2.19,.68,.38,.23),(.53,2.26,.69,.12,.085)])
    for mat, rings in [
        (IRON,[(-1.96,.273),(-1.86,.307),(-1.54,.315)]),
        (TRIM,[(-1.89,.307),(-1.85,.318)]),
        (DARK,[(-1.99,.245),(-1.94,.255)]),
        (SIGNAL,[(-2.,.192),(-1.98,.208)]),
        (CELL,[(-2.01,.149),(-1.99,.159)])]:
        pod(mat, [(x,2.10,.66,r,r*.77) for x,r in rings])


def visor(angle, latitude, extra=0.):
    a, b = radians(angle), radians(latitude)
    return V(((1.21+extra)*cos(a)*cos(b), (.98+extra)*sin(b), (1.21+extra)*sin(a)*cos(b)))


def pressure_hull():
    # Return the fixed cheek beneath the moving seal to close the side gap.
    for low, high in [(-92,-34),(69,92)]:
        m.part.loft(WHITE, [[visor(low+(high-low)*t,b) for t in steps(16)] +
                           [visor(low+(high-low)*t,b,-.095) for t in reversed(steps(16))]
                           for b in [-74+148*q for q in steps(44)]])
    for side in SIGNS:
        m.part.loft(PEARL, [[visor(-92+184*t,b*side) for t in steps(40)] +
                           [visor(-92+184*t,b*side,-.09) for t in reversed(steps(40))]
                           for b in (64,67,71,74,78,82,86,89)])
        for mat,y0,y1,r in [(IRON,.925,1.04,.384),(TRIM,1.039,1.069,.328),
                            (DARK,1.067,1.08,.30),(STEEL,1.08,1.11,.238),(CELL,1.11,1.12,.175)]:
            m.part.loft(mat, [[V((r*cos(a),side*y,r*sin(a))) for a in
                               [tau*j/36 for j in range(36)]] for y in (y0,y1)])

    # Tapered porcelain pressure vessel. Dark bands separate the flush
    # panels, with a single central annular drive at the stern.
    def spindle(mat, rings):
        m.part.loft(mat, [[V((x,w*cos(a),h*sin(a))) for a in
                           [tau*j/56 for j in range(56)]] for x,w,h in rings])
    spindle(DARK,[(-.61,.91,1.),(-.58,.87,.94)])
    # Hollow forward collar leaves room for the headrest and shoulder controls.
    for side in SIGNS:
        m.part.loft(WHITE, [[V((x,side*w*cos(a),h*sin(a))) for a in
                            [pi*(q-.5) for q in steps(32)]] +
                           [V((x,side*(w-.07)*cos(a),(h-.07)*sin(a))) for a in
                            [pi*(.5-q) for q in steps(32)]]
                           for x,w,h in [(-.64,.926,1.10),(-.32,.963,1.163),(0,.975,1.195)]])
    spindle(WHITE,[(-2.73,.356,.362),(-2.59,.427,.44),(-2.43,.49,.558),(-2.16,.60,.681),
                   (-1.59,.768,.83),(-1.10,.877,.998),(-.78,.919,1.071),(-.633,.926,1.10)])
    for mat, rings in [
        (IRON,[(-3.00,.302),(-2.92,.344),(-2.71,.36)]),
        (TRIM,[(-2.79,.364),(-2.75,.368)]),
        (DARK,[(-3.02,.275),(-2.99,.28)]),
        (SIGNAL,[(-3.03,.217),(-3.01,.23)]),
        (CELL,[(-3.04,.17),(-3.02,.18)])]:
        spindle(mat, [(x,r,r) for x,r in rings])
    for side in SIGNS:
        piping(TRIM, [V((x,side*y,z)) for x,y,z in [(-.03,.21,1.17),(-.32,.30,1.105),
                (-.64,.31,1.036),(-.78,.30,1.013),(-1.1,.255,.96),(-1.59,.155,.818),
                (-2.16,.056,.68),(-2.43,.02,.557)]], .016)
    # Low recessed landing shoes keep the original dock height of 142 cm.
    for side in SIGNS:
        for x,y in [(-1.16,.42),(.36,.38)]:
            m.part.loft(IRON, [[V((x+dx,side*y+dy,z)) for dx,dy in m.profile(l,w,.042)]
                               for z,l,w in [(-1.40,.56,.175),(-1.27,.48,.16),(-.66,.37,.15)]])
            box(DARK,x,side*y,-1.39,.62,.20,.06,.026)


def box(mat,x,y,z,l,w,h,c=0):
    m.box(mat,0,x,y,z,l,w,h,c)


def beam(mat,a,b,r):
    m.strut(mat,V(a),V(b),r,8)


def shell(mat,sections):
    m.part.loft(mat,[[V((x,y+u,z+v)) for u,v in m.profile(w,h,c)] for x,y,z,w,h,c in sections])


def cockpit():
    # At 1.2 scale the seat is 60 cm wide with a 40 cm drop to the
    # heel plate and a 79 cm cushion-to-eye height.
    shell(DARK,[(-.62,0,-.51,1.34,.15,.06),(.35,0,-.51,1.48,.15,.06),
                (.76,0,-.51,1.08,.15,.06),(.91,0,-.51,.74,.15,.06)])
    box(IRON,-.108,0,-.298,.54,.61,.30,.072)
    box(CELL,-.075,0,-.152,.485,.50,.102,.036)
    for s in SIGNS:
        box(IRON,-.07,s*.28,-.119,.55,.09,.17,.038)
        box(CELL,-.28,s*.255,.193,.16,.105,.59,.046)
        beam(TRIM,(-.28,s*.193,.48),(-.291,s*.186,.038),.026)
        box(STEEL,-.253,s*.19,.317,.028,.075,.057,.01)
        box(IRON,.485,s*.154,-.424,.47,.229,.022,.009)
        beam(TRIM,(.686,s*.154,-.407),(.532,s*.154,-.31),.027)
        shell(DARK,[(.48,s*.154,-.364,.164,.062,.021),(.588,s*.154,-.204,.164,.062,.021)])
        for j in range(4):
            box(STEEL,.455+j*.025,s*.154,-.35+j*.037,.021,.13,.016)
    box(PEARL,-.49,0,.12,.16,.87,1.10,.14)
    box(DARK,-.39,0,.12,.14,.74,1.02,.12)
    box(IRON,-.396,0,.59,.19,.59,.37,.085)
    # Taper the support back beneath the laminated console.
    shell(DARK,[(.81,0,-.13,.76,.43,.064),(.91,0,-.13,.80,.46,.074),
                (1.02,0,-.18,.56,.34,.065)])
    for s in SIGNS:
        box(IRON,0,s*.694,-.139,1.10,.21,.36,.068)
        box(WHITE,.09,s*.701,.04,1.02,.18,.086,.022)
        box(STEEL,.17,s*.694,.09,.76,.025,.015)
        beam(IRON,(.23,s*.415,-.23),(.117,s*.37,.037),.038)
        beam(DARK,(.117,s*.37,.037),(.154,s*.37,.166),.035)
        box(TRIM,.155,s*.37,.165,.094,.089,.061,.021)
        box(CABIN,.129,s*.37,.197,.022,.037,.009)
        for j in range(5):
            box(CABIN if j==2 else TRIM,.30+.073*j,s*.554,-.039,.044,.044,.068,.012)
        for j in range(3):
            box(PEARL,-.5-j*.13,s*.35,-.20,.07,.14,.05)


def instrument_panel():
    # Work in the tilted display plane, metres, with -X facing the pilot.
    def point(x, y, z):
        return V((x+.17*z, y, .064+z))

    def layer(mat, rings):
        m.part.loft(mat, [[point(x,y,z) for y,z in m.profile(w,h,c)]
                          for x,w,h,c in rings])

    def inset(mat, x, y, z, w, h, depth, cut=0):
        m.part.loft(mat, [[point(d,y+dy,z+dz) for dy,dz in m.profile(w,h,cut)]
                          for d in (x,x+depth)])

    def disc(mat, y, z, rings, sides=24):
        m.part.loft(mat, [[point(x,y+r*cos(tau*j/sides),z+r*sin(tau*j/sides))
                           for j in range(sides)] for x,r in rings])

    # A stepped titanium chassis, champagne reveal, rubber isolation gap,
    # then a recessed glass face with a finely polished bevel.
    layer(DARK, [(.791,.946,.301,.054),(.810,.982,.332,.062),(.864,.919,.287,.051)])
    layer(IRON, [(.777,.939,.298,.051),(.787,.958,.315,.056),(.803,.966,.319,.057)])
    layer(TRIM, [(.774,.851,.284,.041),(.780,.862,.294,.045)])
    layer(DARK, [(.770,.840,.277,.039),(.776,.857,.287,.043)])
    layer(STEEL,[(.766,.823,.265,.035),(.772,.83,.272,.036)])
    layer(DISPLAY,[(.761,.804,.249,.029),(.764,.815,.259,.032),(.771,.815,.259,.032)])

    for side in SIGNS:
        # Removable side rails. Dark countersinks and hex sockets are actual
        # stepped geometry so the tiny rims catch the same light as the case.
        y = side*.445
        inset(DARK,.770,y,0,.048,.216,.010,.012)
        inset(IRON,.767,y,0,.043,.209,.009,.010)
        for z in (-.081,.081):
            disc(DARK,y,z,[(.762,.012),(.768,.015)])
            disc(STEEL,y,z,[(.759,.0085),(.761,.0105),(.765,.0105)])
            disc(DARK,y,z,[(.758,.0048),(.760,.0048)],6)
        for j in range(-3,4):
            inset(DARK,.765,y,j*.014,.029,.006,.004,.0015)
        # The outer etched indexing marks leave the projected HUD area clear.
        for j in range(-5,6):
            width = .022 if j == 0 else (.012 if abs(j) == 5 else .006)
            inset(TRIM if j == 0 else IRON,.760,side*(.388-width/2),j*.017,width,.002,.002)
        for z in (-.107,.107):
            inset(STEEL,.760,side*.336,z,.063,.0015,.002)
            inset(TRIM,.760,side*.294,z,.012,.002,.002)
        # A split brow with a narrow shadow line, no lamps facing the pilot.
        inset(DARK,.774,side*.214,.144,.311,.006,.006,.002)
        inset(STEEL,.772,side*.214,.148,.306,.002,.004)
    inset(TRIM,.771,0,.145,.042,.004,.008,.001)


def canopy():
    # No center mullion. Mirror the half mesh about Y in the actor.
    # Separate outer arc. End the transparent surface inside the side
    # seals, short of the stationary hinge discs.
    rows = [[visor(-34+103*t,66*q,.038) for q in steps(32)] for t in steps(48)]
    m.part = Skin('07 | Visor frame')
    for angle in (-34,69):
        piping(DARK, [visor(angle,66*q,.038) for q in steps(32)], .032, axis=(1,0,0))
        piping(TRIM, [visor(angle,66*q,.060) for q in steps(32)], .016, axis=(1,0,0))
    for mat, lat, offset, size in [(IRON,66,.038,.036),(TRIM,65,.060,.016),
                                    (PEARL,67,.050,.019),(CABIN,67,.066,.006)]:
        piping(mat, [visor(-34+103*t,lat,offset) for t in steps(48)], size, axis=(0,1,0))
    # Low-profile external linkage. Its axle is the fixed pivot used by
    # AOrbitalSkiff::UpdateCanopyPose, behind and above the pilot origin.
    m.part.loft(IRON, [[V((x,y+dy,z+dz)) for dy,dz in m.profile(w,h,.009)]
                       for x,y,z,w,h in [(-.20,1.147,.120,.048,.097),(.398,1.147,.105,.044,.072),
                                         (.470,1.102,.097,.110,.068),(.506,1.026,.091,.185,.060)]])
    for mat,y0,y1,r in [(IRON,1.121,1.165,.074),(TRIM,1.165,1.173,.057),(DARK,1.173,1.179,.043)]:
        m.part.loft(mat, [[V((-.192+r*cos(a),y,.12+r*sin(a))) for a in
                           [tau*j/24 for j in range(24)]] for y in (y0,y1)])
    m.part.complete()
    mesh = bpy.data.meshes.new('Laminated glass')
    n = len(rows[0])
    mesh.from_pydata([v for row in rows for v in row], [],
                     [(i,i+1,i+n+1,i+n) for j in range(len(rows)-1)
                      for i in range(j*n,j*n+n-1)])
    mesh.materials.append(glass)
    mesh.update()
    assert not mesh.validate() and all(f.normal.dot(f.center)>0 for f in mesh.polygons)
    for f in mesh.polygons:
        f.use_smooth = True
    uv = mesh.uv_layers.new(name='Structure').data
    for i,loop in enumerate(mesh.loops):
        u,v = divmod(loop.vertex_index,n)
        uv[i].uv = (u/(len(rows)-1),v/(n-1))
    glass.diffuse_color = (.92,.92,.92,.11)
    shader = glass.node_tree.nodes.get('Principled BSDF')
    shader.inputs['Base Color'].default_value = (.92,.92,.92,1)
    shader.inputs['Alpha'].default_value = .11
    shader.inputs['Roughness'].default_value = .14
    obj = bpy.data.objects.new('08 | Laminated glass',mesh)
    scene.collection.objects.link(obj)


def check_opening(fixed, moving):
    # Both halves are mirrored about Y. Test their actual triangles against
    # the shell, hinges, cockpit, controls and wings at half-degree intervals.
    def tree(obj, pose):
        return BVHTree.FromPolygons([pose @ v.co for v in obj.data.vertices],
                                    [f.vertices[:] for f in obj.data.polygons])

    body = [(obj.name, tree(obj, obj.matrix_world)) for obj in fixed]
    pivot = V((-.192,0,.12))
    for i in range(129):
        angle = .5*i
        # Blender and UE have opposite pitch signs.
        pose = Matrix.Translation(pivot) @ Matrix.Rotation(radians(-angle),4,'Y') @ Matrix.Translation(-pivot)
        for obj in moving:
            pane = tree(obj, pose @ obj.matrix_world)
            for name, mesh in body:
                assert not pane.overlap(mesh), (angle, obj.name, name)
    print('Skiff: 129 canopy poses clear of hull and wings PASS')


def check_view():
    # Instrument edges and the footwell must stay inside the rotating visor.
    station = scene.objects['06 | Pilot station']
    console = scene.objects['06b | Laminated instrument console']
    for v in (*station.data.vertices, *console.data.vertices):
        x,y,z = v.co
        if x > 0:
            assert (x*x+z*z)/1.21**2 + (y/.98)**2 < .99, v.co
    # Only the four forward strips emit. Check the light mounts against
    # the actual FBX geometry (Blender +Y maps to Unreal -Y).
    for obj in scene.objects:
        if obj.type != 'MESH':
            continue
        strip_verts = {i for f in obj.data.polygons if f.material_index == STRIP for i in f.vertices}
        if not obj.name.startswith('Wing |'):
            assert not strip_verts, obj.name
            continue
        mount = V((1.77, 2.40, .78))
        assert min((V(tuple(map(abs,obj.data.vertices[i].co))) - mount).length
                   for i in strip_verts) < .05, obj.name
    graph=bpy.context.evaluated_depsgraph_get()
    for pitch in range(-10,26,5):
        for yaw in range(-44,45,2):
            d=V((1,tan(radians(yaw)),tan(radians(pitch)))).normalized()
            hit,point,_,idx,obj,_=scene.ray_cast(graph,V((-.13,0,.56)),d,distance=7)
            assert hit and obj.data.materials[obj.data.polygons[idx].material_index]==glass, (pitch,yaw,point,obj)
    # Ray slopes bound the lower-centre suit instruments in the pilot view.
    for dx in (-.28,0,.28):
        for dz in (-.44,-.53,-.615):
            hit,point,_,idx,obj,_=scene.ray_cast(graph,V((-.13,0,.56)),V((1,dx,dz)).normalized(),distance=2)
            assert hit and obj.data.materials[obj.data.polygons[idx].material_index]==display, (dx,dz,point,obj)
    print('Skiff: 360 cockpit sight rays through glass + 9 HUD rays on black display PASS')


def export(name,objects):
    for obj in scene.objects:
        obj.select_set(obj in objects)
    bpy.context.view_layer.objects.active=objects[0]
    bpy.ops.object.join()
    ship=bpy.context.object
    ship.name=name
    # Joining meshes merges UVs by name. An empty extra channel leaves
    # cockpit or pane faces with no tangent basis in the exported FBX.
    assert len(ship.data.uv_layers) == 1
    ship.data.calc_tangents()
    assert all(loop.tangent.length > .99 for loop in ship.data.loops)
    bpy.ops.object.material_slot_remove_unused()
    print(name,list(ship.dimensions),len(ship.data.polygons))
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,object_types={'MESH'},
                             axis_forward='-Y',axis_up='Z',bake_anim=False,use_triangles=True,use_tspace=True,
                             apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',mesh_smooth_type='FACE')


for tier in SIGNS:
    for side in SIGNS:
        m.part = Skin(f'Wing | {tier:+} Z {side:+} Y')
        wing(side, tier)
        m.part.complete()
m.part = Skin('05 | Pressure hull')
pressure_hull()
m.part.complete()
m.part = m.Assembly('06 | Pilot station')
cockpit()
m.part.complete()
m.part = Skin('06b | Laminated instrument console')
instrument_panel()
m.part.complete()
hull=list(scene.objects)
canopy()
leaf=[o for o in scene.objects if o not in hull]
for obj in leaf:
    mirror=obj.copy()
    mirror.scale.y=-1
    scene.collection.objects.link(mirror)
check_view()
check_opening(hull, [o for o in scene.objects if o not in hull])
m.studio()
scene.camera.data.lens = 56
scene.camera.location=(11,-11,6)
scene.camera.rotation_euler=(V((-.6,0,-.3))-scene.camera.location).to_track_quat('-Z','Y').to_euler()
for area in bpy.context.screen.areas:
    if area.type=='VIEW_3D':
        area.spaces.active.region_3d.view_distance=16
        area.spaces.active.region_3d.view_rotation=scene.camera.rotation_euler.to_quaternion()
out=PROJECT_ROOT/'Saved/Skiff'
out.mkdir(exist_ok=True,parents=True)
m.ART.mkdir(exist_ok=True,parents=True)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(m.ART/'Skiff.blend'),compress=True)
export('SM_Skiff',hull)
export('SM_SkiffCanopy',leaf)
