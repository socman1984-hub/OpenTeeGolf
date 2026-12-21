# The game's own turf: blades of grass at each mowing height, made here from nothing (no bought
# pack, so it can live in the public repo) - the greens, the collars round them, the fairways and
# tees, the first cut beside them, the rough and the tall grass. Run by make_game_assets.py right
# after build_course.py's game-assets mode, in build_course.py's own namespace (its helpers -
# new_material, param_sample, wind_offset, mow_shade, write_glb, make_turf_type - and its
# TURF_GRASS table, which this updates): every kind in TURF_GRASS is made again here.
#
# What's different from build_course.py's first turf:
#   - the blades are opaque: no masked cards. A blade belongs to its cut by where it stands - each
#     vertex reads the course's masks where it is (the distance fields, 0.5 on each outline) and a
#     blade outside its cut is folded down under the ground (world position offset), so the line
#     between two cuts is as crisp as the masks, softened only by each blade's own few centimetres
#     either way (its random value), as a real mowing line is
#   - every mowing height has its own blades: the greens (4-5 mm, the finest), the collar (1 cm),
#     the fairways and tees (1.5 cm), the first cut (3 cm, a band FirstCutM wide round them - the
#     game sets it to 0 when the first cut is off, and the rough grows to the fairway then), the
#     rough (longer and clumpier) and the tall grass
#   - mown blades are cut square across the top, not pointed; they lean with the mower in stripes
#     (layer_mow: the bands of the ground's own stripes, which way each band was mown) and are
#     lighter or darker as the ground's stripes are, so blades and ground show one pattern
#   - the colour is the ground's own surface colour (build_course.py TURF / FRINGE), darker at the
#     root and lighter at the tip, each blade a little different, lit through from behind (two-sided
#     foliage), with the designer's colour on top (Tint, and TurfTint: the fairway or green look)
#   - the wind comes from MPC_Wind (wind_offset), as the trees' does
#   - a blade is kept or folded whole: every vertex reads the masks at its blade's root (the third UV
#     channel: where the root is in the patch, the same for all of a blade's vertices). Read where each
#     vertex stood, a blade leaning across an edge had its tip folded under the ground and its root left
#     standing (or the other way) - a stretched, flat sliver lit pale, dotted along the rough's edge.
#     Worked out from each vertex's own offset from the root (stored at half precision) the vertices of
#     one blade still put its root a fraction of a millimetre apart, enough right on an edge for half a
#     blade or one seed head to fold while the rest stood: big flat shards along the tall grass's front
#     (2026-12-16, Majestic Springs 1st)
#
# Keep TURF_CUTS' draw distances and densities the same as OTGGrass.cpp's DefaultKinds.

import math
import random
import traceback
import zlib

import unreal

# mowing heights (cm) and the rest, per kind. Keys as build_course.py's TURF_GRASS, plus:
#   keep: which cut the blades belong to (see KEEP)
#   segs: segments up a blade; cut: a mown blade's top as a share of its width (None: pointed)
#   up: how much a blade's normal leans up to the sky (mown turf lit as a surface, not speckled)
#   mow: the stripes' kind ("fairway", "green") or None; mow_lean: how far a striped blade leans with
#   the mower, as a share of its height
#   clump_mix: the share of blades in clumps (the rest spread evenly)
#   patch_cm: a round patch this wide (blades thinning out at its edge, so the patches overlap
#   without seams)
MOWN_SPEC = 0.03  # (0.1 until 2026-12-09: looking toward the sun the greens still took a pale khaki sheen, twice
                  # as bright across the green - with specular off they were their own colour)
                  # the mown cuts' blades' specular (see cut_material) - and the rough's: at 0.5 (roughness 0.48)
                  # its blades mirrored the sky, a blue-grey frost over the rough beside its green ground

