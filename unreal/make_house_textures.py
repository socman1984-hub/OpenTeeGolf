"""Bake the house materials, including both 4K and 2K maps (NumPy and Pillow).

Run python unreal/make_house_textures.py, then unreal/make_assets.ps1.
Heights and coordinates are millimetres, V increases down the slope. The RGB
mask packs occlusion, roughness and metallic. Normal maps use DirectX Y.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).with_name("textures") / "houses"
N = 4096
U = (np.arange(N, dtype=np.float32)[None, :] + .5) / N
V = U.T


def noise(rng, nx=N, ny=None):
    """Periodic bicubic field, including across opposite edges."""
    ny = ny or nx
    a = rng.standard_normal((ny, nx), dtype=np.float32)
    if nx == ny == N:
        return a
    pad = Image.fromarray(np.pad(a, 2, mode="wrap"))
    return np.asarray(pad.resize((N, N), Image.Resampling.BICUBIC, box=(2, 2, nx+2, ny+2)))


def smooth(x):
    t = np.clip(x, 0, 1)
    return t*t*(3-2*t)


def rows(rng, span, heights, count, wobble=0):
    """Variable lengths, with a random start in each course. The pieces
    spanning the left and right edges must have the same finish and grain."""
    y = (V * span + wobble) % span
    divisions = np.cumsum([0] + heights, dtype=np.float32)
    row = np.searchsorted(divisions[1:-1], y).astype(np.int32)
    x = (U*span + rng.uniform(0, span, len(heights)).astype('f')[row]) % span
    widths = rng.uniform(.48, 1.52, (len(heights), count)).astype('f')
    edges = np.cumsum(widths * (span / widths.sum(1, keepdims=True)), axis=1)
    starts = np.column_stack([np.zeros(len(heights), 'f'), edges[:, :-1]])
    col = np.zeros((N, N), np.int16)
    for edge in edges.T[:-1]:
        col += x > edge[row]
    left = x - starts[row, col]
    right = edges[row, col] - x
    def pick():
        return rng.uniform(-1, 1, widths.shape).astype('f')[row, col]
    return left, right, y-divisions[row], divisions[row+1]-y, col, pick


def shingles(rng, span):
    # Laminated overlay tabs in alternating widths, with the darker base
    # course showing between them. A few mm of stagger at each butt edge.
    fine = noise(rng)
    grit = noise(rng, 1650)
    a, b, top, end, col, pick = rows(rng, span, [140]*16, 12, .45*grit + 1.3*noise(rng, 7, 18))
    overlay = (col % 2 == 0)
    gap = np.minimum(a,b) + .38*grit
    tab = smooth(gap/2) * overlay * smooth((end-1.5-pick()*1.5)/1.4)
    joint = .58*np.exp(-top/9) + .17*np.exp(-gap.clip(0)/3.1)
    flecks = .13*fine + .12*grit + .055*noise(rng, 560)
    # Mineral blends run across tabs. Keep the course shadows legible as
    # the small granules filter out on the far side of a fairway.
    blend = .041*noise(rng, 12, 52) + .028*noise(rng, 7, 11)
    tone = (1 + .088*pick() + .123*(tab-.5) + blend + flecks) * (1-joint)
    warm = .038*pick() + .055*grit + .025*fine
    z = 4.6*top/140 + 2.7*tab + .17*grit + .12*fine - .8*joint
    return (50, 52, 55), tone, warm, z, 1-joint, .87+.043*grit-.023*tab, 0


def seam(rng, span):
    # Coated metal pans with double folds, pencil ribs and mild oil canning.
    x = U*span
    d = abs((x+200) % 400-200)
    fold = smooth((9-d)/6)
    rib = smooth((6-abs(d-125))/5)
    side = np.exp(-d/14)
    roll = noise(rng, 21, 5)
    patina = noise(rng, 640, 14)
    dust = noise(rng)
    tone = (1-.28*side+.16*fold-.045*rib + .016*patina+.025*dust+.021*roll)
    z = 14*fold + .95*rib + .7*roll + .016*dust
    return (74, 86, 91), tone, .02*roll, z, 1-.32*side, .43+.04*roll+.02*patina, .14


def tile(rng, span):
    # Interlocking pantiles, one raised roll and one dished channel per tile.
    x = U*span
    u = (x % 200)/200
    i = (x//200).astype(int)
    profile = .5+.5*np.cos(2*np.pi*(u-.27))
    roll = profile**1.65
    y = (V*span+4*roll+noise(rng, 32)*.8) % span
    j = (y//300).astype(int)
    def kiln():
        return rng.uniform(-1, 1, (8, 12)).astype('f')[j,i]
    v = y % 300
    lip = smooth(v/4)*smooth((300-v)/3)
    clay = noise(rng, 1220)
    dust = noise(rng, 58)
    edge = np.minimum(u, 1-u)*200
    joint = .52*np.exp(-v/13) + .29*np.exp(-edge/3)
    z = 46*roll + 16*v/300 - 2.5*(1-lip) - 4*np.exp(-edge/2) + .1*clay
    tone = (1+.105*kiln()+.037*dust+.03*clay+.025*noise(rng)+.05*roll)*(1-joint)
    return (174,83,49), tone, .085*kiln()+.018*dust, z, 1-joint, .68+.04*dust+.03*clay, 0


def cedar(rng, span):
    # Split cedar. Grain is local to each shake, running down the board.
    fine = noise(rng)
    grain = noise(rng, 1650, 34)
    a,b,top,end,col,pick = rows(rng, span, [200]*12, 15, .65*grain + 2*noise(rng, 17, 25))
    x = a + 1.7*np.sin(top*.023 + 3*pick()) + .3*grain
    rings = np.sin(x*(1.2+.62*pick()) + .0018*x*x + 3*pick())
    checks = np.exp(-abs(x-(a+b)*(.5+.34*pick()))/.8)*smooth((55+pick()*60-end)/18)
    edge = np.minimum(a,b) - .5*grain
    joint = .65*np.exp(-edge.clip(0)/3.1) + .46*np.exp(-top/9) + .53*checks
    age = pick()
    tone = (1+.138*pick()+.045*rings+.045*grain+.039*fine+.034*noise(rng,360,20))*(1-joint)
    z = top*.036 + 1.2*pick() - 4*smooth((3-edge)/3) + .19*grain + .15*rings - 2*checks
    return (151,126,98), tone, .104*age+.018*grain, z, 1-.76*joint, .78+.04*age+.024*fine, 0


def stone(rng, span):
    grain = noise(rng, 880)
    chips = noise(rng, 235)
    rock = noise(rng, 50)
    a,b,top,end,col,pick = rows(rng, span, [200,300,150,250,300,200,250,150,200,150,250], 5,
                                1.35*chips+2.4*rock)
    dx = np.minimum(a,b)+chips*1.7+grain*.65
    dy = np.minimum(top,end)+grain*.61
    # Rounded, chipped corners with recessed warm grey mortar.
    d = 16-np.hypot((16-dx).clip(0),(16-dy).clip(0))
    face = smooth((d-4)/6)
    pores = (grain-1.25).clip(0)
    flecks = .042*grain+.034*noise(rng)-.079*pores
    strata = noise(rng, 23, 260)
    tone = (.76 + face*(.24+.13*pick()+.052*rock+.04*chips+.026*strata) + flecks)
    z = face*(7+1.6*pick()+1.18*rock+.51*chips+.22*strata) + .16*grain-.36*pores
    return (189,173,147), tone, .05*pick()*face+.02*rock, z, .66+.34*face, .81+.04*chips, 0


def membrane(rng, span):
    # Lightly weathered sheet roof, welded laps with dirt along the low edge.
    mottling = noise(rng, 9)
    grit = noise(rng)
    d = (U*span+1.7*noise(rng, 4)) % 1500
    lap = smooth((68-d)/4)
    soil = np.exp(-d/20)*(.7+.18*noise(rng, 46))
    tone = 1-.24*soil+.03*lap+.025*mottling+.021*grit+.013*noise(rng,125)
    z = 2*lap+2.2*mottling+.08*grit
    return (144,143,137), tone, .008*mottling, z, 1-.19*soil, .74+.023*grit, 0


SURFACES = {
    "ArchitecturalShingles": (shingles, 2240),
    "StandingSeam": (seam, 2400),
    "Terracotta": (tile, 2400),
    "CedarShake": (cedar, 2400),
    "Limestone": (stone, 2400),
    "RoofMembrane": (membrane, 6000),
}


def bake(name, seed):
    fn, span = SURFACES[name]
    base, tone, warmth, z, ao, rough, metal = fn(np.random.default_rng(seed), span)
    def save(kind, channels):
        data = np.empty((N,N,3), np.uint8)
        for k, c in enumerate(channels):
            data[:,:,k] = np.rint(np.clip(c, 0, 255))
        image = Image.fromarray(data)
        for size, sub in ((4096,"4k"),(2048,"2k")):
            out = ROOT / sub
            out.mkdir(parents=True, exist_ok=True)
            im = image if N == size else image.resize((size,size), Image.Resampling.BOX)
            if kind == "Normal" and size < N:
                # Average directions across the footprint, then restore unit
                # length before encoding. Important on folded seams and laps.
                n = np.asarray(im, dtype=np.float32) - 127.5
                n *= 127.5 / np.linalg.norm(n, axis=2, keepdims=True).clip(.01)
                im = Image.fromarray(np.rint(n+127.5).clip(0,255).astype('uint8'))
            im.save(out / f"{name}_{kind}.jpg", quality=95, subsampling=0)
    save("Color", (base[i]*tone*(1+warmth*w) for i,w in enumerate((1,-.12,-.95))))
    save("ORM", (ao*255, rough*255, metal*255))
    dx,dy = [(np.roll(z,1,i)-np.roll(z,-1,i))*(N/(2*span)) for i in (1,0)]
    inv = 127.5 / np.sqrt(1+dx*dx+dy*dy)
    save("Normal", (127.5+dx*inv,127.5+dy*inv,127.5+inv))
    print(name, "baked", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--only", choices=SURFACES)
    args = parser.parse_args()
    for index, name in enumerate(SURFACES):
        if not args.only or name == args.only:
            bake(name, 7254+index)
    (ROOT/"tiles.json").write_text(json.dumps({k:v[1]/1000 for k,v in SURFACES.items()}, indent=2)+"\n")
