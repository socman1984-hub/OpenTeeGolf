"""The aerial photo's colour correction for a course exported before 0.41: photo_colour.png beside its
photo.jpg, as the export now writes it (public/js/export-unreal.js photoColour) - Sentinel-2's broad
colour over the photo's, per channel, value / 160, 512 px over photo.jpg's area.

    python scripts/photo-colour.py <course id> [<course id> ...]
    python scripts/photo-colour.py --all

Reads the export from Documents/OpenTeeGolf/Courses/<id> and the Sentinel-2 tiles the web game
downloaded with the course (<id>/<id>.sat/s2_14_*.jpg in Documents/OpenTeeGolf/CourseSources, where the
game's helper builds, or the web game's courses/). A course without them is skipped.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = os.path.join(os.path.expanduser('~'), 'Documents', 'OpenTeeGolf', 'Courses')
# (where a course's downloads are: the game's helper builds in CourseSources, the web game in courses/)
SOURCES = [os.path.join(os.path.expanduser('~'), 'Documents', 'OpenTeeGolf', 'CourseSources'), os.path.join(ROOT, 'courses')]
SIDE, BLUR_M, ZOOM = 512, 30, 14


def blurred(rgb, valid, sigma):
    """Gaussian blur of an RGB float image, ignoring where valid is 0 (normalised by the blurred mask)"""
    def g(a):
        im = Image.fromarray(np.clip(a * 255 / max(a.max(), 1e-6), 0, 255).astype(np.uint8))
        return np.asarray(im.filter(ImageFilter.GaussianBlur(sigma))).astype(float) / 255 * max(a.max(), 1e-6)
    w = g(valid.astype(float))
    out = np.stack([g(rgb[..., c] * valid) for c in range(3)], -1)
    return out / np.maximum(w, 1e-3)[..., None], w


def one(cid):
    exp = os.path.join(GAME, cid)
    sat = next((d for d in (os.path.join(r, cid, cid + '.sat') for r in SOURCES) if os.path.isfile(os.path.join(d, 'manifest.json'))), None)
    if not os.path.isfile(os.path.join(exp, 'course.json')) or not os.path.isfile(os.path.join(exp, 'photo.jpg')):
        return print(f'{cid}: no export')
    if not sat:
        return print(f'{cid}: no downloaded photo folder in CourseSources or courses/')
    course = json.load(open(os.path.join(exp, 'course.json'), encoding='utf-8'))
    geo = json.load(open(os.path.join(sat, 'manifest.json'), encoding='utf-8'))['geo']
    span = course['sizeMetres']
    x0, z1 = course['courseOrigin']['x'], course['courseOrigin']['z']
    res = span / SIDE
    # the photo, SIDE a side
    photo = np.asarray(Image.open(os.path.join(exp, 'photo.jpg')).convert('RGB').resize((SIDE, SIDE), Image.BOX)).astype(float)
    # Sentinel-2 at each cell's centre (zoom 14 tiles, Web Mercator)
    n = 2 ** ZOOM
    jj, ii = np.mgrid[0:SIDE, 0:SIDE]
    x = x0 + (ii + 0.5) * res
    z = z1 - (jj + 0.5) * res
    lat = geo['lat'][0] + geo['lat'][1] * x + geo['lat'][2] * z
    lon = geo['lon'][0] + geo['lon'][1] * x + geo['lon'][2] * z
    tx = (lon + 180) / 360 * n
    r = np.radians(lat)
    ty = (1 - np.log(np.tan(r) + 1 / np.cos(r)) / math.pi) / 2 * n
    s2 = np.zeros((SIDE, SIDE, 3))
    have = np.zeros((SIDE, SIDE))
    tiles = {}
    for X, Y in set(zip(np.floor(tx).astype(int).ravel(), np.floor(ty).astype(int).ravel())):
        f = os.path.join(sat, f's2_{ZOOM}_{X}_{Y}.jpg')
        if os.path.isfile(f):
            tiles[(X, Y)] = np.asarray(Image.open(f).convert('RGB')).astype(float)
    if not tiles:
        return print(f'{cid}: no Sentinel-2 tiles')
    TX, TY = np.floor(tx).astype(int), np.floor(ty).astype(int)
    for (X, Y), t in tiles.items():
        m = (TX == X) & (TY == Y)
        px = np.clip(((tx[m] - X) * 256).astype(int), 0, 255)
        py = np.clip(((ty[m] - Y) * 256).astype(int), 0, 255)
        s2[m] = t[py, px]
        have[m] = 1
    sigma = max(1.0, BLUR_M / res)
    P, _ = blurred(photo, np.ones((SIDE, SIDE)), sigma)
    Q, w = blurred(s2, have, sigma)
    ratio = np.where((w > 0.06)[..., None], (Q + 1) / (P + 1), 1.0)
    out = np.round(np.clip(ratio, 0.1, 1.59) * 160).astype(np.uint8)
    Image.fromarray(out).save(os.path.join(exp, 'photo_colour.png'))
    print(f'{cid}: photo_colour.png written - the photo times {np.median(ratio.reshape(-1, 3), 0).round(2)} (R G B, median)')


if __name__ == '__main__':
    ids = sys.argv[1:]
    if ids == ['--all']:
        ids = sorted(d for d in os.listdir(GAME) if os.path.isfile(os.path.join(GAME, d, 'photo.jpg')))
    if not ids:
        sys.exit(__doc__)
    for cid in ids:
        try:
            one(cid)
        except Exception as e:
            print(f'{cid}: skipped ({e})')