TURF_CUTS = {
    # (the mown cuts tile: square patches, patch_cm a side, on an exact grid as dense as that -
    # OTGGrass.cpp's density is 1e4 / patch_cm^2 per 100 m2 - turned by quarter turns, so they cover
    # the ground evenly, no clumps or gaps)
    "green": {"keep": "green", "square": True, "height_cm": (0.4, 0.6), "width_mm": (1.0, 1.5), "lean": 0.15, "blades": 520, "segs": 2, "cut": 0.75, "up": 0.97,
              "patch_cm": 20, "density": 2500, "draw_m": (14, 24), "shade": (0.88, 1.12),
              "mow": "green", "mow_lean": 0.3,
              "root": (0.032, 0.052, 0.014), "tip": (0.058, 0.096, 0.025), "dry": (0.09, 0.1, 0.035), "dry_share": 0.0, "vary": 0.1},
    "fringe": {"keep": "fringe", "square": True, "height_cm": (0.8, 1.1), "width_mm": (1.3, 1.9), "lean": 0.18, "blades": 480, "segs": 2, "cut": 0.7, "up": 0.96,
               "patch_cm": 20, "density": 2500, "draw_m": (18, 30), "shade": (0.88, 1.12),
               "root": (0.027, 0.043, 0.011), "tip": (0.052, 0.083, 0.022), "dry": (0.09, 0.1, 0.035), "dry_share": 0.005, "vary": 0.1},
    "fairway": {"keep": "fairway", "square": True, "height_cm": (0.9, 1.3), "width_mm": (1.5, 2.2), "lean": 0.2, "blades": 460, "segs": 2, "cut": 0.7, "up": 0.96,
                "patch_cm": 20, "density": 2500, "draw_m": (24, 38), "shade": (0.88, 1.12),
                "mow": "fairway", "mow_lean": 0.35,
                "root": (0.03, 0.046, 0.012), "tip": (0.058, 0.089, 0.023), "dry": (0.11, 0.12, 0.045), "dry_share": 0.01, "vary": 0.1},
    # (the first cut: fine, short, still - no wind, a mown 2-3 cm cut doesn't move - spaced a little apart,
    # so they read as depth in its ground's texture, not a speckled strip: 2-3 mm wide, 340 a patch, they did)
    "cut1": {"keep": "cut1", "square": True, "masks": ["rough"], "height_cm": (1.8, 3.0), "width_mm": (0.8, 1.3), "lean": 0.15, "blades": 220, "segs": 2, "cut": 0.6, "up": 0.94, "wind": False,
             "patch_cm": 20, "density": 1250, "draw_m": (25, 40), "shade": (0.85, 1.15),
             "root": (0.034, 0.052, 0.014), "tip": (0.075, 0.11, 0.027), "dry": (0.11, 0.12, 0.045), "dry_share": 0.01, "vary": 0.1,
             "depth": (0.65, 0.7)},
    # the rough: longer, clumpier, pointed (it grows back between cuts), still one even green
    # (each blade its own: lighter or darker, yellower or bluer, a few dry; lit as blades, not as a
    # surface - "up" 0.92 lit every blade as the ground, an even flat green - with a waxy sheen and
    # dark down among the roots. At one even green, one width and one shade it looked painted. A fifth of
    # its blades in tufts, the rest even across the patch: with over half in tufts the rough showed bare
    # ground between them, oval holes from a little way off)
    # (flat blades with the ground between them, as a rough looks from the ball: 300 a patch made a dense
    # carpet up close; 70 at 8-13 mm - drawn 1.6 to 2.5 times that, the patches spread - read as thick as
    # leeks. 120 at 4-7 mm, and copies of the patch with thinner blades, ROUGH_WIDTHS: the grass designer's
    # Blade width picks the one drawn nearest the width asked for, the spread counted)
    # (2026-12-10: thin blades spaced out, none in tufts, as golf sims that read as real draw their rough over its
    # ground's grass texture - at 4-7 mm with a fifth of them bunched in 4.5 cm tufts, the tufts were what stood
    # out from the ball, fat and smeared)
    "rough": {"keep": "rough", "masks": ["rough"], "height_cm": (8.0, 16.0), "width_mm": (1.5, 3.0), "lean": 0.4, "blades": 90, "segs": 5, "up": 0.6, "taper": 4.0,
              "patch_cm": 30, "density": 2400, "draw_m": (70, 100), "clumps": 0, "clump_cm": 4.5, "clump_mix": 0.0,
              "root": (0.022, 0.036, 0.011), "tip": (0.085, 0.122, 0.038), "dry": (0.14, 0.13, 0.06), "dry_share": 0.06, "vary": 0.22,
              "hue": 1.0, "ao_root": 0.3, "rough": 0.85, "spec": MOWN_SPEC, "sss": 1.8, "depth": (0.55, 0.7),
              # (still: a kept rough's short blades don't sway - only the deep rough and the tall grass move in the wind, 2026-12-11)
              "wind": False},
}
# (build_course.py's own kinds: the rough's tufts, the far-off rough and the tall grass. Kept, made
# again here with these blades: opaque, more segments up the long ones)
KEEP_OF = {"rough_clump": "rough", "rough_far": "rough"}
SEGS_OF = {"rough_far": 2, "rough_clump": 4}
# a striped blade's lean and the stripes' width per stripe kind (build_course.py MOW_WIDTH_M)
FIRST_CUT_M = 1.5          # the first cut's width (the game's FirstCutM; 0 when it's off)
BLADE_JITTER = 0.008       # each blade's own edge, either way (mask units: 1/6 a metre each; 0.008 = 5 cm)
# The rough's blades in patches (golf sims that read as real show their rough in soft streaks, lighter
# where the blades lie toward the light): over a few metres they lean one way together, by
# PATCH_LEAN of their height at most, a field of directions PATCH_LEAN_M across; and grow a little
# taller or shorter together, PATCH_HEIGHT either way. Their colour the rough's patches, as the ground
# under them (build_course.py ROUGH_PATCH_*), and each patch of blades a little lighter or darker
# than the next, CLUMP_VARY either way
PATCH_LEAN = 0.35
PATCH_LEAN_M = 3.0
PATCH_HEIGHT = 0.15
CLUMP_VARY = 0.05


def _rand_for(kind):
    return random.Random(7 + zlib.crc32(kind.encode()) % 997)


