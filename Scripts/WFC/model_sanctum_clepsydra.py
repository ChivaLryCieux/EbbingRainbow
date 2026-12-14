"""Build the metered spillways, toothed drum and deep stone shield of the water clock."""
from math import cos, pi, sin
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from _temple_mesh import Assembly


clock=Assembly()


def bar(left,right,bottom,top,y,width,slot=0):
    clock.profile([(left,bottom),(right,bottom),(right,top),(left,top)],y,width,slot)


def ring(radius0,radius1,z,y,depth,segments,slot):
    for j in range(segments):
        first=(j+.012)*2*pi/segments
        last=(j+.988)*2*pi/segments
        clock.profile([(r*cos(a),z+r*sin(a)) for r,a in
                       [(radius0,first),(radius1,first),(radius1,last),(radius0,last)]],
                      y,depth,slot)


bar(-4.2,4.2,0,.34,0,2.4,1)
bar(-3.75,3.75,.34,.75,0,1.78)
for sign in (-1,1):
    clock.profile([(sign*x,z) for x,z in [(3.65,.74),(3.92,7.5),(2.96,8.7),
                  (2.51,8.7),(3.2,7.23),(2.97,2.28),(2.49,.74)]],0,1.28)
    bar(sign*3.15-.071,sign*3.15+.071,1.1,6.36,-.48,.31,1)
    for j in range(3):
        x=sign*(.59+j*.62)
        bar(x-.107,x+.107,.75,2.12+.42*j,-.46,.34,1)
bar(-2.96,2.96,8.7,9.0,0,1.47)
ring(2.14,2.58,5.05,-.39,1.36,36,0)
ring(1.72,2.15,5.05,-.62,.79,36,1)
ring(.58,.83,5.05,-.74,.64,18,0)
for j in range(12):
    theta=2*pi*j/12
    points=[(.8,-.13),(1.72,-.17),(1.72,.17),(.8,.13)]
    clock.profile([(x*cos(theta)-z*sin(theta),5.05+x*sin(theta)+z*cos(theta))
                   for x,z in points],-.52,.53,0)
clock.export('SM_TempleClepsydra')
