"""Bake tiling turf colour and DirectX normals. Needs NumPy, Numba and Pillow.

    python unreal/make_grass_textures.py
    python unreal/make_grass_textures.py --size 4096
    powershell -ExecutionPolicy Bypass -File unreal/make_assets.ps1

Each tile covers DETAIL_TILE_M in build_course.py. The ground material adds
course colours, mowing stripes and weather. The blade shapes, gaps between
crowns and the local grain of the cut are baked here.
"""
import argparse
import math
from pathlib import Path

import numpy as np
from numba import njit
from PIL import Image

OUT = Path(__file__).with_name("textures")
BASE_SIZE = 2048
TILE_MM = 2500

# Projected length and width (mm), leaf area per unit ground, blades per
# crown, taper, variation in lay, dry fraction, relief and linear colour.
CUTS = {
    "tee":     (6, 1.7, 4.8, 4, 0.24, 1.12, 0.020, 0.43, (0.115, 0.190, 0.043)),
    "fairway": (11, 2.1, 4.5, 5, 0.35, 0.77, 0.016, 0.56, (0.106, 0.176, 0.039)),
    "fringe":  (8, 1.5, 5.4, 5, 0.28, 0.52, 0.007, 0.47, (0.093, 0.167, 0.039)),
    "rough":   (31, 2.9, 4.2, 8, 0.65, 1.51, 0.057, 0.83, (0.087, 0.139, 0.036)),
    "native":  (69, 3.4, 3.7, 12, 0.92, 1.24, 0.155, 1.0, (0.129, 0.152, 0.052)),
    # Close reel cut, fine leaves with blunt tips and very little exposed thatch.
    "green":   (3.5, 1.25, 6.2, 4, 0.12, 0.46, 0.003, 0.26, (0.120, 0.207, 0.054)),
    # Optional species in the course editor. Keep these after the original
    # cuts so regenerating the defaults uses the same random seeds.
    "bentgrass": (4.5, 1.1, 6.4, 5, 0.17, 0.51, 0.004, 0.32, (0.107, 0.194, 0.056)),
    "bermuda":   (9, 1.8, 5.1, 6, 0.52, 0.49, 0.031, 0.52, (0.121, 0.177, 0.035)),
    "ryegrass":  (15, 2.7, 4.6, 9, 0.48, 1.13, 0.013, 0.68, (0.081, 0.151, 0.043)),
    "fescue":    (38, 1.25, 3.7, 15, 0.94, 0.82, 0.124, 0.95, (0.136, 0.155, 0.061)),
}


def field(rng, count, size):
    grid = rng.standard_normal((count, count), dtype=np.float32)
    pad = Image.fromarray(np.pad(grid, 2, mode="wrap"))
    return np.asarray(pad.resize((size, size), Image.Resampling.BICUBIC,
                                 box=(2, 2, count+2, count+2)))