def cut_patch(kind, cfg, seed=7):
    """A round patch of blades, cfg["patch_cm"] across (y up, metres - write_glb's frame): each blade a
    strip curving over as it leans, tapering to a point (the long grass) or cut square across (cfg
    "cut": the mown), twisting a little, darker at the root. Thinner towards the patch's edge, so the
    patches the game scatters overlap without a seam. Vertex colours: how far up, the blade's random
    value, whether it's dry (write_glb puts them in the UVs). And its blade's root (glb x, z: the
    same for every vertex of the blade), for the third UV channel."""
    rnd = _rand_for(kind)
    R = cfg["patch_cm"] / 200.0
    segs = cfg.get("segs", SEGS_OF.get(kind, 3))
    cut = cfg.get("cut")
    up = cfg.get("up", 0.93)
    pos, nrm, col, idx, root = [], [], [], [], []

    def disk():
        # (uniform over the disk, then thinned by a soft edge: a blade near the rim kept less often)
        while True:
            r = R * math.sqrt(rnd.random())
            a = rnd.random() * math.tau
            if rnd.random() < 1.0 - 0.7 * max(0.0, (r / R - 0.6) / 0.4):
                return r * math.cos(a), r * math.sin(a)

    if cfg.get("square"):
        def disk():
            return (rnd.random() - 0.5) * 2 * R, (rnd.random() - 0.5) * 2 * R
    clumps = [disk() for _ in range(cfg.get("clumps", 0))]
    mix = cfg.get("clump_mix", 1.0)
    for _ in range(cfg["blades"]):
        if clumps and rnd.random() < mix:
            cx, cz = clumps[rnd.randrange(len(clumps))]
            x, z = cx + rnd.gauss(0, cfg["clump_cm"] / 100.0), cz + rnd.gauss(0, cfg["clump_cm"] / 100.0)
            d = math.hypot(x, z)
            if d > R:
                x, z = x * R / d, z * R / d
        else:
            x, z = disk()
        h = rnd.uniform(*cfg["height_cm"]) / 100.0
        w = rnd.uniform(*cfg["width_mm"]) / 1000.0
        face = rnd.random() * math.tau
        bend = rnd.random() * math.tau
        lean = rnd.uniform(0.15, 1.0) * cfg["lean"] * h
        twist = rnd.uniform(-0.7, 0.7)
        bx, bz = math.cos(bend), math.sin(bend)
        v = rnd.random()
        dry = 1.0 if rnd.random() < cfg.get("dry_share", 0.0) else 0.0
        base = len(pos) // 3
        rows = []
        for i in range(segs + 1):
            t = i / segs
            cxp, czp = x + bx * lean * t * t, z + bz * lean * t * t
            cy = h * t * (1 - 0.25 * (lean / max(h, 1e-6)) * t)
            ang = face + twist * t
            fx, fz = math.cos(ang), math.sin(ang)
            if cut is None:
                half = 0.5 * w * (1 - t ** cfg.get("taper", 1.6))   # (taper: higher, a ribbon narrowing only near its tip)
            else:
                half = 0.5 * w * (1 - (1 - cut) * t)
            # (the face's normal, leaned well up toward the sky: mown turf lit as one surface)
            nx, nz = -fz, fx
            n = (nx * (1 - up), up, nz * (1 - up))
            ln = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2)
            pts = [(cxp, cy, czp)] if half <= 1e-6 else [(cxp - fx * half, cy, czp - fz * half), (cxp + fx * half, cy, czp + fz * half)]
            row = []
            for p in pts:
                row.append(len(pos) // 3)
                pos += [p[0], p[1], p[2]]
                nrm += [n[0] / ln, n[1] / ln, n[2] / ln]
                col += [t, v, dry, 1.0]
                root += [x, z]
            rows.append(row)
        for a, b in zip(rows, rows[1:]):
            if len(b) == 1:
                idx += [a[0], b[0], a[1]]
            else:
                idx += [a[0], b[0], a[1], a[1], b[0], b[1]]
        # a seed head on some (the tall grass, the wildflowers): a slim spindle past the tip, nodding
        # over the way the blade leans - two crossed strips, so it reads from any side
        if rnd.random() < cfg.get("seed_share", 0):
            tx, ty, tz = pos[rows[-1][0] * 3], pos[rows[-1][0] * 3 + 1], pos[rows[-1][0] * 3 + 2]
            L = rnd.uniform(*cfg.get("head_len", (0.06, 0.11)))
            hx, hy, hz = tx + bx * L * 0.45, ty + L * 0.85, tz + bz * L * 0.45
            sb = len(pos) // 3
            fx, fz = math.cos(face), math.sin(face)
            for (ax, az) in ((fx, fz), (-fz, fx)):
                wd = rnd.uniform(*cfg.get("head_w", (0.004, 0.007)))
                for (px_, py_, pz_), half in (((tx, ty, tz), 0.0), (((tx + hx) / 2, (ty + hy) / 2, (tz + hz) / 2), wd), ((hx, hy, hz), 0.0)):
                    for sgn in (-1, 1):
                        pos += [px_ + ax * half * sgn, py_, pz_ + az * half * sgn]
                        nrm += [0.0, 1.0, 0.0]
                        col += [1.0, v, 1.0, 1.0]
                        root += [x, z]
            for k in (0, 6):
                q = sb + k
                idx += [q, q + 2, q + 1, q + 1, q + 2, q + 3, q + 2, q + 4, q + 3, q + 3, q + 4, q + 5]
    return pos, nrm, col, idx, root


# Which blades stay (HLSL, per vertex: the masks where it stands, t its blade's own outline - 0.5,
# a few cm either way). Anything else is folded under the ground.
KEEP = {
    "green": ("Green",), "fringe": ("Fringe", "Green", "Bunker"),
    "fairway": ("Fairway", "Tee", "Green", "Fringe", "Bunker", "Path", "Road"),
    "cut1": ("Fairway", "Tee", "Fringe", "Green", "Native", "Bunker", "Water", "Path", "Road"),
    "rough": ("Rough", "Fairway", "Tee", "Fringe", "Green", "Bunker", "Water", "Path", "Road"),
    "native": ("Native", "Fairway", "Tee", "Fringe", "Green", "Water", "Path", "Road"),
}
KEEP_CODE = {
    "green": "k *= step(t, Green);",
    "fringe": "k *= step(t, Fringe) * step(Green, t);",
    "fairway": "k *= step(t, max(Fairway, Tee)) * step(Green, t) * step(Fringe, t);",
    # (the first cut: a band FirstCutM wide outside the fairways, tees and collars - none when it's 0)
    # (all of it, tall grass mapped there or not: the rough and the deep rough are kept out of the band,
    # so where the first cut stood back from the tall grass nothing grew - bare holes beside the fairways)
    "cut1": "float m = max(max(Fairway, Tee), Fringe); k *= step(t - B, m) * step(m, t) * step(Green, t) * step(0.001, B);",
    "rough": "float m = max(max(Fairway, Tee), Fringe); k *= step(t, Rough) * step(m, t - B) * step(Green, t);",
    "native": "float m = max(max(max(Fairway, Tee), Fringe), Green); k *= step(t, Native) * step(m, t);",
}


def keep_rule(kind, cfg):
    if cfg.get("keep"):
        return cfg["keep"]
    if kind in KEEP_OF:
        return KEEP_OF[kind]
    return "native" if "native" in cfg["masks"] else "rough"


def contact_uniforms(mat):
    """Shared world-space contact points in centimetres, local to the playing world."""
    # UE limits a material to two collections. Keep all existing wind
    # parameter IDs and reuse the same collection for turf motion.
    collection = wind_collection()
    params = list(collection.get_editor_property("vector_parameters"))
    names = {str(p.get_editor_property("parameter_name")) for p in params}
    missing = [n for n in ("Footprint", "TornTurf", "CutAxis") if n not in names]
    if missing:
        for key in missing:
            p = unreal.CollectionVectorParameter()
            p.set_editor_property("parameter_name", key)
            p.set_editor_property("default_value", unreal.LinearColor(0, 0, -1000000, 0))
            params.append(p)
        collection.set_editor_property("vector_parameters", params)
        unreal.EditorAssetLibrary.save_loaded_asset(collection)
    for i, key in enumerate(("Footprint", "TornTurf", "CutAxis")):
        node = mel.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, -1600, 3600+i*150)
        node.set_editor_property("collection", collection)
        node.set_editor_property("parameter_name", key)
        yield key, node, ""


