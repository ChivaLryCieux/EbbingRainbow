"""Offline spherical relief maps. The two designs have no run seed or RNG."""
from math import cos, exp, pi, sin, sqrt
from pathlib import Path
from struct import pack
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT

W, H = 512, 257
DEST = PROJECT_ROOT / "Content/Orbital/Heights"


def fade(t):
    t = min(1, max(0, t))
    return t * t * (3 - 2 * t)


def folds(x, y, z):
    # Rotate the strata at each octave to avoid a grid in either polar view.
    value = 0
    for amplitude in (.49, .24, .12, .06, .03):
        value += amplitude * sin(x + cos(y)) * cos(y + sin(z)) * sin(z + cos(x))
        x, y, z = 1.7*y + 1.2*z, 1.2*y - 1.7*z, 2.08*x
    return value


def terrace(val, steps, sharpness=0.45):
    scaled = val * steps
    whole = int(scaled // 1)
    frac = scaled - whole
    smooth = fade(max(0.0, min(1.0, (frac - 0.5 * (1.0 - sharpness)) / max(0.05, sharpness))))
    return (whole + smooth) / steps


def glacier(x, y, z):
    base = folds(4*x, 4*y + .8, 4*z)
    cut = z + .34*x - .18*sin(5*y + 2*x) + .22*base
    ridge = 1 - abs(sin(5*cut + 2*y + base))
    canyon = abs(cut)
    wall = fade((canyon - .055) / .13)
    shelf = .44 + .54*base + .26*ridge**2 + .13*folds(11*y, 11*z, 11*x)
    stepped = .62*shelf + .38*terrace(max(0.0, min(1.0, shelf)), 7.0, 0.36)
    rift_floor = .16 + .07*base + .04*folds(16*x, 16*y, 16*z)
    polar_basin = .08 * exp(-((abs(z) - .84) / .085)**2)
    h = rift_floor + (stepped - rift_floor) * wall - polar_basin
    # Broad, safe observatory sites at both poles.
    return .55 + (h - .55) * fade((.988 - abs(z))/.07)


# Longitude, latitude, angular radius and depth of individual impact basins.
IMPACTS = [(2.59, .39, .45, .42), (-2.55, -.52, .35, .33), (1.8, -.47, .24, .29),
           (-1.5, .26, .58, .45), (.4, .85, .38, .34), (.37, -.5, .51, .43),
           (2.85, .94, .15, .17), (-.43, -.93, .23, .24), (1.74, .35, .19, .23),
           (-2.98, .52, .21, .22), (-2.12, -.79, .17, .17), (2.07, .12, .12, .14)]
BASINS = [(cos(a)*cos(b), sin(a)*cos(b), sin(b), r, d) for a,b,r,d in IMPACTS]


def caldera(x, y, z):
    stone = folds(6*x, 6*y, 6*z)
    raw = .54 + .38*stone + .15*folds(14*x, 14*y, 14*z)
    h = .65*raw + .35*terrace(max(0.0, min(1.0, raw)), 6.0, 0.32)
    for i, j, k, radius, depth in BASINS:
        distance = sqrt(max(0, 2 - 2*(i*x + j*y + k*z))) / radius
        if distance < 1.55:
            t = distance + .075 * stone
            rim = .58 * exp(-((t - 1.0) / .15)**2)
            bowl = 1.0 - fade((t - .36) / .56)
            bowl_stepped = .72 * bowl + .28 * terrace(bowl, 3.0, 0.38)
            peak = .30 * exp(-(t / .16)**2)
            h += depth * (rim - bowl_stepped + peak)
    # Keep both the -X observatory site and +Z landing pole cleanly leveled.
    level = fade((x + .98) / .06) * fade((.985 - z) / .06)
    return .52 + (h - .52) * level


def bake(fn):
    values = []
    for j in range(H):
        lat = pi * (.5 - j/(H-1))
        for i in range(W):
            lon = 2*pi*(i/W - .5)
            v = fn(cos(lat)*cos(lon), cos(lat)*sin(lon), sin(lat))
            values.append(round(65535 * min(1, max(0, v))))
    assert len(set(values[:W])) == len(set(values[-W:])) == 1
    DEST.mkdir(parents=True, exist_ok=True)
    (DEST / (fn.__name__ + ".u16")).write_bytes(pack(f"<{W*H}H", *values))
    print(fn.__name__, min(values), max(values))


if __name__ == "__main__":
    bake(glacier)
    bake(caldera)