@njit
def blades(seed, length, width, density, crown, taper, scatter, dry, lay, vigour):
    """Rasterise curved leaves at twice the resolution, retaining the
    highest leaf at each sample. Neighbours share a root and prevailing lay.
    """
    np.random.seed(seed)
    n = lay.shape[0]*2
    scale = lay.shape[0]//BASE_SIZE
    px = n/TILE_MM
    z = np.zeros((n, n), np.float32)
    light = np.full((n, n), 0.28, np.float32)
    straw = np.full((n, n), 0.48, np.float32)
    count = int(density*TILE_MM**2 / (length*width*(1 - taper*0.5)*crown))
    for _ in range(count):
        # Keep the crowns in the same physical positions in both bakes.
        x, y = np.random.randint(BASE_SIZE*2)*scale, np.random.randint(BASE_SIZE*2)*scale
        rich = vigour[y//2, x//2]
        heading = lay[y//2, x//2] + np.random.normal()*0.35
        root = np.random.uniform(0.75, 1.20) * rich
        aged = np.random.random() < dry * 0.55 / rich
        for _ in range(crown):
            a = heading + np.random.normal()*scatter
            c, s = math.cos(a), math.sin(a)
            x0 = x + np.random.normal()*width*px
            y0 = y + np.random.normal()*width*px
            size = length*px*np.random.uniform(0.5, 1.45)*rich
            w = width*px*np.random.uniform(0.33, 0.67)
            bend = size*np.random.uniform(-0.15, 0.15)
            pale = aged or np.random.random() < dry*0.45
            warmth = np.random.uniform(0.68, 1) if pale else np.random.uniform(-0.16, 0.18)
            value = root*np.random.uniform(0.70, 1.28)
            high = np.random.uniform(0.52, 1.18)*rich
            lean = np.random.uniform(-0.2, 0.2)
            # Rasterise a narrow strip at a time on long blades. Across the
            # strip the folded leaf has a raised midrib and two sloping sides.
            strips = 1 + int(size/14)
            for j in range(strips):
                lo, hi = j/strips, (j+1)/strips
                b0, b1 = 4*bend*lo*(1-lo), 4*bend*hi*(1-hi)
                xa, xb = x0 + c*size*lo - s*b0, x0 + c*size*hi - s*b1
                ya, yb = y0 + s*size*lo + c*b0, y0 + s*size*hi + c*b1
                pad = w + abs(bend)/(strips*strips)
                for iy in range(math.floor(min(ya, yb)-pad), math.ceil(max(ya, yb)+pad)):
                    for ix in range(math.floor(min(xa, xb)-pad), math.ceil(max(xa, xb)+pad)):
                        t = ((ix-x0)*c + (iy-y0)*s)/size
                        if t < lo or t >= hi:
                            continue
                        side = ((iy-y0)*c - (ix-x0)*s - 4*bend*t*(1-t))/(w*(1 - taper*t*t))
                        if abs(side) > 1:
                            continue
                        u, v = ix % n, iy % n
                        h = high*(0.18 + t*(1.62 - 0.91*t)) + 0.12*(1-abs(side))
                        if h <= z[v, u]:
                            continue
                        z[v, u] = h
                        light[v, u] = value*(0.58 + 0.53*t)*(1.12 - 0.22*abs(side) + lean*side)
                        straw[v, u] = warmth
    return z, light, straw


def bake(slot, seed, size=BASE_SIZE):
    rng = np.random.default_rng(seed)
    scale = size//BASE_SIZE
    out = OUT if scale == 1 else OUT / "4k"
    out.mkdir(exist_ok=True)
    length, width, density, crown, taper, scatter, dry, relief, colour = CUTS[slot]
    lay = field(rng, 14, size)*0.64 + field(rng, 52, size)*0.38
    if slot == "native":
        lay *= 2.0
    elif slot in ("green", "bentgrass"):
        # Rolling combs the tops in one direction. Keep small changes in
        # grain within a pass and let the course shader set stripe width.
        lay *= 0.48
    elif slot == "bermuda":
        # Creeping runners give neighbouring leaves a common grain.
        lay = 0.52*lay + field(rng, 6, size)*0.96
    clumps = field(rng, round(1450/length), size)
    patches = field(rng, 12, size)
    # The optional species get their broad variation in world space. Baking
    # it into the 2.5 m tile as well made the lower mips repeat visibly.
    species = slot in ("bentgrass", "bermuda", "ryegrass", "fescue")
    if species:
        patches = patches * .12
        clumps = clumps * (.48 if slot == "fescue" else .8)
    vigour = 1 + relief*(0.16*clumps + 0.10*patches)
    if slot == "tee":
        # Thin, recovering areas of turf where players stand.
        vigour -= np.clip((field(rng, 33, size) + clumps*0.28 - 1.35)*0.25, 0, 0.42)
    high, light, dry_leaf = blades(seed, length, width, density, crown, taper, scatter,
                                   dry, lay, np.clip(vigour, 0.46, 1.4))

    def down(a):
        return a.reshape(size, 2, size, 2).mean(axis=(1, 3))

    # Short-range occlusion between blades. Keep the longer slopes of the
    # grass in the normal map so the sun can change direction.
    h = down(high)
    shade = (h - sum(np.roll(h, k*scale, axis=i) for k in (-3, 3) for i in (0, 1))/4)
    tone = down(light)*np.clip(1 + shade*0.48 + patches*0.035, 0.45, 1.3)
    tone *= 1 + rng.standard_normal(tone.shape, dtype=np.float32)*0.044
    warmth = down(dry_leaf) + clumps*0.034
    if slot in ("green", "bentgrass"):
        # The clipped canopy is even in height. Small colonies vary in
        # colour and catch light differently as their leaves turn.
        colonies = field(rng, 64, size)
        tone = 1 + 0.78*(tone - 1) + 0.035*colonies + 0.032*np.sin(lay)
        warmth += 0.022*colonies
    del high, light, dry_leaf, lay, vigour, patches, clumps, shade
    rgb = np.stack([tone*(1+warmth), tone*(1-0.10*warmth), tone*(1-0.42*warmth)], axis=-1)
    rgb *= np.array(colour, np.float32)/rgb.mean(axis=(0, 1), dtype=np.float64)
    color = np.rint(255*(1.055*np.clip(rgb, 0.0032, 1)**(1/2.4) - 0.055))
    slopes = [(np.roll(h, 1, i) - np.roll(h, -1, i))*relief for i in (1, 0)]
    normal = np.stack([*slopes, np.ones_like(h)], axis=-1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    for kind, data in (("color", color), ("normal", np.rint(127.5*(normal+1)))):
        Image.fromarray(data.astype(np.uint8)).save(out / f"otg_{slot}_{kind}.jpg", quality=95, subsampling=0)
    print(slot, size, "baked", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--size", type=int, choices=(2048, 4096), default=BASE_SIZE)
    parser.add_argument("--cut", choices=tuple(CUTS), help="Only bake this surface")
    args = parser.parse_args()
    for index, cut in enumerate(CUTS):
        if args.cut is None or args.cut == cut:
            bake(cut, 4103+index, args.size)
