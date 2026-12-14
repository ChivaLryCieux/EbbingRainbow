"""Build three modular bridge understructures in Blender. Local +X spans the gap."""
from math import sin, cos, pi
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from _temple_mesh import Assembly as Bridge


def girder():
    bridge = Bridge()
    bridge.profile([(-5,0),(5,0),(5,-.22),(4.5,-.32),(-4.5,-.32),(-5,-.22)],0,4,1)
    return bridge


# Ribbed, open elliptical vault cut into three parallel webs.
arch = girder()
angles = [pi*i/40 for i in range(41)]
for y in (-1.61,0,1.61):
    outer = [(4.98*cos(a),-3.48+3.21*sin(a)) for a in angles]
    inner = [(4.27*cos(a),-3.48+2.78*sin(a)) for a in reversed(angles)]
    arch.profile(outer+inner,y,.52)
    for s in (-1,1):
        for j in range(3):
            x = 2.1+j*.87
            h = 3.46-3.21*(1-(x/4.98)**2)**.5
            arch.profile([(s*(x+dx),z) for dx,z in [(-.12,-.29),(.12,-.29),(.12,-h-.08),(-.12,-h-.08)]],y,.34)
arch.export('SM_TempleVault')

# Pairs of swept, tapering wings stop short of meeting above the abyss.
wing = girder()
for s in (-1,1):
    for k in range(5):
        y = (k-2)*.74
        reach = 4.72-abs(k-2)*.55
        height = 2.15+abs(k-2)*.61
        curve = [(s*(4.99-reach*t/20),-.5-height*(1-t/20)**1.85) for t in range(21)]
        wing.profile([(s*4.99,-.29)]+curve+[(s*(5-reach),-.29)],y,.49)
wing.export('SM_TempleWing')

# Deep diamond cells and staggered voussoirs, leaving triangular skylights.
lattice = girder()
for y in (-1.54,1.54):
    lattice.profile([(-4.98,-1.93),(4.98,-1.93),(4.98,-2.19),(-4.98,-2.19)],y,.51,1)
    for j in range(4):
        x = -5+2.5*j
        lattice.profile([(x,-.27),(x+.38,-.27),(x+1.25,-1.58),(x+2.12,-.27),
                         (x+2.5,-.27),(x+1.42,-2.06),(x+1.08,-2.06)],y,.62)
        lattice.profile([(x+1.08,-2.16),(x+1.42,-2.16),(x+1.25,-2.62)],y,.45)
lattice.export('SM_TempleLattice')
