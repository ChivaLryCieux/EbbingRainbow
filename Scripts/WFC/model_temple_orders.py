"""Blender background build. Stone profiles face local -Y. Units in metres."""
from math import pi, sin, cos
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from _temple_mesh import Assembly


def slab(m, x, y, z, width, depth, height, slot=0):
    l, r = x-width/2, x+width/2
    m.profile([(l,z),(r,z),(r,z+height),(l,z+height)], y, depth, slot)


def arc(m, z, r, outer, y, depth, count, slot=0, sweep=pi):
    for k in range(count):
        a, b = (k+.014)*sweep/count, (k+.986)*sweep/count
        m.profile([(d*cos(t),z+d*sin(t)) for t,d in
                   [(a,r),(a,outer),(b,outer),(b,r)]],y,depth,slot)


# An actual opening through a 36 m monolithic square. Each sector has a
# straight external arris, circular inner edge and recessed black reveal.
m = Assembly()
for k in range(64):
    a, b = (k+.008)*pi/32, (k+.992)*pi/32
    def rim(t):
        return 18/max(abs(cos(t)),abs(sin(t)))
    m.profile([(d*cos(t),18+d*sin(t)) for t,d in
               [(a,13),(a,rim(a)),(b,rim(b)),(b,13)]],0,6)
arc(m,18,11.9,13.2,0,5.4,64,1,2*pi)
arc(m,18,11.4,12,0,3.8,64,0,2*pi)
arc(m,18,11.22,11.5,0,3.15,64,1,2*pi)
m.export('SM_TempleOculus')

# Repeating two-storey cells with pointed light slots, deep capitals,
# overhanging eaves and a tracery of secondary openings.
m = Assembly()
for s in [-1,1]:
    slab(m,s*2.58,0,0,.8,1.24,10.4)
    for z in (0,4.4,9.8):
        slab(m,s*2.58,0,z,1,1.5,.24,1)
    m.profile([(s*2.2,4.45),(s*2.2,6.8),(0,6.8),(0,6.35),
               (s*1.4,5.44)],0,1.18)
slab(m,0,0,6.74,6,1.6,.3,1)
for x in (-.73,.73):
    slab(m,x,0,7,.26,.9,3)
for x in (-1.46,0,1.46):
    arc(m,9.1,.61,.86,0,1.06,12)
slab(m,0,0,9.93,6,1.8,.52)
slab(m,0,0,10.45,6,1.5,.18,1)
m.export('SM_TempleArcade')

# A downward, deeply fluted belfry. The base is at z=0.
m = Assembly()
for z,w,h in [(0,10,.44),(-.44,9,.32),(-.76,8.5,.6),(-1.36,7.6,.52)]:
    slab(m,0,0,z-h,w,w,h,int(w==9))
slab(m,0,0,-12,4.9,4.9,10.2,1)
for s in (-1,1):
    for j in range(-2,3):
        x, z = 1.39*j, -17.3+abs(j)*2.58
        for u,v,w,d in [(x,s*2.87,.94,1.03),(s*2.87,x,1.03,.94)]:
            m.profile([(u-w/2,-1.8),(u+w/2,-1.8),(u+w/2,z+.8),
                       (u,z),(u-w/2,z+.8)],v,d)
for j in range(6):
    w = 4.68-.62*j
    slab(m,0,0,-12.8-j*1.02,w,w,1.05,j%2)
slab(m,0,0,-21,.66,.66,3.18,1)
m.export('SM_TempleBelfry')

# Open rib, 5.6 m clear span. Projecting imposts and a black keystone.
m = Assembly()
for s in (-1,1):
    slab(m,s*3.11,0,0,.6,.76,2.55)
    for z in (0,2.29):
        slab(m,s*3.11,0,z,.84,1,.22,1)
arc(m,2.5,2.8,3.42,0,.8,25)
m.profile([(-.22,5.21),(.22,5.21),(.31,6.05),(-.31,6.05)],0,1.04,1)
m.export('SM_TempleRib')
