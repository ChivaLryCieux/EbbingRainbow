"""Generate Sanctum's ornamental kit in centimetres and import with UE Python."""
from math import cos, sin, sqrt, pi, tau
from pathlib import Path
import json
import stat
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

OUT = PROJECT_ROOT / "Saved/SanctumKit"
OUT.mkdir(exist_ok=True, parents=True)


def sub(a, b):
    return tuple(x-y for x, y in zip(a, b))


def cross(a, b):
    x, y, z = a
    u, v, w = b
    return y*w-z*v, z*u-x*w, x*v-y*u


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def unit(a):
    length = sqrt(dot(a, a))
    assert length > 1e-9, a
    return tuple(x/length for x in a)


class Mesh:
    """Parametric surfaces with split normals at profile breaks, smooth along sweeps."""
    def __init__(self):
        self.parts = {}

    def surface(self, slot, fn, nu, nv, flip=False):
        points, normals, uv, indices = self.parts.setdefault(slot, ([], [], [], []))
        for j in range(nv+1):
            for i in range(nu+1):
                u, v = i/nu, j/nv
                p = fn(u, v)
                h = .00001
                du = sub(fn(u+h, v), fn(u-h, v))
                dv = sub(fn(u, v+h), fn(u, v-h))
                n = unit(cross(dv, du) if flip else cross(du, dv))
                a = len(points)
                points.append(p)
                normals.append(n)
                uv.append((u, v))
                if i and j:
                    b = a-nu-1
                    indices.extend([b-1, a, b, b-1, a-1, a] if flip else [b-1, b, a, b-1, a, a-1])

    def face(self, slot, vertices):
        points, normals, uv, indices = self.parts.setdefault(slot, ([], [], [], []))
        a = len(points)
        x, y, z = vertices[:3]
        n = unit(cross(sub(y, x), sub(z, x)))
        for i, p in enumerate(vertices):
            points.append(p)
            normals.append(n)
            t = tau*i/len(vertices)
            uv.append((.5+.48*cos(t), .5+.48*sin(t)))
            if i >= 2:
                indices.extend((a, a+i-1, a+i))

    def export(self, name):
        data = bytearray()
        doc = dict(asset={"version": "2.0"}, scene=0, scenes=[{"nodes": [0]}],
                   nodes=[{"mesh": 0, "name": name}], meshes=[{"name": name, "primitives": []}],
                   materials=[], bufferViews=[], accessors=[])

        def accessor(values, kind, fmt):
            idx = len(doc["accessors"])
            raw = struct.pack("<"+str(len(values)*len(values[0]))+fmt, *(x for v in values for x in v))
            doc["bufferViews"].append(dict(buffer=0, byteOffset=len(data), byteLength=len(raw)))
            data.extend(raw)
            doc["accessors"].append(dict(bufferView=idx, componentType=5126 if fmt=="f" else 5125,
                                         count=len(values), type=kind,
                                         min=list(map(min, zip(*values))), max=list(map(max, zip(*values)))))
            return idx

        for slot, (points, normals, uv, indices) in self.parts.items():
            # UE (X,Y,Z) -> glTF (X,Z,Y). Reverse triangle winding for the reflection.
            for i in range(0, len(indices), 3):
                a, b, c = indices[i:i+3]
                n = cross(sub(points[b], points[a]), sub(points[c], points[a]))
                assert dot(n, n) > 1e-12 and dot(n, normals[a]) > 0, (name, slot, i, points[a])
                indices[i+1], indices[i+2] = c, b
            attributes = dict(POSITION=accessor([(x/100,z/100,y/100) for x,y,z in points], "VEC3", "f"),
                              NORMAL=accessor([(x,z,y) for x,y,z in normals], "VEC3", "f"),
                              TEXCOORD_0=accessor(uv, "VEC2", "f"))
            doc["meshes"][0]["primitives"].append(dict(attributes=attributes, material=len(doc["materials"]),
                indices=accessor([(i,) for i in indices], "SCALAR", "I")))
            doc["materials"].append({"name": slot})
        doc["buffers"] = [{"byteLength": len(data)}]
        header = json.dumps(doc, separators=(",", ":")).encode()
        header += b" "*(-len(header)%4)
        path = OUT / (name+".glb")
        path.write_bytes(struct.pack("<4s4I", b"glTF", 2, 28+len(header)+len(data), len(header), 0x4E4F534A)
                         + header + struct.pack("<I4s", len(data), b"BIN\0") + data)
        print(name, sum(len(p[3])//3 for p in self.parts.values()), "triangles")
        return path


def radial(r, a, z):
    return r*cos(a), r*sin(a), z


def railing(hand=0, profile="Grip"):
    """One straight metre or a twelve-step, 72-degree arc. End frames coincide exactly."""
    m = Mesh()
    # A rounded white grip, a dark reveal, two fine brass cords and a lower stretcher.
    sections = [("Ivory", 0, 0, 8.3, 5.6, 24), ("Basalt", 0, -5, 6, 3.6, 12),
                ("Aurum", 0, -8.5, 5, 1.2, 12)]
    if profile == "Wire":
        sections = [("Aurum", 0, 0, 1.7, 1.7, 10)]
    if profile == "Shoe":
        sections = [("Basalt", 0, 0, 10, 24, 24), ("Aurum", 9.5, 4, 1.3, 2, 10),
                    ("Aurum", -9.5, 4, 1.3, 2, 10)]
    if hand:
        sections.extend([("Aurum", 0, -27, 1.7, 1.7, 10), ("Aurum", 0, -69, 1.7, 1.7, 10),
                         ("Basalt", 0, -146, 12, 55, 24),
                         ("Aurum", 10, -123, 2.1, 3, 10), ("Aurum", 10, -170, 2, 2, 10)])
    for slot, offset, height, width, depth, sides in sections:
        def swept(u, v):
            y = offset + width*cos(tau*u)
            z = height + depth*sin(tau*u)
            if hand:
                t = v*12-.5
                return radial(708+y, hand*t*pi/30, 120+18*t+z)
            return 100*v, y, z
        m.surface(slot, swept, sides, 72 if hand else 1, hand > 0)
        for end in (0, 1):
            # Recess the end faces of adjacent arcs so their caps do not coincide.
            v = end + (1-2*end)*.0001 if hand else end
            cap = [swept(i/sides, v) for i in range(sides)]
            m.face(slot, cap if bool(end) != (hand > 0) else cap[::-1])
    return m


def spindle():
    m = Mesh()
    # Lathed socket, fluted ceramic stem and paired retaining rings.
    profile = [(0,9), (3,9), (4,7.5), (8,7.5), (11,5.8), (14,5.8), (16,4.3),
               (44,3.4), (77,3.9), (80,5), (82,5), (83,4), (89,6.5), (92,6.5), (95,5), (102,5)]
    for i, ((z,r), (top,r2)) in enumerate(zip(profile,profile[1:])):
        def lathe(u, v):
            radius = r + v*(r2-r)
            if i in (6,7):
                radius -= .43*sin(pi*v)*cos(8*tau*u)
            return radial(radius, tau*u, z+(top-z)*v)
        m.surface("Ivory" if i in (3,6,7,11) else "Aurum", lathe, 32, 5 if i in (6,7) else 1)
    for z, r in (profile[0],profile[-1]):
        m.face("Aurum", [radial(r, (-1 if z==0 else 1)*tau*i/32, z) for i in range(32)])
    return m


def tread(spiral=0):
    m = Mesh()
    # The leading edge rolls through 90 degrees into the riser.
    height = 84 if spiral else 20
    profile = [(-.5,-height), (.5,-height), (.5,0), (-.30,0), (-.345,0), (-.43,0)]
    profile.extend([(-.43-.07*sin(i*pi/12), 2.8*(cos(i*pi/12)-1)) for i in range(1,7)])
    def vertex(t, z, v):
        if spiral:
            return radial(408+304*v, spiral*t*pi/30, z)
        return t*40, 100*v-50, z
    for i, ((t,z),(tt,zz)) in enumerate(zip(profile,profile[1:]+profile[:1])):
        def panel(u,v):
            return vertex(t+(tt-t)*u,z+(zz-z)*u,v)
        m.surface("Aurum" if i==3 else "Ivory", panel, 6 if spiral and i in (0,2) else 1, 1, spiral<=0)
    for side in (0,1):
        # Fan from an interior point to avoid collinear top-edge triangles.
        rim = [vertex(t,z,side) for t,z in profile]
        if bool(side) != (spiral>0):
            rim.reverse()
        for a,b in zip(rim,rim[1:]+rim[:1]):
            m.face("Ivory", [vertex(0,-height*.5,side),a,b])
    return m

def tetrahedron():
    """One-metre edge length. Clip the four tips and bevel all six edges."""
    m = Mesh()
    h = sqrt(2/3)*100
    points = [radial(100/sqrt(3), i*tau/3, h/4) for i in range(3)] + [(0,0,-3*h/4)]
    def inset(i, j, k, width=.016):
        return tuple(a*(1-2*width)+width*(b+c) for a,b,c in zip(points[i],points[j],points[k]))
    def outward(slot, ps):
        a,b,c = ps[:3]
        m.face(slot, ps if dot(cross(sub(b,a),sub(c,a)),a)>0 else ps[::-1])
    for i in range(4):
        j,k,l = [n for n in range(4) if n!=i]
        outward("Aurum", [inset(i,j,k),inset(i,k,l),inset(i,l,j)])
        rings = [[inset(j,k,l,w),inset(k,l,j,w),inset(l,j,k,w)] for w in (.016,.055,.067)]
        for n in range(3):
            for d,slot in enumerate(("Ivory","Aurum")):
                outer,inner = rings[d:d+2]
                outward(slot,[outer[n-1],outer[n],inner[n],inner[n-1]])
        outward("Ivory",rings[-1])
        for j in range(i+1,4):
            a,b = [n for n in range(4) if n not in (i,j)]
            outward("Aurum",[inset(i,j,a),inset(i,j,b),inset(j,i,b),inset(j,i,a)])
    return m


def calyx():
    """A hollow, asymmetric seed vessel with seven pale curling blades and gilded veins."""
    m = Mesh()
    for i in range(7):
        angle = tau*i/7
        length = 385+93*sin(3*angle+.6)
        def leaf(u, v, vein=False):
            # Elliptical cross sections taper to narrow, recurved tips.
            a = angle+1.52*v+.25*sin(pi*v)
            breadth = sin(pi*v)
            r = 19 + 97*breadth**2 + (44+36*cos(angle))*v**4
            width = 5 + 39*breadth**2-4*v
            depth = 2 + 12*breadth-1.6*v
            y = width*cos(tau*u)
            x = depth*sin(tau*u)
            if vein:
                y = .10*width*cos(tau*u)
                x = depth*(.93+.19*sin(tau*u))
            x += r - .17*width*cos(tau*u)**2*(not vein)
            return x*cos(a)-y*sin(a)+33*v*v, x*sin(a)+y*cos(a), length*v
        for vein in (False,True):
            sides = 10 if vein else 24
            slot = "Aurum" if vein else "Ivory"
            def skin(u,v):
                return leaf(u,v,vein)
            m.surface(slot,skin,sides,48,True)
            for end in (0,1):
                rim = [skin(j/sides,end) for j in range(sides)]
                for a,b in zip(rim,rim[1:]+rim[:1]):
                    center = tuple((x+y)/2 for x,y in zip(skin(.25,end),skin(.75,end)))
                    m.face(slot, [center,b,a] if end else [center,a,b])
    return m


def arch():
    """Continuous semicircular arch, 560 cm clear span, with tangent piers."""
    m = Mesh()

    def sweep(inner, outer, back, front, start, stop, bevel, piers=False):
        # One closed, chamfered radial profile. No interior caps or gaps
        # between samples. The inner and outer normals follow the arc.
        a, b, c, d, k = inner, outer, back, front, bevel
        ring = [(a+k,d), (b-k,d), (b,d-k), (b,c+k),
                (b-k,c), (a+k,c), (a,c+k), (a,d-k)]
        def point(t, r, y):
            return r*cos(t), y, 250+r*sin(t)
        samples = max(2, round(160*(stop-start)/pi))
        for (r0,y0),(r1,y1) in zip(ring, ring[1:]+ring[:1]):
            def skin(u,v):
                return point(start+(stop-start)*u, r0+(r1-r0)*v, y0+(y1-y0)*v)
            m.surface("Ivory", skin, samples, 1)
            if piers:
                for side in (1,-1):
                    def leg(u,v):
                        return side*(r0+(r1-r0)*v), y0+(y1-y0)*v, 2+248*u
                    m.surface("Ivory", leg, 1, 1, side < 0)
        for end, t in enumerate((start,stop)):
            cap = [point(t,r,y) for r,y in ring]
            if piers:
                cap = [(x,y,2.) for x,y,z in cap]
            m.face("Ivory", cap[::-1] if end else cap)

    sweep(280,342,-40,40,0,pi,2.6,True)
    # Shallow branching runs on the broad faces. Leave both edges of the
    # arch uninterrupted, including the crown. No radial masonry joints.
    for side in (-1,1):
        def band(r0,r1,a,b,y0,y1):
            lo,hi = sorted((side*(y0-.5),side*y1))
            sweep(r0,r1,lo,hi,a*pi/180,b*pi/180,.48)
        for angle, length, radius in [(4,25,289),(35,18,303),(62,32,290),
                                      (99,21,301),(130,28,288),(158,18,304)]:
            def branch(a, span, r, width, y, depth, levels):
                band(r,r+width,a,a+span,y,y+depth)
                if levels:
                    branch(a+.05*span,.57*span,r+width*.08,width*.48,y+depth,depth*.65,levels-1)
                    branch(a+.38*span,.57*span,r+width*.65,width*.28,y+depth,depth*.48,0)
            branch(angle,length,radius,26,40,6,2)
            r = 322 if radius < 300 else 286
            band(r,r+10,angle+length*.27,angle+length*.90,40,44)
            for j in range(3):
                a = angle+length*.28+j*1.55
                band(r+1.5,r+8.5,a,a+1.1,44,48-j*.7)

    # Retain the graphite shoes at the two original spring points.
    for side in (-1,1):
        for z in (0,229):
            x = 311*side
            base = [(x-42,-50,z),(x+42,-50,z),(x+42,50,z),(x-42,50,z)]
            top = [(u,v,w+22) for u,v,w in base]
            m.face("Basalt",base[::-1])
            m.face("Basalt",top)
            for i in range(4):
                j = (i+1)%4
                m.face("Basalt",[base[i],base[j],top[j],top[i]])
    return m


def generate(arch_only=False):
    yield arch().export("SM_SanctumArch")
    if arch_only:
        return
    for name, mesh in [
        ("Grip",railing()), ("HelixL",railing(-1)), ("HelixR",railing(1)),
        ("Wire",railing(profile="Wire")), ("Shoe",railing(profile="Shoe")),
        ("Spindle",spindle()), ("Tread",tread()), ("Sector",tread(1)), ("SectorL",tread(-1)),
        ("Tetra",tetrahedron()), ("Calyx",calyx())
    ]:
        yield mesh.export("SM_Sanctum"+name)


def install(ue, files):
    folder = "/Game/Sanctum/Art"
    materials = {"Ivory":"Precast", "Aurum":"Inlay", "Basalt":"Bark"}
    for file in files:
        name = file.stem
        subpath = f"{name}/StaticMeshes/{name}"
        dest = PROJECT_ROOT / "Content/Sanctum/Art" / (subpath+".uasset")
        dest.parent.mkdir(parents=True,exist_ok=True)
        if dest.exists():
            dest.chmod(dest.stat().st_mode | stat.S_IWRITE)
        task = ue.AssetImportTask()
        task.filename = str(file)
        task.destination_path = folder
        task.automated = task.replace_existing = True
        task.save = False
        ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        mesh, = [a for a in task.get_objects() if isinstance(a,ue.StaticMesh)]
        assert mesh.get_path_name() == f"{folder}/{subpath}.{name}", mesh.get_path_name()
        slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
        ue.log(f"[SanctumKit] {name} {mesh.get_bounding_box()} {slots}")
        for idx, key in enumerate(slots):
            mat = ue.load_asset("/Game/WFC/Temple/M_Temple"+materials[key])
            assert mat
            mesh.set_material(idx, mat)
        assert ue.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
    ue.log("[SanctumKit] Complete")


if "unreal" in sys.modules:
    import unreal
    install(unreal, generate("-SanctumArchOnly" in unreal.SystemLibrary.get_command_line()))
else:
    list(generate())