def cut_material(kind, land_size_cm):
    """The blades' material: opaque, two-sided foliage (lit through from behind). The blades not in
    their cut folded under the ground, the rest leaning in the wind (MPC_Wind) and with the mower,
    shrinking into the ground far off; coloured as the ground's surface under them."""
    cfg = TURF_GRASS[kind]
    rule = keep_rule(kind, cfg)
    mat = new_material("M_Turf_" + kind)
    if kind == "green":
        cup_opening(mat)
    mat.set_editor_property("two_sided", True)
    first_ok(mat, ("shading_model",), unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    hmax = cfg["height_cm"][1] * cfg.get("scale", (1, 1.2))[1]
    first_ok(mat, ("max_world_position_offset_displacement",), float(hmax * 1.6 + 4))
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    S = unreal.MaterialSamplerType

    def const(v, x=-1600, y=0):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    def const3(rgb, x=-1600, y=0):
        c = E(unreal.MaterialExpressionConstant3Vector, x, y)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def op(cls, a, b, x, y, a_out="", b_out=""):
        n = E(cls, x, y)
        mel.connect_material_expressions(a, a_out, n, "A")
        mel.connect_material_expressions(b, b_out, n, "B")
        return n

    def lerp(a, b, t, x, y, t_out=""):
        n = E(unreal.MaterialExpressionLinearInterpolate, x, y)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        mel.connect_material_expressions(t, t_out, n, "Alpha")
        return n

    def custom(code, out_type, inputs, x, y):
        c = E(unreal.MaterialExpressionCustom, x, y)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out_type)
        ins = []
        for n, _, _ in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        for n, node, out in inputs:
            mel.connect_material_expressions(node, out, c, n)
        return c

    def scalar(name, v, x, y):
        p = E(unreal.MaterialExpressionScalarParameter, x, y)
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", float(v))
        return p

    def channel(index, comp, x, y):
        tc = E(unreal.MaterialExpressionTextureCoordinate, x - 150, y)
        tc.set_editor_property("coordinate_index", index)
        m = E(unreal.MaterialExpressionComponentMask, x, y)
        m.set_editor_property("r", comp == "r")
        m.set_editor_property("g", comp == "g")
        mel.connect_material_expressions(tc, "", m, "")
        return m

    # where this point is on the course, 0..1 (the level's origin is the course's north-west corner)
    wp = E(unreal.MaterialExpressionWorldPosition, -2400, 0)
    try:
        wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    except Exception:
        pass
    xy = E(unreal.MaterialExpressionComponentMask, -2250, 0)
    xy.set_editor_property("r", True)
    xy.set_editor_property("g", True)
    mel.connect_material_expressions(wp, "", xy, "")
    size = scalar("LandSizeCm", land_size_cm, -2250, 100)
    uv = op(unreal.MaterialExpressionDivide, xy, size, -2100, 0)
    # (and where its blade's root is, for which blades stay: the third UV channel, the root's place in
    # the patch - Unreal's local x, y from the glb's x, z, in metres - snapped to a millimetre (Nanite
    # stores UVs a cluster at a time, a hair apart) and put in the world from the instance's own space
    # (its place, turn, size and tilt): every vertex of a blade the same point, so it's kept or folded
    # whole. Not "local" space: for instanced meshes that's the whole component's, every root at its corner)
    rt = E(unreal.MaterialExpressionTextureCoordinate, -2800, 160)
    rt.set_editor_property("coordinate_index", 2)
    rt_mm = E(unreal.MaterialExpressionRound, -2700, 160)
    mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, rt, const(1000.0, -2800, 220), -2750, 160), "", rt_mm, "")
    rt3 = op(unreal.MaterialExpressionAppendVector, rt_mm, const(0.0, -2700, 220), -2650, 160)
    rt_cm = op(unreal.MaterialExpressionMultiply, rt3, const(0.1, -2650, 220), -2550, 160)
    rt_w = E(unreal.MaterialExpressionTransformPosition, -2450, 160)
    rt_w.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE)
    rt_w.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    mel.connect_material_expressions(rt_cm, "", rt_w, "")
    rt_xy = E(unreal.MaterialExpressionComponentMask, -2300, 160)
    rt_xy.set_editor_property("r", True)
    rt_xy.set_editor_property("g", True)
    mel.connect_material_expressions(rt_w, "", rt_xy, "")
    ruv = op(unreal.MaterialExpressionDivide, rt_xy, size, -2100, 160)
    t_up, t_rand, t_dry = channel(0, "r", -1700, 260), channel(0, "g", -1700, 320), channel(1, "r", -1700, 380)
    # (the rough's blades: where each blade's root is in the world, cm - its patches, PATCH_*)
    patchy = rule == "rough"
    root_xy = rt_xy if patchy else None

    # which blades stay: the masks where each vertex stands
    names = KEEP[rule]
    samples = []
    for i, nm in enumerate(names):
        s = param_sample(mat, "Mask_" + nm.lower(), ruv, -1900, 1800 + i * 160, S.SAMPLERTYPE_LINEAR_GRAYSCALE)
        samples.append((nm, s, "R"))
    band = op(unreal.MaterialExpressionDivide, scalar("FirstCutM", FIRST_CUT_M, -1900, 3400), const(6.0, -1900, 3460), -1750, 3400)
    code = "float t = 0.5 + (Rand - 0.5) * %.4f;\nfloat k = 1;\n" % (2 * BLADE_JITTER)
    if "Bunker" in names:
        code += "k *= step(Bunker, t);\n"
    for nm in ("Water", "Path", "Road"):
        if nm in names:
            code += "k *= step(%s, 0.5);\n" % nm
    code += KEEP_CODE[rule] + "\nreturn k;"
    keep = custom(code, unreal.CustomMaterialOutputType.CMOT_FLOAT1, samples + [("Rand", t_rand, ""), ("B", band, "")], -1500, 1800)

    # how high above its foot, in the world (the instance's size in it)
    lz = world_height(mat)
    # far off, shrinking into the ground (GRASS_FADE of the way from the first draw distance to the
    # second), so the grass thins away instead of popping
    d0 = cfg["draw_m"][0] * 100.0
    d1 = d0 + (cfg["draw_m"][1] * 100.0 - d0) * GRASS_FADE
    dist = E(unreal.MaterialExpressionDistance, -1600, 1000)
    mel.connect_material_expressions(E(unreal.MaterialExpressionCameraPositionWS, -1750, 1000), "", dist, "A")
    mel.connect_material_expressions(wp, "", dist, "B")
    fade = E(unreal.MaterialExpressionSmoothStep, -1450, 1000)
    mel.connect_material_expressions(const(d0, -1600, 1100), "", fade, "Min")
    mel.connect_material_expressions(const(d1, -1600, 1150), "", fade, "Max")
    mel.connect_material_expressions(dist, "", fade, "Value")
    wind = const3((0, 0, 0), -1400, 1300)   # (cfg "wind" False: still, as a short mown cut is)
    if cfg.get("wind", True):
        try:
            wind = wind_offset(mat, lz, GRASS_BEND / hmax, 0.25, GRASS_WAVE_CM)
        except Exception:
            warn("Turf %s: no wind (%s)" % (kind, traceback.format_exc().splitlines()[-1]))
    mow = None
    if cfg.get("mow"):
        mow = param_sample(mat, "Mow", uv, -1900, 1500, S.SAMPLERTYPE_LINEAR_COLOR)
    ins = [("K", keep, ""), ("LZ", lz, ""), ("Fade", fade, ""), ("Wind", wind, "")]
    code = "float3 o = Wind;\n"
    if mow is not None:
        on_green = cfg["mow"] == "green"
        by_name = {n.lower(): node for n, node, _ in samples}
        zero = const(0.0)
        is_green = const(float(on_green))
        code += "float2 P = R*.01;\n" + mower_pass()
        code += "o.xy -= axis * lay * saturate(Strength) * LZ * LZ * %.5f;\n" % (cfg.get("mow_lean", 0.3) / hmax)
        ins += [("Mow", mow, "RGB"), ("R", rt_xy, ""), ("IsGreen", is_green, ""),
                ("Strength", scalar("MowGreen" if on_green else "MowFairway", 1, -1600, 1960), "")]
        for key, pin in (("fairway", "Fair"), ("tee", "Tee"), ("green", "Green")):
            ins.append((pin, by_name[key], "R") if key in by_name else (pin, zero, ""))
    if patchy:
        # (leaning together a few metres at a time, one way in this patch, another in the next - the
        # field's value two full turns of direction - and taller or shorter together)
        code += hlsl_value_noise("pl_a", "R / %.1f" % (PATCH_LEAN_M * 100.0), "pla")
        code += hlsl_value_noise("pl_b", "R / %.1f + 13.1" % (PATCH_LEAN_M * 70.0), "plb")
        code += hlsl_value_noise("pl_c", "R / %.1f + 47.9" % (PATCH_LEAN_M * 80.0), "plc")
        code += ("float pl_t = pl_a * 12.566;\n"
                 "o.xy += float2(cos(pl_t), sin(pl_t)) * (0.4 + 0.6 * pl_b) * LZ * LZ * %.5f;\n"
                 "o.z += LZ * %.4f * (pl_c * 2 - 1);\n") % (PATCH_LEAN / hmax, PATCH_HEIGHT)
        ins += [("R", root_xy, "")]
        # The mower misses tufts right at the sand cut. Keep their roots on
        # the same mask, with an uneven silhouette over the exposed soil.
        ins += [s for s in samples if s[0] == "Bunker"]
        code += """
float rim = smoothstep(.445,.493,Bunker);
float clump = smoothstep(.28,.75,pl_b);
o.z += rim * (.19+.41*clump) * LZ * (1-Fade);
o.xy += rim * clump * float2(cos(pl_t),sin(pl_t)) * .23 * LZ * (1-Fade);
"""
    if kind != "rough_far":
        ins += list(contact_uniforms(mat)) + [("BladePos", wp, "")]
        code += """
// Bend about the root. A rolling ball parts the tips before reaching
// them. The undisturbed wind and mowing lean return behind the ball.
float3 toBall = BladePos.xyz - Footprint.xyz;
float rr = dot(toBall.xy,toBall.xy);
if (rr < 25 && abs(toBall.z)<12) {
    float h = max(0,LZ);
    float bend = (1-smoothstep(2.,23.,rr))*smoothstep(0.,.64,h);
    o.xy += toBall.xy * rsqrt(max(.05,rr)) * min(2.38,h*.78)*bend;
    o.z -= h*.53*bend;
}
float3 toCut = BladePos.xyz - TornTurf.xyz;
if (dot(toCut,toCut)<625) {
    float2 r = float2(dot(toCut.xy,CutAxis.xy),dot(toCut.xy,float2(-CutAxis.y,CutAxis.x)));
    r /= max(float2(.1,.1),CutAxis.zz*float2(1.,.39));
    float cut = 1-smoothstep(.26,.66,dot(r,r));
    o.z -= cut*(max(0,LZ)+.35);
}
"""
    code += "o *= K;\no.z -= (1 - K) * (LZ + 3) + LZ * Fade;\nreturn o;"
    wpo = custom(code, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ins, -1100, 1200)
    mel.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    # colour: root to tip (a little past linear: most of what shows is the upper blade), a dry tip on
    # a few, each blade lighter or darker; the photo's light and shade, as the ground has it
    up_c = E(unreal.MaterialExpressionPower, -1550, 260)
    mel.connect_material_expressions(t_up, "", up_c, "Base")
    mel.connect_material_expressions(const(0.8, -1650, 300), "", up_c, "Exp")
    col = lerp(const3(cfg["root"], -1450, 200), const3(cfg["tip"], -1450, 240), up_c, -1300, 250)
    dried = lerp(col, op(unreal.MaterialExpressionMultiply, const3(cfg["dry"], -1450, 420), t_up, -1350, 420), t_dry, -1150, 300)
    vary = op(unreal.MaterialExpressionAdd, const(1.0 - cfg["vary"], -1300, 480), op(unreal.MaterialExpressionMultiply, t_rand, const(2 * cfg["vary"], -1450, 520), -1300, 520), -1150, 480)
    col = op(unreal.MaterialExpressionMultiply, dried, vary, -1000, 350)
    if cfg.get("hue"):
        # (and its own hue: a little yellower or bluer, from its random value)
        col = custom("float h = frac(Rand * 7.31); float3 t = lerp(float3(1.1, 1.03, 0.72), float3(0.86, 1.0, 1.18), h); return Col * lerp(float3(1, 1, 1), t, %.3f);" % cfg["hue"],
                     unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("Rand", t_rand, ""), ("Col", col, "")], -950, 300)
    if patchy:
        # (the rough's patches, as the ground under the blade has them - worked out once a vertex, the
        # blade's root the same up it - and each patch of blades its own a little lighter or darker)
        try:
            pf = custom(rough_patch_code("R", "V"), unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                        [("R", root_xy, ""), ("V", scalar("RoughVary", 1.0, -1100, 160), "")], -950, 120)
            try:
                vi = E(unreal.MaterialExpressionVertexInterpolator, -850, 120)
                mel.connect_material_expressions(pf, "", vi, "")
                pf = vi
            except Exception:
                warn("Turf %s: the rough's patches worked out per pixel (%s)" % (kind, traceback.format_exc().splitlines()[-1]))
            col = op(unreal.MaterialExpressionMultiply, col, pf, -800, 300)
            pir = E(unreal.MaterialExpressionPerInstanceRandom, -1000, 60)
            cv = op(unreal.MaterialExpressionAdd, const(1.0 - CLUMP_VARY, -1000, 20), op(unreal.MaterialExpressionMultiply, pir, const(2 * CLUMP_VARY, -1000, 100), -900, 60), -850, 40)
            col = op(unreal.MaterialExpressionMultiply, col, cv, -750, 300)
        except Exception:
            warn("Turf %s: no patches (%s)" % (kind, traceback.format_exc().splitlines()[-1]))
    ph = param_sample(mat, "Photo", uv, -1900, 600, S.SAMPLERTYPE_COLOR)
    photo_blur(ph)
    lum = E(unreal.MaterialExpressionDotProduct, -1700, 600)
    mel.connect_material_expressions(ph, "RGB", lum, "A")
    mel.connect_material_expressions(const3((0.2126, 0.7152, 0.0722), -1850, 700), "", lum, "B")
    lo_hi = cfg.get("shade", (0.75, 1.25))
    shade = op(unreal.MaterialExpressionMin,
               op(unreal.MaterialExpressionMax, op(unreal.MaterialExpressionDivide, lum, const(0.3, -1700, 700), -1550, 600), const(lo_hi[0], -1550, 700), -1400, 600),
               const(lo_hi[1], -1400, 700), -1250, 600)
    col = op(unreal.MaterialExpressionMultiply, col, shade, -900, 400)
    roughness = const(cfg.get("rough", 0.58 if cfg.get("cut") else 0.65), -500, 820)
    if mow is not None:
        # Pixel masks use world XY. Root transforms belong to the vertex stage.
        fields = {k: param_sample(mat, "Mask_" + k, uv, -1900, 2700+i*150, S.SAMPLERTYPE_LINEAR_GRAYSCALE)
                  for i, k in enumerate(("fairway", "tee", "green"))}
        tee = custom("return smoothstep(.48,.52,T);", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                     [("T", fields["tee"], "R")], -1500, 2900)
        finish = mown_finish(mat, custom, mow, fields, is_green, tee, const(1.0))
        col = custom("return C*F.rgb;", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                     [("C", col, ""), ("F", finish, "")], -800, 450)
        roughness = custom("return saturate(R+F.a);", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                           [("R", roughness, ""), ("F", finish, "")], -370, 820)
    # the designer's colours: the kind's own (Tint), and for the mown cuts the fairway's or the
    # green's look (TurfTint, as the ground under them takes it: AOTGRuntimeCourse::SetTurfLook)
    for i, pname in enumerate(("Tint", "TurfTint")):
        p = E(unreal.MaterialExpressionVectorParameter, -900, 250 - i * 80)
        p.set_editor_property("parameter_name", pname)
        p.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
        col = op(unreal.MaterialExpressionMultiply, col, p, -700, 350 - i * 40, "", "RGB")
    # (depth: low down among the others a blade is in their shade, sun or not - the grass casts no
    # shadows, so its lower blade is darkened here, from depth[0] at the root to none depth[1] of the
    # way up; and lit through from behind only up where the light reaches. Without it the rough was lit
    # evenly root to tip, and read as painted)
    sss_col = col
    if cfg.get("depth"):
        d0_, d1_ = cfg["depth"]
        deep = E(unreal.MaterialExpressionSmoothStep, -800, 150)
        mel.connect_material_expressions(const(0.0, -950, 120), "", deep, "Min")
        mel.connect_material_expressions(const(d1_, -950, 160), "", deep, "Max")
        mel.connect_material_expressions(t_up, "", deep, "Value")
        k_d = lerp(const(d0_, -800, 100), const(1.0, -800, 60), deep, -650, 120)
        col = op(unreal.MaterialExpressionMultiply, col, k_d, -550, 300)
        sss_col = op(unreal.MaterialExpressionMultiply, col, deep, -550, 520)
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    # lit through from behind: a warmer, yellower green
    # (sss: how strongly - the rough's long blades glow lime against the sun, as a real lawn's do)
    k_ = cfg.get("sss", 1.0)
    mel.connect_material_property(op(unreal.MaterialExpressionMultiply, sss_col, const3((0.95 * k_, 1.05 * k_, 0.5 * k_), -650, 600), -500, 560), "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    # (in the turf's own shade low down)
    ao = lerp(const(cfg.get("ao_root", 0.6), -650, 750), const(1.0, -650, 790), up_c, -500, 760)
    try:
        mel.connect_material_property(ao, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    except Exception:
        pass
    mel.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    # (the mown cuts' short, flat-lying blades: hardly any - Unreal's specular climbs to a mirror at a
    # low angle unless it's under about 0.25, and seen along the ground they glared with the sky, a
    # pale band whatever their colour)
    spec = const(cfg.get("spec", MOWN_SPEC if cfg.get("cut") else 0.4), -500, 880)
    if mow is not None:
        spec = dew_specular(mat, custom, spec, const(1.0))
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


# The rough's blades' widths, % of as made, each its own copy of the patch (the rough itself is 100;
# OTGCourseGrass.cpp's RoughWidths the same)
ROUGH_WIDTHS = (27, 40, 58, 82)


def make_rough_width(pct):
    """SM_Turf_rough_w<pct>: the rough's patch with its blades pct% as wide, the same blades otherwise
    (the same seed), drawn with the rough's material, M_Turf_rough"""
    import tempfile
    cfg = dict(TURF_GRASS["rough"])
    cfg["width_mm"] = tuple(w * pct / 100.0 for w in cfg["width_mm"])
    name = "SM_Turf_rough_w%d" % pct
    tmp = os.path.join(tempfile.gettempdir(), "OTG_Turf_rough_w%d.glb" % pct)
    write_glb(tmp, *cut_patch("rough", cfg))
    meshes = static_meshes(import_file(tmp, CONTENT + "/Turf/rough_w%d" % pct, name))
    mesh = ([m for m in meshes if m.get_name() == name] or meshes or [None])[0]
    if mesh is None:
        raise RuntimeError("the rough's %d%% patch didn't import" % pct)
    mat = unreal.load_asset(CONTENT + "/M_Turf_rough")
    for i in range(len(mesh.get_editor_property("static_materials"))):
        mesh.set_material(i, mat)
    nanite_on(mesh)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    return mesh


def nanite_on(mesh):
    """Nanite on, as the rough's own patch has it: with no shape preservation (UE 5.8 has no
    preserve_area - make_rough_width failed on it and saved none of this; preserving the blades' area
    drew the mid-distance rough as a dark blue-green wall). Headless there's no
    StaticMeshEditorSubsystem: the settings go on the mesh and it's built again"""
    ns = mesh.get_editor_property("nanite_settings")
    ns.set_editor_property("enabled", True)
    sub = None
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    except Exception:
        pass
    if sub is not None:
        sub.set_nanite_settings(mesh, ns, True)
    else:
        mesh.set_editor_property("nanite_settings", ns)
        try:
            mesh.build()
        except Exception:
            pass


def make_cut_turf():
    """Every kind of turf made again with these blades and this material (build_course.py's
    make_turf_type, which calls turf_patch and turf_material: these, from here on)."""
    global turf_patch, turf_material
    turf_patch = cut_patch
    turf_material = cut_material
    for k, cfg in TURF_CUTS.items():
        cfg = dict(cfg)
        cfg.setdefault("masks", {"green": ["green"], "fringe": ["fringe"], "fairway": ["fairway", "tee"]}.get(k, ["rough"]))
        TURF_GRASS[k] = cfg
    # (the far-off rough from the new rough, as build_course.py makes it)
    far = dict(TURF_GRASS["rough"])
    far.update({"blades": max(40, far["blades"] // 4), "width_mm": (far["width_mm"][0] * 2.0, far["width_mm"][1] * 2.2),
                "patch_cm": far["patch_cm"] * 2, "density": far["density"] / 12.0, "draw_m": (330.0, 400.0), "scale": (1.1, 1.45),
                "clumps": 0, "segs": 2})
    TURF_GRASS["rough_far"] = far
    if os.environ.get("OTG_ONLY") in ("turf", "living"):
        for kind in ("fairway", "green", "rough", "rough_clump", "rough_far"):
            cut_material(kind, meta["sizeMetres"] * 100.0)
        return
    # (the rough's patch again with its blades thinner, each its own mesh with the rough's material:
    # OTGCourseGrass.cpp picks one by the designer's Blade width and how far the patches are spread)
    for f in ROUGH_WIDTHS:
        step("Turf rough at %d%% width" % f, lambda f=f: make_rough_width(f))
    only = [k.strip() for k in os.environ.get("OTG_TURF_ONLY", "").split(",") if k.strip()]
    for kind in TURF_GRASS:
        if only and kind not in only:
            continue
        made = []
        step("Turf " + kind, lambda kind=kind: made.append(make_turf_type(kind)))
        # (Nanite keeps the thin blades' area as it simplifies them far off, instead of losing them)
        try:
            mesh = made[0]
            ns = mesh.get_editor_property("nanite_settings")
            ns.set_editor_property("preserve_area", True)
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, ns, True)
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        except Exception:
            pass
    log("Turf (make_turf.py): %s" % ", ".join(k for k in TURF_GRASS if not only or k in only))


if RUNTIME:
    make_cut_turf()
