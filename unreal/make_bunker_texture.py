"""Bake the bunker material from scratch with NumPy and Pillow.

    python unreal/make_bunker_texture.py
    python unreal/make_bunker_texture.py --size 4096
    powershell -ExecutionPolicy Bypass -File unreal/make_assets.ps1

Each bake writes two PNGs and their scale and linear mean in bunker.json,
under textures for 2K and textures/4k for 4K. make_assets imports both.

Distances and heights are in mm. Each pull of the rake replaces earlier
marks underneath it. Both maps come from the same periodic sand surface.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


OUT = Path(__file__).with_name("textures")
BASE_SIZE = 2048
TILE = 5400
PITCH = 32
TEETH = 17


def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def noise(rng, cells, size):
    """Smooth, wrapping noise. Pad by two lattice points for the cubic filter."""
    grid = rng.standard_normal((cells, cells), dtype=np.float32)
    padded = Image.fromarray(np.pad(grid, 2, mode="wrap"))
    return np.asarray(padded.resize((size, size), Image.Resampling.BICUBIC,
                                    box=(2, 2, cells + 2, cells + 2)))


def rake(rng, grit, lumps):
    height = np.zeros_like(grit)
    size = height.shape[0]
    line = np.arange(size, dtype=np.float32) * (TILE / size)

    def pull(x, y, angle, length, radius, strength):
        # A hand swings around a shoulder. Distance to the centre of that
        # circle gives parallel tooth tracks, even on a tight turn.
        half = length / 2
        reach = half + TEETH*PITCH/2 + 180
        dx = (line - x + TILE/2) % TILE - TILE/2
        dy = (line - y + TILE/2) % TILE - TILE/2
        rows, cols = np.flatnonzero(abs(dy) < reach), np.flatnonzero(abs(dx) < reach)
        patch = np.ix_(rows, cols)
        c, s = np.cos(angle), np.sin(angle)
        across = dx[None, cols]*c - dy[rows, None]*s
        along = dx[None, cols]*s + dy[rows, None]*c
        sign = np.sign(radius)
        u = radius - sign*np.hypot(radius - across, along)
        v = abs(radius)*np.arctan2(along, sign*(radius - across))
        u += 1.2*lumps[patch] + 0.52*grit[patch]

        # One corner digs in harder. Set the teeth down, draw sand back,
        # then tilt and lift the head, leaving a broken little mound.
        side = TEETH*PITCH/2 - abs(u)
        contact = v + half + rng.uniform(-0.25, 0.25)*u + 14*lumps[patch]
        lift = half - v + rng.uniform(-0.42, 0.42)*u + 21*lumps[patch]
        cover = smooth((side + 8)/30) * smooth(contact/85) * smooth(lift/115)
        tooth = np.rint(u/PITCH)
        d = u - tooth*PITCH
        depth = rng.uniform(0.65, 1.20, TEETH).astype(np.float32)
        pressure = depth[np.clip(tooth.astype(int) + TEETH//2, 0, TEETH-1)]
        pressure *= np.clip(1 + rng.uniform(-0.4, 0.4)*u/270 + 0.18*lumps[patch] + 0.14*grit[patch], 0.18, 1.5)
        pressure *= smooth(contact/165) * smooth(lift/rng.uniform(150, 390))
        groove = 1.25*np.exp(-((abs(d) - 10)/5)**2) - 4.6*np.exp(-(d/6)**2)
        spill = (2.3*np.exp(-(side/17)**2) + 3.5*np.exp(-((lift - 78)/42)**2))
        spill *= np.clip(0.8 + 0.35*lumps[patch], 0.1, 1.2)
        old = height[patch]
        height[patch] = old + cover*(strength*(groove*pressure + spill) - old)

    # Faint, older strokes beneath the fresh work. The rake crosses tile
    # boundaries freely, so a pass lifted on one edge began on the other.
    for x in range(0, TILE, 450):
        start = rng.uniform(0, TILE)
        for y in range(0, TILE, 1800):
            pull(x, start+y, rng.uniform(-0.18, 0.18), 2080, rng.choice([-4800, 4800]), 0.56)

    # Centre of a group of pulls, heading, number of pulls, signed turn
    # radius. Step sideways or backwards and turn to reach the next area.
    groups = [
        (600, 780, -40, 4, 2400), (2450, 580, 47, 5, -3400),
        (4180, 440, 68, 4, -1750), (4850, 2230, -16, 4, 2550),
        (4350, 3850, 206, 5, 4600), (3080, 2490, 4, 4, -1750),
        (1330, 2040, -65, 3, 2200), (460, 3800, -35, 4, -3100),
        (2010, 3950, 77, 4, 1800), (2960, 5100, 141, 3, 2350),
    ]
    for x, y, heading, count, radius in groups:
        a = np.deg2rad(heading)
        fan = rng.uniform(0.06, 0.20)
        for i in range(count):
            step = i - (count-1)/2
            offset = step*400 + rng.uniform(-38, 38)
            back = rng.uniform(-145, 145)
            pull(x + offset*np.cos(a) + back*np.sin(a), y - offset*np.sin(a) + back*np.cos(a),
                 a - fan*step + rng.uniform(-0.06, 0.06), rng.uniform(1350, 1980),
                 radius - offset, rng.uniform(0.77, 1.15))
        # A short last pass smoothing the place where the person stood.
        if rng.random() < 0.55:
            pull(x + 850*np.sin(a), y + 850*np.cos(a), a + rng.uniform(-1.1, 1.1),
                 rng.uniform(760, 1140), -radius, 0.76)
    return height


def bake(size=BASE_SIZE):
    rng = np.random.default_rng(4157)
    scale = size // BASE_SIZE
    out = OUT if scale == 1 else OUT / "4k"
    lumps, grit = noise(rng, 108, size), noise(rng, 615, size)
    marks = rake(rng, grit, lumps)
    grains = rng.standard_normal(marks.shape, dtype=np.float32)
    clumps = noise(rng, 950, size)
    # Only the finest grains shrink with the texel. Keep the rake teeth
    # and the ridges between them at the same width and depth in mm.
    relief = marks + 1.6*lumps + 0.68*grit + 0.38*clumps + (0.31/scale)*grains

    # Centred differences with wrapping. Terrain tangent X and Y point
    # along increasing U and V (east and south) in OTGCourseGround.cpp.
    slopes = [(np.roll(relief, 1, i) - np.roll(relief, -1, i)) * (size / (2*TILE)) for i in (1, 0)]
    normal = np.stack([*slopes, np.ones_like(relief)], axis=-1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)

    # Only cavity darkening in the valleys. The game supplies the sun.
    tone = (1 + 0.060*marks + 0.035*noise(rng, 12, size) + 0.032*lumps
            + 0.056*grit + 0.085*clumps + 0.14*grains)
    warmth = 0.025*grit + 0.05*rng.standard_normal(marks.shape, dtype=np.float32)
    rgb = np.stack([0.60*(tone + warmth), 0.50*tone, 0.34*(tone - warmth)], axis=-1)
    color = np.rint(255 * (1.055 * np.clip(rgb, 0.005, 1)**(1/2.4) - 0.055)).astype(np.uint8)
    mean = (((color / 255.0 + 0.055) / 1.055)**2.4).mean(axis=(0, 1))
    out.mkdir(exist_ok=True)
    Image.fromarray(color).save(out / "bunker_color.png")
    Image.fromarray(np.rint(127.5 * (normal + 1)).astype(np.uint8)).save(out / "bunker_normal.png")
    info = {"tile_m": TILE / 1000, "mean": mean.round(5).tolist()}
    (out / "bunker.json").write_text(json.dumps(info) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--size", type=int, choices=(2048, 4096), default=BASE_SIZE)
    bake(parser.parse_args().size)
