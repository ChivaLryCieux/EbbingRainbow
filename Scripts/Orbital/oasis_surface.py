"""Shared metric parameterisation of the inner landscape and UE PCG seed points."""
from math import pi, tau, sin, cos, floor
from functools import lru_cache

RADIUS, HALF = 450, 880
SECTOR = pi/3
NX, NA = 176, 80
DX, DA = 2*HALF/NX, SECTOR/NA


def angle(strip, j):
    return -pi/2 + strip*tau/3 + (j-NA/2)*DA


def distance_to_path(x, y):
    # Same distance fields as the material (metres on the unrolled cylinder).
    main = 62*sin(x*.007) + 26*sin(x*.017+.6)
    branch = -115 - 56*cos(x*.009)
    bypass = 135 + 41*sin(x*.011)
    return min(abs(y-main)-6, abs(y-branch)-3, abs(y-bypass)-3,
               abs(abs(x)-530-33*cos(y*.022))-4,
               abs((x*x+(y-15)**2)**.5-88)-5)


@lru_cache(None)
def vertex(strip, i, j):
    x = i*DX-HALF
    y = (j-NA/2)*DA*RADIUS
    a = angle(strip, j)
    edge = min(1, (HALF-abs(x))/44, min(j,NA-j)/5)
    h = (4.8 + 2.5*sin(x*.018+strip*4)*cos(y*.029)
         + 1.75*sin(y*.052+x*.009+strip) + .6*cos(.064*x-.08*y))
    r = RADIUS - h*edge*min(1, max(.12, distance_to_path(x,y)/36))
    return x, r*cos(a), r*sin(a)


def plant_frame(strip, x, y):
    # Interpolate precisely the same two triangles as Blender. FBX mirrors Y in Unreal.
    u, v = (x+HALF)/DX, y/(DA*RADIUS)+NA/2
    i, j = floor(u), floor(v)
    u, v = u-i, v-j
    a = vertex(strip, i, j)
    b = vertex(strip, i+1, j+1)
    c = vertex(strip, i+1, j) if u >= v else vertex(strip, i, j+1)
    p = tuple(a[k]*(1-max(u,v)) + b[k]*min(u,v) + c[k]*abs(u-v) for k in range(3))
    return (p[0], -p[1], p[2])
