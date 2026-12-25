"""Tileable 10 cm material mask for the reliquary castings. No external inputs."""
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Common"))
from _project_paths import PROJECT_ROOT


def bake():
    size = 512
    rng = random.Random(5219)
    values = [128.] * (size * size)
    for cells, amplitude in ((4, 24), (16, 23), (64, 29), (128, 25), (256, 21), (512, 28)):
        grid = [[rng.uniform(-amplitude, amplitude) for _ in range(cells)] for _ in range(cells)]
        step = size // cells
        ramp = [(j/step)**2 * (3 - 2*j/step) for j in range(step)]
        for y in range(size):
            row, f = divmod(y, step)
            v = ramp[f]
            line = [a*(1-v)+b*v for a, b in zip(grid[row], grid[(row+1) % cells])]
            line.append(line[0])
            for x in range(size):
                col, f = divmod(x, step)
                u = ramp[f]
                values[y*size+x] += line[col]*(1-u)+line[col+1]*u
    # A few pores and short tool marks. Wrap cuts crossing the tile seam.
    for _ in range(2100):
        x, y = rng.randrange(size), rng.randrange(size)
        for j in range(rng.choice((1, 1, 1, 2, 3, 8))):
            values[y*size+(x+j) % size] -= rng.uniform(30, 88)
    header = struct.pack("<BBB9xHHBB", 0, 0, 2, size, size, 24, 32)
    data = bytearray(header)
    for v in values:
        data.extend([max(0, min(255, round(v)))] * 3)
    path = PROJECT_ROOT / "Art/Weapons/T_CastGrain.tga"
    path.write_bytes(data)
    # Shallow pits. Encode DirectX tangent-space normals in BGR row order.
    normals = bytearray(header)
    for i in range(size*size):
        y, x = divmod(i, size)
        dx = values[y*size+(x-1) % size] - values[y*size+(x+1) % size]
        dy = values[i-size] - values[(i+size) % len(values)]
        scale = 127 / (dx*dx + dy*dy + 420*420)**.5
        normals.extend((round(128 + 420*scale), round(128 - dy*scale), round(128 + dx*scale)))
    path.with_name("T_CastGrain_N.tga").write_bytes(normals)


if __name__ == "__main__":
    bake()
