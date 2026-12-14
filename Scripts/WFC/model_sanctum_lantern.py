"""Export the fluted lantern assembly. Metres, with the gallery at Z=0."""
from math import cos, pi, sin
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _temple_mesh import Assembly


def frustum(mesh, low, high, radius0, radius1, slot=0, sides=12):
    start = len(mesh.verts)
    for z, radius in ((low, radius0), (high, radius1)):
        for side in range(sides):
            angle = 2*pi*side/sides
            mesh.verts.append((radius*cos(angle), radius*sin(angle), z))
    for side in range(sides):
        nxt = (side+1) % sides
        mesh.faces.append((start+side, start+nxt, start+sides+nxt, start+sides+side))
    mesh.faces.append(tuple(range(start+sides-1, start-1, -1)))
    mesh.faces.append(tuple(range(start+sides, start+2*sides)))
    mesh.slots.extend([slot]*(sides+2))


lantern = Assembly()
for z0, z1, r0, r1, slot in (
    (0,.26,2.82,2.82,1), (.26,.5,2.82,2.5,0), (.50,.78,2.48,1.85,0),
    (.78,.97,1.85,1.45,1), (.97,1.21,1.45,1.21,0),
    (1.21,2.57,.7,.73,1), (2.57,2.91,1.96,2.17,0),
    (2.91,3.13,2.17,2.38,1), (3.13,3.37,2.38,2.38,0),
    (3.37,3.79,2.38,1.67,0), (3.79,4.27,1.67,.63,0),
    (4.27,4.54,.63,.32,1), (4.54,4.67,.32,.23,0)
):
    frustum(lantern,z0,z1,r0,r1,slot)

for side in range(12):
    angle = 2*pi*side/12
    start = len(lantern.verts)
    lantern.profile([(1.62,.68),(1.98,.68),(2.16,1.28),(1.98,2.92),
                     (1.63,2.92),(1.55,2.64),(1.77,1.31)],0,.38)
    for idx in range(start,len(lantern.verts)):
        x,y,z = lantern.verts[idx]
        lantern.verts[idx] = (x*cos(angle)-y*sin(angle),x*sin(angle)+y*cos(angle),z)

lantern.export('SM_TempleLantern')
