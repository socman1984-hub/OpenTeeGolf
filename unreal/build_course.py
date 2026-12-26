# Build an OpenTeeGolf course in Unreal Engine 5 from the game's export (a prototype).
# Run inside the Unreal Editor (Tools > Execute Python Script), with the "Python Editor Script
# Plugin" enabled. See README.md next to this file for the steps.
#
#   1. Run with EXPORT_DIR set: it prints the Landscape import settings for heightmap.png.
#   2. Import the landscape by hand with those settings (Landscape mode > Manage > Import from File).
#   3. Run again. It builds:
#        - the ground: the aerial photo for colour, the game's lawn, rough and sand textures for
#          close-up detail and relief, blended by the course's surface masks
#        - 3D grass on the rough (Unreal's landscape grass)
#        - the trees: the game's own tree models, each where the game plants it, turned and sized
#          the same (placeholder shapes if the models weren't exported)
#        - the water: every pond and stream surface at its level
#        - a marker on every tee and pin
#      Each part is reported in the Output Log; one failing doesn't stop the rest.
#
# Coordinates (from the export): X east, Y south, Z up, centimetres; the landscape's north-west
# corner at 0, 0.

import json
import os
import traceback
import unreal

# ---- set this to the course's export folder (OpenTeeGolf/exports/<course id>)
# (the game's assets, make_game_assets.py, set OTG_RUNTIME: the materials and meshes exported courses are built with at run time)
EXPORT_DIR = os.environ.get("OTG_EXPORT_DIR") or os.path.join(os.environ.get("OTG_SCRIPT_DIR") or os.path.dirname(os.path.abspath(__file__)), "..", "exports", "Majestic_Springs_Golf_Club")

# Which parts to build on this run (False: leave what's in the level as it is). Building only what
# changed is much quicker: the ground's material takes the longest (Unreal compiles its shaders).
BUILD = {"ground": True, "trees": True, "water": True, "boulders": True, "markers": True, "props": True}
if os.environ.get("OTG_EXPORT_DIR"):
    BUILD = {k: True for k in BUILD}
# Imported pictures and models are reused on later runs; True imports them all again (after a new
# export of the course from the game)
REIMPORT = not (os.environ.get("OTG_RUNTIME") and os.environ.get("OTG_ONLY") in ("forest", "scenery", "turf", "region", "living", "ground", "buildings"))

# The game's ground textures (CC0), next to the exports folder
GAME_TEXTURES = os.path.normpath(os.path.join(EXPORT_DIR, "..", "..", "public", "textures"))
if os.environ.get("OTG_RUNTIME"):
    # The commandlet runs a temporary copy of this script, without a course export.
    project = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    GAME_TEXTURES = os.path.normpath(os.path.join(project, "..", "..", "public", "textures"))
# Their average colours (linear), as in the game (scene.js GROUND_MEAN): dividing by them keeps
# the photo's colour and adds only the textures' detail
# (the mown turf: unreal/textures/turf_*.jpg, ambientCG Grass005 at its full 2K - the web game's
# lawn_*.jpg is the same grass at 1K, used when they're missing)
GROUND_MEAN = {"lawn": (0.137, 0.239, 0.0275), "rough": (0.118, 0.152, 0.03)}
# The ground under the rough close by: thatch - moss, soil and twigs (unreal/textures/thatch_*.jpg,
# ambientCG Ground037, CC0) - in place of the rough's own top-down grass, which seen between the blades
# read as a bright, wavy pattern. Full up to THATCH_M[0] m off, gone by THATCH_M[1], THATCH_AMOUNT of it;
# over its own average, so the rough's palette colour still sets its green
THATCH_MEAN = (0.336, 0.311, 0.110)
THATCH_TILE_M = 1.6
THATCH_M = (12.0, 40.0)
THATCH_AMOUNT = 0.85
DETAIL_TILE_M = 2.5       # metres each ground texture covers
DETAIL_FADE_M = (60.0, 220.0)   # the ground textures' detail eased off between these distances...
DETAIL_NEAR = 1.0               # the ground textures' detail close by (0.85 read as a soft, washed turf up close)
DETAIL_FAR = 0.35               # ...to this much of it far off
# The surface masks are always in memory (never streamed: streamed down, the course's edges go
# blocky), so a big course's 8192-pixel masks are kept at this size: they're smooth distance fields,
# so the edges still follow the outlines (a dozen masks: 0.25 GB at 4096, 1 GB at 8192). The mowing
# directions, which change only between holes, at half this.
MASK_MAX_PX = 4096
# The bed under ponds and streams (seen through the clear water): stones and gravel in patches
# over silt, darker toward the middle where it's deeper. The pebbles are make_bed_texture.py's
# (unreal/textures). BED_TILE_M: metres one copy of the pebbles covers (a second copy, BED_BIG
# times larger, makes the patches of bigger stones); BED_PATCH_M: how big the patches are;
# BED_SILT: the silt's colour and BED_SILT_MAX how much of the bed it covers at most; BED_TINT:
# the stones' colour (x the texture's); BED_DEEP: how dark the middle gets (x)
BED_TILE_M = 1.3
BED_BIG = 2.4
BED_PATCH_M = 9.0
# (all wet and darker than dry ground would be: BED_SILT 0.30, BED_TINT 0.95 and BED_DEEP 0.7 until 2026-12-12 read
# as a bright beige band through the shallow water all round a pond. Now dark olive silt, stones dulled by algae,
# and the bed dark by BED_DEEP_M, so it fades into the deep water - with the ponds' murk, OTGWaterEws.cpp)
BED_SILT = (0.035, 0.033, 0.022)
BED_SILT_MAX = 0.55
BED_TINT = (0.36, 0.36, 0.3)
BED_DEEP = 0.1
BED_DEEP_M = 2.4   # (metres in from the shore by which the bed is BED_DEEP dark - before the water's own murk hides it)
# Pebbles lie only on a stream's flat bottom (layer_stream.png, from the web version's derive-layers.js): where the
# ground's normal is steeper than BED_FLAT (its upward part, the lower value: fully mud; the higher:
# fully stones, wavering a little from place to place), and in ponds and on the banks it's mud
# (make_bed_texture.py's creekmud) - with a few gravel patches in a pond's shallows (POND_GRAVEL)
BED_FLAT = (0.955, 0.985)
BED_INNER = (0.54, 0.6)   # (and only this far into the water: the water's field, 0.5 on the edge, 1 three metres in)
POND_GRAVEL = 0.45
MUD_TINT = (0.24, 0.245, 0.18)   # (wet, a little green with algae: 0.95, 0.9, 0.85 read as pale sand, far lighter than the grass)
# The bank round the water: wet mud for up to BANK_M metres out from the water's edge, the width
# wandering along the shore and in some stretches none (grass to the edge); BANK_DARK: how much darker
# the wet mud is than the dry; BANK_GRASS: how much of the (wet, darkened) turf stays in it - grass
# growing through the mud rather than a bare strip; BANK_SOFT: the patches' lightness range that sets
# its width - wide, so its outer edge fades into the grass (0.28..0.45 until 2026-12-12 cut it off in
# ragged flecks of orange mud over the turf)
BANK_M = 0.9
BANK_DARK = 0.5
BANK_GRASS = 0.4
BANK_SOFT = (0.2, 0.55)
# The designer's Water tab (OTGWaterDesign.h) picks the water's edge and the pond bottom from a few looks:
# they're the material's Bank_* and Bed_* parameters (each 0 = as above, so a course with none picked looks
# the same), sharing the unraked sand between bank and bed (the ground is near 64 textures).
# The sand, wet: BED_SAND_TINT under the water, BANK_SAND_TINT on the bank;
# the pebbles on a stony bank BANK_STONE_TINT
BED_SAND_TINT = (0.55, 0.52, 0.45)
BANK_SAND_TINT = (0.8, 0.77, 0.7)
BANK_STONE_TINT = (0.55, 0.55, 0.5)
BED_TEXTURES = os.path.normpath(os.path.join(os.path.dirname(os.path.dirname(GAME_TEXTURES)), "unreal", "textures"))
# GROUND TEXTURES: a shader can bind 64 textures (D3D12), and the ground's Nanite base pass has 62 - its
# own 51 (37 the game sets: the photo, the 2 mask packs and 4 masks, the mowing, water look, forest floor
# and terrain margin maps, the turf slots' 24 and the bunker's 2; and 14 fixed ones) and 11 of the
# engine's. Past 64 the whole ground fails to compile when the game is cooked - only a warning in the
# cook's log - and draws as Unreal's grey checkerboard in the packaged game (0.39.0 at 67, and 0.43.0
# at 67 again, when each of the 11 masks was a texture). Count before adding a texture read to
# build_ground; MASK_PACKS has an alpha channel free. make_release.ps1 stops on that warning.
# The car parks' asphalt (Content/AsphaltMat's set 4: fine stones, even wear) and the cart paths'
# (Content/Asphalt_Rough_01: newer, finer, even - set 4 read as a dusty dirt track close up), at 2048 and
# as light on average as the web version's asphalt_color.jpg was, so PATH_TINT and ROAD_TINT (and the
# /0.208 they're divided by) still give the same shade. One normal map for both (Asphalt_Rough_01's, its
# fine relief): the ground material is near its 64 textures
ASPHALT_COLOR = os.path.join(BED_TEXTURES, "asphalt_color.jpg")
PATH_ASPHALT_COLOR = os.path.join(BED_TEXTURES, "path_asphalt_color.jpg")
ASPHALT_NORMAL = os.path.join(BED_TEXTURES, "asphalt_normal.jpg")
# (metres a copy of it covers: its stones a centimetre or two across; larger, they read as flakes)
ASPHALT_TILE_M = 1.5
# The fallback for cuts without a dedicated texture is Megascans Cut Grass
# when installed, or the ambientCG turf above. The grass designer can still
# select any of the Fab surfaces for each slot (OTGCourseGrass.cpp).
# Megascans Cut Grass sfenffsa: an even speckle, nothing in it to repeat. (Grass Cut pjvqk0, tried as the
# default for its separate blades, has pale bits of debris that showed as a grid every 2.5 m.) Its 4K maps
# where there (the game uses a surface's 4K set where it has one - make_game_assets.py fab_turf_maps,
# OTGCourseGrass.cpp TurfTextureMaps), else its 2K ones
FAB_TURF_SETS = ("/Game/Fab/Megascans/Surfaces/Cut_Grass_sfenffsa/High/sfenffsa_tier_1/Textures/T_sfenffsa_4K_",
                 "/Game/Fab/Megascans/Surfaces/Cut_Grass_sfenffsa/Medium/sfenffsa_tier_2/Textures/T_sfenffsa_2K_")
# The surfaces whose ground texture the grass designer picks, each its own (OTGCourseGrass.cpp
# TurfSlots: keep the two the same): fairways, tees, greens, collars, the first cut - and the rough and
# the tall grass, whose own ground (the rough's baked grass, its thatch close by) stays unless a texture
# is picked for them (TURF_OPT_IN: Turf_<slot>_On)
TURF_SLOTS = ("fairway", "tee", "green", "fringe", "cut1", "rough", "native")
# The ground textures baked by make_grass_textures.py, in the order
# shown in OTGCourseGrass.cpp's OwnCuts. The normal map follows the colour.
OWN_CUTS = ("tee", "fairway", "fringe", "green", "rough", "native")
TURF_SPECIES = ("bentgrass", "bermuda", "ryegrass", "fescue")
# The golf turf pack supplies the first cut default and unraked
# sand for the banks. Its other cuts remain available in the Grass tab.
GOLF_TURF = "/Game/GolfTurf/Textures/T_GT_"
GOLF_TURF_SLOTS = {"fairway": "Fairway", "tee": "Tee", "green": "Green", "fringe": "Fringe", "cut1": "SemiRough",
                   "rough": "Rough", "native": "Rough"}
TURF_OPT_IN = ("rough", "native")
# The surfaces that can mix more grasses in (the course editor's Grass tab: OTGCourseGrass.cpp ApplyTurfTexture)
TURF_MIX_SLOTS = ("fairway", "tee", "green", "rough", "native")
TURF_TWO = (0.1, 0.45)      # the turf's second, larger repeat (hiding the first's grid): this much close by..
TURF_TWO_M = (8.0, 35.0)    # ..to this much far off, between these distances
# The game's turf colours (linear; scene.js terrain shader): the photo gives only light and shade on
# the grass, the colour is the turf's own - deep, even greens rather than the photo's lime and grey.
# The mown turf only a little brighter and greener than the rough (it was 60% brighter: lime fairways
# and greens on a dark rough), set apart by its mowing stripes as a real course's is
TURF = {"fairway": (0.04, 0.061, 0.016), "green": (0.04, 0.066, 0.017), "rough": (0.045, 0.066, 0.018), "bunker": (0.52, 0.41, 0.25),
        "water": (0.03, 0.03, 0.018),   # (the pond floor under Unreal's water: dark silt, not the photo's pale water)
        "native": (0.085, 0.095, 0.035)}   # (under the tall grass: its own mix of green and straw, so it carries on when the blades end)
# The photo's light and shade on the turf: its brightness over 0.3, kept within these (a narrower
# range: an evener fairway, less of the photo's blotches - and each cut nearer its palette colour
# whatever the photo: OTGPalette.h, unreal/tests/turf_colours.py). Golf sims that read as real show
# soft patches a few metres across, lighter and darker by 5-8%: at 0.9..1.1 the fairways read as one
# flat colour, so a little wider
TURF_SHADE = (0.85, 1.15)
# Patches (the stream bed's stones and silt, the bank's width, the meadow's grasses and flowers)
# are read from the rock texture's lightness seen much larger: its linear lightness is about 0.07
# to 0.12, so it's weighted up to about 0.27..0.46 (median 0.35), the range the thresholds use
PATCH_LUM_W = (1.17, 1.56, 1.17)
# The cart paths: asphalt too, a little lighter than the car parks' (worn by carts and sun), so they
# still read against the grass (they were concrete-light, 0.36, before the asphalt pack)
PATH_TINT = (0.10, 0.098, 0.093)
# The public roads and paved car parks (layer_road.png): dark asphalt, as the web version paints them
ROAD_TINT = (0.062, 0.061, 0.058)
# Mowing stripes on the fairways, tees and greens: bands along each hole's line of play
# (layer_mow.png, from the web version's derive-layers.js), MOW_WIDTH_M wide (fairway, green), lighter and darker by
# MOW_CONTRAST (fairway, green) - and, as real stripes, which band is light depends on which way you
# look along them, and they fade looking across. The fringe round each green: its own deeper green.
MOW_WIDTH_M = (3.2, 1.2)
MOW_CONTRAST = (0.11, 0.08)
# (the tees: this much of the fairways' stripes - tuned against reference golf-sim screenshots, 2026-12-09, whose tees
# are an even green close up; at full strength the tee under the ball read as wide fanned bands)
MOW_TEE = 0.2
FRINGE = (0.036, 0.057, 0.015)   # (the cart paths' concrete, as prop_material's)
ROUGH_SHADE = 0.55        # the ground under the rough's blades: this much of its colour close by,
ROUGH_SHADE_M = (35, 85)  # back to all of it between these distances (m; the rough's blades: 70-100 m)
# The rough's patches: soft areas a few metres across a little lighter and yellower or darker and
# bluer, with a few drier spots - golf sims that read as real show their rough mottled so, where ours
# was one even green. One field over the course (world position, value noise), read the same by the
# ground (build_course.py) and by the blades standing on it (make_turf.py cut_material, at each blade's
# root), so the two agree. Its strength the material's RoughVary (OTG.Grass.RoughVary at run time).
ROUGH_PATCH_M = (7.0, 1.8)  # the field's two sizes (m)
ROUGH_PATCH_LIGHT = 0.12    # lighter or darker by up to this
ROUGH_PATCH_WARM = 0.07     # the lighter patches this much redder (yellower)..
ROUGH_PATCH_COOL = 0.12     # ..and this much less blue; the darker ones the other way
ROUGH_PATCH_DRY = 0.18      # the dry spots (a third field's highest): this far toward straw


def hlsl_value_noise(out, p, tag):
    """HLSL lines: float <out> = smooth value noise at float2 <p> (one per whole unit), 0..1 (Dave
    Hoskins' hash: no sin, so it holds over a course's thousands of cells)"""
    lines = ["float2 %s_i = floor(%s); float2 %s_f = frac(%s); %s_f = %s_f * %s_f * (3 - 2 * %s_f);" % ((tag, p) * 2 + (tag,) * 4)]
    hs = []
    for j, off in enumerate(("0, 0", "1, 0", "0, 1", "1, 1")):
        h = "%s_h%d" % (tag, j)
        lines.append("float3 %s = frac(float3(%s_i + float2(%s), (%s_i + float2(%s)).x).xyz * 0.1031); %s += dot(%s, %s.yzx + 33.33);" % (h, tag, off, tag, off, h, h, h))
        hs.append("frac((%s.x + %s.y) * %s.z)" % (h, h, h))
    lines.append("float %s = lerp(lerp(%s, %s, %s_f.x), lerp(%s, %s, %s_f.x), %s_f.y);" % (out, hs[0], hs[1], tag, hs[2], hs[3], tag, tag))
    return "\n".join(lines) + "\n"


def rough_patch_code(p="P", v="V"):
    """HLSL (a Custom node's body): the rough's colour, times this, at world position float2 <p> (cm),
    <v> of the way (0: none)"""
    big, small = ROUGH_PATCH_M
    code = hlsl_value_noise("rp_a", "%s / %.1f" % (p, big * 100.0), "rpa")
    code += hlsl_value_noise("rp_b", "%s / %.1f + 31.7" % (p, small * 100.0), "rpb")
    code += hlsl_value_noise("rp_c", "%s / %.1f + 71.3" % (p, small * 60.0), "rpc")
    code += ("float rp_d = clamp(((0.6 * rp_a + 0.4 * rp_b) - 0.5) * 2.5, -1, 1);\n"
             "float3 rp_m = (1 + %.4f * rp_d) * float3(1 + %.4f * rp_d, 1, 1 - %.4f * rp_d);\n"
             "rp_m = lerp(rp_m, rp_m * float3(1.25, 1.05, 0.6), smoothstep(0.74, 0.92, rp_c) * %.4f);\n"
             "return lerp(float3(1, 1, 1), rp_m, %s);") % (ROUGH_PATCH_LIGHT, ROUGH_PATCH_WARM, ROUGH_PATCH_COOL, ROUGH_PATCH_DRY, v)
    return code
TURF_GRAZE_DARK = 0.72    # the mown turf's colour looking along it at the horizon (the blades' sides and shade)
TURF_GRAZE_EXP = 2.5      # (how quickly it darkens toward the horizon: Fresnel exponent)
GROUND_SPECULAR = 0.03   # (0.1 until 2026-12-09: toward the sun the mown turf took a pale sheen - make_turf.py MOWN_SPEC)
                             # the ground's specular: under about 0.25 Unreal's climb to a mirror at a low angle fades
                          # (at 0.5, and still at 0.3, the fairways and greens seen along the ground glared with the sky)
TURF_AMOUNT_MOWN = 1.0   # the same on the fairways, tees, greens and collars (the photo's lime there read as a bright carpet)
MOWN_PHOTO_OUT = 0.3      # 'near the mown cuts': all of it out to 1.2 m round them, none by 3 m (distance field units) -
                          # the photo's share kept out there, and the rough's shade off the first cut's strip
TURF_AMOUNT = 0.88     # how much of the turf colour over the photo's (the rest the photo's own)
WET_BANK = (0.4, 0.55)   # the ground darkens towards the water from 0.6 m out (mask 0.4), to this much at the edge
EDGE_SOFT_M = 0.3         # how wide the blend is at the edge of each surface
BUNKER_EDGE_SOFT_M = 0.08 # the sand's (the material's BunkerEdge): wider, a yellow-olive ring of sand and rough mixed
TREE_CULL_CM = (90000, 130000)   # trees fade out between 900 and 1300 m
CONIFERS = {"pine", "loblolly", "redcedar", "douglasfir", "ponderosa", "spruce", "cypress", "baldcypress", "hemlock", "juniper", "holly"}


# Unreal's own trees (from Fab), used in place of the game's broadleaf trees: every whole-tree mesh
# in these folders (the wind-animated ones). Each game tree gets the one closest to its height, so
# small trees aren't stretched giants; conifers (none in these packs) keep the game's models.
# Leave the list empty to use the game's models for every tree.
UE_BROADLEAF_FOLDERS = ["/Game/EuropeanBeech/Geometry/SimpleWind", "/Game/EuropeanHornbeam/Geometry/SimpleWind"]
UE_TREE_KINDS = ("_Forest_", "_Field_")      # (not the saplings and seedlings)
# Conifers: whole trees exported from the Megaplants' Procedural Vegetation Editor (its Export saves
# "Tree_..." meshes next to the graph, or put them in /Game/OTG_Conifers); the game's own models if
# there are none. (Only meshes named Tree_ or SM_: not the branch and twig parts beside them.)
UE_CONIFER_FOLDERS = ["/Game/OTG_Conifers", "/Game/Megaplant_Library/Tree_Norway_Spruce", "/Game/Megaplant_Library/Tree_Baltic_Pine"]
UE_CONIFER_NAMES = ("Tree_", "SM_")
# Turf: real blades of grass, made by this script (turf_patch) - a patch of separate blades, each
# tapering to a point and leaning over, in the turf's own colours - grown by Unreal's landscape grass
# over each surface and cut off exactly at its edge (turf_material). Per surface: the blades'
# heights and widths, how many a patch, the patch size, patches per 10 x 10 m, how far out it's
# drawn (fading out between the two: beyond, the ground's colour carries it on), and the colours
# (linear: root, tip, dry tips and their share). More blades, patches and distance cost frame rate.
TURF_GRASS = {
    "rough": {"masks": ["rough"], "height_cm": (5.0, 10.0), "width_mm": (3.0, 5.5), "lean": 0.45, "blades": 300,
              "patch_cm": 30, "density": 2400, "draw_m": (70, 100),
              # (kept: one even green, as a looked-after rough is - no straw blades, little variation;
              # a little lighter than it was, nearer the mown turf beside it)
              "root": (0.036, 0.058, 0.015), "tip": (0.092, 0.136, 0.032), "dry": (0.092, 0.13, 0.031), "dry_share": 0.0, "vary": 0.08},
    # tufts through the rough: taller clumps of the same grass, in the rough's own colours (the
    # Megascans clumps that were here came in their own straw and lime, spots all over the rough)
    "rough_clump": {"masks": ["rough"], "height_cm": (11.0, 22.0), "width_mm": (3.0, 5.0), "lean": 0.6, "blades": 90,
                    "patch_cm": 30, "density": 70, "draw_m": (60, 90), "clumps": 1, "clump_cm": 7, "scale": (0.75, 1.3),
                    "root": (0.034, 0.055, 0.014), "tip": (0.088, 0.13, 0.03), "dry": (0.088, 0.13, 0.03), "dry_share": 0.0, "vary": 0.1},
    # (a fairway is mown short and even: blades all of a height, the patches on a grid with little
    # jitter, close enough to cover the ground, and the photo's blotches mostly left out)
    "fairway": {"masks": ["fairway", "tee"], "height_cm": (1.5, 1.9), "width_mm": (2.0, 2.8), "lean": 0.12, "blades": 480,
                "patch_cm": 24, "density": 2600, "draw_m": (30, 42), "jitter": 0.3, "scale": (0.95, 1.05), "shade": (0.88, 1.12),
                "root": (0.03, 0.052, 0.012), "tip": (0.075, 0.13, 0.03), "dry": (0.13, 0.14, 0.05), "dry_share": 0.01, "vary": 0.08},
    # Tall wild grass (fescue) where the web game has deep rough and native grass - under the trees
    # and out of play (layer_native.png, from the web version's derive-layers.js): clumps of long thin blades, some
    # gone to straw, many carrying a seed head
    # (patch: where in the meadow it grows - the rock texture's light and dark this many metres
    # across, between these lightnesses, "invert" for the other patches - so the tall and the
    # short grass take turns and the flowers come in clumps)
    "native": {"masks": ["native"], "height_cm": (35.0, 85.0), "width_mm": (2.0, 3.5), "lean": 0.65, "blades": 110,
               "patch_cm": 60, "density": 320, "draw_m": (140, 200), "clumps": 4, "clump_cm": 9, "seed_share": 0.06,
               "scale": (0.7, 1.3), "patch": (16.0, 0.31, 0.39, False),
               # (tuned against reference golf-sim screenshots, 2026-12-09: a dark olive-tan fescue, few seed heads - it was
               # tip (0.09, 0.125, 0.035), dry (0.3, 0.25, 0.11) on a fifth, seed heads on 0.3: a field of it read as ripe wheat)
               "root": (0.02, 0.028, 0.008), "tip": (0.05, 0.052, 0.02), "dry": (0.09, 0.075, 0.035), "dry_share": 0.35, "vary": 0.25},
    # shorter, greener wild grass between the tall stands
    "native_short": {"masks": ["native"], "height_cm": (15.0, 35.0), "width_mm": (2.5, 4.5), "lean": 0.5, "blades": 160,
                     "patch_cm": 50, "density": 520, "draw_m": (110, 160), "clumps": 6, "clump_cm": 8, "seed_share": 0.02,
                     "scale": (0.75, 1.25), "patch": (16.0, 0.31, 0.39, True),
                     "root": (0.02, 0.03, 0.008), "tip": (0.05, 0.058, 0.02), "dry": (0.085, 0.072, 0.033), "dry_share": 0.3, "vary": 0.28},   # (as the tall grass above: it was tip (0.075, 0.115, 0.03), dry (0.24, 0.21, 0.1) on a tenth, seed heads on 0.08)
    # golden fescue, gone over: tall, wispy and floppy, most of it straw and seed heads - its own
    # patches, over the green grass's, so the meadow is a mix (as an unkept fescue rough is)
    "fescue_gold": {"masks": ["native"], "height_cm": (40.0, 95.0), "width_mm": (1.5, 2.8), "lean": 0.85, "blades": 120,
                    "patch_cm": 60, "density": 280, "draw_m": (140, 200), "clumps": 3, "clump_cm": 14, "seed_share": 0.5,
                    "scale": (0.6, 1.4), "patch": (22.0, 0.34, 0.39, False),
                    "root": (0.03, 0.04, 0.012), "tip": (0.2, 0.17, 0.07), "dry": (0.36, 0.29, 0.13), "dry_share": 0.65, "vary": 0.3},
    # tussocks: dense mounds of blades bent out every way, green and straw, here and there
    "tussock": {"masks": ["native"], "height_cm": (18.0, 45.0), "width_mm": (2.5, 4.0), "lean": 0.9, "blades": 220,
                "patch_cm": 40, "density": 90, "draw_m": (110, 160), "clumps": 1, "clump_cm": 20, "seed_share": 0.04,
                "scale": (0.6, 1.5),
                "root": (0.02, 0.028, 0.009), "tip": (0.055, 0.058, 0.022), "dry": (0.1, 0.082, 0.038), "dry_share": 0.4, "vary": 0.35},   # (as the tall grass above: it was tip (0.1, 0.12, 0.04), dry (0.3, 0.25, 0.11))
    # wildflowers: thin stems, each with a small head in its colour (the "dry" colour, on the heads)
    "flowers_yellow": {"masks": ["native"], "height_cm": (30.0, 60.0), "width_mm": (1.5, 2.5), "lean": 0.25, "blades": 18,
                       "patch_cm": 45, "density": 70, "draw_m": (70, 100), "clumps": 2, "clump_cm": 10, "seed_share": 1.0,
                       "head_len": (0.025, 0.05), "head_w": (0.008, 0.014), "patch": (9.0, 0.43, 0.48, False),
                       "root": (0.02, 0.035, 0.008), "tip": (0.06, 0.09, 0.02), "dry": (0.8, 0.55, 0.04), "dry_share": 0.0, "vary": 0.2},
    "flowers_white": {"masks": ["native"], "height_cm": (25.0, 50.0), "width_mm": (1.5, 2.5), "lean": 0.25, "blades": 16,
                      "patch_cm": 45, "density": 70, "draw_m": (70, 100), "clumps": 2, "clump_cm": 10, "seed_share": 1.0,
                      "head_len": (0.015, 0.03), "head_w": (0.012, 0.02), "patch": (11.0, 0.44, 0.49, False),
                      "root": (0.02, 0.035, 0.008), "tip": (0.06, 0.09, 0.02), "dry": (0.75, 0.74, 0.66), "dry_share": 0.0, "vary": 0.15},
    "flowers_purple": {"masks": ["native"], "height_cm": (20.0, 45.0), "width_mm": (1.5, 2.5), "lean": 0.3, "blades": 16,
                       "patch_cm": 45, "density": 60, "draw_m": (70, 100), "clumps": 2, "clump_cm": 10, "seed_share": 1.0,
                       "head_len": (0.02, 0.035), "head_w": (0.01, 0.016), "patch": (7.0, 0.44, 0.5, False),
                       "root": (0.02, 0.035, 0.008), "tip": (0.06, 0.09, 0.02), "dry": (0.3, 0.07, 0.36), "dry_share": 0.0, "vary": 0.2},
}
# (low down among the others a blade is in their shade, sun or not - the grass casts no shadow maps:
# make_turf.py's cut_material darkens it from depth[0] at the root to none depth[1] of the way up. The
# tall grasses deepest. Not the wildflowers: their heads aren't at the top of
# the blade's rise, and darkened they all but vanished)
for _k, _d in {"rough_clump": (0.55, 0.7), "native": (0.45, 0.6), "native_short": (0.5, 0.65), "fescue_gold": (0.5, 0.6),
               "tussock": (0.45, 0.65)}.items():
    # Give cut_material the same matte finish as turf_material. Its glossy defaults
    # turned the sunlit tips white. Set this before copying the distant patches.
    TURF_GRASS[_k].update(depth=_d, rough=0.85, spec=0.06, sss=0.7)
# The tall grass far off (150 to 450 m: past where the near grass fades): each kind again, with a
# third of the blades but twice as wide, a fifth as many patches, each bigger - cheap enough to draw
# that far, so the meadows keep their texture into the distance instead of going flat (the game
# draws these only from 150 m out: OTGGrass.cpp's "_far" kinds)
for _k in ("native", "native_short", "fescue_gold", "tussock"):
    _c = dict(TURF_GRASS[_k])
    _c["blades"] = max(30, _c["blades"] // 3)
    _c["width_mm"] = (_c["width_mm"][0] * 1.8, _c["width_mm"][1] * 2.0)
    _c["density"] = _c["density"] / 5.0
    _c["draw_m"] = (380.0, 450.0)
    _lo, _hi = _c.get("scale", (0.85, 1.2))
    _c["scale"] = (_lo * 1.3, _hi * 1.3)
    TURF_GRASS[_k + "_far"] = _c
# The rough far off (80 to 220 m: past where its near blades shrink away, it went bare - flat
# ground colour from 100 m on): a quarter of the blades, twice as wide, in patches twice the size,
# a twelfth as many - a texture of grass rather than blades, cheap enough to cover the rough out to
# the second shot's distance (OTGGrass.cpp's "rough_far")
_c = dict(TURF_GRASS["rough"])
_c["blades"] = max(40, _c["blades"] // 4)
_c["width_mm"] = (_c["width_mm"][0] * 2.0, _c["width_mm"][1] * 2.2)
_c["patch_cm"] = _c["patch_cm"] * 2
_c["density"] = _c["density"] / 12.0
_c["draw_m"] = (170.0, 220.0)
_c["scale"] = (1.1, 1.45)
TURF_GRASS["rough_far"] = _c

# Beyond the first of its draw_m distances a blade shrinks down into the ground, gone by
# GRASS_FADE of the way to the second (where Unreal stops drawing it): the grass thins out into the
# ground's own colour instead of popping in and out as you move
GRASS_FADE = 0.9
# In a full wind the tips of the tallest blades lean this much of their height downwind; gusts run
# across the grass in waves this far apart (cm)
GRASS_BEND = 0.4
GRASS_WAVE_CM = 900.0


def load(name):
    with open(os.path.join(EXPORT_DIR, name), encoding="utf-8") as f:
        return json.load(f)


def exists(name):
    return os.path.exists(os.path.join(EXPORT_DIR, name))


# Game-assets mode (OTG_RUNTIME set; make_game_assets.py runs it): no course. The reusable pieces an
# exported course is built from at run time (AOTGRuntimeCourse) go into the game's own content - the
# ground and turf materials with the course's pictures as parameters (Photo, Mask_<surface>, Mow;
# LandSizeM / LandSizeCm the course's size), the turf, boulder and tree stand-in assets, the water and
# path / building materials.
RUNTIME = bool(os.environ.get("OTG_RUNTIME"))
MASK_KEYS = ("fairway", "green", "tee", "bunker", "water", "rough", "native", "stream", "path", "fringe", "road")
meta = {"id": "runtime", "name": "runtime", "samples": 2017, "metresPerSample": 1, "sizeMetres": 2016,
        "landscape": {"locationZ": 0}} if RUNTIME else load("course.json")
CONTENT = os.environ.get("OTG_CONTENT") or ("/Game/OpenTeeGolf/Game/Runtime" if RUNTIME else "/Game/OpenTeeGolf/" + meta["id"])


def tiny_png(path, w, h, rgb):
    """A small one-colour PNG (8-bit grey when rgb is a number, else RGB, or RGBA of four): parameter defaults."""
    import struct, zlib
    grey = isinstance(rgb, (int, float))
    colour_type = 0 if grey else 6 if len(rgb) == 4 else 2
    row = bytes([int(rgb)] * w) if grey else bytes(list(rgb) * w)
    raw = b"".join(b"\0" + row for _ in range(h))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, colour_type, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


_defaults = {}


def default_texture(kind):
    """The parameters' defaults (made once): a blank mask, a plain photo, a mowing map along x."""
    if kind in _defaults:
        return _defaults[kind]
    import tempfile
    path = os.path.join(tempfile.gettempdir(), "OTG_Default_%s.png" % kind)
    tiny_png(path, 4, 4, {"mask": 0, "photo": (70, 90, 50), "data": (255, 128, 128), "masks": (255, 128, 0), "waterlook": (0, 0, 0),
                           "maskpack": (0, 0, 0, 0)}[kind])
    t = import_texture(path, "T_Default_" + kind, "data" if kind in ("waterlook", "maskpack") else kind if kind not in ("photo", "masks") else "color")
    if kind == "masks":
        # (packed masks - red, green, blue each a mask - as the tree packs' Mask textures are)
        t.set_editor_property("srgb", False)
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        unreal.EditorAssetLibrary.save_loaded_asset(t)
    _defaults[kind] = t
    return t


# The masks the game hands its materials four to a texture, a mask a channel (OTGCourseShared.h
# MaskPacks, AOTGRuntimeCourse::PackMasks: keep the two the same) - with a texture a mask the ground was
# past a shader's 64 textures (GROUND TEXTURES, above). The other four masks - water, rough, native,
# stream - are a texture each, Mask_<key>. A pack's pixels are a mask's own, 8 bits a channel, so a
# packed mask reads exactly as its own texture did.
MASK_PACKS = {"Masks_A": ("fairway", "green", "tee", "bunker"), "Masks_B": ("path", "fringe", "road")}
PACKED_MASK = {"Mask_" + k: (pack, "RGBA"[i]) for pack, keys in MASK_PACKS.items() for i, k in enumerate(keys)}
_pack_reads = []      # (material, pack, uv, the read): one read of a pack at a uv, while a material is made
_mask_channels = []   # (the packed masks' nodes: see _Mel)


def packed_mask(mat, name, uv, x, y):
    """A packed mask (PACKED_MASK) read at uv: its channel of its pack, as a node of its own with the one
    output - which connects where the code names a mask texture's red, "R" (_Mel)."""
    pack, channel = PACKED_MASK[name]
    read = next((r[3] for r in _pack_reads if r[0] == mat and r[1] == pack and r[2] == uv), None)
    if read is None:
        read = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x - 260, y)
        read.set_editor_property("parameter_name", pack)
        read.set_editor_property("texture", default_texture("maskpack"))
        read.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        read.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        mel.connect_material_expressions(uv, "", read, "UVs")
        _pack_reads.append((mat, pack, uv, read))
    n = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
    for ch in "rgba":
        n.set_editor_property(ch, ch == "r")
    if not mel.connect_material_expressions(read, channel, n, ""):
        raise RuntimeError("Packed mask %s: %s's %s not connected" % (name, pack, channel))
    _mask_channels.append(n)
    return n


def param_sample(mat, name, uv, x, y, sampler):
    """A texture parameter (the course's picture, set at run time) read at uv."""
    if RUNTIME and name in PACKED_MASK:
        return packed_mask(mat, name, uv, x, y)
    kind = {unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE: "mask", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR: "data"}.get(sampler, "photo")
    if name in ("WaterLook", "ForestFloor"):
        kind = "waterlook"   # (black: the game's own edge and bottom everywhere)
    n = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("texture", default_texture(kind))
    n.set_editor_property("sampler_type", sampler)
    n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    mel.connect_material_expressions(uv, "", n, "UVs")
    return n
assets = unreal.AssetToolsHelpers.get_asset_tools()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
class _Mel(object):
    """unreal.MaterialEditingLibrary, with one change: a packed mask's node (packed_mask) has one output,
    so where the code connects a mask by its texture's red, "R", it connects by that."""
    def __getattr__(self, name):
        return getattr(unreal.MaterialEditingLibrary, name)

    def connect_material_expressions(self, a, a_out, b, b_in):
        if a_out == "R" and any(a == n for n in _mask_channels):
            a_out = ""
        return unreal.MaterialEditingLibrary.connect_material_expressions(a, a_out, b, b_in)


mel = _Mel()


def log(msg):
    unreal.log("[OpenTeeGolf] " + msg)


def warn(msg):
    unreal.log_warning("[OpenTeeGolf] " + msg)


def step(name, fn):
    """Run one part of the build; report and carry on if it fails."""
    try:
        fn()
    except Exception:
        warn("%s failed:\n%s" % (name, traceback.format_exc()))


# ------------------------------------------------------------------ the landscape

def print_landscape_settings():
    L = meta["landscape"]
    log("Course: %s - %d x %d samples, %g m between samples (%.0f m across)" % (
        meta["name"], meta["samples"], meta["samples"], meta["metresPerSample"], meta["sizeMetres"]))
    log("Landscape mode > Manage > New > Import from File: %s" % os.path.join(EXPORT_DIR, "heightmap.png"))
    log("  Location: X 0, Y 0, Z %s" % L["locationZ"])
    log("  Scale:    X %s, Y %s, Z %s" % (L["scaleXY"], L["scaleXY"], L["scaleZ"]))
    log("  Resolution: %d x %d (keep the size the file has)" % (meta["samples"], meta["samples"]))


def find_landscape():
    """The landscape (preferring the Landscape itself over its streaming proxies)."""
    proxies = []
    for a in actors.get_all_level_actors():
        if isinstance(a, unreal.Landscape):
            return a
        if isinstance(a, unreal.LandscapeProxy):
            proxies.append(a)
    return proxies[0] if proxies else None


# Where the landscape really is. Unreal centres a new landscape on the Location typed in, so its
# north-west corner (the export's 0, 0) is wherever the actor ended up; the export's heights assume
# the actor at Z = landscape.locationZ. Everything placed is shifted by this.
OFFSET = unreal.Vector(0, 0, 0)


def measure_offset(land):
    global OFFSET
    loc = land.get_actor_location()
    OFFSET = unreal.Vector(loc.x, loc.y, loc.z - meta["landscape"]["locationZ"])
    log("Landscape corner at %.0f, %.0f (Z offset %.0f cm): placing everything from there" % (OFFSET.x, OFFSET.y, OFFSET.z))


def at(x, y, z):
    return unreal.Vector(x + OFFSET.x, y + OFFSET.y, z + OFFSET.z)


# ------------------------------------------------------------------ importing

def import_file(path, folder, name=None, save=True):
    """Import a file into folder; returns the assets now in that folder. (A model already imported
    into its own folder is reused unless REIMPORT.)"""
    if not name and not REIMPORT and unreal.EditorAssetLibrary.does_directory_exist(folder):
        have = [unreal.load_asset(p) for p in unreal.EditorAssetLibrary.list_assets(folder, recursive=True, include_folder=False)]
        if any(isinstance(a, unreal.StaticMesh) for a in have):
            return have
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = folder
    if name:
        task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = save
    assets.import_asset_tasks([task])
    return [unreal.load_asset(p) for p in unreal.EditorAssetLibrary.list_assets(folder, recursive=True, include_folder=False)]


def import_texture(path, name, kind="color"):
    """kind: color (sRGB), mask (linear greyscale) or normal"""
    if not REIMPORT and unreal.EditorAssetLibrary.does_asset_exist(CONTENT + "/Textures/" + name):
        return unreal.load_asset(CONTENT + "/Textures/" + name)
    import_file(path, CONTENT + "/Textures", name)
    t = unreal.load_asset(CONTENT + "/Textures/" + name)
    if t and kind == "data":
        t.set_editor_property("srgb", False)
        for prop, val in (("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP),
                          ("never_stream", True), ("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD),
                          ("power_of_two_mode", unreal.TexturePowerOfTwoSetting.NONE),
                          ("max_texture_size", MASK_MAX_PX // 2)):
            try:
                t.set_editor_property(prop, val)
            except Exception:
                pass
        unreal.EditorAssetLibrary.save_loaded_asset(t)
        return t
    if t and kind != "color":
        t.set_editor_property("srgb", False)
        t.set_editor_property("compression_settings",
                              unreal.TextureCompressionSettings.TC_GRAYSCALE if kind == "mask" else unreal.TextureCompressionSettings.TC_NORMALMAP)
        if kind == "mask":
            # (always at full detail: streamed down to a smaller copy, the course's edges go blocky)
            # (and filtered smoothly with mips: the masks are distance fields, so blending between
            # pixels follows the true outline; a point-filtered or mip-less copy comes out in steps)
            for prop, val in (("never_stream", True), ("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD),
                              ("filter", unreal.TextureFilter.TF_TRILINEAR),
                              ("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP),
                              ("power_of_two_mode", unreal.TexturePowerOfTwoSetting.NONE),
                              ("max_texture_size", MASK_MAX_PX)):
                try:
                    t.set_editor_property(prop, val)
                except Exception:
                    pass
        unreal.EditorAssetLibrary.save_loaded_asset(t)
    return t


def ground_maps(stem, extension):
    """Keep 2K as the material default. The game can substitute a complete
    4K pair at course load. Both live in the always-cooked runtime folder."""
    high = os.path.join(BED_TEXTURES, "4k")
    if RUNTIME and all(os.path.isfile(os.path.join(high, stem.lower() + "_" + k + extension))
                       for k in ("color", "normal")):
        import_ground_pair(stem, extension, high, "_4K")
    return import_ground_pair(stem, extension, BED_TEXTURES, "")


def import_ground_pair(stem, extension, source, suffix):
    """Save each texture once, after setting the format and residency."""
    maps = []
    folder = CONTENT + "/Textures"
    for kind in ("color", "normal"):
        name = stem.lower() + "_" + kind
        asset = "T_" + stem + suffix + "_" + kind
        if not REIMPORT and unreal.EditorAssetLibrary.does_asset_exist(folder + "/" + asset):
            maps.append(unreal.load_asset(folder + "/" + asset))
            continue
        import_file(os.path.join(source, name + extension), folder, asset, save=False)
        t = unreal.load_asset(folder + "/" + asset)
        t.set_editor_property("never_stream", True)
        t.set_editor_property("srgb", kind == "color")
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT
                              if kind == "color" else unreal.TextureCompressionSettings.TC_NORMALMAP)
        if suffix == "_4K":
            # The Windows world groups cook at 2048. Use the same 4096
            # group as the other high-resolution grass maps.
            t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_PROJECT02)
        if not unreal.EditorAssetLibrary.save_loaded_asset(t, False):
            raise RuntimeError("Could not save " + asset)
        maps.append(t)
    return tuple(maps)


def new_material(name):
    """An empty material: an existing one cleared and set back to plain lit and opaque (an existing
    one can't be deleted while the level uses it), or a new one"""
    path = CONTENT + "/" + name
    del _pack_reads[:], _mask_channels[:]   # (the last material's nodes)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        if isinstance(mat, unreal.Material):
            mel.delete_all_material_expressions(mat)
            for e in list(mel.get_material_expressions(mat)):   # (some, like the grass output, stay behind)
                mel.delete_material_expression(mat, e)
            for prop, val in (("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT), ("blend_mode", unreal.BlendMode.BLEND_OPAQUE),
                              ("two_sided", False)):
                try:
                    mat.set_editor_property(prop, val)
                except Exception:
                    pass
            return with_usage(mat)
        unreal.EditorAssetLibrary.delete_asset(path)
    return with_usage(assets.create_asset(name, CONTENT, unreal.Material, unreal.MaterialFactoryNew()))


def with_usage(mat):
    """The ways the course's meshes use a material (Nanite meshes, instanced grass and trees),
    declared up front: the editor adds a missing one as it goes, but a packaged game draws the
    material as the grey default instead"""
    for prop in ("used_with_nanite", "used_with_instanced_static_meshes"):
        try:
            mat.set_editor_property(prop, True)
        except Exception:
            warn("%s: %s not set" % (mat.get_name(), prop))
    return mat


def spawn_mesh(mesh, loc):
    """A static mesh actor in the level (spawn_actor_from_object makes nothing when Unreal runs
    headless, as the pack builder runs it)"""
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, loc)
    a.static_mesh_component.set_static_mesh(mesh)
    return a


def static_meshes(found):
    return [a for a in found if isinstance(a, unreal.StaticMesh)]


def mesh_box(meshes):
    """Combined bounding box (min, max Vectors, centimetres) of meshes as imported."""
    lo, hi = [1e18] * 3, [-1e18] * 3
    for m in meshes:
        b = m.get_bounding_box()
        for i, k in enumerate("xyz"):
            lo[i] = min(lo[i], getattr(b.min, k))
            hi[i] = max(hi[i], getattr(b.max, k))
    return lo, hi


# ------------------------------------------------------------------ the ground

PHOTO_TURF_LUM = 0.04     # 'Aerial photo colors': the whole photo's average brightness brought to this (linear) - its fairways then about the game's turf
PHOTO_TURF_GREY = 0.35    # and the photo's colours this far towards grey (satellite pictures' greens are lime)
PHOTO_TURF_GAIN = 1.5     # and lit turf's red and blue (shares of its green) show about this times their square: undone (PhotoTurfGain)
PHOTO_BLUR_MIPS = 2.0     # the photo read this many mips down (each halves it: 2 = about 2 m), so its pixels don't show as steps


def photo_blur(s):
    """A texture sample of the photo read PHOTO_BLUR_MIPS further down its mips: its light and shade
    without its pixels (aerial photos are about a metre a pixel; mown areas' edges come out in steps)"""
    try:
        s.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_BIAS)
        s.set_editor_property("const_mip_value", int(PHOTO_BLUR_MIPS))
    except Exception:
        warn("Photo blur not set: " + traceback.format_exc().splitlines()[-1])

def exterior_exposure(mat, colour, orm):
    """Preserve scanned normal and ORM maps. Rain tracks follow the slope
    and larger areas of fading stay continuous over adjoining mesh sections."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    node = E(unreal.MaterialExpressionCustom, -190, -240)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    node.set_editor_property("code", """
float3 P=WP*.01;
float3 N=normalize(Normal);
float roof=smoothstep(.24,.79,abs(N.z));
float2 h=normalize(float2(-N.y,N.x)+.00001);
float2 flow=float2(dot(P.xy,h),P.z);
float2 windswept=P.xy*.226+float2(.11,-.27)*P.z;
float a=max(length(ddx(P)),length(ddy(P)));
""" + hlsl_value_noise("weather", "windswept", "wearA") + hlsl_value_noise(
        "run", "flow*float2(4.8,.33)", "wearB") + hlsl_value_noise(
        "patina", "P.xy*1.62+P.z*.207", "wearC") + """
float wetFace=saturate(.45-.34*N.y-.24*N.x);
float rainmarks=smoothstep(.56,.91,run)*(1.-smoothstep(.06,.41,a));
float moss=wetFace*smoothstep(.37,.87,weather*.66+patina*.34);
float3 tint=lerp(float3(1,1,1),float3(.67,.79,.60),moss*(.54+.46*roof));
tint*=1.+.22*(weather-.51)-.145*rainmarks*(.5+.5*weather);
float sunbleach=roof*(1.-wetFace)*smoothstep(.52,.85,patina);
return Base.rgb*tint+float3(.012,.011,.008)*sunbleach;
""")
    args = [("Base", colour), ("WP", E(unreal.MaterialExpressionWorldPosition, -740, -520)),
            ("Normal", E(unreal.MaterialExpressionVertexNormalWS, -740, -700))]
    pins = []
    for name, _ in args:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    for name, source in args:
        if not mel.connect_material_expressions(source, "", node, name):
            raise RuntimeError("Missing house material input " + name)
    rough = E(unreal.MaterialExpressionComponentMask, -360, 860)
    rough.set_editor_property("r", False)
    rough.set_editor_property("g", True)
    mel.connect_material_expressions(orm, "RGB", rough, "")
    return wet_surface(mat, node, "", rough, .78, .32)


def house_materials():
    """Stream the house finishes from the best available source. One UV unit
    on the generated houses is one metre. Per-house tints are vertex colours."""
    root = os.path.join(BED_TEXTURES, "houses")
    with open(os.path.join(root, "tiles.json")) as f:
        sizes = json.load(f)
    folder = CONTENT + "/Houses"
    modes = {"Color": ("TC_DEFAULT", "SAMPLERTYPE_COLOR"),
             "Normal": ("TC_NORMALMAP", "SAMPLERTYPE_NORMAL"),
             "ORM": ("TC_MASKS", "SAMPLERTYPE_MASKS")}
    textures = {}
    for surface in sizes:
        high = os.path.join(root, "4k")
        use_high = all(os.path.isfile(os.path.join(high, surface+"_"+k+".jpg")) for k in modes)
        source = high if use_high else os.path.join(root, "2k")
        textures[surface] = {}
        for k, (compression, _) in modes.items():
            stem = surface+"_"+k
            name = "T_House_"+stem
            path = folder+"/"+name
            if os.environ.get("OTG_ONLY") == "buildings" and unreal.EditorAssetLibrary.does_asset_exist(path):
                textures[surface][k] = unreal.load_asset(path)
                continue
            if REIMPORT or not unreal.EditorAssetLibrary.does_asset_exist(path):
                import_file(os.path.join(source, stem+".jpg"), folder, name, save=False)
            t = unreal.load_asset(path)
            t.set_editor_property("srgb", k == "Color")
            t.set_editor_property("compression_settings", getattr(unreal.TextureCompressionSettings, compression))
            t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_PROJECT02)
            t.set_editor_property("never_stream", False)
            if not unreal.EditorAssetLibrary.save_loaded_asset(t, False):
                raise RuntimeError("Could not save " + path)
            textures[surface][k] = t

    mat = new_material("M_HouseExterior")
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    uv = E(unreal.MaterialExpressionTextureCoordinate, -1200, 0)
    tile = E(unreal.MaterialExpressionScalarParameter, -1200, 180)
    tile.set_editor_property("parameter_name", "TileMetres")
    tile.set_editor_property("default_value", 1.0)
    div = E(unreal.MaterialExpressionDivide, -950, 0)
    mel.connect_material_expressions(uv, "", div, "A")
    mel.connect_material_expressions(tile, "", div, "B")
    maps = {}
    for i, (k, (_, sampler)) in enumerate(modes.items()):
        node = E(unreal.MaterialExpressionTextureSampleParameter2D, -700, i*350)
        node.set_editor_property("parameter_name", k)
        node.set_editor_property("texture", textures["ArchitecturalShingles"][k])
        node.set_editor_property("sampler_type", getattr(unreal.MaterialSamplerType, sampler))
        mel.connect_material_expressions(div, "", node, "UVs")
        maps[k] = node
    colour = E(unreal.MaterialExpressionMultiply, -280, 0)
    mel.connect_material_expressions(maps["Color"], "RGB", colour, "A")
    mel.connect_material_expressions(E(unreal.MaterialExpressionVertexColor, -650, -250), "", colour, "B")
    P = unreal.MaterialProperty
    colour, rough = exterior_exposure(mat, colour, maps["ORM"])
    for node, channel, prop in ((colour, "", P.MP_BASE_COLOR), (maps["Normal"], "RGB", P.MP_NORMAL),
                                (maps["ORM"], "R", P.MP_AMBIENT_OCCLUSION), (rough, "", P.MP_ROUGHNESS),
                                (maps["ORM"], "B", P.MP_METALLIC)):
        if not mel.connect_material_property(node, channel, prop):
            raise RuntimeError("House material connection failed: " + str(prop))
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    for surface, metres in sizes.items():
        name = "MI_House_" + surface
        path = folder + "/" + name
        mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
            assets.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, mat)
        mel.set_material_instance_scalar_parameter_value(mi, "TileMetres", metres)
        for k, texture in textures[surface].items():
            mel.set_material_instance_texture_parameter_value(mi, k, texture)
        mel.update_material_instance(mi)
        if not unreal.EditorAssetLibrary.save_loaded_asset(mi, False):
            raise RuntimeError("Could not save " + path)
    log("House surfaces: " + ", ".join(sizes))


def house_brick_material():
    """Use the Hearthline brick relief and separate the clay from the mortar
    before applying the house's brick colour. No duplicate texture sets."""
    paths = ["/HearthlineHomes/Textures/T_HH_Brick_" + s for s in ("D", "N", "ORM")]
    if not all(unreal.EditorAssetLibrary.does_asset_exist(p) for p in paths):
        log("Hearthline brick maps unavailable, keeping the plugin material")
        return
    mat = new_material("M_HouseBrick")
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    S = unreal.MaterialSamplerType
    maps = []
    for i, path in enumerate(paths):
        texture = unreal.load_asset(path)
        sampler = (S.SAMPLERTYPE_COLOR, S.SAMPLERTYPE_NORMAL, S.SAMPLERTYPE_MASKS)[i]
        if i == 2 and texture.get_editor_property("compression_settings") != unreal.TextureCompressionSettings.TC_MASKS:
            sampler = S.SAMPLERTYPE_LINEAR_COLOR
        sample = E(unreal.MaterialExpressionTextureSample, -800, i * 340)
        sample.set_editor_property("texture", texture)
        sample.set_editor_property("sampler_type", sampler)
        maps.append(sample)
    colour, normal, orm = maps
    vertex = E(unreal.MaterialExpressionVertexColor, -800, -220)
    mix = E(unreal.MaterialExpressionCustom, -360, 0)
    mix.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    # Linear RGB of typical clay is (0.40,0.15,0.10), mortar (0.59,0.57,0.54).
    # A linear combination also preserves joint coverage in distant mip levels.
    mix.set_editor_property("code", """
        float fired = max(0, (Brick.r - 1.09 * Brick.b) / 0.29);
        float joint = max(0, Brick.b - 0.10 * fired);
        return saturate(pow(saturate(Tint.rgb), 2.2) * fired + float3(.79,.76,.70) * joint);
    """)
    inputs = []
    for name in ("Brick", "Tint"):
        param = unreal.CustomInput()
        param.set_editor_property("input_name", name)
        inputs.append(param)
    mix.set_editor_property("inputs", inputs)
    if not (mel.connect_material_expressions(colour, "RGB", mix, "Brick") and
            mel.connect_material_expressions(vertex, "", mix, "Tint")):
        raise RuntimeError("Could not connect brick and vertex colours")
    P = unreal.MaterialProperty
    mix, rough = exterior_exposure(mat, mix, orm)
    for node, channel, prop in ((mix, "", P.MP_BASE_COLOR), (normal, "RGB", P.MP_NORMAL),
                                (orm, "R", P.MP_AMBIENT_OCCLUSION), (rough, "", P.MP_ROUGHNESS),
                                (orm, "B", P.MP_METALLIC)):
        if not mel.connect_material_property(node, channel, prop):
            raise RuntimeError("Brick material connection failed: " + str(prop))
    mel.recompile_material(mat)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mat, False):
        raise RuntimeError("Could not save M_HouseBrick")


def cup_opening(mat):
    """Clip the active cup in world cm, including across terrain tile seams."""
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    pos = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -840, -4100)
    cup = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -840, -3920)
    cup.set_editor_property("parameter_name", "CupXYRadius")
    cup.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    mask = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -540, -4100)
    mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    mask.set_editor_property("code", "float2 d = Pos.xy - Cup.xy; return step(Cup.z * Cup.z, dot(d,d));")
    inputs = []
    for name in ("Pos", "Cup"):
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        inputs.append(i)
    mask.set_editor_property("inputs", inputs)
    mel.connect_material_expressions(pos, "", mask, "Pos")
    mel.connect_material_expressions(cup, "", mask, "Cup")
    mel.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)


def cup_material():
    """The cup mesh supplies colour, with the finish of each surface in alpha."""
    mat = new_material("M_PuttingCup")
    vertex = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -400, 0)
    mel.connect_material_property(vertex, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(vertex, "A", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 260)
    spec.set_editor_property("r", 0.16)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def terrain_margin(mat, base, normal, fine=None):
    """Give both meshes identical colour and microdetail at exposed tile edges."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def custom(code, output, args, x, y):
        node = E(unreal.MaterialExpressionCustom, x, y)
        node.set_editor_property("code", code)
        node.set_editor_property("output_type", output)
        inputs = []
        for name, _, _ in args:
            item = unreal.CustomInput()
            item.set_editor_property("input_name", name)
            inputs.append(item)
        node.set_editor_property("inputs", inputs)
        for name, src, pin in args:
            mel.connect_material_expressions(src, pin, node, name)
        return node

    out = unreal.CustomMaterialOutputType
    wp = E(unreal.MaterialExpressionWorldPosition, -1760, 9750)
    offset = E(unreal.MaterialExpressionVectorParameter, -1760, 9970)
    offset.set_editor_property("parameter_name", "MarginUV")
    offset.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    uv = custom("return (WP.xy*.01+Map.xy)*Map.z;", out.CMOT_FLOAT2,
                [("WP", wp, ""), ("Map", offset, "")], -1500, 9800)
    edge = param_sample(mat, "TerrainMargin", uv, -1220, 9800, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    edge.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
    distant = fine is not None
    if fine is None:
        grain_uv = custom("return WP.xy / 15400.;", out.CMOT_FLOAT2, [("WP", wp, "")], -1500, 10100)
        fine = far_detail_sample(mat, grain_uv, -1220, 10100)
    # A zero scale disables the blend on courses with no real surroundings.
    weight = custom("""
float2 border = min(UV,1-UV);
return A*smoothstep(0,.003,min(border.x,border.y));
""", out.CMOT_FLOAT1, [("A", edge, "A"), ("UV", uv, "")], -860, 9760)
    # Only the survey mesh needs extra ground detail. Reuse its sampled
    # colour and grain. Keep the course material's packed inputs unchanged.
    finish = """
float grain = .25*(1+.58*(Detail.b-.5)+.32*(Patch-.5));
return lerp(Base,RGB*grain,Weight);
"""
    args = [("Base", base, ""), ("RGB", edge, "RGB"), ("Detail", fine, "RGB"),
            ("Patch", fine, "A"), ("Weight", weight, "")]
    if distant:
        args.append(("WP", wp, ""))
        finish = """
float2 p = WP.xy*.01;
float ground = smoothstep(.009,.072,RGB.g-RGB.r);
float sealed = smoothstep(-.012,.009,RGB.b-RGB.r)*(1-ground);
float2 uv = p * lerp(float2(9,9),float2(16,5),ground);
float2 footprint = fwidth(uv);
float3 hash = frac(floor(uv).xyx*float3(.1031,.1030,.0973));
hash += dot(hash,hash.yzx+33.33);
float grains = (frac((hash.x+hash.y)*hash.z)-.5)*(1-smoothstep(.33,1.4,max(footprint.x,footprint.y)));
float mottling = .83*(Detail.b-.5)+.47*(Patch-.5)+.51*grains;
float cut = sin(dot(p,float2(.82,1.19))) * ground * smoothstep(.18,.42,RGB.g);
float3 c = RGB*.25*(1+mottling*(1-.67*sealed)+.056*cut);
return lerp(Base,c,Weight);
"""
    colour = custom(finish, out.CMOT_FLOAT3, args, -340, 9740)
    relief = custom("return lerp(N,normalize(float3((Detail.rg-.5)*.24,1)),Weight);",
                    out.CMOT_FLOAT3, [("N", normal, ""), ("Detail", fine, "RGB"),
                                      ("Weight", weight, "")], -340, 10060)
    return colour, relief


def build_ground(land):
    """Landscape material: the photo for colour; lawn, rough and sand textures for detail and
    relief up close, picked by the surface masks; 3D grass on the rough."""
    N = meta["samples"]
    if RUNTIME:
        # (the course's pictures: parameters, set by the game when it builds the course)
        photo = "Photo"
        masks = {k: "Mask_" + k for k in MASK_KEYS}
    else:
        photo = import_texture(os.path.join(EXPORT_DIR, "photo.jpg"), "T_CoursePhoto")
        masks = {k: import_texture(os.path.join(EXPORT_DIR, "layer_%s.png" % k), "T_Mask_" + k, "mask")
                 for k in MASK_KEYS if exists("layer_%s.png" % k)}
    tex = {}
    for k in ("lawn", "rough", "sand"):
        tex[k] = import_texture(os.path.join(GAME_TEXTURES, k + "_color.jpg"), "T_%s_color" % k)
        tex[k + "_n"] = import_texture(os.path.join(GAME_TEXTURES, k + "_normal.jpg"), "T_%s_normal" % k, "normal")
    # the mown turf - fairways, tees, greens - at the grass's full 2K, with its roughness: no blades
    # are drawn on them, so the ground is all there is up close
    tex["lawn_r"] = None
    if os.path.exists(os.path.join(BED_TEXTURES, "turf_color.jpg")):
        tex["lawn"] = import_texture(os.path.join(BED_TEXTURES, "turf_color.jpg"), "T_turf_color")
        tex["lawn_n"] = import_texture(os.path.join(BED_TEXTURES, "turf_normal.jpg"), "T_turf_normal", "normal")
        tex["lawn_r"] = import_texture(os.path.join(BED_TEXTURES, "turf_roughness.jpg"), "T_turf_roughness", "mask")
    # Base set for slots that have no dedicated maps.
    tex["turf"] = (tex["lawn"], tex["lawn_n"], default_texture("masks"))
    for base in FAB_TURF_SETS:
        if all(unreal.EditorAssetLibrary.does_asset_exist(base + s) for s in ("B", "N", "ORM")):
            tex["turf"] = tuple(unreal.load_asset(base + s) for s in ("B", "N", "ORM"))
            log("Mown turf: Fab cut grass to start with (%s)" % base.rsplit("/", 1)[-1])
            break
    tex["turf_slot"] = {}
    for slot, name in GOLF_TURF_SLOTS.items():
        if slot in OWN_CUTS:
            continue
        maps = [GOLF_TURF + name + s for s in ("_BC", "_N", "_ORH")]
        if all(unreal.EditorAssetLibrary.does_asset_exist(m_) for m_ in maps):
            tex["turf_slot"][slot] = tuple(unreal.load_asset(m_) for m_ in maps)
    # Also reference our cuts from the ground so the cooker includes them.
    # The material reads only colour and normal (roughness comes from read_r).
    for slot in OWN_CUTS:
        tex["turf_slot"][slot] = ground_maps("OTG_" + slot, ".jpg")
    if RUNTIME:
        # Picker options, loaded only when selected. Reuse the existing
        # surface slots so the ground stays within the shader texture limit.
        for species in TURF_SPECIES:
            ground_maps("OTG_" + species, ".jpg")
    log("OpenTeeGolf ground textures: " + ", ".join(OWN_CUTS))
    sand = [GOLF_TURF + "Sand" + s for s in ("_BC", "_N")]
    if all(unreal.EditorAssetLibrary.does_asset_exist(m_) for m_ in sand):
        tex["sand"], tex["sand_n"] = (unreal.load_asset(m_) for m_ in sand)
    # Keep rake marks out of beaches and stream beds. The baked maps share a
    # physical scale, and the colour is divided by its mean for OTG.Palette.Sand.
    with open(os.path.join(BED_TEXTURES, "bunker.json")) as f:
        bunker = json.load(f)
    GROUND_MEAN["bunker"] = bunker["mean"]
    tex["bunker"], tex["bunker_n"] = ground_maps("bunker", ".png")
    # the rough: the game's own rough grass photographed from above (bake_turf.py), when it's there -
    # the ground under the blades and on past them the same grass, not the web version's texture
    if os.path.exists(os.path.join(BED_TEXTURES, "rough_baked_color.jpg")):
        tex["rough"] = import_texture(os.path.join(BED_TEXTURES, "rough_baked_color.jpg"), "T_rough_baked_color")
        tex["rough_n"] = import_texture(os.path.join(BED_TEXTURES, "rough_baked_normal.jpg"), "T_rough_baked_normal", "normal")
        try:
            GROUND_MEAN["rough"] = tuple(json.load(open(os.path.join(BED_TEXTURES, "rough_baked.json")))["mean"])
        except Exception:
            warn("rough_baked.json: " + traceback.format_exc().splitlines()[-1])
    if os.path.exists(os.path.join(BED_TEXTURES, "thatch_color.jpg")):
        tex["thatch"] = import_texture(os.path.join(BED_TEXTURES, "thatch_color.jpg"), "T_thatch_color")
        tex["thatch_n"] = import_texture(os.path.join(BED_TEXTURES, "thatch_normal.jpg"), "T_thatch_normal", "normal")
    # (the stream bed's)
    tex["rock"] = import_texture(os.path.join(GAME_TEXTURES, "rock_color.jpg"), "T_rock_color")
    if os.path.exists(os.path.join(BED_TEXTURES, "creekbed_color.png")):
        tex["bed"] = import_texture(os.path.join(BED_TEXTURES, "creekbed_color.png"), "T_creekbed_color")
        tex["bed_n"] = import_texture(os.path.join(BED_TEXTURES, "creekbed_normal.png"), "T_creekbed_normal", "normal")
    else:
        warn("No stream-bed pebbles (run make_bed_texture.py): the bed is plain rock")
        tex["bed"], tex["bed_n"] = tex["rock"], tex["sand_n"]
    if os.path.exists(os.path.join(BED_TEXTURES, "creekmud_color.png")):
        tex["mud"] = import_texture(os.path.join(BED_TEXTURES, "creekmud_color.png"), "T_creekmud_color")
        tex["mud_n"] = import_texture(os.path.join(BED_TEXTURES, "creekmud_normal.png"), "T_creekmud_normal", "normal")
    else:
        warn("No mud for the banks and ponds (run make_bed_texture.py): pebbles everywhere")
        tex["mud"], tex["mud_n"] = tex["bed"], tex["bed_n"]

    mat = new_material("M_CourseGround_Runtime" if RUNTIME else "M_CourseGround")
    if RUNTIME:
        cup_opening(mat)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def coords(scale, y, param=None):
        if RUNTIME:
            # (world position: the terrain's north-west corner is the level's origin; scale in
            # landscape samples is that many metres a texture - or, for the whole landscape, its size)
            wp = E(unreal.MaterialExpressionWorldPosition, -2400, y)
            xy = E(unreal.MaterialExpressionComponentMask, -2300, y)
            for ch in "rgba":
                xy.set_editor_property(ch, ch in "rg")
            mel.connect_material_expressions(wp, "", xy, "")
            if scale == N - 1 or param:
                # (a parameter: the whole landscape's size, or a texture's metres the game can change -
                # Bunker_TileM, the sand picked in the Grass tab: OTGCourseGrass.cpp ApplyBunkerTexture)
                size = E(unreal.MaterialExpressionScalarParameter, -2400, y + 60)
                size.set_editor_property("parameter_name", param or "LandSizeM")
                size.set_editor_property("default_value", float(scale) * meta["metresPerSample"] if param else float(meta["sizeMetres"]))
            else:
                size = E(unreal.MaterialExpressionConstant, -2400, y + 60)
                size.set_editor_property("r", float(scale) * meta["metresPerSample"])
            cm = E(unreal.MaterialExpressionMultiply, -2300, y + 60)
            mel.connect_material_expressions(size, "", cm, "A")
            hundred = E(unreal.MaterialExpressionConstant, -2400, y + 120)
            hundred.set_editor_property("r", 100.0)
            mel.connect_material_expressions(hundred, "", cm, "B")
            d = E(unreal.MaterialExpressionDivide, -2200, y)
            mel.connect_material_expressions(xy, "", d, "A")
            mel.connect_material_expressions(cm, "", d, "B")
            return d
        c = E(unreal.MaterialExpressionLandscapeLayerCoords, -2200, y)
        c.set_editor_property("mapping_scale", float(scale))
        return c

    def sample(t, uv, x, y, sampler, parameter=None):
        if isinstance(t, str):
            return param_sample(mat, t, uv, x, y, sampler)
        if parameter:
            s = E(unreal.MaterialExpressionTextureSampleParameter2D, x, y)
            s.set_editor_property("parameter_name", parameter)
        else:
            s = E(unreal.MaterialExpressionTextureSample, x, y)
        s.set_editor_property("texture", t)
        s.set_editor_property("sampler_type", sampler)
        # (shared samplers: the ground reads more textures than DirectX 11's 16 samplers)
        s.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        mel.connect_material_expressions(uv, "", s, "UVs")
        return s

    def op(cls, a, b, x, y, a_out="", b_out=""):
        n = E(cls, x, y)
        mel.connect_material_expressions(a, a_out, n, "A")
        mel.connect_material_expressions(b, b_out, n, "B")
        return n

    def const3(rgb, x, y):
        c = E(unreal.MaterialExpressionConstant3Vector, x, y)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def const(v, x, y):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    def sparam(name, v, x, y):
        """A number the game sets at run time"""
        c = E(unreal.MaterialExpressionScalarParameter, x, y)
        c.set_editor_property("parameter_name", name)
        c.set_editor_property("default_value", v)
        return c

    # The Water tab's edge and bottom, pond by pond: the WaterLook texture over the land (the game draws
    # it - AOTGRuntimeCourse::DrawWaterLook - each pond's bank and bed in its own look, the rest the
    # course's). Red, green: the edge as a point on a square - mud (0, 0), grass (1, 0), sand (0, 1),
    # stones (1, 1); blue, 1 - alpha: the bottom - silt, mud, gravel, sand the same way. Black (alpha 1):
    # the game's own, mud and silt. Each of Bank_* and Bed_* worked out from it, as
    # FOTGWaterDesign::MaterialParams has them for each look (one texture read: see GROUND TEXTURES)
    water_look = {}
    WL_CODE = {
        "Bank_Width":  "1.0 - 0.5*g + 2.0*s + 0.8*t",
        "Bank_Grass":  "0.4 + 0.6*g - 0.35*s - 0.3*t",
        "Bank_Sand":   "s",
        "Bank_Stones": "t",
        "Bed_Silt":    "1.0 - 0.65*bm - 0.75*bg - 0.85*bs",
        "Bed_Gravel":  "1.0 - bm - 0.85*bs",
        "Bed_Stones":  "bg",
        "Bed_Sand":    "bs",
    }

    def wl(name, x, y):
        if "tex" not in water_look:
            water_look["tex"] = param_sample(mat, "WaterLook", big, -2000, 6400, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        # Texture sample's default output is RGB. Read alpha from its own pin.
        code = ("float g = L.r*(1-L.g), s = (1-L.r)*L.g, t = L.r*L.g; float v = 1-LAlpha;"
                " float bm = L.b*(1-v), bg = (1-L.b)*v, bs = L.b*v; return " + WL_CODE[name] + ";")
        return custom(code, unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                      [("L", water_look["tex"], "RGB"), ("LAlpha", water_look["tex"], "A")], x, y)

    S = unreal.MaterialSamplerType
    big = coords(N - 1, 0)                                      # 0..1 over the whole landscape
    fine = coords(DETAIL_TILE_M / meta["metresPerSample"], 900)  # one texture every few metres
    ph = sample(photo, big, -1800, -400, S.SAMPLERTYPE_COLOR)
    photo_blur(ph)
    m = {k: sample(t, big, -2000, 200 + i * 220, S.SAMPLERTYPE_LINEAR_GRAYSCALE) for i, (k, t) in enumerate(masks.items())}
    raw = dict(m)   # (the distance fields themselves, before the edge step)
    # Crisp, smooth edges: the masks are distance fields (0.5 on each outline, 3 m either side
    # spread over 0..1), so a narrow step round 0.5 - EDGE_SOFT_M wide - follows the true outline.
    # (Far off, the masks' mips blur the field, and the step still follows the outline. A step
    # widened by the screen-space change of the mask, DDX/DDY, came out metres wide on the
    # landscape: the edges went jagged.)
    half = EDGE_SOFT_M / (4.0 * 3.0)   # (3 m = 0.5 of the mask)
    for i, k in enumerate(list(m)):
        y = 200 + i * 220
        ss = E(unreal.MaterialExpressionSmoothStep, -1800, y)
        if k == "bunker":
            # (the sand's own, narrower: across the 30 cm blend half sand and half rough came out a
            # yellow-olive ring round every bunker. BunkerEdge in metres, a parameter to tune)
            be = E(unreal.MaterialExpressionScalarParameter, -2150, y)
            be.set_editor_property("parameter_name", "BunkerEdge")
            be.set_editor_property("default_value", BUNKER_EDGE_SOFT_M)
            bh = op(unreal.MaterialExpressionMultiply, be, const(1.0 / 12.0, -2150, y + 60), -2050, y)
            mel.connect_material_expressions(op(unreal.MaterialExpressionSubtract, const(0.5, -2050, y - 60), bh, -1950, y - 50), "", ss, "Min")
            mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, const(0.5, -2050, y + 60), bh, -1950, y + 50), "", ss, "Max")
        else:
            mel.connect_material_expressions(const(0.5 - half, -1950, y - 50), "", ss, "Min")
            mel.connect_material_expressions(const(0.5 + half, -1950, y + 50), "", ss, "Max")
        mel.connect_material_expressions(m[k], "R", ss, "Value")
        m[k] = ss
    # The collar right up to each green: the collar's mask is a band of its own, not a distance field
    # from the green's outline, so its edge and the green's each crossed 0.5 a little apart - a strip a
    # few cm wide that was neither, with none of the turf's normal, colour or low-angle shade: a lit
    # crease, a "lip", round every green. The collar fills just that strip: the last 30 cm outside the
    # green. (A metre of it showed on the approach as a pale band round the green's front)
    # (collar_turf: the same before the green's taken off it, for the turf's weights below - they take
    # the green off the collar themselves, f = collar x (1 - green), and taken off twice the two came to
    # only 3/4 across the green's 15 cm edge: a dark line round every green)
    collar_turf = m.get("fringe")
    try:
        if "fringe" in m and "green" in m and not os.environ.get("OTG_NO_COLLAR_FILL"):
            near = E(unreal.MaterialExpressionSmoothStep, -1700, 2950)
            mel.connect_material_expressions(const(0.5 - 0.3 / 6.0, -1850, 2900), "", near, "Min")
            mel.connect_material_expressions(const(0.5 - 0.15 / 6.0, -1850, 2950), "", near, "Max")
            mel.connect_material_expressions(raw["green"], "R", near, "Value")
            collar_turf = op(unreal.MaterialExpressionMax, m["fringe"], near, -1500, 2850)
            ng = E(unreal.MaterialExpressionOneMinus, -1700, 3000)
            mel.connect_material_expressions(m["green"], "", ng, "")
            m["fringe"] = op(unreal.MaterialExpressionMax, m["fringe"], op(unreal.MaterialExpressionMultiply, near, ng, -1600, 2950), -1500, 2950)
    except Exception:
        warn("The collar up to the greens skipped:" + chr(10) + traceback.format_exc())
    # Some courses (including the range) have unbroken fairway under the
    # bunker. Keep its colour, stripes and grass normals out of the sand.
    turf_limit = E(unreal.MaterialExpressionOneMinus, -1650, 950)
    mel.connect_material_expressions(m["bunker"], "", turf_limit, "")
    for i, k in enumerate(("fairway", "green", "tee", "rough", "fringe")):
        if k in m:
            m[k] = op(unreal.MaterialExpressionMin, m[k], turf_limit, -1600, 200 + i * 160)
    if collar_turf is not None:
        collar_turf = op(unreal.MaterialExpressionMin, collar_turf, turf_limit, -1400, 2850)
    mown = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionAdd, m["fairway"], m["green"], -1500, 300, "", ""), m["tee"], -1300, 300, "", "")
    # detail: each texture over its own average colour, weighted by its surface
    detail = None
    normal = None
    # (the turf a second time, larger and shifted - 2.7 times the tile, no whole multiple of it - so
    # its 2.5 m repeat doesn't show as a grid across a fairway)
    fine2 = op(unreal.MaterialExpressionAdd, coords(DETAIL_TILE_M * 2.7 / meta["metresPerSample"], 1150), const3((0.37, 0.71, 0), -2200, 1250), -2100, 1150, "", "RG")
    # the first cut: a band FirstCutM wide round the fairways, tees and collars (the game sets it - 0
    # when the first cut is off), on the rough - no blades grow on it (OTGGrassKinds.cpp cut1), so it's
    # the mown turf's ground there, not the rough's (nor its thatch close by)
    band = band_in = None   # (band_in: the same, before the rough's own edge fades it)
    rough_w = m["rough"]
    try:
        bm, bout = None, ""
        for k in ("fairway", "tee", "fringe"):
            if k in raw:
                if bm is None:
                    bm, bout = raw[k], "R"
                else:
                    bm, bout = op(unreal.MaterialExpressionMax, bm, raw[k], -1950, 2400, bout, "R"), ""
        if bm is not None:
            fc = E(unreal.MaterialExpressionScalarParameter, -2100, 2500)
            fc.set_editor_property("parameter_name", "FirstCutM")
            fc.set_editor_property("default_value", 1.5)
            # (the band's outer edge, in the distance fields' units: 0.5 on the outline, 1/6 a metre a unit)
            lo = op(unreal.MaterialExpressionSubtract, const(0.5, -1950, 2500), op(unreal.MaterialExpressionDivide, fc, const(6.0, -2050, 2560), -1950, 2550), -1850, 2500)
            inner = E(unreal.MaterialExpressionSmoothStep, -1750, 2400)
            mel.connect_material_expressions(op(unreal.MaterialExpressionSubtract, lo, const(half, -1850, 2600), -1800, 2550), "", inner, "Min")
            mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, lo, const(half, -1850, 2650), -1800, 2600), "", inner, "Max")
            mel.connect_material_expressions(bm, bout, inner, "Value")
            on = E(unreal.MaterialExpressionSaturate, -1800, 2700)
            mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, fc, const(10.0, -1900, 2720), -1850, 2700), "", on, "")
            band_in = op(unreal.MaterialExpressionMultiply, inner, on, -1650, 2450)
            band = op(unreal.MaterialExpressionMultiply, band_in, m["rough"], -1550, 2450)
    except Exception:
        band = band_in = None
        warn("First cut's mown ground skipped:" + chr(10) + traceback.format_exc())

    def custom(code, out_type, inputs, x, y):
        c = E(unreal.MaterialExpressionCustom, x, y)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out_type)
        ins = []
        for n_, _, _ in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n_)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        for n_, node, out in inputs:
            mel.connect_material_expressions(node, out, c, n_)
        return c

    # The mown turf: a texture for each of TURF_SLOTS - the fairways, tees, greens, collars and the first
    # cut - parameters the game sets (Turf_<slot>_Colour, _Normal, _ORM: the grass designer's choice of
    # the Fab surfaces, FOTGTurfLook::Texture). Each read only where its own surface is (a branch in
    # Custom HLSL - five sets read everywhere and blended by weight would cost every ground pixel 25
    # samples), over its own average colour (its smallest mip: so any texture can be swapped in at run
    # time, no measuring first). And each with its second, larger repeat (TURF_TWO) only far off: close
    # by the two overlaid read as a ghosted, double image - the turf looked soft up close
    # (read through the view's shared sampler: the 21 turf textures are past a material's 16 samplers of
    # their own. The world textures' shared one, Material.Wrap_WorldGroupSettings, was tried for
    # sharper turf looking along the ground: it came out softer)
    turf_detail = turf_normal = turf_rough = turf_w = None
    try:
        one_minus = lambda x, y: op(unreal.MaterialExpressionSubtract, const(1.0, -1700, y), x, -1650, y)
        g = m["green"]
        f = op(unreal.MaterialExpressionMultiply, collar_turf, one_minus(g, 3100), -1600, 3100) if collar_turf is not None else const(0.0, -1600, 3100)
        gf = op(unreal.MaterialExpressionAdd, g, f, -1550, 3150)
        t = op(unreal.MaterialExpressionMultiply, m["tee"], one_minus(gf, 3200), -1600, 3200)
        gft = op(unreal.MaterialExpressionAdd, gf, t, -1550, 3250)
        fw = op(unreal.MaterialExpressionMultiply, m["fairway"], one_minus(gft, 3300), -1600, 3300)
        taken = E(unreal.MaterialExpressionSaturate, -1500, 3350)
        mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, gft, fw, -1550, 3350), "", taken, "")
        cut = op(unreal.MaterialExpressionMultiply, band, one_minus(taken, 3400), -1600, 3400) if band is not None else const(0.0, -1600, 3400)
        weights = {"fairway": fw, "tee": t, "green": g, "fringe": f, "cut1": cut}
        # (the rough's own ground less the collars and the first cut, which are the turf's now)
        rough_w = op(unreal.MaterialExpressionMax, op(unreal.MaterialExpressionSubtract, op(unreal.MaterialExpressionSubtract, m["rough"], f, -1500, 3500), cut, -1450, 3500), const(0.0, -1500, 3550), -1400, 3500)
        # (the rough and the tall grass in it: their own ground - rough_w, below - unless the game turns
        # their slot on, Turf_<slot>_On 1 - then the texture picked, read only there)
        nat_w = op(unreal.MaterialExpressionMultiply, m["native"], rough_w, -1350, 3550) if "native" in m else const(0.0, -1350, 3550)
        rough_only = op(unreal.MaterialExpressionSubtract, rough_w, nat_w, -1300, 3500)
        own = []
        for k_, w_, y_ in (("rough", rough_only, 3750), ("native", nat_w, 3850)):
            on = E(unreal.MaterialExpressionScalarParameter, -1450, y_)
            on.set_editor_property("parameter_name", "Turf_%s_On" % k_)
            on.set_editor_property("default_value", 0.0)
            weights[k_] = op(unreal.MaterialExpressionMultiply, w_, on, -1300, y_)
            own.append(op(unreal.MaterialExpressionMultiply, w_, one_minus(on, y_ + 50), -1250, y_ + 50))
        rough_w = op(unreal.MaterialExpressionAdd, own[0], own[1], -1200, 3800)
        # (the second repeat: TURF_TWO[0] close by, TURF_TWO[1] from TURF_TWO_M[1] on)
        two_far = E(unreal.MaterialExpressionSmoothStep, -1700, 3600)
        mel.connect_material_expressions(const(TURF_TWO_M[0] * 100.0, -1850, 3600), "", two_far, "Min")
        mel.connect_material_expressions(const(TURF_TWO_M[1] * 100.0, -1850, 3650), "", two_far, "Max")
        mel.connect_material_expressions(E(unreal.MaterialExpressionPixelDepth, -1850, 3700), "", two_far, "Value")
        two = E(unreal.MaterialExpressionLinearInterpolate, -1550, 3600)
        mel.connect_material_expressions(const(TURF_TWO[0], -1650, 3650), "", two, "A")
        mel.connect_material_expressions(const(TURF_TWO[1], -1650, 3700), "", two, "B")
        mel.connect_material_expressions(two_far, "", two, "Alpha")

        # Each surface's grass, read so it doesn't repeat: a smooth random field over the ground picks, every
        # few tiles, where in the picture each tile is read from, the edges between blended (Inigo Quilez's
        # "texture repetition" - one more read) - one grass looks as grass does, no 2.5 m grid. And up to
        # two more grasses mixed in (their colour maps, Turf_<slot>_Colour2, _Colour3: the course editor's Grass tab), in patches about
        # 20 m across with ragged edges, each set by its threshold on its own noise (Turf_<slot>_Mix2,
        # _Mix3: 2 is none). Every grass is over its own average colour, so each takes the course's colour
        # and the mix is in the blades, not in blotches. (The noise: Dave Hoskins' hash, sound at the ground's
        # thousands of tiles, where sin() hashes go to stripes.)
        def noise(o, e):
            return ("float %s;\n{ float2 p_ = %s; float2 i_ = floor(p_), f_ = frac(p_); f_ = f_ * f_ * (3 - 2 * f_);\n"
                    "  float4 h_;\n"
                    "  [unroll] for (int k_ = 0; k_ < 4; k_++) { float3 q_ = frac(float3((i_ + float2(k_ & 1, k_ >> 1)).xyx) * 0.1031); q_ += dot(q_, q_.yzx + 33.33); h_[k_] = frac((q_.x + q_.y) * q_.z); }\n"
                    "  %s = lerp(lerp(h_.x, h_.y, f_.x), lerp(h_.z, h_.w, f_.x), f_.y); }\n") % (o, e, o)
        head = ("float2 dx = ddx(UV), dy = ddy(UV);\n"
                "if (W < 0.0005) return 0;\n"
                "SamplerState S = GetMaterialSharedSampler(TexSampler, View.MaterialTextureBilinearWrapedSampler);\n"
                "float2 U2 = UV / 2.7 + float2(0.37, 0.71);\n"
                + noise("kn", "UV * 0.35") +
                "float kl = kn * 8, kf = frac(kl), ki = floor(kl);\n"
                "float2 oa = sin(float2(3, 7) * ki), ob = sin(float2(3, 7) * (ki + 1));\n"
                "float bl = smoothstep(0.2, 0.8, kf);\n"
                # (the second, larger repeat read the same way, on its own field: read plain, its 6.75 m grid
                # showed further off, where it's most of what's seen)
                + noise("kn2", "U2 * 0.35 + float2(7.7, 3.3)") +
                "float kl2 = kn2 * 8, ki2 = floor(kl2);\n"
                "float2 oa2 = sin(float2(5, 2) * ki2), ob2 = sin(float2(5, 2) * (ki2 + 1));\n"
                "float bl2 = smoothstep(0.2, 0.8, frac(kl2));\n"
                "float mb = 0, mc = 0;\n"
                "if (M2 < 1.5 || M3 < 1.5) {\n"
                + noise("n1a", "UV * 0.12 + float2(17.3, 5.1)") + noise("n1b", "UV * 0.45 + float2(3.7, 41.9)")
                + noise("n2a", "UV * 0.1 + float2(61.2, 23.8)") + noise("n2b", "UV * 0.4 + float2(29.5, 7.3)") +
                "  float n1 = n1a * 0.75 + n1b * 0.25, n2 = n2a * 0.75 + n2b * 0.25;\n"
                "  mb = M2 < 1.5 ? smoothstep(M2 - 0.04, M2 + 0.04, n1) : 0;\n"
                "  mc = M3 < 1.5 ? smoothstep(M3 - 0.04, M3 + 0.04, n2) : 0;\n"
                "}\n")

        def mixed(read, t):
            # (the first grass, then the others where their patches are)
            return (read("Tex", "r") +
                    "if (mb > 0.001) { " + read("Tex2", "r2") + " r = lerp(r, r2, mb); }\n"
                    "if (mc > 0.001) { " + read("Tex3", "r3") + " r = lerp(r, r3, mc); }\n").replace("@T", t)

        def read_c(T, o):
            # (a grass mixed in keeps half its own colour's difference from the main grass's: else, coloured
            # to the course's green the same as it, a mix shows only in the blades - nothing from a few metres).
            # Softened and capped: a yellow grass has next to no blue, and the plain ratio over it blew a
            # mixed-in grass's blue up several times - cyan patches)
            own = "" if T == "Tex" else "{o} *= clamp(sqrt((m_{T} + 0.03) / (m_Tex + 0.03)), 0.65, 1.5);\n"
            return ("float3 m_{T} = max({T}.SampleLevel(S, float2(0.5, 0.5), 15).rgb, 0.002);\n"
                    "float3 a_{T} = {T}.SampleGrad(S, UV + oa, dx, dy).rgb, b_{T} = {T}.SampleGrad(S, UV + ob, dx, dy).rgb;\n"
                    "@T {o} = lerp(a_{T}, b_{T}, smoothstep(0.2, 0.8, kf - 0.1 * dot(a_{T} - b_{T}, 1))) / m_{T};\n"
                    "if (Two > 0.01) {o} *= lerp(1, lerp({T}.SampleGrad(S, U2 + oa2, dx / 2.7, dy / 2.7).rgb, {T}.SampleGrad(S, U2 + ob2, dx / 2.7, dy / 2.7).rgb, bl2) / m_{T}, Two);\n" + own).format(T=T, o=o)

        def read_n(T, o):
            return ("@T {o} = lerp(lerp({T}.SampleGrad(S, UV + oa, dx, dy).rg, {T}.SampleGrad(S, UV + ob, dx, dy).rg, bl) * 2 - 1,\n"
                    "  lerp({T}.SampleGrad(S, U2 + oa2, dx / 2.7, dy / 2.7).rg, {T}.SampleGrad(S, U2 + ob2, dx / 2.7, dy / 2.7).rg, bl2) * 2 - 1, Two * 0.9);\n").format(T=T, o=o)

        def read_r(T, o):
            # (the roughness from the grass's colour map, not its ORM: lighter than its average - lit blade tips -
            # smoother, darker - the gaps between - rougher. Each surface's ORM read too came to 67 of a shader's
            # 64 textures in the Nanite ground's base pass, and the whole ground failed into the default checker
            # material in the packaged game - 0.39.0. Its own ORM's roughness only varied 0.68-0.95 anyway)
            return ("float3 mr_{T} = max({T}.SampleLevel(S, float2(0.5, 0.5), 15).rgb, 0.002);\n"
                    "@T {o} = saturate(1.1 - 0.6 * dot(lerp({T}.SampleGrad(S, UV + oa, dx, dy).rgb, {T}.SampleGrad(S, UV + ob, dx, dy).rgb, bl) / mr_{T}, 1.0 / 3));\n").format(T=T, o=o)

        # (and over it all, the turf a little lighter and darker in broad soft patches, 10 to 40 m - as real
        # turf is, watered and worn unevenly: nothing repeats at any distance)
        broad = (noise("v1", "UV * 0.06 + float2(41.3, 9.7)") + noise("v2", "UV * 0.25 + float2(13.1, 77.9)") +
                 "r *= lerp(0.9, 1.1, v1 * 0.65 + v2 * 0.35);\n")
        code_c = head + mixed(read_c, "float3") + broad + "return r * W * Leaf;"
        # (the course editor's preview of a mix, M_TurfMixPreview: the same reads, flat on a picture)
        global _TURF_PREVIEW_CODE
        _TURF_PREVIEW_CODE = ("float W = 1, Two = 0;\n" + head + mixed(read_c, "float3") + broad + "return r * m_Tex;").replace(
            "GetMaterialSharedSampler(TexSampler, View.MaterialTextureBilinearWrapedSampler)", "TexSampler")
        code_n = head + mixed(read_n, "float2") + "return float3(r, sqrt(saturate(1 - dot(r, r)))) * W;"
        code_r = head + mixed(read_r, "float") + "return lerp(0.68, 0.95, r) * W;"
        F3, F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT1
        for i, slot in enumerate(TURF_SLOTS):
            y = 4000 + i * 400
            w = weights[slot]
            # (the grasses mixed in: their colour only, over the main grass's normal and roughness - all three
            # of each, on every surface, came to 93 textures, past a shader's 64 - and only on the surfaces the
            # Grass tab offers, TURF_MIX_SLOTS. Elsewhere the inputs are the main grass's own, never read: M 2)
            mixes = slot in TURF_MIX_SLOTS
            mix = []
            for n_ in ("2", "3"):
                if mixes:
                    mp = E(unreal.MaterialExpressionScalarParameter, -2200, y + 360 + len(mix) * 40)
                    mp.set_editor_property("parameter_name", "Turf_%s_Mix%s" % (slot, n_))
                    mp.set_editor_property("default_value", 2.0)
                else:
                    mp = const(2.0, -2200, y + 360 + len(mix) * 40)
                mix.append(mp)
            off = const(2.0, -2200, y + 440)
            outs = []
            for j, (suffix, sampler, code, ot) in enumerate((("Colour", S.SAMPLERTYPE_COLOR, code_c, F3), ("Normal", S.SAMPLERTYPE_NORMAL, code_n, F3), ("ORM", S.SAMPLERTYPE_MASKS, code_r, F1))):
                # (the roughness read from the main colour map: no ORM texture of its own - read_r)
                texs = [colour_main] if j == 2 else []
                for n_ in (("", "2", "3") if mixes and j == 0 else ("",) if j < 2 else ()):
                    p = E(unreal.MaterialExpressionTextureObjectParameter, -1900 - len(texs) * 100, y + j * 120)
                    p.set_editor_property("parameter_name", "Turf_%s_%s%s" % (slot, suffix, n_))
                    p.set_editor_property("texture", tex["turf_slot"].get(slot, tex["turf"])[j])
                    p.set_editor_property("sampler_type", sampler)
                    texs.append(p)
                if j == 0:
                    colour_main = texs[0]
                while len(texs) < 3:
                    texs.append(texs[0])
                m2, m3 = (mix[0], mix[1]) if j == 0 else (off, off)
                inputs = [("Tex", texs[0], ""), ("Tex2", texs[1], ""), ("Tex3", texs[2], ""), ("UV", fine, ""), ("W", w, ""), ("Two", two, ""),
                          ("M2", m2, ""), ("M3", m3, "")]
                if j == 0:
                    leaf = E(unreal.MaterialExpressionVectorParameter, -2200, y + 180)
                    leaf.set_editor_property("parameter_name", "Leaf_" + slot)
                    leaf.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
                    inputs.append(("Leaf", leaf, "RGB"))
                outs.append(custom(code, ot, inputs, -1650, y + j * 120))
            turf_detail = outs[0] if turf_detail is None else op(unreal.MaterialExpressionAdd, turf_detail, outs[0], -1400, y)
            turf_normal = outs[1] if turf_normal is None else op(unreal.MaterialExpressionAdd, turf_normal, outs[1], -1400, y + 120)
            turf_rough = outs[2] if turf_rough is None else op(unreal.MaterialExpressionAdd, turf_rough, outs[2], -1400, y + 240)
            turf_w = w if turf_w is None else op(unreal.MaterialExpressionAdd, turf_w, w, -1400, y + 300)
    except Exception:
        turf_detail = turf_normal = turf_rough = turf_w = None
        rough_w = m["rough"]
        warn("Mown turf's textures skipped:" + chr(10) + traceback.format_exc())
    if turf_detail is not None:
        detail, normal = turf_detail, turf_normal
    # Bend the pulls gently over several tiles so the same overlap doesn't
    # line up across the bunker. Both maps follow exactly the same curves.
    sand_uv = custom("""
        return UV + float2(0.09*sin(1.73*UV.y + 0.42*UV.x), 0.07*sin(1.31*UV.x - 0.53*UV.y));
    """, unreal.CustomMaterialOutputType.CMOT_FLOAT2,
        [("UV", coords(bunker["tile_m"] / meta["metresPerSample"], 2150, "Bunker_TileM"), "")], -2000, 2150)
    duff_maps = None
    for i, (k, w, wout) in enumerate((("rough", rough_w, ""), ("bunker", m["bunker"], ""))):
        uv = sand_uv if k == "bunker" else fine
        c = sample(tex[k], uv, -1800, 1600 + i * 500, S.SAMPLERTYPE_COLOR, "Bunker_Colour" if k == "bunker" else None)
        n = sample(tex[k + "_n"], uv, -1800, 1850 + i * 500, S.SAMPLERTYPE_NORMAL, "Bunker_Normal" if k == "bunker" else None)
        r = op(unreal.MaterialExpressionDivide, c, const3(GROUND_MEAN[k], -1600, 1700 + i * 500), -1400, 1600 + i * 500, "RGB")
        if k == "bunker":
            style = E(unreal.MaterialExpressionScalarParameter, -1950, 10900)
            style.set_editor_property("parameter_name", "BunkerStyle")
            style.set_editor_property("default_value", 1.0)
            sand = bunker_finish(mat, custom, raw[k], style)
            # Fine parallel grooves break up on steep sand and underfoot.
            r = custom("return lerp(1, Colour, .32 + .64*Bed.y);", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                       [("Colour", r, ""), ("Bed", sand, "")], -1300, 2100)
            n = custom("return normalize(lerp(float3(0,0,1), Relief, .12 + .63*Bed.y));", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                       [("Relief", n, "RGB"), ("Bed", sand, "")], -1300, 2350)
        if k in ("lawn", "rough"):
            # (the rough too: its 2.5 m repeat showed far off as a woven grid over the deep rough)
            y0 = 1500 + i * 500
            c2 = sample(tex[k], fine2, -1800, y0, S.SAMPLERTYPE_COLOR)
            r2 = op(unreal.MaterialExpressionDivide, c2, const3(GROUND_MEAN[k], -1600, y0 - 50), -1500, y0 - 50, "RGB")
            half2 = E(unreal.MaterialExpressionLinearInterpolate, -1450, y0)
            mel.connect_material_expressions(const(1.0, -1550, y0 + 20), "", half2, "A")
            mel.connect_material_expressions(r2, "", half2, "B")
            mel.connect_material_expressions(const(0.45, -1550, y0 + 60), "", half2, "Alpha")
            r = op(unreal.MaterialExpressionMultiply, r, half2, -1350, y0 + 50)
            n2 = sample(tex[k + "_n"], fine2, -1800, y0 + 250, S.SAMPLERTYPE_NORMAL)
            nb = E(unreal.MaterialExpressionLinearInterpolate, -1450, y0 + 300)
            mel.connect_material_expressions(n, "RGB", nb, "A")
            mel.connect_material_expressions(n2, "RGB", nb, "B")
            mel.connect_material_expressions(const(0.4, -1550, y0 + 320), "", nb, "Alpha")
            n = nb
        if k == "rough" and tex.get("thatch") is not None:
            # (close by, the thatch under the blades: see THATCH_M)
            try:
                tuv = coords(THATCH_TILE_M / meta["metresPerSample"], 8200)
                tc = sample(tex["thatch"], tuv, -1800, 8200, S.SAMPLERTYPE_COLOR)
                tn = sample(tex["thatch_n"], tuv, -1800, 8450, S.SAMPLERTYPE_NORMAL)
                tr = op(unreal.MaterialExpressionDivide, tc, const3(THATCH_MEAN, -1650, 8250), -1500, 8200, "RGB")
                away = E(unreal.MaterialExpressionSmoothStep, -1500, 8600)
                mel.connect_material_expressions(const(THATCH_M[0] * 100.0, -1650, 8600), "", away, "Min")
                mel.connect_material_expressions(const(THATCH_M[1] * 100.0, -1650, 8650), "", away, "Max")
                mel.connect_material_expressions(E(unreal.MaterialExpressionPixelDepth, -1650, 8700), "", away, "Value")
                near_t = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, const(1.0, -1450, 8650), away, -1400, 8600),
                            const(THATCH_AMOUNT, -1400, 8700), -1300, 8600)
                rt = E(unreal.MaterialExpressionLinearInterpolate, -1250, 8200)
                mel.connect_material_expressions(r, "", rt, "A")
                mel.connect_material_expressions(tr, "", rt, "B")
                mel.connect_material_expressions(near_t, "", rt, "Alpha")
                r = rt
                nt = E(unreal.MaterialExpressionLinearInterpolate, -1250, 8450)
                mel.connect_material_expressions(n, "", nt, "A")
                mel.connect_material_expressions(tn, "RGB", nt, "B")
                mel.connect_material_expressions(near_t, "", nt, "Alpha")
                n = nt
                duff_maps = (tc, tn)
            except Exception:
                warn("Thatch under the rough skipped:" + chr(10) + traceback.format_exc())
        dk = op(unreal.MaterialExpressionMultiply, r, w, -1200, 1600 + i * 500, "", wout)
        # (the lawn's and the rough's normal is the Lerp of their two repeats - one output, no "RGB": asked
        # for "RGB" the link failed, the rough's normal came out nothing and it took no sunlight, navy)
        nk = op(unreal.MaterialExpressionMultiply, n, w, -1200, 1850 + i * 500, "", wout)
        detail = dk if detail is None else op(unreal.MaterialExpressionAdd, detail, dk, -1000, 1600 + i * 500)
        normal = nk if normal is None else op(unreal.MaterialExpressionAdd, normal, nk, -1000, 1850 + i * 500)
    # (water: no detail, flat)
    detail = op(unreal.MaterialExpressionAdd, detail, m["water"], -900, 2700, "", "")
    normal = op(unreal.MaterialExpressionAdd, normal, op(unreal.MaterialExpressionMultiply, const3((0, 0, 1), -1200, 3000), m["water"], -1100, 3000, "", ""), -900, 2950)
    # (roads and cart paths: none of the rough's grain, thatch or relief under the asphalt - its own
    # grain is in its colour; on the paths, close up, the thatch read as straw strewn over them)
    for j, k_ in enumerate(("road", "path")):
        if k_ not in m:
            continue
        rd = E(unreal.MaterialExpressionLinearInterpolate, -800 + j * 50, 2700)
        mel.connect_material_expressions(detail, "", rd, "A")
        mel.connect_material_expressions(const(1.0, -900, 2750 + j * 40), "", rd, "B")
        mel.connect_material_expressions(m[k_], "", rd, "Alpha")
        detail = rd
        rn = E(unreal.MaterialExpressionLinearInterpolate, -800 + j * 50, 2950)
        mel.connect_material_expressions(normal, "", rn, "A")
        mel.connect_material_expressions(const3((0, 0, 1), -900, 3000 + j * 40), "", rn, "B")
        mel.connect_material_expressions(m[k_], "", rn, "Alpha")
        normal = rn
    mix = E(unreal.MaterialExpressionLinearInterpolate, -700, 1000)
    mel.connect_material_expressions(const(1.0, -900, 950), "", mix, "A")
    mel.connect_material_expressions(detail, "", mix, "B")
    # (its strength: full close by, eased off far away - DETAIL_FADE_M - where a texture repeating every
    # few metres is a few pixels across and reads as a pattern rather than as grass)
    far = E(unreal.MaterialExpressionSaturate, -1000, 1250)
    mel.connect_material_expressions(op(unreal.MaterialExpressionDivide,
        op(unreal.MaterialExpressionSubtract, E(unreal.MaterialExpressionPixelDepth, -1400, 1200), const(DETAIL_FADE_M[0] * 100.0, -1400, 1260), -1250, 1200),
        const((DETAIL_FADE_M[1] - DETAIL_FADE_M[0]) * 100.0, -1250, 1280), -1100, 1200), "", far, "")
    strength = E(unreal.MaterialExpressionLinearInterpolate, -900, 1200)
    mel.connect_material_expressions(const(DETAIL_NEAR, -1000, 1150), "", strength, "A")
    mel.connect_material_expressions(const(DETAIL_FAR, -1000, 1300), "", strength, "B")
    mel.connect_material_expressions(far, "", strength, "Alpha")
    mel.connect_material_expressions(strength, "", mix, "Alpha")
    # Turf colour: each surface's own, lit by the photo's light and shade (its brightness over 0.3,
    # kept within 0.65..1.35), over the photo's colour except on water
    lum = E(unreal.MaterialExpressionDotProduct, -1500, -600)
    mel.connect_material_expressions(ph, "RGB", lum, "A")
    mel.connect_material_expressions(const3((0.2126, 0.7152, 0.0722), -1700, -550), "", lum, "B")
    # (between 0.65 and 1.35: a Max then a Min, whose inputs are plain A and B)
    shade = op(unreal.MaterialExpressionMin,
               op(unreal.MaterialExpressionMax, op(unreal.MaterialExpressionDivide, lum, const(0.3, -1500, -450), -1300, -600), const(TURF_SHADE[0], -1300, -450), -1200, -600),
               const(TURF_SHADE[1], -1200, -450), -1100, -600)
    fair_tee = op(unreal.MaterialExpressionAdd, m["fairway"], m["tee"], -1500, -300, "", "")

    def tinted(colour, k, x, y):
        """A surface's colour times its TurfTint_<k> (the turf's palette at run time; white: as made)"""
        tint = E(unreal.MaterialExpressionVectorParameter, x - 200, y + 40)
        tint.set_editor_property("parameter_name", "TurfTint_" + k)
        tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
        return op(unreal.MaterialExpressionMultiply, const3(colour, x - 150, y), tint, x, y, "", "RGB")
    turf = None
    # (the course editor's "Aerial photo colors": a surface coloured as the aerial photo has it - the
    # photo over the light and shade multiplied in below, so that isn't counted twice. PhotoColour_<k>,
    # 1 for the photo's, 0 for the game's palette: AOTGRuntimeCourse::SetPictures)
    # The exports' photos are bright and lime (Majestic's fairways 8 times the game's turf): brought to the
    # game's brightness by the photo's own average (its last mip - the same texture, no more of the 64),
    # PHOTO_TURF_LUM for the whole photo's average, and a third of the way to grey
    photo_col = ph
    try:
        avg = sample(photo, big, -1800, -800, S.SAMPLERTYPE_COLOR)
        avg.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_LEVEL)
        avg.set_editor_property("const_mip_value", 14)
        lw = const3((0.2126, 0.7152, 0.0722), -1700, -750)
        alum = E(unreal.MaterialExpressionDotProduct, -1600, -800)
        mel.connect_material_expressions(avg, "RGB", alum, "A")
        mel.connect_material_expressions(lw, "", alum, "B")
        # (PhotoTurfLum: the brightness it's brought to, set as a course loads - OTG.Photo.TurfLum,
        # AOTGRuntimeCourse::SetPictures)
        tl = E(unreal.MaterialExpressionScalarParameter, -1550, -880)
        tl.set_editor_property("parameter_name", "PhotoTurfLum")
        tl.set_editor_property("default_value", PHOTO_TURF_LUM)
        k = op(unreal.MaterialExpressionDivide, tl, op(unreal.MaterialExpressionMax, alum, const(0.02, -1550, -760), -1500, -800), -1400, -820)
        scaled = op(unreal.MaterialExpressionMultiply, ph, k, -1300, -800, "RGB", "")
        plum = E(unreal.MaterialExpressionDotProduct, -1200, -850)
        mel.connect_material_expressions(scaled, "", plum, "A")
        mel.connect_material_expressions(lw, "", plum, "B")
        grey = E(unreal.MaterialExpressionLinearInterpolate, -1100, -800)
        mel.connect_material_expressions(scaled, "", grey, "A")
        mel.connect_material_expressions(plum, "", grey, "B")
        # (PhotoTurfGrey: set as a course loads - OTG.Photo.Grey, AOTGRuntimeCourse::SetPictures)
        tg = E(unreal.MaterialExpressionScalarParameter, -1250, -720)
        tg.set_editor_property("parameter_name", "PhotoTurfGrey")
        tg.set_editor_property("default_value", PHOTO_TURF_GREY)
        mel.connect_material_expressions(tg, "", grey, "Alpha")
        # (drawn so it shows as the map's colour: lit, the turf's red and blue as shares of its green
        # come out about PhotoTurfGain times their square, so each share is the square root of the
        # photo's over it - OTG.Photo.BladeGain, AOTGRuntimeCourse::SetPictures; the blades the same,
        # PhotoTurfColours)
        gch = E(unreal.MaterialExpressionComponentMask, -1000, -900)
        gch.set_editor_property("r", False); gch.set_editor_property("g", True); gch.set_editor_property("b", False); gch.set_editor_property("a", False)
        mel.connect_material_expressions(grey, "", gch, "")
        gsafe = op(unreal.MaterialExpressionMax, gch, const(0.002, -1000, -860), -950, -880)
        share = op(unreal.MaterialExpressionDivide, grey, gsafe, -900, -820)
        root = E(unreal.MaterialExpressionSquareRoot, -850, -820)
        mel.connect_material_expressions(op(unreal.MaterialExpressionMax, share, const(0.0, -900, -780), -870, -800), "", root, "")
        gain = E(unreal.MaterialExpressionScalarParameter, -1000, -980)
        gain.set_editor_property("parameter_name", "PhotoTurfGain")
        gain.set_editor_property("default_value", PHOTO_TURF_GAIN)
        s_ = E(unreal.MaterialExpressionSquareRoot, -950, -980)
        mel.connect_material_expressions(op(unreal.MaterialExpressionDivide, const(1.0, -1000, -1020), gain, -970, -1000), "", s_, "")
        # ((s, 1, s): the green kept as it is)
        w_ = op(unreal.MaterialExpressionAdd, s_, op(unreal.MaterialExpressionMultiply,
                op(unreal.MaterialExpressionSubtract, const(1.0, -950, -1060), s_, -900, -1040), const3((0, 1, 0), -950, -1100), -850, -1040), -800, -1000)
        matched = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, root, w_, -780, -880), gsafe, -760, -840)
        photo_col = op(unreal.MaterialExpressionDivide, matched, shade, -700, -750)
    except Exception:
        photo_col = op(unreal.MaterialExpressionDivide, ph, shade, -1300, -700, "RGB", "")
        warn("The photo's colours toned skipped:" + chr(10) + traceback.format_exc())

    def photo_or(base, k, x, y):
        pc = E(unreal.MaterialExpressionScalarParameter, x - 150, y + 60)
        pc.set_editor_property("parameter_name", "PhotoColour_" + k)
        pc.set_editor_property("default_value", 0.0)
        lp = E(unreal.MaterialExpressionLinearInterpolate, x, y)
        mel.connect_material_expressions(base, "", lp, "A")
        mel.connect_material_expressions(photo_col, "", lp, "B")
        mel.connect_material_expressions(pc, "", lp, "Alpha")
        return lp

    def looked(base, k, x, y):
        """A surface's colour turned as the grass designer has it: times TurfLook_<k>, over the aerial
        photo's colours as over the game's (in the palette's tint alone, a course with the photo's
        colours had its sliders do nothing)"""
        p = E(unreal.MaterialExpressionVectorParameter, x - 200, y + 60)
        p.set_editor_property("parameter_name", "TurfLook_" + k)
        p.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
        return op(unreal.MaterialExpressionMultiply, base, p, x, y, "", "RGB")
    for i, (k, w, wout) in enumerate((("fairway", fair_tee, ""), ("green", m["green"], ""), ("rough", m["rough"], ""), ("bunker", m["bunker"], ""), ("water", m["water"], ""))):
        base = const3(TURF[k], -1300, -300 + i * 120)
        if k in ("fairway", "green", "rough"):
            # (the turf's palette for the fairways (and tees), greens and rough: a multiplier, white
            # leaving it as it is - FOTGCourseTurf::TintGround - and the grass designer's, looked)
            tint = E(unreal.MaterialExpressionVectorParameter, -1500, -300 + i * 120)
            tint.set_editor_property("parameter_name", "TurfTint_" + k)
            tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
            base = op(unreal.MaterialExpressionMultiply, base, tint, -1200, -280 + i * 120, "", "RGB")
            base = looked(photo_or(base, k, -1150, -300 + i * 120), k, -1120, -290 + i * 120)
            if k == "rough" and band_in is not None:
                # (the first cut's band in its own colour from the grass designer, as its blades are:
                # TurfLook_cut1. Full from where the band starts to show, not faded in with it: else its
                # edges kept a line of the colour it was)
                fcl = E(unreal.MaterialExpressionLinearInterpolate, -1110, -285 + i * 120)
                fca = E(unreal.MaterialExpressionSaturate, -1150, -200 + i * 120)
                mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, band_in, const(5.0, -1250, -190 + i * 120), -1200, -200 + i * 120), "", fca, "")
                mel.connect_material_expressions(base, "", fcl, "A")
                mel.connect_material_expressions(looked(base, "cut1", -1130, -240 + i * 120), "", fcl, "B")
                mel.connect_material_expressions(fca, "", fcl, "Alpha")
                base = fcl
        elif k == "bunker":
            # (the sand's colour turned at run time too - OTG.Palette.Sand*, FOTGCourseTurf::TintGround:
            # as made it read near white beside the turf, its grain lost)
            base = tinted(TURF[k], k, -1150, -300 + i * 120)
        t = op(unreal.MaterialExpressionMultiply, base, w, -1100, -300 + i * 120, "", wout)
        turf = t if turf is None else op(unreal.MaterialExpressionAdd, turf, t, -900, -300 + i * 120)
    if "native" in m:
        nat = E(unreal.MaterialExpressionLinearInterpolate, -850, -250)
        mel.connect_material_expressions(turf, "", nat, "A")
        mel.connect_material_expressions(photo_or(tinted(TURF["native"], "native", -1000, -200), "rough", -950, -200), "", nat, "B")
        # (a gradual change, not a line: from the rough's colour at the outline to the deep rough's
        # ~2.5 m in - the field's 0.5 at the outline, 3 m = 0.5 - so the rough itself is untouched)
        nss = E(unreal.MaterialExpressionSmoothStep, -1100, -150)
        mel.connect_material_expressions(const(0.5, -1250, -190), "", nss, "Min")
        mel.connect_material_expressions(const(0.5 + 2.5 / 6.0, -1250, -110), "", nss, "Max")
        mel.connect_material_expressions(raw["native"], "R", nss, "Value")
        native_turf = op(unreal.MaterialExpressionMin, nss, turf_limit, -1050, -150)
        mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, native_turf, const(0.85, -1000, -150), -950, -150), "", nat, "Alpha")
        turf = nat
    # the fringe round the greens: its own deeper green
    if "fringe" in m:
        fr = E(unreal.MaterialExpressionLinearInterpolate, -850, -350)
        mel.connect_material_expressions(turf, "", fr, "A")
        mel.connect_material_expressions(photo_or(tinted(FRINGE, "fringe", -1000, -350), "green", -950, -350), "", fr, "B")
        mel.connect_material_expressions(m["fringe"], "", fr, "Alpha")
        turf = fr
    # mowing stripes on the fairways, tees and greens (not the fringe)
    finish = None
    if RUNTIME or exists("layer_mow.png"):
        mow_t = "Mow" if RUNTIME else import_texture(os.path.join(EXPORT_DIR, "layer_mow.png"), "T_Mow", "data")
        mow = mow_axis(mat, big, -1800, 7000, None if RUNTIME else mow_t)
        striped = E(unreal.MaterialExpressionSaturate, -1300, 7100)
        mel.connect_material_expressions(mown, "", striped, "")
        for k in ("fringe", "path", "road", "water", "stream", "bunker"):
            if k in m:
                striped = op(unreal.MaterialExpressionMultiply, striped, one_minus(m[k], 7150), -850, 7100)
        finish = mown_finish(mat, custom, mow, raw, m["green"], m["tee"], striped)
        turf = custom("return C*F.rgb;", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                      [("C", turf, ""), ("F", finish, "")], -750, -400)
    turf = op(unreal.MaterialExpressionMultiply, turf, shade, -800, -400)
    # Near the mown cuts: 1 on them and out to 1.2 m round them, easing to 0 by 3 m out (the distance
    # fields: 0.5 on each outline, 0 at 3 m out) - the first cut's strip and the photo's spill past the
    # outlines (both below)
    near_mown = None
    try:
        near_m, near_out = None, ""
        for k in ("fairway", "green", "tee", "fringe"):
            if k in raw:
                if near_m is None:
                    near_m, near_out = raw[k], "R"   # (a texture sample: its red)
                else:
                    near_m, near_out = op(unreal.MaterialExpressionMax, near_m, raw[k], -1050, -60, near_out, "R"), ""
        if near_m is not None:
            near_mown = E(unreal.MaterialExpressionSmoothStep, -950, -60)
            mel.connect_material_expressions(const(0.0, -1050, -20), "", near_mown, "Min")
            mel.connect_material_expressions(const(MOWN_PHOTO_OUT, -1050, 20), "", near_mown, "Max")
            mel.connect_material_expressions(near_m, near_out, near_mown, "Value")
    except Exception:
        near_mown = None
        warn("Near the mown cuts skipped:" + chr(10) + traceback.format_exc())
    rough_near = None
    # (the ground under the rough's blades, near enough for them to be drawn: in their shade - darker,
    # fading back to the rough's own colour where the blades thin away. Seen between the blades as the
    # same bright green as the far rough, the rough looked thin and painted)
    try:
        dpx = E(unreal.MaterialExpressionPixelDepth, -1400, 7400)
        near_k = E(unreal.MaterialExpressionSmoothStep, -1250, 7400)
        mel.connect_material_expressions(const(ROUGH_SHADE_M[0] * 100.0, -1400, 7460), "", near_k, "Min")
        mel.connect_material_expressions(const(ROUGH_SHADE_M[1] * 100.0, -1400, 7500), "", near_k, "Max")
        mel.connect_material_expressions(dpx, "", near_k, "Value")
        under = E(unreal.MaterialExpressionLinearInterpolate, -1100, 7400)
        mel.connect_material_expressions(const(ROUGH_SHADE, -1250, 7550), "", under, "A")
        mel.connect_material_expressions(const(1.0, -1250, 7590), "", under, "B")
        mel.connect_material_expressions(near_k, "", under, "Alpha")
        rk = E(unreal.MaterialExpressionLinearInterpolate, -950, 7400)
        mel.connect_material_expressions(const(1.0, -1100, 7650), "", rk, "A")
        mel.connect_material_expressions(under, "", rk, "B")
        # (not in the first cut's strip round the mown cuts: its 3 cm blades shade nothing, and the
        # ground between them drawn in the rough's shade was a dark outline round every green)
        shaded = m["rough"]
        if near_mown is not None:
            shaded = op(unreal.MaterialExpressionMultiply, m["rough"],
                        op(unreal.MaterialExpressionSubtract, const(1.0, -1150, 7700), near_mown, -1050, 7700), -1000, 7680)
        mel.connect_material_expressions(shaded, "", rk, "Alpha")
        turf = op(unreal.MaterialExpressionMultiply, turf, rk, -750, -350)
        # (1 under the rough's blades close by, easing to RoughUnderFar where they end: RoughUnder, below. Far
        # off the ground carries the rough's look on where its blades - and the costly far ones - thin out)
        ruf = E(unreal.MaterialExpressionScalarParameter, -1100, 7800)
        ruf.set_editor_property("parameter_name", "RoughUnderFar")
        ruf.set_editor_property("default_value", 0.0)
        ru_fade = E(unreal.MaterialExpressionLinearInterpolate, -950, 7780)
        mel.connect_material_expressions(const(1.0, -1100, 7860), "", ru_fade, "A")
        mel.connect_material_expressions(ruf, "", ru_fade, "B")
        mel.connect_material_expressions(near_k, "", ru_fade, "Alpha")
        # (in it right up to the first cut's band - only that is the mown turf's ground: kept off the 3 m
        # round the mown cuts with the shade above, the rough there was the bare ground's lime, a bright
        # strip along every fairway with the blades thinner over it)
        under_w = m["rough"]
        if band is not None:
            under_w = E(unreal.MaterialExpressionSaturate, -1000, 7760)
            mel.connect_material_expressions(op(unreal.MaterialExpressionSubtract, m["rough"], band, -1100, 7760), "", under_w, "")
        rough_near = op(unreal.MaterialExpressionMultiply, under_w, ru_fade, -900, 7720)
    except Exception:
        warn("Rough's shade under its blades skipped:" + chr(10) + traceback.format_exc())
    paved_uv = {}

    def asphalt_grain(y, src=None, name="T_asphalt_color", band=(0.13, 0.27)):
        """The asphalt's colour, its repeats hidden: two copies at sizes that never line up (ASPHALT_TILE_M
        and 1.57 times it), mixed by a third seen far larger (patches tens of metres across), which also
        lightens and darkens it a little - one copy alone made a grid of the same marks over a car park.
        Built once (paths and roads share it); paved_uv["uv"] is the fine copy's, for the normal map"""
        if name in paved_uv:
            return paved_uv[name]
        asphalt = import_texture(src or ASPHALT_COLOR, name)
        mps = meta["metresPerSample"]
        if "uv" not in paved_uv:
            paved_uv["uv"] = coords(ASPHALT_TILE_M / mps, y)
        a = sample(asphalt, paved_uv["uv"], -1500, y, S.SAMPLERTYPE_COLOR)
        b = sample(asphalt, coords(ASPHALT_TILE_M * 1.57 / mps, y + 120), -1500, y + 120, S.SAMPLERTYPE_COLOR)
        big = sample(asphalt, coords(ASPHALT_TILE_M * 23.3 / mps, y + 240), -1500, y + 240, S.SAMPLERTYPE_COLOR)
        k = E(unreal.MaterialExpressionSmoothStep, -1350, y + 240)
        # (band: the texture's own spread of lightness, linear, about its 10th to 90th percentile)
        mel.connect_material_expressions(const(band[0], -1450, y + 300), "", k, "Min")
        mel.connect_material_expressions(const(band[1], -1450, y + 340), "", k, "Max")
        lum = E(unreal.MaterialExpressionComponentMask, -1400, y + 240)
        lum.set_editor_property("g", True)
        mel.connect_material_expressions(big, "RGB", lum, "")
        mel.connect_material_expressions(lum, "", k, "Value")
        mix = E(unreal.MaterialExpressionLinearInterpolate, -1300, y)
        mel.connect_material_expressions(a, "RGB", mix, "A")
        mel.connect_material_expressions(b, "RGB", mix, "B")
        mel.connect_material_expressions(k, "", mix, "Alpha")
        shade = E(unreal.MaterialExpressionLinearInterpolate, -1300, y + 200)
        mel.connect_material_expressions(const(0.86, -1400, y + 380), "", shade, "A")
        mel.connect_material_expressions(const(1.12, -1400, y + 420), "", shade, "B")
        mel.connect_material_expressions(k, "", shade, "Alpha")
        paved_uv[name] = op(unreal.MaterialExpressionMultiply, mix, shade, -1250, y)
        return paved_uv[name]

    # the cart paths, in the ground itself (their own mesh can sit a touch above or below it): the
    # game's concrete grain, as the paths' mesh has it
    if "path" in m:
        try:
            pa = asphalt_grain(6400, PATH_ASPHALT_COLOR, "T_path_asphalt_color", (0.16, 0.235))
            pc = op(unreal.MaterialExpressionMultiply, pa, const3(tuple(c / 0.208 for c in PATH_TINT), -1300, 6500), -1150, 6400)
            paved = E(unreal.MaterialExpressionLinearInterpolate, -700, -500)
            mel.connect_material_expressions(turf, "", paved, "A")
            mel.connect_material_expressions(pc, "", paved, "B")
            mel.connect_material_expressions(m["path"], "", paved, "Alpha")
            turf = paved
        except Exception:
            warn("Paths not painted in the ground:\n" + traceback.format_exc())
    # the public roads and paved car parks (OpenStreetMap), over the paths where they cross: asphalt,
    # the same grain as the paths' a little larger, dark
    if "road" in m:
        try:
            ra = asphalt_grain(6700)
            rc = op(unreal.MaterialExpressionMultiply, ra, const3(tuple(c / 0.208 for c in ROAD_TINT), -1300, 6800), -1150, 6700)
            road = E(unreal.MaterialExpressionLinearInterpolate, -650, -500)
            mel.connect_material_expressions(turf, "", road, "A")
            mel.connect_material_expressions(rc, "", road, "B")
            mel.connect_material_expressions(m["road"], "", road, "Alpha")
            turf = road
        except Exception:
            warn("Roads not painted in the ground:\n" + traceback.format_exc())
    amount = const(TURF_AMOUNT, -800, -100)
    # (the mown cuts: the turf's colour alone - the photo's greens and fairways are a pale lime, four to
    # ten times as light as the palette's, so its share made most of how light they read and the
    # palette hardly moved them. The photo's light and shade still comes through: shade, above)
    try:
        mown_all = mown
        if "fringe" in m:
            mown_all = op(unreal.MaterialExpressionAdd, mown, m["fringe"], -950, -150, "", "")
        mown01_ = E(unreal.MaterialExpressionSaturate, -850, -150)
        mel.connect_material_expressions(mown_all, "", mown01_, "")
        # (and a few metres out round them: the photo's lime spreads past the outlines, and its share of
        # the rough's colour drew a pale ring round every green - the distance fields, 0 at 3 m out)
        if near_mown is not None:
            mown01_ = op(unreal.MaterialExpressionMax, mown01_, near_mown, -800, -100)
        am = E(unreal.MaterialExpressionLinearInterpolate, -750, -120)
        mel.connect_material_expressions(amount, "", am, "A")
        mel.connect_material_expressions(const(TURF_AMOUNT_MOWN, -850, -80), "", am, "B")
        mel.connect_material_expressions(mown01_, "", am, "Alpha")
        amount = am
    except Exception:
        warn("Mown turf's own colour skipped:\n" + traceback.format_exc())
    if "path" in m:
        # (on a cart path, the asphalt alone too: the photo's path, often pale concrete or the grass
        # over it, showed through most of it)
        pa_ = E(unreal.MaterialExpressionLinearInterpolate, -725, -100)
        mel.connect_material_expressions(amount, "", pa_, "A")
        mel.connect_material_expressions(const(1.0, -825, -50), "", pa_, "B")
        mel.connect_material_expressions(m["path"], "", pa_, "Alpha")
        amount = pa_
    if "road" in m:
        # (on a road, the asphalt alone: none of the photo's own green under it)
        ra_ = E(unreal.MaterialExpressionLinearInterpolate, -700, -100)
        mel.connect_material_expressions(amount, "", ra_, "A")
        mel.connect_material_expressions(const(1.0, -800, -50), "", ra_, "B")
        mel.connect_material_expressions(m["road"], "", ra_, "Alpha")
        amount = ra_
    # Aerial colour from the old outline or green grass beneath a bunker
    # made the sand yellow-green. Retain the photo's luminance only.
    amount = op(unreal.MaterialExpressionMax, amount, m["bunker"], -650, -80)
    graded = E(unreal.MaterialExpressionLinearInterpolate, -600, -300)
    mel.connect_material_expressions(ph, "RGB", graded, "A")
    mel.connect_material_expressions(turf, "", graded, "B")
    mel.connect_material_expressions(amount, "", graded, "Alpha")
    # The ground under the rough's blades, close by, in the blades' own colour (RoughUnderColour, the
    # game's - OTGCourseGrass.cpp TintGround), RoughUnder of the way: seen between the blades, the ground
    # in its own green (or the aerial photo's) read as bare patches. Lit by the photo's light and shade,
    # as the turf is; back to the course's own colour where the blades end
    if rough_near is not None:
        try:
            ru = E(unreal.MaterialExpressionScalarParameter, -900, 7850)
            ru.set_editor_property("parameter_name", "RoughUnder")
            ru.set_editor_property("default_value", 0.0)
            ruc = E(unreal.MaterialExpressionVectorParameter, -900, 7950)
            ruc.set_editor_property("parameter_name", "RoughUnderColour")
            ruc.set_editor_property("default_value", unreal.LinearColor(0.045, 0.066, 0.018, 1))
            under_c = op(unreal.MaterialExpressionMultiply, ruc, shade, -750, 7950, "RGB", "")
            ug = E(unreal.MaterialExpressionLinearInterpolate, -550, -250)
            mel.connect_material_expressions(graded, "", ug, "A")
            mel.connect_material_expressions(under_c, "", ug, "B")
            # (not on the paths, roads, sand or water the rough's mask runs under)
            ua = op(unreal.MaterialExpressionMultiply, rough_near, ru, -750, 7850)
            for j, k_ in enumerate(("path", "road", "bunker", "water")):
                if k_ in m:
                    ua = op(unreal.MaterialExpressionMultiply, ua,
                            op(unreal.MaterialExpressionSubtract, const(1.0, -900, 8050 + j * 60), m[k_], -800, 8050 + j * 60, "", ""), -700, 8050 + j * 60)
            mel.connect_material_expressions(ua, "", ug, "Alpha")
            graded = ug
        except Exception:
            warn("The ground under the rough in its blades' colour skipped:" + chr(10) + traceback.format_exc())
    # The rough's patches (ROUGH_PATCH_*): the same field its blades are coloured by, on the rough's
    # ground near and far - not the deep rough, the paths, roads, sand or water its mask runs under
    try:
        rv = E(unreal.MaterialExpressionScalarParameter, -900, 8300)
        rv.set_editor_property("parameter_name", "RoughVary")
        rv.set_editor_property("default_value", 1.0)
        on_rough = op(unreal.MaterialExpressionMultiply, m["rough"], rv, -750, 8300)
        for j, k_ in enumerate(("native", "path", "road", "bunker", "water")):
            if k_ in m:
                on_rough = op(unreal.MaterialExpressionMultiply, on_rough,
                              op(unreal.MaterialExpressionSubtract, const(1.0, -900, 8380 + j * 60), m[k_], -800, 8380 + j * 60, "", ""), -700, 8380 + j * 60)
        pwp = E(unreal.MaterialExpressionWorldPosition, -900, 8700)
        pxy = E(unreal.MaterialExpressionComponentMask, -800, 8700)
        for ch in "rgba":
            pxy.set_editor_property(ch, ch in "rg")
        mel.connect_material_expressions(pwp, "", pxy, "")
        pc = E(unreal.MaterialExpressionCustom, -600, 8500)
        pc.set_editor_property("code", rough_patch_code())
        pc.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        pins = []
        for n_ in ("P", "V"):
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n_)
            pins.append(ci)
        pc.set_editor_property("inputs", pins)
        mel.connect_material_expressions(pxy, "", pc, "P")
        mel.connect_material_expressions(on_rough, "", pc, "V")
        graded = op(unreal.MaterialExpressionMultiply, graded, pc, -450, -200)
    except Exception:
        warn("The rough's patches skipped:" + chr(10) + traceback.format_exc())
    base = op(unreal.MaterialExpressionMultiply, graded, mix, -400, 0)
    wetk = E(unreal.MaterialExpressionSaturate, -600, 150)
    mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply,
                                        op(unreal.MaterialExpressionSubtract, raw["water"], const(WET_BANK[0], -800, 200), -700, 150, "R", ""),
                                        const(1.0 / max(1e-3, 0.5 - WET_BANK[0]), -700, 250), -650, 150), "", wetk, "")
    wet = E(unreal.MaterialExpressionLinearInterpolate, -500, 100)
    mel.connect_material_expressions(const(1.0, -600, 50), "", wet, "A")
    mel.connect_material_expressions(const(WET_BANK[1], -600, 80), "", wet, "B")
    mel.connect_material_expressions(wetk, "", wet, "Alpha")
    base = op(unreal.MaterialExpressionMultiply, base, wet, -350, 0)
    # The bed under the water: pebbles and gravel over silt - two sizes of the pebbles in patches,
    # silt settled over them in other patches (both from much larger copies of the rock texture's
    # light and dark), the stones' relief, darker toward the middle - in place of the ground's own
    # colours wherever it's water (there the photo shows the trees over a creek, and the rough's
    # green runs under it)
    bank_amt = {}
    try:
        bed_uv = coords(BED_TILE_M / meta["metresPerSample"], 3400)
        big_uv = coords(BED_TILE_M * BED_BIG / meta["metresPerSample"], 3500)
        patch_uv = coords(BED_PATCH_M / meta["metresPerSample"], 3600)
        silt_uv = coords(BED_PATCH_M * 2.7 / meta["metresPerSample"], 3700)
        small = sample(tex["bed"], bed_uv, -1800, 3400, S.SAMPLERTYPE_COLOR)
        large = sample(tex["bed"], big_uv, -1800, 3600, S.SAMPLERTYPE_COLOR)
        patches = sample(tex["rock"], patch_uv, -1800, 3800, S.SAMPLERTYPE_COLOR)
        silt_p = sample(tex["rock"], silt_uv, -1800, 4000, S.SAMPLERTYPE_COLOR)

        def patchy(src, lo, hi, x, y):
            """0..1 patches from a texture's lightness (between lo and hi)"""
            k = E(unreal.MaterialExpressionSmoothStep, x, y)
            mel.connect_material_expressions(const(lo, x - 150, y + 100), "", k, "Min")
            mel.connect_material_expressions(const(hi, x - 150, y + 150), "", k, "Max")
            lum = E(unreal.MaterialExpressionDotProduct, x - 100, y)
            mel.connect_material_expressions(src, "RGB", lum, "A")
            mel.connect_material_expressions(const3(PATCH_LUM_W, x - 200, y + 200), "", lum, "B")
            mel.connect_material_expressions(lum, "", k, "Value")
            return k

        bigger = patchy(patches, 0.30, 0.42, -1600, 3800)
        bed = E(unreal.MaterialExpressionLinearInterpolate, -1400, 3500)
        mel.connect_material_expressions(small, "RGB", bed, "A")
        mel.connect_material_expressions(large, "RGB", bed, "B")
        mel.connect_material_expressions(bigger, "", bed, "Alpha")
        bed = op(unreal.MaterialExpressionMultiply, bed, const3(BED_TINT, -1400, 3700), -1250, 3500)
        # mud: the pond floor, a stream's sloping sides and the bare bank (lighter and darker in
        # large patches)
        mud_uv = coords(BED_TILE_M * 1.7 / meta["metresPerSample"], 4500)
        mud = sample(tex["mud"], mud_uv, -1800, 4500, S.SAMPLERTYPE_COLOR)
        mud_n = sample(tex["mud_n"], mud_uv, -1800, 4700, S.SAMPLERTYPE_NORMAL)
        mvar = E(unreal.MaterialExpressionLinearInterpolate, -1500, 4600)
        mel.connect_material_expressions(const(0.78, -1650, 4600), "", mvar, "A")
        mel.connect_material_expressions(const(1.15, -1650, 4650), "", mvar, "B")
        mel.connect_material_expressions(patchy(silt_p, 0.24, 0.46, -1650, 4800), "", mvar, "Alpha")
        mud_c = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, mud, const3(MUD_TINT, -1600, 4700), -1450, 4500, "RGB", ""), mvar, -1350, 4550)
        # where the stones lie: a stream's flat bottom (the ground's slope, the limit wavering with
        # the patches), and a few gravel patches in a pond
        vn = E(unreal.MaterialExpressionVertexNormalWS, -1900, 5000)
        nz = E(unreal.MaterialExpressionDotProduct, -1750, 5000)   # (its upward part)
        mel.connect_material_expressions(vn, "", nz, "A")
        mel.connect_material_expressions(const3((0, 0, 1), -1900, 5100), "", nz, "B")
        wav = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, bigger, const(0.5, -1700, 5150), -1600, 5100), const(0.02, -1600, 5200), -1500, 5100)
        flat = E(unreal.MaterialExpressionSmoothStep, -1350, 5000)
        mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, const(BED_FLAT[0], -1500, 4950), wav, -1400, 4950), "", flat, "Min")
        mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, const(BED_FLAT[1], -1500, 5050), wav, -1400, 5050), "", flat, "Max")
        mel.connect_material_expressions(nz, "", flat, "Value")
        if "stream" in raw:
            streamk = E(unreal.MaterialExpressionSmoothStep, -1350, 5250)
            mel.connect_material_expressions(const(0.25, -1500, 5250), "", streamk, "Min")
            mel.connect_material_expressions(const(0.55, -1500, 5300), "", streamk, "Max")
            mel.connect_material_expressions(raw["stream"], "R", streamk, "Value")
        else:
            streamk = const(0.0, -1350, 5250)
        gravel = op(unreal.MaterialExpressionMultiply, patchy(patches, 0.40, 0.47, -1650, 5400),
                    op(unreal.MaterialExpressionMultiply, const(POND_GRAVEL, -1600, 5450), wl("Bed_Gravel", -1700, 5480), -1500, 5450), -1350, 5400)
        # (and only in the deeper middle of the channel: its edges are mud too, the line wandering)
        inner = E(unreal.MaterialExpressionSmoothStep, -1250, 5350)
        mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, const(BED_INNER[0], -1400, 5350), wav, -1300, 5350), "", inner, "Min")
        mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, const(BED_INNER[1], -1400, 5400), wav, -1300, 5400), "", inner, "Max")
        mel.connect_material_expressions(raw["water"], "R", inner, "Value")
        stones = E(unreal.MaterialExpressionLinearInterpolate, -1200, 5200)
        mel.connect_material_expressions(gravel, "", stones, "A")
        mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, flat, inner, -1250, 5250), "", stones, "B")
        mel.connect_material_expressions(streamk, "", stones, "Alpha")
        # (the Water tab's gravel bottom: stones all over - Bed_Stones; the stream's channel keeps its own)
        stones = op(unreal.MaterialExpressionMax, stones, wl("Bed_Stones", -1250, 5300), -1150, 5250)
        stony = E(unreal.MaterialExpressionLinearInterpolate, -1100, 3500)
        mel.connect_material_expressions(mud_c, "", stony, "A")
        mel.connect_material_expressions(bed, "", stony, "B")
        mel.connect_material_expressions(stones, "", stony, "Alpha")
        bed = stony
        silty = op(unreal.MaterialExpressionMultiply, patchy(silt_p, 0.26, 0.44, -1600, 4100),
                   op(unreal.MaterialExpressionMultiply, const(BED_SILT_MAX, -1550, 4250), wl("Bed_Silt", -1650, 4280), -1500, 4250), -1400, 4100)
        silted = E(unreal.MaterialExpressionLinearInterpolate, -1150, 3500)
        mel.connect_material_expressions(bed, "", silted, "A")
        mel.connect_material_expressions(const3(BED_SILT, -1300, 4200), "", silted, "B")
        mel.connect_material_expressions(silty, "", silted, "Alpha")
        bed = silted
        # (the Water tab's sandy bottom: unraked sand, wet - Bed_Sand)
        sand_s = sample(tex["sand"], mud_uv, -1800, 4300, S.SAMPLERTYPE_COLOR)
        sand_bed = op(unreal.MaterialExpressionMultiply, sand_s, const3(BED_SAND_TINT, -1650, 4350), -1550, 4300, "RGB", "")
        sanded = E(unreal.MaterialExpressionLinearInterpolate, -1100, 3450)
        mel.connect_material_expressions(bed, "", sanded, "A")
        mel.connect_material_expressions(sand_bed, "", sanded, "B")
        mel.connect_material_expressions(wl("Bed_Sand", -1250, 3450), "", sanded, "Alpha")
        bed = sanded
        # deeper toward the middle: the water's distance field runs 0.5 on the shore to 1 three metres in
        # (dark by BED_DEEP_M: the water's murk hides the bed a little further in, and where the bed was still
        # light there, it ended in a hard line)
        deep = E(unreal.MaterialExpressionSaturate, -1300, 3900)
        mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply,
                                            op(unreal.MaterialExpressionSubtract, raw["water"], const(0.5, -1500, 4000), -1400, 3950, "R", ""),
                                            const(6.0 / BED_DEEP_M, -1400, 4050), -1350, 3950), "", deep, "")
        dark = E(unreal.MaterialExpressionLinearInterpolate, -1150, 3800)
        mel.connect_material_expressions(const(1.0, -1300, 3750), "", dark, "A")
        mel.connect_material_expressions(const(BED_DEEP, -1300, 3800), "", dark, "B")
        mel.connect_material_expressions(deep, "", dark, "Alpha")
        bed = op(unreal.MaterialExpressionMultiply, bed, dark, -1050, 3600)
        # the bank: wet mud out from the edge, as wide as the patches say (in places only a narrow wet rim:
        # with none, the blend was a step right on the waterline - a hard, ragged edge)
        lo = op(unreal.MaterialExpressionSubtract, const(0.5 - 0.25 / 6.0, -1000, 5600),
                op(unreal.MaterialExpressionMultiply, patchy(patches, BANK_SOFT[0], BANK_SOFT[1], -1300, 5700),
                   op(unreal.MaterialExpressionMultiply, const(BANK_M / 6.0, -1150, 5750), wl("Bank_Width", -1250, 5780), -1100, 5750), -1000, 5700), -900, 5600)
        bank = E(unreal.MaterialExpressionSmoothStep, -800, 5600)
        mel.connect_material_expressions(lo, "", bank, "Min")
        mel.connect_material_expressions(const(0.5, -900, 5700), "", bank, "Max")
        mel.connect_material_expressions(raw["water"], "R", bank, "Value")
        bank_amt["k"] = bank
        bank_mud = op(unreal.MaterialExpressionMultiply, mud_c, const(BANK_DARK, -800, 5500), -700, 5500)
        # (the Water tab's edges: a sandy beach - Bank_Sand - or stones - Bank_Stones - for the mud)
        bank_sandy = E(unreal.MaterialExpressionLinearInterpolate, -650, 5520)
        mel.connect_material_expressions(bank_mud, "", bank_sandy, "A")
        mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, sand_s, const3(BANK_SAND_TINT, -800, 5560), -720, 5560, "RGB", ""), "", bank_sandy, "B")
        mel.connect_material_expressions(wl("Bank_Sand", -800, 5600), "", bank_sandy, "Alpha")
        bank_stony = E(unreal.MaterialExpressionLinearInterpolate, -620, 5560)
        mel.connect_material_expressions(bank_sandy, "", bank_stony, "A")
        mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, small, const3(BANK_STONE_TINT, -800, 5640), -720, 5640, "RGB", ""), "", bank_stony, "B")
        mel.connect_material_expressions(wl("Bank_Stones", -800, 5680), "", bank_stony, "Alpha")
        bank_c = E(unreal.MaterialExpressionLinearInterpolate, -600, 5450)   # (grass through the mud: Bank_Grass, BANK_GRASS unless picked)
        mel.connect_material_expressions(bank_stony, "", bank_c, "A")
        mel.connect_material_expressions(base, "", bank_c, "B")
        mel.connect_material_expressions(wl("Bank_Grass", -700, 5420), "", bank_c, "Alpha")
        banked = E(unreal.MaterialExpressionLinearInterpolate, -350, -100)
        mel.connect_material_expressions(base, "", banked, "A")
        mel.connect_material_expressions(bank_c, "", banked, "B")
        mel.connect_material_expressions(bank, "", banked, "Alpha")
        base = banked
        bed_col = E(unreal.MaterialExpressionLinearInterpolate, -250, 0)
        mel.connect_material_expressions(base, "", bed_col, "A")
        mel.connect_material_expressions(bed, "", bed_col, "B")
        mel.connect_material_expressions(m["water"], "", bed_col, "Alpha")
        base = bed_col
        # (the stones' relief)
        bed_n = sample(tex["bed_n"], bed_uv, -1800, 4400, S.SAMPLERTYPE_NORMAL)
        bn = E(unreal.MaterialExpressionLinearInterpolate, -500, 4400)
        mel.connect_material_expressions(mud_n, "RGB", bn, "A")
        mel.connect_material_expressions(bed_n, "RGB", bn, "B")
        mel.connect_material_expressions(stones, "", bn, "Alpha")
        banked_n = E(unreal.MaterialExpressionLinearInterpolate, -350, 300)
        mel.connect_material_expressions(normal, "", banked_n, "A")
        mel.connect_material_expressions(mud_n, "RGB", banked_n, "B")
        mel.connect_material_expressions(bank, "", banked_n, "Alpha")
        bed_nrm = E(unreal.MaterialExpressionLinearInterpolate, -250, 300)
        mel.connect_material_expressions(banked_n, "", bed_nrm, "A")
        mel.connect_material_expressions(bn, "", bed_nrm, "B")
        mel.connect_material_expressions(m["water"], "", bed_nrm, "Alpha")
        normal = bed_nrm
    except Exception:
        warn("Stream bed skipped:\n" + traceback.format_exc())
    else:
        if RUNTIME and duff_maps:
            # Reuse the existing thatch, soil, gravel, patch and normal reads.
            # Only one new texture binding on the ground's tight sampler budget.
            trees = sample("ForestFloor", coords(N-1, 9000), -1800, 9000, S.SAMPLERTYPE_LINEAR_COLOR)
            trees.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
            region_soil = region_vector(mat, "RegionalSoil", (1, 1, 1), -1700, 9650)
            region_air = region_vector(mat, "ExposureMix", (0, 0, 0), -1700, 9820)
            # The lie map protects playable rough. Its visual texture extends
            # over all countryside, so only the other masks clip the edges here.
            exclusion = None
            for i, key in enumerate(k for k in MASK_KEYS if k not in ("rough", "native")):
                exclusion = raw[key] if i == 0 else op(unreal.MaterialExpressionMax, exclusion, raw[key],
                                                     -1900+i*80, 9300, "R" if i == 1 else "", "R")
            floor_mask = custom("""
float edge = 1-smoothstep(.33,.46,Protected);
// rock_color's linear green is around .09, mostly between .065 and .125.
float fleck = saturate((dot(Patch,float3(.3,.59,.11))-.048)*11)-.5;
float wide = saturate((Wide.g-.05)*11);
// R is the local fall of litter, G conifer influence, B exposed soil.
float shade = saturate(Cover.r*(1.21+.53*fleck)+.29*Cover.b);
float stony = 1-smoothstep(.015,.26,wide+.42*fleck-.36*(1-Up));
float moss = smoothstep(.19,.63,wide+.44*fleck+.28*(shade-.5))*(1-stony);
return float4(edge*smoothstep(.065,.89,shade),moss*(1-.87*Cover.b),stony*(1-.8*Cover.b),shade);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT4,
                    [("Protected", exclusion, ""), ("Cover", trees, "RGB"), ("Patch", patches, "RGB"),
                     ("Wide", silt_p, "RGB"), ("Up", nz, "")], -950, 9070)
            base = custom("""
// World-anchored flecks disappear when they are smaller than a pixel.
float footprint = max(length(ddx(P)),length(ddy(P)));
float3 meadow = Ground;
// Gaps in unmanaged cover reveal the same ground at every LOD. Existing
// rock and soil reads supply the grains, with no new texture samplers.
float exposed = saturate(Climate.r+Climate.g+Climate.b)*Uncut;
if (exposed > .001) {
    float broken = saturate(dot(Thatch,float3(.83,1.35,.54))*.54 + .34*F.y);
    float wind = sin(dot(P,float2(.41,.74)) + 2.6*sin(P.y*.36) + broken*.51);
    float dry = saturate(.77*Climate.r + .38*Climate.g + .29*Climate.b);
    float gaps = smoothstep(.41,.93,broken+.15*wind+.22*Climate.r);
    float3 dust = float3(.057,.040,.022)*SoilTone*clamp(.36+broken+.35*Soil.r,.49,1.4);
    float3 beach = float3(.106,.083,.048)*(.6+.57*broken);
    float3 earthBase = lerp(dust,beach,Climate.g);
    float3 straw = float3(.083,.069,.021)*(.61+.52*broken);
    meadow = lerp(meadow,lerp(straw,earthBase,gaps),dry*exposed*(.48+.5*gaps));
}
if (F.x < .001) return meadow;
float grain = clamp(dot(Thatch,float3(1.0,1.7,1.1)),.18,2.2);
float3 earth = (float3(.032,.024,.017)*grain + .05*Soil)*SoilTone;
float3 green = float3(.026,.047,.016)*grain;
float3 c = lerp(lerp(earth,green,F.y),Pebbles*float3(.29,.31,.33),F.z);
float needles = saturate(Canopy.g/max(Canopy.r,.01));
c = lerp(c,earth*float3(1.16,.94,.76),.33*needles+.41*Canopy.b);
if (footprint < .045) {
    // An irregular scatter of pointed leaves and longer, narrow needles.
    // Offset the two grids so no line of cells stays visible.
    [unroll] for (int k=0; k<2; ++k) {
        float scale = k==0 ? 6.5 : 10.3;
        float2 q = P*scale + float2(1.27,3.21)*k;
        float3 r = frac(floor(q).xyx*float3(.1031,.1030,.0973));
        r += dot(r,r.yzx+33.33);
        r = frac((r.xxy+r.yzz)*r.zyx);
        float2 v = frac(q)-.5-.32*(r.xy-.5);
        float2 axis = normalize(r.yz-.5+.0001);
        float x = dot(v,axis), y = dot(v,float2(-axis.y,axis.x));
        float taper = saturate(1-abs(x)/(.16+.17*r.x));
        bool leaf = r.x > lerp(.18,.96,needles);
        float width = leaf ? (.094+.075*r.y)*sqrt(taper) : .018*saturate(taper*4);
        float aa = max(.002,.48*footprint*scale);
        float a = saturate((width-abs(y))/aa+.5)*saturate(2*width/aa);
        a *= (1-smoothstep(.004,.045,footprint))*smoothstep(.35,.67,r.z+.25*grain-.3*F.z);
        a *= 1-.72*Canopy.b;
        float3 litter = lerp(float3(.036,.021,.011),float3(.14,.082,.036),r.y);
        if (leaf) litter *= .82+.33*(1-smoothstep(0,.02,abs(y)));
        c = lerp(c,litter*(.82+.3*step(0,y)),a);
    }
}
c *= lerp(.92,.48,F.w);
return lerp(meadow,c,.92*F.x);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                    [("Ground", base, ""), ("F", floor_mask, ""), ("Canopy", trees, "RGB"), ("P", coords(1.0 / meta["metresPerSample"], 9600), ""),
                     ("SoilTone", region_soil, ""), ("Climate", region_air, ""), ("Uncut", nat_w, ""),
                     ("Thatch", duff_maps[0], "RGB"), ("Pebbles", small, "RGB"), ("Soil", mud, "RGB")], -620, 9050)
            normal = custom("""
return lerp(Ground,lerp(Duff,Stones,F.z),F.x*.84);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                    [("Ground", normal, ""), ("F", floor_mask, ""), ("Duff", duff_maps[1], "RGB"),
                     ("Stones", bed_n, "RGB")], -620, 9450)
    # Keep the cut edge and bank shade beyond the fine texture fade.
    base = custom("""
if (Bed.x < -.48) return Ground;
float d = Bed.x;
float3 tint = Style == 2 ? float3(1.04,1.05,1.12) : Style == 3 ? float3(.97,.92,.82) :
              Style == 4 ? float3(1.09,.91,.72) : float3(1.04,.965,1.055);
float3 result = Ground * lerp(1, tint * Bed.z, W);
// Exposed roots under the turf, broken by small cascades of sand.
float roots = smoothstep(-.055,-.014,d) * (1-smoothstep(.004,.043+.028*Bed.w,d));
float3 soil = float3(.012,.009,.004) * (.50+1.06*Bed.w);
result = lerp(result,soil,roots*(.82+.16*Bed.w));
// Isolated spill into short rough, kept clear of maintained cuts and paving.
float spray = smoothstep(.77,.94,Bed.w) * smoothstep(-.46,-.08,d) * (1-smoothstep(-.09,-.02,d));
return lerp(result,float3(.09,.071,.044)*tint, spray*Rough*.76);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                  [("Ground", base, ""), ("Bed", sand, ""), ("W", m["bunker"], ""),
                   ("Rough", rough_w, ""), ("Style", style, "")], -480, 10900)
    # The mown turf seen at a low angle: darker, as real turf is - looking along it you see the blades'
    # sides and the shade between them, not the lit tops. Drawn as a flat floor it took the sun full
    # on and read as a bright lime carpet next to the rough's own blades (the green 2.6 times as
    # light as the rough on screen). TURF_GRAZE_DARK at the horizon, none looking straight down
    try:
        fr = E(unreal.MaterialExpressionFresnel, -700, -450)
        fr.set_editor_property("exponent", TURF_GRAZE_EXP)
        fr.set_editor_property("base_reflect_fraction", 0.0)
        cut = mown
        if "fringe" in m:
            cut = op(unreal.MaterialExpressionAdd, mown, m["fringe"], -850, -500, "", "")
        cut01 = E(unreal.MaterialExpressionSaturate, -700, -500)
        mel.connect_material_expressions(cut, "", cut01, "")
        graze = op(unreal.MaterialExpressionMultiply, fr, cut01, -550, -450)
        gd = E(unreal.MaterialExpressionLinearInterpolate, -400, -450)
        mel.connect_material_expressions(const(1.0, -550, -400), "", gd, "A")
        mel.connect_material_expressions(const(TURF_GRAZE_DARK, -550, -350), "", gd, "B")
        mel.connect_material_expressions(graze, "", gd, "Alpha")
        base = op(unreal.MaterialExpressionMultiply, base, gd, -300, -450)
    except Exception:
        warn("Turf grazing shade skipped:\n" + traceback.format_exc())
    if RUNTIME:
        base = shot_wear(mat, custom, base)
    # wet: in rain the ground darkens (water in the soil and on the blades) - drying after
    wet = None
    try:
        wet = weather_param(mat, "Wet", -900, -300)
        dark = E(unreal.MaterialExpressionLinearInterpolate, -300, -300)
        mel.connect_material_expressions(const(1.0, -450, -350), "", dark, "A")
        mel.connect_material_expressions(const(0.6, -450, -300), "", dark, "B")
        mel.connect_material_expressions(wet, "", dark, "Alpha")
        base = op(unreal.MaterialExpressionMultiply, base, dark, -200, -200)
    except Exception:
        wet = None
        warn("Wet ground skipped:\n" + traceback.format_exc())
    # On the paths and car parks the asphalt's own relief, not the turf's: under the asphalt's colour
    # the turf's normal map read as grass blades close up
    if "uv" in paved_uv:
        try:
            paved = m["path"] if "path" in m else m["road"]
            if "path" in m and "road" in m:
                paved = op(unreal.MaterialExpressionMax, m["path"], m["road"], -500, 6900)
            an = sample(import_texture(ASPHALT_NORMAL, "T_asphalt_normal", "normal"), paved_uv["uv"], -1300, 6900, S.SAMPLERTYPE_NORMAL)
            pn = E(unreal.MaterialExpressionLinearInterpolate, -200, 300)
            mel.connect_material_expressions(normal, "", pn, "A")
            mel.connect_material_expressions(an, "RGB", pn, "B")
            mel.connect_material_expressions(paved, "", pn, "Alpha")
            normal = pn
        except Exception:
            warn("Asphalt relief skipped:" + chr(10) + traceback.format_exc())
    if RUNTIME:
        base, normal = terrain_margin(mat, base, normal)
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    # roughness: dull ground, the mown turf a little less so where its blades lie flat (the grass's own map)
    rough_out = const(0.88, -400, 400)
    if turf_rough is not None:
        try:
            # (the turf slots' own, weighted by their surfaces: over their total, eased in by it)
            tv = op(unreal.MaterialExpressionDivide, turf_rough, op(unreal.MaterialExpressionMax, turf_w, const(0.001, -750, 7650), -650, 7650), -600, 7600)
            ro = E(unreal.MaterialExpressionLinearInterpolate, -450, 7600)
            mel.connect_material_expressions(rough_out, "", ro, "A")
            mel.connect_material_expressions(tv, "", ro, "B")
            mown01 = E(unreal.MaterialExpressionSaturate, -600, 7700)
            mel.connect_material_expressions(turf_w, "", mown01, "")
            mel.connect_material_expressions(mown01, "", ro, "Alpha")
            rough_out = ro
        except Exception:
            warn("Turf roughness skipped:\n" + traceback.format_exc())
    # (wet: glossier - a sheen on the grass, a shine on bare ground)
    if wet is not None:
        try:
            glossy = E(unreal.MaterialExpressionLinearInterpolate, -300, 450)
            mel.connect_material_expressions(rough_out, "", glossy, "A")
            mel.connect_material_expressions(const(0.42, -450, 500), "", glossy, "B")
            mel.connect_material_expressions(wet, "", glossy, "Alpha")
            rough_out = glossy
        except Exception:
            warn("Wet sheen skipped:\n" + traceback.format_exc())
    # Apply the local film after wetness so heavy rain cannot flatten puddle highlights.
    if finish is not None:
        rough_out = custom("return saturate(R+F.a);", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                           [("R", rough_out, ""), ("F", finish, "")], -370, 420)
    mel.connect_material_property(rough_out, "", unreal.MaterialProperty.MP_ROUGHNESS)
    # (grass and soil reflect little: GROUND_SPECULAR)
    spec = const(GROUND_SPECULAR, -400, 500)
    if finish is not None:
        spec = dew_specular(mat, custom, spec, striped)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)

    # Turf on the rough and the fairways (and tees): grown a metre past each edge (Unreal places
    # grass by a coarse map, one value a landscape sample), and cut off at the edge itself by the
    # blades' own material
    try:
        if RUNTIME:
            raise StopIteration   # (no landscape grass on the run-time terrain: AOTGRuntimeCourse grows it)
        go = E(unreal.MaterialExpressionLandscapeGrassOutput, -400, 700)
        inputs = []
        for kind, cfg in TURF_GRASS.items():
            if any(nm not in raw for nm in cfg["masks"]):
                log("Turf %s: no %s mask in this export (the web version's derive-layers.js makes it)" % (kind, "/".join(cfg["masks"])))
                continue
            gt = make_turf_type(kind)
            gi = unreal.GrassInput()
            gi.set_editor_property("name", kind.capitalize())
            gi.set_editor_property("grass_type", gt)
            inputs.append((gi, kind, cfg))
        go.set_editor_property("grass_types", [gi for gi, _, _ in inputs])
        for gi, kind, cfg in inputs:
            w = raw[cfg["masks"][0]]
            wout = "R"
            for nm in cfg["masks"][1:]:
                w = op(unreal.MaterialExpressionMax, w, raw[nm], -800, 800, wout, "R")
                wout = ""
            # (0.33: a metre outside the edge)
            sat = E(unreal.MaterialExpressionSaturate, -600, 800)
            mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply,
                                                op(unreal.MaterialExpressionSubtract, w, const(0.33, -800, 900), -700, 850, wout, ""),
                                                const(12.0, -700, 950), -650, 850), "", sat, "")
            # (never in the water: the rough and the wild grass run under a creek's outline)
            dry = E(unreal.MaterialExpressionSaturate, -600, 950)
            mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply,
                                                op(unreal.MaterialExpressionSubtract, const(0.45, -800, 1000), raw["water"], -700, 1000, "", "R"),
                                                const(10.0, -700, 1050), -650, 1000), "", dry, "")
            # (nor on the bare mud of the bank)
            if "k" in bank_amt:
                bare = E(unreal.MaterialExpressionOneMinus, -650, 1100)
                mel.connect_material_expressions(bank_amt["k"], "", bare, "")
                dry = op(unreal.MaterialExpressionMultiply, dry, bare, -580, 1000)
            # (its patches of the meadow)
            if "patch" in cfg:
                size_m, lo, hi, inv = cfg["patch"]
                pt = sample(tex["rock"], coords(size_m / meta["metresPerSample"], 6000), -900, 6000, S.SAMPLERTYPE_COLOR)
                pl = E(unreal.MaterialExpressionDotProduct, -800, 6000)
                mel.connect_material_expressions(pt, "RGB", pl, "A")
                mel.connect_material_expressions(const3(PATCH_LUM_W, -900, 6100), "", pl, "B")
                pk = E(unreal.MaterialExpressionSmoothStep, -700, 6000)
                mel.connect_material_expressions(const(lo, -800, 6100), "", pk, "Min")
                mel.connect_material_expressions(const(hi, -800, 6150), "", pk, "Max")
                mel.connect_material_expressions(pl, "", pk, "Value")
                if inv:
                    pk2 = E(unreal.MaterialExpressionOneMinus, -650, 6000)
                    mel.connect_material_expressions(pk, "", pk2, "")
                    pk = pk2
                dry = op(unreal.MaterialExpressionMultiply, dry, pk, -580, 1050)
            # (never on a cart path or a road)
            for pk_, y_ in (("path", 1150), ("road", 1250)):
                if pk_ in raw:
                    off = E(unreal.MaterialExpressionSaturate, -650, y_)
                    mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, const(0.85, -800, y_), raw[pk_], -720, y_, "", "R"), const(2.0, -800, y_ + 50), -700, y_), "", off, "")
                    dry = op(unreal.MaterialExpressionMultiply, dry, off, -580, y_ - 50)
            mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, sat, dry, -550, 900), "", go, kind.capitalize())
        log("Turf: on %s" % ", ".join(TURF_GRASS))
    except StopIteration:
        pass
    except Exception:
        warn("Turf skipped:\n" + traceback.format_exc())

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    if land:
        land.set_editor_property("landscape_material", mat)
    try:
        n = mel.get_num_material_expressions(mat)
        log("Ground material: %d nodes" % n)
    except Exception:
        pass
    log("Ground material: turf colours, the photo's light and shade, detail textures and masks")


# ------------------------------------------------------------------ turf: real blades of grass

def write_glb(path, pos, nrm, col, idx, uv2=None):
    """A glTF binary with one mesh: positions and normals (metres, y up), vertex colours (linear RGBA),
    triangles. The colours' red and green also go in the first UV channel and blue in the second:
    an importer may drop vertex colours (the game project's does), never UVs. uv2: a third channel,
    two numbers a vertex (make_turf.py: each vertex's offset from its blade's root; imported as
    Unreal's local (glb x, glb z, glb y) x 100)."""
    import struct
    bp = struct.pack("<%df" % len(pos), *pos)
    bn = struct.pack("<%df" % len(nrm), *nrm)
    bc = struct.pack("<%df" % len(col), *col)
    uv0, uv1 = [], []
    for i in range(0, len(col), 4):
        uv0 += [col[i], col[i + 1]]
        uv1 += [col[i + 2], 0.0]
    bu0 = struct.pack("<%df" % len(uv0), *uv0)
    bu1 = struct.pack("<%df" % len(uv1), *uv1)
    bi = struct.pack("<%dI" % len(idx), *idx)
    bu2 = struct.pack("<%df" % len(uv2), *uv2) if uv2 else b""
    blob = bp + bn + bc + bu0 + bu1 + bu2 + bi
    nv = len(pos) // 3
    xs, ys, zs = pos[0::3], pos[1::3], pos[2::3]
    views, off = [], 0
    for b in (bp, bn, bc, bu0, bu1) + ((bu2,) if uv2 else ()) + (bi,):
        views.append({"buffer": 0, "byteOffset": off, "byteLength": len(b)})
        off += len(b)
    gj = {
        "asset": {"version": "2.0", "generator": "OpenTeeGolf build_course.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "Turf"}],
        "meshes": [{"name": "Turf", "primitives": [{"attributes": dict({"POSITION": 0, "NORMAL": 1, "COLOR_0": 2, "TEXCOORD_0": 3, "TEXCOORD_1": 4}, **({"TEXCOORD_2": 5} if uv2 else {})), "indices": 6 if uv2 else 5, "material": 0}]}],
        "materials": [{"name": "Turf", "doubleSided": True}],
        "buffers": [{"byteLength": len(blob)}], "bufferViews": views,
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": nv, "type": "VEC3", "min": [min(xs), min(ys), min(zs)], "max": [max(xs), max(ys), max(zs)]},
            {"bufferView": 1, "componentType": 5126, "count": nv, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": nv, "type": "VEC4"},
            {"bufferView": 3, "componentType": 5126, "count": nv, "type": "VEC2"},
            {"bufferView": 4, "componentType": 5126, "count": nv, "type": "VEC2"},
        ] + ([{"bufferView": 5, "componentType": 5126, "count": nv, "type": "VEC2"}] if uv2 else []) + [
            {"bufferView": 6 if uv2 else 5, "componentType": 5125, "count": len(idx), "type": "SCALAR"},
        ],
    }
    js = json.dumps(gj).encode("utf-8")
    js += b" " * (-len(js) % 4)
    blob += b"\0" * (-len(blob) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(blob), 0x004E4942) + blob)


def turf_patch(kind, cfg, seed=7):
    """A square patch of turf, cfg["patch_cm"] across, of separate blades: each a narrow strip that
    tapers to a point, leaning and curving over, darker at the root. Normals lean up towards the
    sky (as lawns are shaded: a blade's face alone would light the turf in speckles)."""
    import math, random
    rnd = random.Random(seed)
    P = cfg["patch_cm"] / 100.0
    pos, nrm, col, idx = [], [], [], []
    # (wild grass grows in clumps: blades round a few centres)
    clumps = [((rnd.random() - 0.5) * P * 0.8, (rnd.random() - 0.5) * P * 0.8) for _ in range(cfg.get("clumps", 0))]
    for _ in range(cfg["blades"]):
        if clumps:
            cxz = clumps[rnd.randrange(len(clumps))]
            x = max(-P / 2, min(P / 2, cxz[0] + rnd.gauss(0, cfg["clump_cm"] / 100.0)))
            z = max(-P / 2, min(P / 2, cxz[1] + rnd.gauss(0, cfg["clump_cm"] / 100.0)))
        else:
            x, z = (rnd.random() - 0.5) * P, (rnd.random() - 0.5) * P
        h = rnd.uniform(*cfg["height_cm"]) / 100.0
        w = rnd.uniform(*cfg["width_mm"]) / 1000.0
        face = rnd.random() * math.tau                 # which way the blade's flat side faces
        bend = rnd.random() * math.tau                 # which way it leans
        lean = rnd.uniform(0.15, 1.0) * cfg["lean"] * h
        fx, fz = math.cos(face), math.sin(face)        # across the blade
        bx, bz = math.cos(bend), math.sin(bend)
        # (the vertex colours carry where on the blade, the blade's own random value and whether its
        # tip is dry - the material makes the colours from them: Unreal reads vertex colours as sRGB)
        v = rnd.random()
        dry = 1.0 if rnd.random() < cfg["dry_share"] else 0.0
        base = len(pos) // 3
        levels = (0.0, 0.35, 0.7, 1.0)
        for li, t in enumerate(levels):
            cx, cz = x + bx * lean * t * t, z + bz * lean * t * t
            cy = h * t * (1 - 0.25 * (lean / max(h, 1e-6)) * t)
            half = 0.5 * w * (1 - t ** 1.5) if t < 1 else 0.0
            pts = [(cx - fx * half, cy, cz - fz * half), (cx + fx * half, cy, cz + fz * half)] if t < 1 else [(cx, cy, cz)]
            # (the face's normal, leaned well up towards the sky)
            nx, nz = -fz, fx
            n = (nx * 0.3, 0.95, nz * 0.3)
            ln = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2)
            c = [t, v, dry]
            for p in pts:
                pos += [p[0], p[1], p[2]]
                nrm += [n[0] / ln, n[1] / ln, n[2] / ln]
                col += [c[0], c[1], c[2], 1.0]
        # (levels 0..2 two points each, the tip one)
        a0, a1, b0, b1, c0, c1, tp = base, base + 1, base + 2, base + 3, base + 4, base + 5, base + 6
        idx += [a0, b0, a1, a1, b0, b1, b0, c0, b1, b1, c0, c1, c0, tp, c1]
        # a seed head on some: a slim spindle, straw coloured, carried on past the tip and nodding
        # over the way the blade leans
        if rnd.random() < cfg.get("seed_share", 0):
            tx, ty, tz = pos[(base + 6) * 3], pos[(base + 6) * 3 + 1], pos[(base + 6) * 3 + 2]
            L = rnd.uniform(*cfg.get("head_len", (0.06, 0.11)))
            hx, hy, hz = tx + bx * L * 0.45, ty + L * 0.85, tz + bz * L * 0.45
            sb = len(pos) // 3
            for (ax, az) in ((fx, fz), (-fz, fx)):          # (two crossed cards, so it reads from any side)
                wd = rnd.uniform(*cfg.get("head_w", (0.004, 0.007)))
                for (px_, py_, pz_), half in (((tx, ty, tz), 0.0), (((tx + hx) / 2, (ty + hy) / 2, (tz + hz) / 2), wd), ((hx, hy, hz), 0.0)):
                    for sgn in (-1, 1):
                        pos += [px_ + ax * half * sgn, py_, pz_ + az * half * sgn]
                        nrm += [0.0, 1.0, 0.0]
                        col += [1.0, v, 1.0, 1.0]
            for k in (0, 6):
                q = sb + k
                idx += [q, q + 2, q + 1, q + 1, q + 2, q + 3, q + 2, q + 4, q + 3, q + 3, q + 4, q + 5]
    return pos, nrm, col, idx


def turf_material(kind, land_size_cm):
    """The blades: their own colours (the vertex colours), lit through like real leaves (two-sided
    foliage), lighter and darker with the photo's light and shade like the ground under them - and
    cut off exactly at the edge of their surface (the mask, read where each pixel of a blade is), so
    the line between rough and fairway is as crisp as the masks."""
    mat = new_material("M_Turf_" + kind)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    first_ok(mat, ("shading_model",), unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v, x, y):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    def const3(rgb, x, y):
        c = E(unreal.MaterialExpressionConstant3Vector, x, y)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def op(cls, a, b, x, y, a_out="", b_out=""):
        n = E(cls, x, y)
        mel.connect_material_expressions(a, a_out, n, "A")
        mel.connect_material_expressions(b, b_out, n, "B")
        return n

    def tex(name, uv, x, y, gray=True):
        if RUNTIME:
            pname = {"T_CoursePhoto": "Photo", "T_Mow": "Mow"}.get(name, name.replace("T_Mask_", "Mask_"))
            return param_sample(mat, pname, uv, x, y, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE if gray else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        s = E(unreal.MaterialExpressionTextureSample, x, y)
        s.set_editor_property("texture", unreal.load_asset(CONTENT + "/Textures/" + name))
        s.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE if gray else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        mel.connect_material_expressions(uv, "", s, "UVs")
        return s

    # where this pixel is on the landscape, 0..1 (X east, Y south from the north-west corner)
    wp = E(unreal.MaterialExpressionWorldPosition, -2200, 0)
    xy = E(unreal.MaterialExpressionComponentMask, -2000, 0)
    xy.set_editor_property("r", True)
    xy.set_editor_property("g", True)
    mel.connect_material_expressions(wp, "", xy, "")
    corner = E(unreal.MaterialExpressionConstant2Vector, -2000, 120)
    corner.set_editor_property("r", OFFSET.x)
    corner.set_editor_property("g", OFFSET.y)
    if RUNTIME:
        size = E(unreal.MaterialExpressionScalarParameter, -1850, 120)
        size.set_editor_property("parameter_name", "LandSizeCm")
        size.set_editor_property("default_value", float(land_size_cm))
    else:
        size = const(land_size_cm, -1850, 120)
    uv = op(unreal.MaterialExpressionDivide, op(unreal.MaterialExpressionSubtract, xy, corner, -1850, 0), size, -1700, 0)
    # the surface the blades belong to
    names = TURF_GRASS[kind]["masks"]
    mask = tex("T_Mask_" + names[0], uv, -1500, 0)
    mval = mask
    for i, nm in enumerate(names[1:]):
        mval = op(unreal.MaterialExpressionMax, mval, tex("T_Mask_" + nm, uv, -1500, 200 + i * 200), -1300, 100 + i * 200, "R" if mval is mask else "", "R")
    # (none on a cart path or a road)
    for i, nm in enumerate(("path", "road")):
        if RUNTIME or unreal.EditorAssetLibrary.does_asset_exist(CONTENT + "/Textures/T_Mask_" + nm):
            pth = tex("T_Mask_" + nm, uv, -1500, 400 + i * 120)
            keep = E(unreal.MaterialExpressionOneMinus, -1300, 400 + i * 120)
            mel.connect_material_expressions(pth, "R", keep, "")
            mval = op(unreal.MaterialExpressionMultiply, mval, keep, -1150, 300 + i * 120, "R" if mval is mask else "", "")
    # ... and never past the outline of a mown surface (fairway, tee, green, fringe): blades on the
    # rough cut off exactly where the ground's own edge between them is drawn - a smooth curve, not
    # the ragged line of whole tufts. (The rough's outline and a tee's are separate shapes: they
    # needn't meet.)
    mval_out = "R" if mval is mask else ""
    for i, nm in enumerate(n for n in ("fairway", "tee", "green", "fringe") if n not in names):
        if not (RUNTIME or unreal.EditorAssetLibrary.does_asset_exist(CONTENT + "/Textures/T_Mask_" + nm)):
            continue
        off = E(unreal.MaterialExpressionOneMinus, -1300, 2200 + i * 120)
        mel.connect_material_expressions(tex("T_Mask_" + nm, uv, -1500, 2200 + i * 120), "R", off, "")
        mval = op(unreal.MaterialExpressionMin, mval, off, -1150, 2200 + i * 120, mval_out, "")
        mval_out = ""
    mel.connect_material_property(mval, mval_out, unreal.MaterialProperty.MP_OPACITY_MASK)
    mat.set_editor_property("opacity_mask_clip_value", 0.5)
    # colour: the blade's own, times the photo's light and shade there (as the ground's)
    ph = tex("T_CoursePhoto", uv, -1500, 600, gray=False)
    photo_blur(ph)
    lum = E(unreal.MaterialExpressionDotProduct, -1300, 600)
    mel.connect_material_expressions(ph, "RGB", lum, "A")
    mel.connect_material_expressions(const3((0.2126, 0.7152, 0.0722), -1500, 800), "", lum, "B")
    lo_hi = TURF_GRASS[kind].get("shade", (0.7, 1.3))
    shade = op(unreal.MaterialExpressionMin,
               op(unreal.MaterialExpressionMax, op(unreal.MaterialExpressionDivide, lum, const(0.3, -1300, 750), -1150, 600), const(lo_hi[0], -1150, 750), -1000, 600),
               const(lo_hi[1], -1000, 750), -850, 600)
    # the blade's colour: root to tip (red: how far up), a dry tip on a few (blue), each blade
    # lighter or darker (green: its own random value)
    cfg = TURF_GRASS[kind]
    # (from the UVs the patch carries them in: first channel how far up and the random value, the
    # second whether the tip is dry)
    def channel(index, comp, x, y):
        tc = E(unreal.MaterialExpressionTextureCoordinate, x - 150, y)
        tc.set_editor_property("coordinate_index", index)
        m = E(unreal.MaterialExpressionComponentMask, x, y)
        m.set_editor_property("r", comp == "r")
        m.set_editor_property("g", comp == "g")
        mel.connect_material_expressions(tc, "", m, "")
        return m
    t_up, t_rand, t_dry = channel(0, "r", -1300, 260), channel(0, "g", -1300, 320), channel(1, "r", -1300, 380)
    up = E(unreal.MaterialExpressionLinearInterpolate, -1100, 300)
    mel.connect_material_expressions(const3(cfg["root"], -1250, 220), "", up, "A")
    mel.connect_material_expressions(const3(cfg["tip"], -1250, 260), "", up, "B")
    mel.connect_material_expressions(t_up, "", up, "Alpha")
    dried = E(unreal.MaterialExpressionLinearInterpolate, -950, 300)
    mel.connect_material_expressions(up, "", dried, "A")
    mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, const3(cfg["dry"], -1100, 420), t_up, -1000, 420), "", dried, "B")
    mel.connect_material_expressions(t_dry, "", dried, "Alpha")
    vary = op(unreal.MaterialExpressionAdd, const(1.0 - cfg["vary"], -1000, 480), op(unreal.MaterialExpressionMultiply, t_rand, const(2 * cfg["vary"], -1100, 520), -1000, 520), -900, 480)
    col = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, dried, vary, -800, 350), shade, -650, 400)
    if kind == "fairway" and (RUNTIME or unreal.EditorAssetLibrary.does_asset_exist(CONTENT + "/Textures/T_Mow")):
        try:
            mw = mow_axis(mat, uv, -1500, 1600, None if RUNTIME else unreal.load_asset(CONTENT + "/Textures/T_Mow"))
            tee_w = tex("T_Mask_tee", uv, -1500, 1900) if RUNTIME or unreal.EditorAssetLibrary.does_asset_exist(CONTENT + "/Textures/T_Mask_tee") else None
            f = mow_shade(mat, mw, const(0.0, -1500, 1700), tee_w)
            if RUNTIME or unreal.EditorAssetLibrary.does_asset_exist(CONTENT + "/Textures/T_Mask_fringe"):
                frm = tex("T_Mask_fringe", uv, -1500, 1800)
                kk = E(unreal.MaterialExpressionLinearInterpolate, -800, 1700)
                mel.connect_material_expressions(f, "", kk, "A")
                mel.connect_material_expressions(const(1.0, -950, 1750), "", kk, "B")
                mel.connect_material_expressions(frm, "R", kk, "Alpha")
                f = kk
                # (and the fringe's blades its deeper green)
                fcol = E(unreal.MaterialExpressionLinearInterpolate, -600, 450)
                mel.connect_material_expressions(col, "", fcol, "A")
                mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, col, const3(tuple(FRINGE[i] / TURF["fairway"][i] for i in range(3)), -800, 500), -700, 500), "", fcol, "B")
                mel.connect_material_expressions(frm, "R", fcol, "Alpha")
                col = fcol
            col = op(unreal.MaterialExpressionMultiply, col, f, -550, 400)
        except Exception:
            warn("Turf fairway: no mowing stripes (%s)" % traceback.format_exc().splitlines()[-1])
    # the course designer's colour for this kind (AOTGRuntimeCourse::SetGrassColours: a hue, strength
    # and brightness turned into a multiplier, set at run time; white leaves it as it is)
    tint = E(unreal.MaterialExpressionVectorParameter, -650, 300)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    col = op(unreal.MaterialExpressionMultiply, col, tint, -500, 380, "", "RGB")
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(op(unreal.MaterialExpressionMultiply, col, const(0.7, -650, 560), -500, 520), "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    # (the tall grass: dull - at roughness 0.62, specular 0.35 a field of it far off went cream-white toward the sun)
    mel.connect_material_property(const(0.85, -500, 700), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(const(0.06, -500, 780), "", unreal.MaterialProperty.MP_SPECULAR)
    # Far off, the blades shrink down into the ground (their height above the patch's foot, scaled
    # by how far into the fade the camera is), so the grass thins away instead of popping
    try:
        d0 = cfg["draw_m"][0] * 100.0
        d1 = d0 + (cfg["draw_m"][1] * 100.0 - d0) * GRASS_FADE
        cam = E(unreal.MaterialExpressionCameraPositionWS, -1400, 1000)
        wpos = E(unreal.MaterialExpressionWorldPosition, -1400, 1100)
        dist = E(unreal.MaterialExpressionDistance, -1250, 1000)
        mel.connect_material_expressions(cam, "", dist, "A")
        mel.connect_material_expressions(wpos, "", dist, "B")
        fade = E(unreal.MaterialExpressionSmoothStep, -1100, 1000)
        mel.connect_material_expressions(const(d0, -1250, 1100), "", fade, "Min")
        mel.connect_material_expressions(const(d1, -1250, 1150), "", fade, "Max")
        mel.connect_material_expressions(dist, "", fade, "Value")
        lp = E(unreal.MaterialExpressionLocalPosition, -1250, 1250)
        lz = E(unreal.MaterialExpressionDotProduct, -1100, 1250)   # (the height above the patch's foot)
        mel.connect_material_expressions(lp, "", lz, "A")
        mel.connect_material_expressions(const3((0, 0, 1), -1250, 1350), "", lz, "B")
        down = op(unreal.MaterialExpressionMultiply, lz, fade, -950, 1200)
        wpo = op(unreal.MaterialExpressionMultiply, const3((0, 0, -1), -850, 1300), down, -700, 1200)
        # and the wind: the blades lean downwind, the taller the more, in waves running across
        try:
            hmax = cfg["height_cm"][1]
            wpo = op(unreal.MaterialExpressionAdd, wpo, wind_offset(mat, lz, GRASS_BEND / hmax, 0.25, GRASS_WAVE_CM), -600, 1200)
        except Exception:
            warn("Turf %s: no wind (%s)" % (kind, traceback.format_exc().splitlines()[-1]))
        mel.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    except Exception:
        warn("Turf %s: no distance fade (%s)" % (kind, traceback.format_exc().splitlines()[-1]))
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def make_turf_type(kind):
    """The grass type for one surface: a turf patch mesh (made here, Nanite), its material, and how
    thick and how far out it grows."""
    cfg = TURF_GRASS[kind]
    folder = CONTENT + "/Turf/" + kind
    import tempfile
    tmp = os.path.join(tempfile.gettempdir(), "OTG_Turf_%s.glb" % kind)
    write_glb(tmp, *turf_patch(kind, cfg))
    meshes = static_meshes(import_file(tmp, folder, "SM_Turf_" + kind))
    if not meshes:
        raise RuntimeError("the %s turf patch didn't import" % kind)
    mesh = [m for m in meshes if m.get_name() == "SM_Turf_" + kind] or meshes
    mesh = mesh[0]
    mat = turf_material(kind, meta["sizeMetres"] * 100.0)
    for i in range(len(mesh.get_editor_property("static_materials"))):
        mesh.set_material(i, mat)
    # Nanite: millions of blades drawn as cheaply as a few thousand cards
    try:
        ns = mesh.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", True)
        try:
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, ns, True)
        except Exception:
            mesh.set_editor_property("nanite_settings", ns)
    except Exception:
        warn("Turf %s: Nanite not turned on (%s)" % (kind, traceback.format_exc().splitlines()[-1]))
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    if RUNTIME:
        return mesh
    path = CONTENT + "/GT_Turf_" + kind
    gt = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not isinstance(gt, unreal.LandscapeGrassType):
        gt = assets.create_asset("GT_Turf_" + kind, CONTENT, unreal.LandscapeGrassType, unreal.LandscapeGrassTypeFactory())
    v = unreal.GrassVariety()
    v.set_editor_property("grass_mesh", mesh)
    for prop, val in (("grass_density", unreal.PerPlatformFloat(default=float(cfg["density"]))),
                      ("start_cull_distance", unreal.PerPlatformInt(default=int(cfg["draw_m"][0] * 100))),
                      ("end_cull_distance", unreal.PerPlatformInt(default=int(cfg["draw_m"][1] * 100))),
                      ("random_rotation", True), ("align_to_surface", True), ("use_grid", True),
                      ("placement_jitter", float(cfg.get("jitter", 1.0))), ("scaling", unreal.GrassScaling.UNIFORM),
                      ("scale_x", unreal.FloatInterval(*cfg.get("scale", (0.85, 1.2)))),
                      ("cast_dynamic_shadow", cfg.get("shadows", False)), ("receives_decals", False)):
        try:
            v.set_editor_property(prop, val)
        except Exception:
            warn("Turf %s: %s not set" % (kind, prop))
    gt.set_editor_property("grass_varieties", [v])
    unreal.EditorAssetLibrary.save_loaded_asset(gt)
    log("Turf %s: %d blades a patch %d cm across, %d patches per 100 m2, drawn to %d m" % (
        kind, cfg["blades"], cfg["patch_cm"], cfg["density"], cfg["draw_m"][1]))
    return gt


# ------------------------------------------------------------------ instanced meshes

def new_actor(label):
    for old in actors.get_all_level_actors():
        if old.get_actor_label() == label:
            actors.destroy_actor(old)
    a = actors.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
    a.set_actor_label(label)
    return a


def add_instances(actor, mesh, transforms, label, cull=None):
    """A HierarchicalInstancedStaticMeshComponent on actor holding all the transforms."""
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    params = unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent, blueprint_context=None)
    handle, fail = sds.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError("Could not add %s: %s" % (label, fail))
    sds.rename_subobject(handle, unreal.Text(label))
    comp = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
    comp.set_static_mesh(mesh)
    comp.set_editor_property("cast_shadow", True)
    if cull:
        comp.set_editor_property("instance_start_cull_distance", cull[0])
        comp.set_editor_property("instance_end_cull_distance", cull[1])
    comp.add_instances(transforms, False, True)
    return comp


def xf(loc, yaw, sx, sy, sz):
    return unreal.Transform(location=loc, rotation=unreal.Rotator(0, 0, yaw), scale=unreal.Vector(sx, sy, sz))


# ------------------------------------------------------------------ trees

def add_lods(mesh):
    """Lower-detail versions for distance (the game's models are detailed up close)."""
    try:
        sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        opts = unreal.StaticMeshReductionOptions()
        opts.set_editor_property("auto_compute_lod_screen_size", False)
        opts.set_editor_property("reduction_settings", [
            unreal.StaticMeshReductionSettings(1.0, 1.0),
            unreal.StaticMeshReductionSettings(0.4, 0.35),
            unreal.StaticMeshReductionSettings(0.15, 0.15),
            unreal.StaticMeshReductionSettings(0.05, 0.05),
        ])
        sms.set_lods(mesh, opts)
    except Exception:
        warn("LODs not made for %s: %s" % (mesh.get_name(), traceback.format_exc().splitlines()[-1]))


def tree_master(name, leaves):
    """Leaves: a picture parameter cut out by its alpha, both sides, barely any shine (a shiny crown
    reads pale blue-white). Bark: a picture and its relief."""
    mat = new_material(name)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    S = unreal.MaterialSamplerType
    if leaves:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("two_sided", True)
        mat.set_editor_property("opacity_mask_clip_value", 0.4)
        t = E(unreal.MaterialExpressionTextureSampleParameter2D, -500, 0)
        t.set_editor_property("parameter_name", "Leaves")
        t.set_editor_property("sampler_type", S.SAMPLERTYPE_COLOR)
        t.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
        mel.connect_material_property(t, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(t, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
        shine = (0.85, 0.1)
    else:
        t = E(unreal.MaterialExpressionTextureSampleParameter2D, -500, 0)
        t.set_editor_property("parameter_name", "Bark")
        t.set_editor_property("sampler_type", S.SAMPLERTYPE_COLOR)
        t.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
        mel.connect_material_property(t, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
        n = E(unreal.MaterialExpressionTextureSampleParameter2D, -500, 300)
        n.set_editor_property("parameter_name", "BarkNormal")
        n.set_editor_property("sampler_type", S.SAMPLERTYPE_NORMAL)
        n.set_editor_property("texture", unreal.load_asset("/Engine/EngineMaterials/DefaultNormal"))
        mel.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
        shine = (0.95, 0.2)
    for prop, v, y in ((unreal.MaterialProperty.MP_ROUGHNESS, shine[0], 600), (unreal.MaterialProperty.MP_SPECULAR, shine[1], 700)):
        c = E(unreal.MaterialExpressionConstant, -400, y)
        c.set_editor_property("r", v)
        mel.connect_material_property(c, "", prop)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def tree_instance(name, folder, master, textures):
    """A material instance of master with its picture parameters set (textures: {param: Texture})."""
    path = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mi = assets.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    for param, t in textures.items():
        if t:
            mel.set_material_instance_texture_parameter_value(mi, param, t)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    return mi


def dress_tree(meshes, md, folder, masters):
    """The tree's bark and leaves get our materials (the exported pictures, the game's colours)."""
    def pic(key, kind="color"):
        f = md.get(key)
        return import_texture(os.path.join(EXPORT_DIR, f), os.path.splitext(f)[0], kind) if f else None
    leaf_mi = tree_instance("MI_Leaves_%d" % md["variant"], folder, masters[0], {"Leaves": pic("leaves")}) if md.get("leaves") else None
    bark_mi = tree_instance("MI_Bark_%d" % md["variant"], folder, masters[1], {"Bark": pic("bark"), "BarkNormal": pic("barkNormal", "normal")}) if md.get("bark") else None
    for mesh in meshes:
        slots = mesh.get_editor_property("static_materials")
        for i, sm in enumerate(slots):
            label = (str(sm.get_editor_property("material_slot_name")) + " " + mesh.get_name()).lower()
            mi = leaf_mi if "lea" in label else bark_mi if "bark" in label else None
            if mi:
                mesh.set_material(i, mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def ue_broadleaf(folders=None, kinds=UE_TREE_KINDS):
    """Unreal's whole trees in folders: [(mesh, height cm)], shortest first."""
    out = []
    for folder in folders or UE_BROADLEAF_FOLDERS:
        if not unreal.EditorAssetLibrary.does_directory_exist(folder):
            continue
        for path in unreal.EditorAssetLibrary.list_assets(folder, recursive=True, include_folder=False):
            name = path.split("/")[-1]
            if kinds and not any(k in name for k in kinds):
                continue
            m = unreal.load_asset(path.split(".")[0])
            if isinstance(m, unreal.StaticMesh):
                b = m.get_bounding_box()
                out.append((m, b.max.z - b.min.z))
    return sorted(out, key=lambda e: e[1])


def hash01(x, y, k):
    import math
    v = math.sin(x * 12.9898 * k + y * 78.233) * 43758.5453
    return v - math.floor(v)


# ------------------------------------------------------------------ mowing stripes

def mow_axis(mat, uv, x, y, texture=None):
    """The mower's direction (layer_mow's red and green, 0..1) and, in blue, how whole the stripes are:
    1, down to 0 where two directions meet. Never a blend of two: the stripes are counted from the land's
    corner, kilometres off, so a direction turning 12 degrees over the couple of metres between a green's
    way and its fairway's ran through hundreds of stripes there - rings a centimetre or two wide on the
    approach (Banff Springs 1st). Each spot takes the way most of the four pixels round it have."""
    if texture is None:
        t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, x - 250, y)
        t.set_editor_property("parameter_name", "Mow")
        t.set_editor_property("texture", default_texture("data"))
    else:
        t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObject, x - 250, y)
        t.set_editor_property("texture", texture)
    t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("description", "MowAxis")
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("code", """
uint sx, sy;
Dirs.GetDimensions(sx, sy);
float2 at = UV*float2(sx,sy)-.5;
int2 base = int2(floor(at));
float2 f = at-floor(at);
float4 share = float4((1-f.x)*(1-f.y), f.x*(1-f.y), (1-f.x)*f.y, f.x*f.y);
float2 way[4];
[unroll] for (int i = 0; i < 4; i++)
    way[i] = Dirs.Load(int3(clamp(base+int2(i&1,i>>1), int2(0,0), int2(sx,sy)-1), 0)).rg;
float most = -1;
float2 best = way[0];
[unroll] for (int j = 0; j < 4; j++) {
    float sum = 0;
    [unroll] for (int k = 0; k < 4; k++) {
        float2 off = abs(way[j]-way[k]);
        sum += max(off.x,off.y) < .006 ? share[k] : 0;
    }
    if (sum > most) { most = sum; best = way[j]; }
}
return float3(best, smoothstep(.5,.95,most));
""")
    ins = []
    for name in ("Dirs", "UV"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    mel.connect_material_expressions(t, "", c, "Dirs")
    mel.connect_material_expressions(uv, "", c, "UV")
    return c


def mower_pass():
    """Same pass for the ground, blade colour and vertex lean. P in metres, Mow from mow_axis."""
    return """
float2 axis = Mow.rg*2-1;
axis *= rsqrt(max(dot(axis,axis), .0001));
float2 across = float2(-axis.y, axis.x);
float along = dot(P,axis);
float repeatM = lerp(%.4f,%.4f,IsGreen);
float edge = (lerp(max(Fair,Tee),Green,IsGreen)-.5)*6;
float cleanup = 1-smoothstep(.82,1.08,edge/repeatM*2);
// A trip out and back, with a few centimetres of shared drift.
float phase = (dot(P,across)+.035*sin(.24*along)+.014*sin(.73*along))/repeatM;
float tri = abs(frac(phase)*2-1);
float lay = (2*smoothstep(.39,.61,tri)-1)*(1-cleanup)*Mow.b;
""" % MOW_WIDTH_M


def shot_wear(mat, custom, base):
    """Blend fresh damage into the ground, before wetness and grazing light."""
    args = [("Turf", base, ""), ("WP", mel.create_material_expression(
        mat, unreal.MaterialExpressionWorldPosition, -2200, 13300), "")]
    # Signed half-length is negative for sand, positive for short pitch
    # marks and longer divots. Never sample a decal outside the ground.
    code = """
float3 mark = 0;
float traceLen = 0;
float best = 1.;
float pixel = max(length(ddx(WP.xy)),length(ddy(WP.xy)));
"""
    for i in range(6):
        name = "ShotTrace%d" % i
        node = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -2200, 13500+i*170)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
        args.extend([(name, node, "RGB"), (name+"Size", node, "A")])
        code += """
{
    float2 off = WP.xy - %s.xy;
    float sq = dot(off,off);
    float extent = %sSize * %sSize;
    if (sq < best*extent) { best = sq/max(.01,extent); mark = %s; traceLen = %sSize; }
}
""" % ((name,)*5)
    code += """
[branch] if (best>=1. || pixel>.47*abs(traceLen)) return Turf.rgb;
// Negative lengths are sand. Extra angle bands distinguish a planted
// shoe and a groomed patch without another texture or material input.
float kind = mark.z > 15. ? 20. : mark.z > 5. ? 10. : 0.;
float2 heading = float2(cos(mark.z-kind),sin(mark.z-kind));
float2 local = WP.xy-mark.xy;
if (kind > 0.) {
    float2 uv = float2(dot(local,float2(-heading.y,heading.x)),dot(local,heading));
    if (kind > 15.) {
        float rake = sin(uv.x*1.87 + .46*sin(uv.y*.067));
        float patch = (1.-smoothstep(19.,25.,abs(uv.x)))*(1.-smoothstep(35.,51.,abs(uv.y)));
        return Turf.rgb*(1.+.19*rake*patch*(1.-smoothstep(.45,1.6,pixel)));
    }
    float2 sole = uv/float2(5.7,15.);
    sole.x *= 1.-.21*sole.y + .2*exp(-28.*(sole.y+.19)*(sole.y+.19));
    float d = length(sole);
    float tread = .5+.5*cos(uv.y*2.6+abs(uv.x)*.54);
    float shoe = (1.-smoothstep(.8,.99,d))*(.29+.12*tread*(1.-smoothstep(.3,1.,pixel)));
    return Turf.rgb*(1.+(.15*exp(-99.*(d-.93)*(d-.93))-shoe)*(1.-smoothstep(1.,4.,pixel)));
}
float width = traceLen>6. ? .39 : traceLen>0. ? .84 : traceLen<-8. ? .48 : .77;
float2 p = float2(dot(local,float2(-heading.y,heading.x))/width,dot(local,heading))/abs(traceLen);
float2 q = p + frac(dot(mark.xy,float2(.051,.017))) * 9.17;
""" + hlsl_value_noise("sod", "q*float2(3.5,5.5)", "soilA") + hlsl_value_noise(
        "chips", "q*float2(11.,19.)", "soilB") + hlsl_value_noise(
        "grit", "q*float2(47.,71.)", "soilC") + """
float flecks = .51*sod+.31*chips+.18*grit;
float fray = .39*(sod-.5)+.28*(chips-.5)+.15*(grit-.5);
float2 cut = float2((p.x+.12*(sod-.5)+.052*sin(p.y*7.))*(1.+.22*p.y),p.y);
float radius = length(cut);
float mask = 1.-smoothstep(.74,.985,length(p));
float3 col;
float coverage;
if (traceLen > 6.) {
    // Moist soil, torn roots and isolated clods around the cut.
    float r = radius+fray;
    float core = 1.-smoothstep(.43,.72,r);
    float root = smoothstep(.49,.79,r)*smoothstep(.4,.71,grit);
    float3 earth = lerp(float3(.006,.003,.001),float3(.045,.023,.009),flecks);
    col = lerp(earth,float3(.095,.073,.023),root)*(.58+.79*grit);
    coverage = core*(.81+.18*sod)+.44*smoothstep(.65,.83,chips)*(1.-smoothstep(.72,.91,r));
} else {
    // A low bruise and an asymmetric lip. The underlying grass and
    // bunker retain their grain, roughness and lighting.
    float sand = step(traceLen,0.);
    float r = radius+fray*.69;
    float cavity = 1.-smoothstep(.14,.67,r);
    float crest = (1.-smoothstep(.035,.205,abs(r-.59)))*saturate(p.y-.46*p.x+.09);
    float3 base = lerp(float3(.009,.011,.002),float3(.069,.046,.026),sand);
    float3 rim = lerp(float3(.044,.049,.009),float3(.29,.225,.142),sand);
    col = lerp(base,rim,saturate(crest*2.7))*(.68+.48*flecks+.22*grit);
    coverage = .68*cavity+.34*crest;
}
float visible = 1.-smoothstep(.12,.47,pixel/abs(traceLen));
float opacity = traceLen<-8. ? .38 : traceLen>6. ? .95 : .8;
return lerp(Turf.rgb,col,mask*saturate(coverage)*opacity*visible);
"""
    return custom(code, unreal.CustomMaterialOutputType.CMOT_FLOAT3, args, -1750, 13400)


def bunker_finish(mat, custom, edge, style):
    """Signed lip distance, grooming, sand brightness and fine debris. All lengths in metres."""
    E = lambda cls, y: mel.create_material_expression(mat, cls, -1850, y)
    strike = E(unreal.MaterialExpressionVectorParameter, 11500)
    strike.set_editor_property("parameter_name", "SandStrike")
    strike.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    code = """
float2 P = WP.xy * .01;
float2 px = ddx(P), py = ddy(P);
float pixel = max(length(px),length(py));
float d = (Edge-.5)*6;
float2 de = float2(ddx(d),ddy(d));
if (d < -.54) return float4(-1,1,1,0);
float2 q = float2(.8*P.x+.6*P.y,.8*P.y-.6*P.x);
""" + hlsl_value_noise("swale", "q / 2.45", "bs0") + hlsl_value_noise(
        "drift", "P / .39 + swale*.64", "bs1") + hlsl_value_noise(
        "crumb", "q / .047 + drift*.91", "bs2") + """
float3 h = frac(floor(P.xyx*105)*float3(.1031,.1030,.0973));
h += dot(h,h.yzx+33.33);
float grit = frac((h.x+h.y)*h.z);
float grain = lerp(.5,grit,1-smoothstep(.004,.019,pixel));
float bits = lerp(.5,crumb,1-smoothstep(.025,.095,pixel));
float debris = saturate(bits*.73 + grain*.65 + drift*.23 - .31);
// Keep grain and loose sand visible without bending the turf line.
d += .016*(drift-.5) + .014*(bits-.5) + .006*(grain-.5);
if (d < -.065) return float4(d,1,1,debris);
float bank = smoothstep(.10,.42,length(Up.xy));
float toe = 1-smoothstep(.03,.56+.56*drift,d);
// Recover the inward direction from the distance field in ground metres.
// Project the sod along the sunlight, shorter at noon.
float2 g = float2(de.x*py.y-de.y*px.y, de.y*px.x-de.x*py.x)*sign(px.x*py.y-px.y*py.x);
float2 inward = g*rsqrt(max(dot(g,g),1.e-16));
float reach = saturate(-dot(Sun.xy,inward)/max(.22,Sun.z)*.38);
float sod = .035 + (.21+.075*drift+.035*bits)*reach;
float castShade = (1-smoothstep(sod*.54,sod+.036,d))*saturate(1-Cloud)*smoothstep(.0,.16,Sun.z);
float shade = 1-smoothstep(.01,.21+.05*bits,d);
float flats = (1-bank)*smoothstep(.5,2.1,d);
float damp = saturate(.6*toe + flats*smoothstep(.51,.88,swale*.71+drift*.29) + Wet*.42);
float groom = (1-.83*toe)*(1-.68*bank)*(.72+.28*smoothstep(.15,.66,drift*.65+swale*.35));
groom *= Style == 3 ? .72 : Style == 2 ? .88 : 1;
float light = (.91+.19*(swale-.5)+.15*(drift-.5)+.11*(bits-.5)+.21*(grain-.5));
light *= (1-.57*shade)*(1-.49*castShade)*(1-.19*bank)*(1-.18*toe)*(1-damp*(Style == 4 ? .13 : .30));
// Scattered, partly brushed-out tracks. Fade before the tread goes subpixel.
if (d > .26 && pixel < .033)
{
    float2 cell = q/5.7;
    float3 r = frac(floor(cell.xyx)*float3(.1031,.1030,.0973));
    r += dot(r,r.yzx+33.33);
    r = frac((r.xxy+r.yzz)*r.zyx);
    float2 delta = (frac(cell)-.5)*5.7 - (r.xy-.5)*2.45;
    float2 axis = float2(cos(6.283*r.z),sin(6.283*r.z));
    float2 p = float2(dot(delta,axis),dot(delta,float2(-axis.y,axis.x)));
    float stride = .52+.13*r.y;
    float foot = clamp(round(p.y/stride),-1,1);
    p.y -= foot*stride;
    p.x -= (1-2*abs(foot))*(.078+.13*p.y);
    float sole = min(length((p-float2(0,.046))/float2(.052,.083)),
                     length((p+float2(0,.077))/float2(.043,.052)));
    sole += .26*(bits-.5)+.18*(grain-.5);
    float wear = smoothstep(.51,.84,r.x)*(1-smoothstep(.008,.033,pixel))*
                 smoothstep(.26,.7,d)*(1-bank)*(.46+.54*drift);
    float pressed = (1-smoothstep(.72,1.18,sole))*wear;
    float ridge = (1-smoothstep(.04,.36,abs(sole-1.22)))*wear;
    light *= 1+ridge*.22-pressed*(.30+.08*cos(p.y*295)*(1-smoothstep(.003,.009,pixel)));
    groom *= 1-pressed;
}
// The most recent wedge cut, aligned with the actual launch. Flatten the rake
// grooves in the scoop and scatter lighter grains downrange in a widening fan.
float2 deltaM = P - Strike.xy;
if (dot(deltaM,deltaM) < .81 && pixel < .07)
{
    float2 aim = float2(Strike.z,StrikeY);
    float2 side = float2(-aim.y,aim.x);
    float x = dot(deltaM,aim), y = dot(deltaM,side);
    float strength = saturate(dot(aim,aim)) * smoothstep(0,.06,d) * (1-smoothstep(.019,.065,pixel));
    float2 uv = float2((x-.043)/.164, y/(.086+.052*x));
    float radius = length(uv) + .29*(bits-.5) + .14*(grain-.5);
    float scoop = (1-smoothstep(.65,1.04,radius))*strength;
    float rim = (1-smoothstep(.02,.25,abs(radius-1.06)))*strength;
    float fan = smoothstep(.10,.21,x)*(1-smoothstep(.25,.72,x));
    fan *= (1-smoothstep(.03,.085+.34*max(x,0),abs(y)))*strength;
    float spray = fan*smoothstep(.29,.72,debris);
    float sunward = dot(uv,float2(dot(aim,Sun.xy),dot(side,Sun.xy)));
    light *= 1-scoop*(.29+.21*sunward)+.24*rim+.22*spray;
    groom *= (1-scoop)*(1-.7*rim)*(1-.78*spray);
}
return float4(d,groom,light,debris);
"""
    return custom(code, unreal.CustomMaterialOutputType.CMOT_FLOAT4,
                  [("WP", E(unreal.MaterialExpressionWorldPosition, 11000), ""),
                   ("Up", E(unreal.MaterialExpressionVertexNormalWS, 11100), ""),
                   ("Wet", weather_param(mat, "Wet", -1850, 11200), ""),
                   ("Sun", E(unreal.MaterialExpressionSkyAtmosphereLightDirection, 11300), ""),
                   ("Cloud", weather_param(mat, "Overcast", -1850, 11400), ""),
                   ("Strike", strike, "RGB"), ("StrikeY", strike, "A"),
                   ("Edge", edge, "R"), ("Style", style, "")], -1600, 11000)


def dew_specular(mat, custom, dry, weight):
    # Water on the blade tips. Keep it in the lit BRDF so shade blocks the glint.
    return custom("return Dry+.024*saturate(Dew*W);", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  [("Dry", dry, ""), ("Dew", weather_param(mat, "Dew", -680, 1100), ""),
                   ("W", weight, "")], -200, 950)


def mown_finish(mat, custom, mow, masks, green, tee, weight):
    """RGB multiplies the designer's colour. A is a roughness offset."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    args = [("WP", E(unreal.MaterialExpressionWorldPosition, -1830, 10050), ""),
            ("Eye", E(unreal.MaterialExpressionCameraVectorWS, -1830, 10150), ""),
            ("Sun", E(unreal.MaterialExpressionSkyAtmosphereLightDirection, -1830, 10250), ""),
            ("Cloud", weather_param(mat, "Overcast", -1830, 10350), ""),
            ("Dew", weather_param(mat, "Dew", -1830, 10400), ""),
            ("Soaked", weather_param(mat, "Wet", -1830, 10420), ""),
            ("Mow", mow, ""), ("Fair", masks["fairway"], "R"), ("Tee", masks["tee"], "R"),
            ("Green", masks["green"], "R"), ("IsGreen", green, ""), ("IsTee", tee, ""), ("W", weight, "")]
    trails = ""
    for i in range(4):
        name = "DewRoll%d" % i
        v = E(unreal.MaterialExpressionVectorParameter, -2400, 10450+i*185)
        v.set_editor_property("parameter_name", name)
        v.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
        args.extend([(name, v, "RGB"), (name+"Y", v, "A")])
        trails += """
{
    float2 a = WP.xy - %(n)s.xy;
    float2 ab = float2(%(n)s.z, %(n)sY) - %(n)s.xy;
    float l2 = dot(ab,ab);
    if (l2>1.) track = min(track,length(a-ab*saturate(dot(a,ab)/l2)));
}
""" % {"n": name}
    for i, name in enumerate(("MowFairway", "MowGreen", "MownVary", "MownWear")):
        p = E(unreal.MaterialExpressionScalarParameter, -1800, 10450+i*90)
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", 1.0)
        args.append((name, p, ""))
    code = """
float2 P = WP.xy*.01;
float footprint = max(length(ddx(P)),length(ddy(P)));
if (W < .001) return float4(1,1,1,0);
""" + mower_pass() + """
// Rotate and displace the smaller fields to break up the growth patterns.
float2 q = float2(.8*P.x+.6*P.y,.8*P.y-.6*P.x);
""" + hlsl_value_noise("soil", "q / 13.7 + 17.4", "mv0") + hlsl_value_noise(
        "tuft", "P / 2.3 + soil*1.6 + 29.8", "mv1") + hlsl_value_noise(
        "tips", "q / .37 + tuft*1.3 + 7.3", "mv2") + """
tips = lerp(tips,.5,smoothstep(.06,.34,footprint));
float stress = .47*soil + .33*tuft + .20*tips;
float dry = smoothstep(.62,.84,stress);
float variation = MownVary*(1-.53*IsGreen);
float3 tint = 1 + variation*((stress-.5)*float3(.39,.23,.09)
              + dry*float3(.24,.045,-.11) + (tips-.5)*.075);
// The outside cleanup pass follows the outline, with a faint overlap.
float fw = %.4f*MowFairway*lerp(1,%.4f,IsTee);
float strength = lerp(fw,%.4f*MowGreen,IsGreen);
float clearSky = 1-saturate(Cloud);
float facing = dot(Eye.xy,axis);
float sheen = saturate(dot(-Eye.xy,Sun.xy))*clearSky;
float gain = .74+.18*sin(4.1*floor(phase*2+.5)+.7)+.19*(tuft-.5);
float light = .78*clamp(1.55*facing,-1,1)+.22*dot(Sun.xy,axis)*clearSky;
float overlap = Mow.b*(1-smoothstep(.01,.085,abs(tri-.5)));
float band = lay*light*gain+.15*overlap*(1-cleanup)
           -.31*cleanup+.43*cleanup*(1-cleanup)*4;
tint *= 1+strength*band*(.76+.24*clearSky)*(1-smoothstep(.12,.5,footprint/repeatM));
float gloss = .034*(stress-.5)*variation-strength*lay*facing*(.18+.52*sheen);
// Dew persists in the lush patches. Filter the fine beads to a soft lobe
// before they become smaller than a pixel. Use the same field on the blades.
float track = 100.;
if (Dew>.02 && footprint<.09) {
__ROLL_SEGMENTS__
}
float swept = (1.-smoothstep(1.6,3.4,track))*(1.-smoothstep(.025,.09,footprint));
float dew = Dew*(1-.65*dry)*(.60+.40*tuft)*(1.-swept);
tint *= 1.+.09*swept*Dew;
// Shallow films on flat, poorly draining patches after sustained rain.
float3 faceN = cross(ddx(WP),ddy(WP));
float level = smoothstep(.9991,.99997,abs(faceN.z)/max(1.e-7,length(faceN)));
float pooling = smoothstep(.59,.98,Soaked)*level*(1.-.9*IsGreen)
              * smoothstep(.63,.72,.56*soil+.38*tuft+.06*tips);
tint = lerp(tint,tint*float3(.78,.87,.98),pooling);
gloss -= .46*pooling;
float beads = (.5-tips)*(1-smoothstep(.015,.13,footprint));
gloss -= dew*(.088+.040*sheen+.09*beads);
tint *= 1-.043*dew;
// Old divots, sand fills and repaired pitch marks. Fade before subpixel
// marks sparkle. Scatter in fixed world cells, orient along the hole.
float traffic = smoothstep(.23,.72,tuft*.68+tips*.32);
float wear = MownWear*(1-smoothstep(.012,.075,footprint))*smoothstep(.06,.48,edge);
if (wear > .001) {
    float scale = lerp(1.15,2.35,IsTee);
    float2 cell = q*scale;
    float3 h = frac(floor(cell).xyx*float3(.1031,.103,.0973));
    h += dot(h,h.yzx+33.33);
    h = frac((h.xxy+h.yzz)*h.zyx);
    float2 offset = (frac(cell)-.5-.56*(h.xy-.5))/scale;
    float2 v = float2(.8*offset.x-.6*offset.y,.6*offset.x+.8*offset.y);
    float2 a = float2(dot(v,axis),dot(v,across));
    a.y += a.x*(h.y-.5)*.8;
    float2 radius = lerp(float2(.061,.023),float2(.017,.016),IsGreen)*(.72+.55*h.x);
    float dist = length(a/radius)+.10*sin(184*a.x+73*a.y);
    float aa = .22+footprint/radius.y;
    float mark = 1-smoothstep(1-aa,1+aa,dist);
    float density = lerp(.07,.27,IsTee)*(.3+1.4*traffic);
    float amount = saturate(wear*mark*step(h.z,density))*(1-.6*IsGreen);
    float3 scar = lerp(float3(.72,.54,.49),float3(1.72,1.2,1.42),smoothstep(.35,.65,h.y));
    tint *= lerp(1,scar,amount);
    gloss += .09*amount;
}
return lerp(float4(1,1,1,0),float4(tint,gloss),saturate(W));
""" % (MOW_CONTRAST[0], MOW_TEE, MOW_CONTRAST[1])
    code = code.replace("__ROLL_SEGMENTS__", trails)
    return custom(code, unreal.CustomMaterialOutputType.CMOT_FLOAT4, args, -1450, 10300)


def mow_shade(mat, mow, green_w, tee_w=None):
    """A brightness factor (about 1) for the mowing stripes: mow is mow_axis's (red and
    green the mower's direction, blue how whole the stripes are), green_w how much of this is green (finer, gentler stripes)."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v):
        c = E(unreal.MaterialExpressionConstant, -1600, 2400)
        c.set_editor_property("r", v)
        return c

    def const3(rgb):
        c = E(unreal.MaterialExpressionConstant3Vector, -1600, 2450)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def op(cls, a, b, a_out=""):
        n = E(cls, -1400, 2400)
        mel.connect_material_expressions(a, a_out, n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        return n

    def lerp(a, b, t):
        n = E(unreal.MaterialExpressionLinearInterpolate, -1300, 2400)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        mel.connect_material_expressions(t, "", n, "Alpha")
        return n

    # the mower's way (x, y), from 0..1 back to -1..1 (z 0)
    d = op(unreal.MaterialExpressionSubtract, op(unreal.MaterialExpressionMultiply, mow, const3((2, 2, 0))), const3((1, 1, 0)))
    dn = E(unreal.MaterialExpressionNormalize, -1300, 2500)
    mel.connect_material_expressions(d, "", dn, "")
    # across it (-y, x): the distance across, in bands
    perp = op(unreal.MaterialExpressionCrossProduct, const3((0, 0, 1)), dn)
    wp = E(unreal.MaterialExpressionWorldPosition, -1800, 2600)
    across = op(unreal.MaterialExpressionDotProduct, wp, perp)
    width = lerp(const(MOW_WIDTH_M[0] * 100.0), const(MOW_WIDTH_M[1] * 100.0), green_w)
    bands = E(unreal.MaterialExpressionFrac, -1200, 2600)
    mel.connect_material_expressions(op(unreal.MaterialExpressionDivide, across, width), "", bands, "")
    # a square wave with soft edges: 0 one band, 1 the next
    tri = E(unreal.MaterialExpressionAbs, -1100, 2600)
    mel.connect_material_expressions(op(unreal.MaterialExpressionSubtract, op(unreal.MaterialExpressionMultiply, bands, const(2.0)), const(1.0)), "", tri, "")
    sq = E(unreal.MaterialExpressionSmoothStep, -1000, 2600)
    mel.connect_material_expressions(const(0.42), "", sq, "Min")
    mel.connect_material_expressions(const(0.58), "", sq, "Max")
    mel.connect_material_expressions(tri, "", sq, "Value")
    pm = op(unreal.MaterialExpressionSubtract, op(unreal.MaterialExpressionMultiply, sq, const(2.0)), const(1.0))
    whole = E(unreal.MaterialExpressionComponentMask, -900, 2650)
    for ch in "rgba":
        whole.set_editor_property(ch, ch == "b")
    mel.connect_material_expressions(mow, "", whole, "")
    pm = op(unreal.MaterialExpressionMultiply, pm, whole)
    # which way you look along the stripes: the light band swaps, and looking across they fade
    cv = E(unreal.MaterialExpressionCameraVectorWS, -1800, 2700)
    look = op(unreal.MaterialExpressionDotProduct, op(unreal.MaterialExpressionMultiply, cv, const3((1, 1, 0))), dn)
    lk = E(unreal.MaterialExpressionClamp, -1100, 2700)
    mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, look, const(2.5)), "", lk, "")
    lk.set_editor_property("min_default", -1.0)
    lk.set_editor_property("max_default", 1.0)
    # (each scaled by the course's mowing: MowFairway, MowGreen - 1 striped, 0 none, the course editor's
    # Fairway / Green mowing; the game sets them from play.json's mowing)
    def param(name):
        p = E(unreal.MaterialExpressionScalarParameter, -1600, 2500)
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", 1.0)
        return p
    contrast = lerp(op(unreal.MaterialExpressionMultiply, const(MOW_CONTRAST[0]), param("MowFairway")),
                    op(unreal.MaterialExpressionMultiply, const(MOW_CONTRAST[1]), param("MowGreen")), green_w)
    if tee_w is not None:   # (the tees: MOW_TEE of it)
        contrast = op(unreal.MaterialExpressionMultiply, contrast, lerp(const(1.0), const(MOW_TEE), tee_w))
    return op(unreal.MaterialExpressionAdd, const(1.0), op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, pm, lk), contrast))


# ------------------------------------------------------------------ wind in the trees and grass

# The game writes the wind into this collection every frame (AOTGRound::UpdateFlag): "Wind" = the
# way it blows (x, y: a unit vector in the level), its speed (m/s, gusts included) and 0. The trees
# and grass lean and sway with it. WIND_FULL_MPS: the speed at which they bend fully.
WIND_MPC = "/Game/OpenTeeGolf/Game/MPC_Wind"
WIND_FULL_MPS = 12.0


def wind_collection():
    if unreal.EditorAssetLibrary.does_asset_exist(WIND_MPC):
        return unreal.load_asset(WIND_MPC)
    folder, name = WIND_MPC.rsplit("/", 1)
    mpc = assets.create_asset(name, folder, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    v = unreal.CollectionVectorParameter()
    v.set_editor_property("parameter_name", "Wind")
    v.set_editor_property("default_value", unreal.LinearColor(1, 0, 2, 0))
    mpc.set_editor_property("vector_parameters", [v])
    unreal.EditorAssetLibrary.save_loaded_asset(mpc)
    log("Wind: made %s" % WIND_MPC)
    return mpc


# What the weather tells the materials (AOTGRound sets them): Wet, 0 dry .. 1 soaked - rising in
# rain, drying slowly after (the ground, paths and buildings darker and glossier); Rain, 0 none .. 1
# a downpour, as it falls (rings spreading on the water).
WEATHER_MPC = "/Game/OpenTeeGolf/Game/MPC_Weather"
WEATHER_PARAMS = ("Wet", "Rain", "Overcast", "Dew")


def passing_cloud_material():
    """Broad patches of moving shade in broken weather, projected through the sun."""
    mat = new_material("M_PassingCloud")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    world = E(unreal.MaterialExpressionWorldPosition, -850, 0)
    wind = E(unreal.MaterialExpressionVectorParameter, -850, 170)
    wind.set_editor_property("parameter_name", "CloudDrift")
    plane = E(unreal.MaterialExpressionVectorParameter, -850, 340)
    plane.set_editor_property("parameter_name", "SunPlane")
    # World centimetres to metres. Project along the light ray so crowns,
    # buildings, slopes and the grass beneath share one moving shadow.
    code = """
float2 p = .01*(WP.xy-WP.z*Plane.xy)-Motion.xy;
float2 q = float2(.8*p.x+.6*p.y,.8*p.y-.6*p.x);
""" + hlsl_value_noise("bank", "q/103.+19.71", "cl0") + hlsl_value_noise(
        "fold", "p/47.+5.62", "cl1") + hlsl_value_noise("wisp", "q/19.+41.3", "cl2") + """
float density = .65*bank+.27*fold+.08*wisp;
return 1-Motion.z*smoothstep(Plane.z-.16,Plane.z+.16,density);
"""
    node = E(unreal.MaterialExpressionCustom, -430, 100)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    fields = [("WP", world, ""), ("Motion", wind, "RGB"), ("Plane", plane, "RGB")]
    inputs = []
    for name, _, _ in fields:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    node.set_editor_property("inputs", inputs)
    for name, value, pin in fields:
        if not mel.connect_material_expressions(value, pin, node, name):
            raise RuntimeError("Cloud input missing " + name)
    mel.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def weather_collection():
    if unreal.EditorAssetLibrary.does_asset_exist(WEATHER_MPC):
        mpc = unreal.load_asset(WEATHER_MPC)
    else:
        folder, name = WEATHER_MPC.rsplit("/", 1)
        mpc = assets.create_asset(name, folder, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
        log("Weather: made %s" % WEATHER_MPC)
    have = [p for p in mpc.get_editor_property("scalar_parameters")]
    names = [str(p.get_editor_property("parameter_name")) for p in have]
    if any(n not in names for n in WEATHER_PARAMS):
        for n in WEATHER_PARAMS:
            if n not in names:
                p = unreal.CollectionScalarParameter()
                p.set_editor_property("parameter_name", n)
                p.set_editor_property("default_value", 0.0)
                have.append(p)
        mpc.set_editor_property("scalar_parameters", have)
        unreal.EditorAssetLibrary.save_loaded_asset(mpc)
    return mpc


def weather_param(mat, name, x, y):
    """A node: one of MPC_Weather's values."""
    n = mel.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, x, y)
    n.set_editor_property("collection", weather_collection())
    n.set_editor_property("parameter_name", name)
    return n


def wet_surface(mat, colour, colour_out, rough, dark, glossy):
    """Colour and roughness nodes made wet by MPC_Weather's Wet: the colour times 1 .. dark, the
    roughness towards glossy. Returns (colour, roughness)."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def k(v, y):
        c = E(unreal.MaterialExpressionConstant, -700, y)
        c.set_editor_property("r", v)
        return c
    wet = weather_param(mat, "Wet", -800, -500)
    d = E(unreal.MaterialExpressionLinearInterpolate, -550, -500)
    mel.connect_material_expressions(k(1.0, -560), "", d, "A")
    mel.connect_material_expressions(k(dark, -520), "", d, "B")
    mel.connect_material_expressions(wet, "", d, "Alpha")
    col = E(unreal.MaterialExpressionMultiply, -300, -400)
    mel.connect_material_expressions(colour, colour_out, col, "A")
    mel.connect_material_expressions(d, "", col, "B")
    r = E(unreal.MaterialExpressionLinearInterpolate, -300, -300)
    mel.connect_material_expressions(rough, "", r, "A")
    mel.connect_material_expressions(k(glossy, -280), "", r, "B")
    mel.connect_material_expressions(wet, "", r, "Alpha")
    return col, r


# Rings spreading on the water where drops land: cells (Cell cm) each with a ring growing from a
# random point, over and over at its own time; out: the surface's tilt there (x, y), 0 between
RIPPLE_HLSL = r"""
float2 p = P.xy / Cell;
float2 tilt = 0;
for (int j = -1; j <= 1; j++)
for (int i = -1; i <= 1; i++)
{
    float2 c = floor(p) + float2(i, j);
    float2 h = frac(sin(float2(dot(c, float2(127.1, 311.7)), dot(c, float2(269.5, 183.3)))) * 43758.5453);
    float age = frac(T * 0.9 + h.x * 7.0);
    float2 d = p - (c + 0.2 + 0.6 * h);
    float r = length(d);
    float ring = r - age * 0.9;
    float wave = sin(ring * 40.0) * exp(-ring * ring * 160.0) * (1.0 - age);
    tilt += (r > 1e-3 ? d / r : 0) * wave;
}
return float3(tilt * 0.6, 0);
"""


def world_height(mat):
    """A node: how far above its foot (its pivot) a point of a mesh is, in the world - its own
    height turned into the world with the instance's scale (a tree model is often made bigger than
    it's placed, and the wind is sized in world centimetres)."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    lp = E(unreal.MaterialExpressionLocalPosition, -2200, 1300)
    tr = E(unreal.MaterialExpressionTransform, -2050, 1300)
    tr.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    tr.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    mel.connect_material_expressions(lp, "", tr, "")
    up = E(unreal.MaterialExpressionConstant3Vector, -2050, 1400)
    up.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 1))
    h = E(unreal.MaterialExpressionDotProduct, -1900, 1300)
    mel.connect_material_expressions(tr, "", h, "A")
    mel.connect_material_expressions(up, "", h, "B")
    return h


def world_reach(mat):
    """A node: how far out from its trunk (the pivot's upright line) a point of a mesh is, in world
    centimetres - for the flutter, which belongs to the branches and leaves, not the trunk."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    lp = E(unreal.MaterialExpressionLocalPosition, -2200, 1500)
    tr = E(unreal.MaterialExpressionTransform, -2050, 1500)
    tr.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    tr.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    mel.connect_material_expressions(lp, "", tr, "")
    xy = E(unreal.MaterialExpressionComponentMask, -1950, 1500)
    for ch in "rgba":
        xy.set_editor_property(ch, ch in "rg")
    mel.connect_material_expressions(tr, "", xy, "")
    ln = E(unreal.MaterialExpressionLength, -1850, 1500)
    mel.connect_material_expressions(xy, "", ln, "")
    return ln


def wind_offset(mat, height, scale, flutter, wave_cm=0.0, flutter_rate=2.3, sway=0.25, parts_cm=0.0, reach=None, reach_cm=150.0):
    """A world position offset bending a plant downwind: height (a node: cm above its foot) squared
    times scale, pushed over by the wind's strength (and swaying a little with it), plus a quicker
    flutter even in still air. wave_cm: gusts running across the plants that far apart (grass);
    sway: how much of the lean comes and goes; parts_cm: parts of a plant this far apart flutter
    out of step (a tree's branches), at flutter_rate (radians a second). reach: a node, how far out
    from the trunk (world_reach) - the flutter fades in over reach_cm from it, so the trunk and the
    big limbs bend with the tree as one, smoothly, and only the branches and leaves flutter."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v):
        c = E(unreal.MaterialExpressionConstant, -1600, 1400)
        c.set_editor_property("r", v)
        return c

    def const3(rgb):
        c = E(unreal.MaterialExpressionConstant3Vector, -1600, 1450)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def op(cls, a, b):
        n = E(cls, -1400, 1400)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        return n

    def sine(x):
        n = E(unreal.MaterialExpressionSine, -1300, 1400)
        n.set_editor_property("period", 6.283)
        mel.connect_material_expressions(x, "", n, "")
        return n

    w = E(unreal.MaterialExpressionCollectionParameter, -1800, 1400)
    w.set_editor_property("collection", wind_collection())
    w.set_editor_property("parameter_name", "Wind")
    rgb = E(unreal.MaterialExpressionComponentMask, -1700, 1400)
    for ch in "rgba":
        rgb.set_editor_property(ch, ch in "rgb")
    mel.connect_material_expressions(w, "", rgb, "")
    way = op(unreal.MaterialExpressionMultiply, rgb, const3((1, 1, 0)))
    speed = op(unreal.MaterialExpressionDotProduct, rgb, const3((0, 0, 1)))
    k = E(unreal.MaterialExpressionSaturate, -1300, 1500)
    mel.connect_material_expressions(op(unreal.MaterialExpressionDivide, speed, const(WIND_FULL_MPS)), "", k, "")
    tm = E(unreal.MaterialExpressionTime, -1800, 1600)
    ph = op(unreal.MaterialExpressionMultiply, E(unreal.MaterialExpressionPerInstanceRandom, -1800, 1700), const(6.283))
    if wave_cm:
        # (the gusts' waves: phase along the wind, so they run downwind across the field)
        along = op(unreal.MaterialExpressionDotProduct, E(unreal.MaterialExpressionWorldPosition, -1800, 1800), way)
        ph = op(unreal.MaterialExpressionAdd, ph, op(unreal.MaterialExpressionMultiply, along, const(-6.283 / wave_cm)))
    # pushed over by the wind's strength, swaying a quarter each way. (The sway and the flutter keep
    # one pace whatever the wind: a pace of time x the wind's strength jumped whenever a gust changed
    # it - time is the seconds since the level opened, a thousand and more - so the leaves leapt
    # somewhere new every frame and smeared into streaks. Only how far they move follows the wind.)
    slow = sine(op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, tm, const(1.1)), ph))
    push = op(unreal.MaterialExpressionMultiply, k, op(unreal.MaterialExpressionAdd, const(1.0 - sway), op(unreal.MaterialExpressionMultiply, slow, const(sway))))
    # A coherent wave front travels downwind at about 6 m/s. Unlike the
    # individual sway it has no per-instance phase, and never resets when
    # the wind speed changes. The same field drives bark, leaves and grass.
    world = E(unreal.MaterialExpressionWorldPosition, -1850, 2020)
    distance = op(unreal.MaterialExpressionDotProduct, world, way)
    phase = op(unreal.MaterialExpressionSubtract, op(unreal.MaterialExpressionMultiply, tm, const(.92)),
               op(unreal.MaterialExpressionMultiply, distance, const(.00152)))
    swell = op(unreal.MaterialExpressionAdd, const(.5), op(unreal.MaterialExpressionMultiply, sine(phase), const(.5)))
    front = op(unreal.MaterialExpressionAdd, const(.69), op(unreal.MaterialExpressionMultiply,
               op(unreal.MaterialExpressionMultiply, swell, swell), const(.67)))
    push = op(unreal.MaterialExpressionMultiply, push, front)
    # flutter: quick and small, some even in still air (each part of the plant in its own time)
    fph = op(unreal.MaterialExpressionMultiply, ph, const(3.0))
    if parts_cm:
        fph = op(unreal.MaterialExpressionAdd, fph, op(unreal.MaterialExpressionDotProduct, E(unreal.MaterialExpressionWorldPosition, -1800, 1900),
                                                     const3((6.283 / parts_cm, 4.7 / parts_cm, 5.3 / parts_cm))))
    fast = sine(op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, tm, const(1.1 * flutter_rate)), fph))
    flut = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, fast, const(flutter)), op(unreal.MaterialExpressionAdd, const(0.2), k))
    if reach is not None:
        out = E(unreal.MaterialExpressionSaturate, -1300, 1700)
        mel.connect_material_expressions(op(unreal.MaterialExpressionDivide, reach, const(reach_cm)), "", out, "")
        flut = op(unreal.MaterialExpressionMultiply, flut, out)
    amt = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionAdd, push, flut),
             op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, height, height), const(scale)))
    return op(unreal.MaterialExpressionMultiply, way, amt)


# The Fab tree packs' own materials are instances of a Megascans master (/Game/MSPresets/
# MS_Foliage_Material/MA_Foliage) that isn't in the project: without it each tree draws with the
# fallback material - its leaf cards solid and dark, the crowns near-black whatever the light. Where
# a material's master is missing, the trees get these instead, carrying that material's own
# textures (Albedo; Mask: red the leaf's outline, green roughness, blue how much light shows through;
# Normal). LEAF_TINT x the albedo, LEAF_THROUGH: the light through the leaves, LEAF_SWAY: how far a
# crown 10 m up bends in a full wind (cm; WIND_FULL_MPS)
LEAF_TINT = (1.25, 1.2, 0.85)
LEAF_THROUGH = (0.55, 0.7, 0.25)
LEAF_SWAY = 15.0   # (was 70: crowns swaying and leaves fluttering read as smeared, jittering leaves - kept very slight)
BARK_TINT = (1.0, 0.97, 0.92)


def has_master(mi):
    p = mi
    while isinstance(p, unreal.MaterialInstance):
        p = p.get_editor_property("parent")
    return isinstance(p, unreal.Material)


def tree_parent_material(kind):
    """M_TreeLeaves / M_TreeBark: the parents of the stand-in materials, their textures parameters."""
    mat = new_material("M_Tree" + kind.capitalize())
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v, x, y):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    def const3(rgb, x, y):
        c = E(unreal.MaterialExpressionConstant3Vector, x, y)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def op(cls, a, b, x, y, a_out="", b_out=""):
        n = E(cls, x, y)
        mel.connect_material_expressions(a, a_out, n, "A")
        mel.connect_material_expressions(b, b_out, n, "B")
        return n

    def param(name, sampler, y):
        t = E(unreal.MaterialExpressionTextureSampleParameter2D, -900, y)
        t.set_editor_property("parameter_name", name)
        t.set_editor_property("sampler_type", sampler)
        t.set_editor_property("texture", default_texture("masks") if sampler == unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
                              else unreal.load_asset("/Engine/EngineMaterials/DefaultNormal") if sampler == unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
                              else unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
        return t

    S = unreal.MaterialSamplerType
    alb = param("Albedo", S.SAMPLERTYPE_COLOR, 0)
    msk = param("Mask", S.SAMPLERTYPE_MASKS, 300)
    nrm = param("Normal", S.SAMPLERTYPE_NORMAL, 600)
    mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    if kind == "leaves":
        mat.set_editor_property("two_sided", True)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        first_ok(mat, ("shading_model",), unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        mat.set_editor_property("opacity_mask_clip_value", 0.4)
        col = op(unreal.MaterialExpressionMultiply, alb, const3(LEAF_TINT, -900, -150), -600, 0, "RGB", "")
        # each tree's own leaf colour, the course designer's (AOTGRuntimeCourse::BuildTrees: per-instance
        # data 0-2, a multiplier less one - so a tree with none, 0 0 0, keeps its colour)
        try:
            own = E(unreal.MaterialExpressionPerInstanceCustomData3Vector, -900, -300)
            own.set_editor_property("data_index", 0)
            try:
                own.set_editor_property("const_default_value", unreal.LinearColor(0, 0, 0, 0))
            except Exception:
                pass   # (0 0 0 already, as it comes)
            col = op(unreal.MaterialExpressionMultiply, col, op(unreal.MaterialExpressionAdd, own, const3((1, 1, 1), -900, -220), -750, -260), -500, -50)
        except Exception:
            warn("Trees: no leaf colour of their own (%s)" % traceback.format_exc().splitlines()[-1])
        mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(msk, "R", unreal.MaterialProperty.MP_OPACITY_MASK)
        rough = E(unreal.MaterialExpressionLinearInterpolate, -500, 350)
        mel.connect_material_expressions(const(0.45, -650, 350), "", rough, "A")
        mel.connect_material_expressions(const(0.85, -650, 400), "", rough, "B")
        mel.connect_material_expressions(msk, "G", rough, "Alpha")
        mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.connect_material_property(const(0.35, -500, 500), "", unreal.MaterialProperty.MP_SPECULAR)
        through = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, col, const3(LEAF_THROUGH, -650, 200), -500, 150), msk, -400, 200, "", "B")
        mel.connect_material_property(through, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    else:
        ao = E(unreal.MaterialExpressionLinearInterpolate, -600, 200)
        mel.connect_material_expressions(const(0.5, -750, 200), "", ao, "A")
        mel.connect_material_expressions(const(1.0, -750, 250), "", ao, "B")
        mel.connect_material_expressions(msk, "R", ao, "Alpha")
        col = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, alb, const3(BARK_TINT, -900, -150), -600, 0, "RGB", ""), ao, -450, 0)
        mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(const(0.85, -500, 400), "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.connect_material_property(const(0.3, -500, 500), "", unreal.MaterialProperty.MP_SPECULAR)
    # the wind: the whole tree leans a very little from its foot (its pivot), more the higher up,
    # each tree in its own time - and no flutter: leaves fluttering in the wind smeared and jittered
    # (the upscaler blending moving leaves between frames)
    try:
        wpo = wind_offset(mat, world_height(mat), LEAF_SWAY / 1000000.0, 0.0, flutter_rate=4.0, sway=0.4,
                          parts_cm=250.0, reach=world_reach(mat))
        mel.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    except Exception:
        warn("Trees: no wind (%s)" % traceback.format_exc().splitlines()[-1])
    try:
        see_through(mat)
    except Exception:
        warn("Trees: not see-through (%s)" % traceback.format_exc().splitlines()[-1])
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


SEE_THROUGH = "OTG see-through"
SEE_THROUGH_DATA = 3   # (the tree's per-instance data: 0-2 its leaf colour, 3 see-through)
KITE_TREE_FOLDERS = ["/Game/KiteDemo/Environments/Trees/ScotsPine_01", "/Game/KiteDemo/Environments/Trees/ScotsPineTall_01",
                     "/Game/KiteDemo/Environments/Trees/HillTree_02", "/Game/KiteDemo/Environments/Trees/HillTree_Tall_02"]


# (F, per-instance data 3: how see-through - 0 solid, 0.5 half its pixels drawn; the game's settings
# set it, FOTGCourseTrees::SeeThrough. Until 0.38 it was 0 or 1, and SeeThroughKeep how much was kept)
SEE_THROUGH_CODE = ("#if RAYHITGROUPSHADER\n"
    "return M;\n"
    "#else\n"
    "if (F <= 0.001 || GetShadowReplaceState()) return M;\n"
    "float n = InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8);\n"
    "return n > 1 - min(F, 0.95) ? 0 : M;\n"
    "#endif")


def see_through_current(mat, node):
    """An earlier see-through node's code brought up to date: 2 changed, 1 as it is."""
    if node.get_editor_property("code") == SEE_THROUGH_CODE:
        return 1
    node.set_editor_property("code", SEE_THROUGH_CODE)
    return 2


def see_through(mat):
    """A tree or bush material made see-through where the round asks (FOTGCourseTrees::SeeThrough: one in the
    way while lining up a shot, per-instance data 3 set to how see-through): it then draws only some of its
    pixels, scattered afresh each frame, which the upscaler blends into a see-through plant. Its shadow stays
    whole. The game finds a material that can by its SeeThroughKeep parameter. 2 made (or brought up to date)
    so now, 1 already, 0 can't."""
    if mat is None or not isinstance(mat, unreal.Material):
        return False
    P = unreal.MaterialProperty
    node = mel.get_material_property_input_node(mat, P.MP_OPACITY_MASK)
    if isinstance(node, unreal.MaterialExpressionCustom) and node.get_editor_property("description") == SEE_THROUGH:
        return see_through_current(mat, node)
    attrs = mat.get_editor_property("use_material_attributes")
    if attrs:
        # (its outputs as material attributes - Megaplant's: broken out, the mask through the see-through,
        # made again; done already if the make's mask comes from it)
        src = mel.get_material_property_input_node(mat, P.MP_MATERIAL_ATTRIBUTES)
        if src is None:
            return False
        if isinstance(src, unreal.MaterialExpressionMakeMaterialAttributes) and src.get_editor_property("desc") == SEE_THROUGH:
            for n in mel.get_inputs_for_material_expression(mat, src):
                if isinstance(n, unreal.MaterialExpressionCustom) and n.get_editor_property("description") == SEE_THROUGH:
                    return see_through_current(mat, n)
            return 1
    blend = mat.get_editor_property("blend_mode")
    if blend not in (unreal.BlendMode.BLEND_OPAQUE, unreal.BlendMode.BLEND_MASKED):
        return False
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    c = E(unreal.MaterialExpressionCustom, 400, 1400)
    c.set_editor_property("description", SEE_THROUGH)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    # (its shadow whole - GetShadowReplaceState, the shadow-pass switch, Nanite's too; ray tracing as it was)
    c.set_editor_property("code", SEE_THROUGH_CODE)
    ins = []
    for n in ("M", "F", "K"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    # M: the mask it had (an opaque material: all of it - it becomes masked)
    if attrs:
        brk = E(unreal.MaterialExpressionBreakMaterialAttributes, -200, 1700)
        mel.connect_material_expressions(src, mel.get_material_property_input_node_output_name(mat, P.MP_MATERIAL_ATTRIBUTES), brk, "")
        mk = E(unreal.MaterialExpressionMakeMaterialAttributes, 700, 1700)
        mk.set_editor_property("desc", SEE_THROUGH)
        missed = []
        for a in ("BaseColor", "Metallic", "Specular", "Roughness", "Anisotropy", "EmissiveColor", "Opacity", "Normal", "Tangent",
                  "WorldPositionOffset", "SubsurfaceColor", "ClearCoat", "ClearCoatRoughness", "AmbientOcclusion", "Refraction",
                  "PixelDepthOffset", "ShadingModel", "Displacement", "SurfaceThickness") + tuple("CustomizedUV%d" % i for i in range(8)):
            if not mel.connect_material_expressions(brk, a, mk, a):
                missed.append(a)
        mel.connect_material_expressions(brk, "OpacityMask", c, "M")
        if not mel.connect_material_expressions(c, "", mk, "OpacityMask"):
            missed.append("OpacityMask")
        if missed:
            warn("Trees: %s see-through, these not carried over: %s" % (mat.get_name(), ", ".join(missed)))
        mel.connect_material_property(mk, "", P.MP_MATERIAL_ATTRIBUTES)
        if blend == unreal.BlendMode.BLEND_OPAQUE:
            mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    elif blend == unreal.BlendMode.BLEND_MASKED and node:
        mel.connect_material_expressions(node, mel.get_material_property_input_node_output_name(mat, P.MP_OPACITY_MASK), c, "M")
    else:
        one = E(unreal.MaterialExpressionConstant, 100, 1400)
        one.set_editor_property("r", 1.0)
        mel.connect_material_expressions(one, "", c, "M")
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    # F: the tree's see-through
    f = E(unreal.MaterialExpressionPerInstanceCustomData, 100, 1480)
    f.set_editor_property("data_index", SEE_THROUGH_DATA)
    try:
        f.set_editor_property("const_default_value", 0.0)
    except Exception:
        pass
    mel.connect_material_expressions(f, "", c, "F")
    k = E(unreal.MaterialExpressionScalarParameter, 100, 1600)
    k.set_editor_property("parameter_name", "SeeThroughKeep")
    k.set_editor_property("default_value", 0.3)
    mel.connect_material_expressions(k, "", c, "K")
    if not attrs:
        mel.connect_material_property(c, "", P.MP_OPACITY_MASK)
    return 2


# (Greenleaf's shrubs, the woods' bushes - OTGKiteDemo.h gv_shrubs, gv_bushes: faded in the way as the trees are)
GV_SHRUB_FOLDER = "/Game/GV_FreeShrubsPack/Meshes/Shrubs"


def see_through_trees():
    """Every tree material the game draws with made see-through: the game's own (M_TreeLeaves, M_TreeBark:
    tree_parent_material does those), Megaplant's conifers', KiteDemo's trees' and Greenleaf's shrubs' masters."""
    meshes = [m for m, _ in ue_broadleaf() + ue_broadleaf(UE_CONIFER_FOLDERS, None)]
    if unreal.EditorAssetLibrary.does_directory_exist(GV_SHRUB_FOLDER):
        for path in unreal.EditorAssetLibrary.list_assets(GV_SHRUB_FOLDER, recursive=True, include_folder=False):
            if "_full_" in path:
                m = unreal.load_asset(path.split(".")[0])
                if isinstance(m, unreal.StaticMesh):
                    meshes.append(m)
    for folder in KITE_TREE_FOLDERS:
        if unreal.EditorAssetLibrary.does_directory_exist(folder):
            for path in unreal.EditorAssetLibrary.list_assets(folder, recursive=False, include_folder=False):
                m = unreal.load_asset(path.split(".")[0])
                if isinstance(m, unreal.StaticMesh):
                    meshes.append(m)
    masters = {}
    for mesh in meshes:
        for sm in mesh.get_editor_property("static_materials"):
            mi = sm.get_editor_property("material_interface")
            if mi is None or "Impostor" in mi.get_name() or tree_standin(mi):
                continue
            base = mi.get_base_material()
            if base and not base.get_path_name().startswith(("/Engine/", CONTENT)):
                masters[base.get_path_name()] = base
    done = 0
    for path, mat in sorted(masters.items()):
        try:
            r = see_through(mat)
            if r:
                done += 1
                if r == 2:
                    mel.recompile_material(mat)
                    unreal.EditorAssetLibrary.save_loaded_asset(mat)
                    log("Trees: %s made see-through" % path)
        except Exception:
            warn("Trees: %s not made see-through:\n%s" % (path, traceback.format_exc()))
    warn("Trees: %d of %d pack tree materials see-through (%s)" % (done, len(masters), ", ".join(sorted(masters))))


_tree_parents = {}
_tree_standins = {}


def tree_standin(mi):
    """The stand-in for a pack material whose master is missing (None if it has its master, or it's
    the impostor's, which Nanite trees don't draw)."""
    if mi is None or not isinstance(mi, unreal.MaterialInstance) or has_master(mi):
        return None
    key = mi.get_path_name()
    if key in _tree_standins:
        return _tree_standins[key]
    texs = {str(p.parameter_info.name): p.parameter_value for p in mi.get_editor_property("texture_parameter_values")}
    if "Impostor" in key or "Albedo" not in texs:
        _tree_standins[key] = None
        return None
    kind = "leaves" if "TwoSided" in key or "Leaves" in key else "bark"
    if kind not in _tree_parents:
        _tree_parents[kind] = tree_parent_material(kind)
    name = "MI_Standin_" + mi.get_name()
    path = CONTENT + "/Trees/" + name
    mic = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
        assets.create_asset(name, CONTENT + "/Trees", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mic, _tree_parents[kind])
    for pname in ("Albedo", "Mask", "Normal"):
        t = texs.get(pname)
        if t:
            mel.set_material_instance_texture_parameter_value(mic, pname, t)
    # (and refreshed: without it the instance draws with the parent's placeholder textures)
    mel.update_material_instance(mic)
    unreal.EditorAssetLibrary.save_loaded_asset(mic)
    _tree_standins[key] = mic
    log("Trees: %s stands in for %s (its master material is missing)" % (name, mi.get_name()))
    return mic


def plant_ue_broadleaf(actor, trees, choices):
    """Each tree: one of the three meshes nearest its height (picked by its position, so the woods
    mix), scaled to the game's height within reason, turned at random."""
    by_mesh = {}
    for t in trees:
        h = t["h"]
        near = sorted(choices, key=lambda e: abs(e[1] - h))[:3]
        mesh, mh = near[int(hash01(t["x"], t["y"], 3.1) * len(near)) % len(near)]
        s = max(0.7, min(1.4, h / max(1.0, mh))) * (0.92 + 0.16 * hash01(t["x"], t["y"], 5.3))
        yaw = hash01(t["x"], t["y"], 2.9) * 360
        by_mesh.setdefault(mesh, []).append(xf(at(t["x"], t["y"], t["z"] - 10), yaw, s, s, s))
    for mesh, xs in by_mesh.items():
        comp = add_instances(actor, mesh, xs, mesh.get_name(), TREE_CULL_CM)
        try:
            for i, sm in enumerate(mesh.get_editor_property("static_materials")):
                sub = tree_standin(sm.get_editor_property("material_interface"))
                if sub:
                    comp.set_material(i, sub)
        except Exception:
            warn("Trees: stand-in materials not set on %s:\n%s" % (mesh.get_name(), traceback.format_exc()))
        log("Trees: %s x %d" % (mesh.get_name(), len(xs)))
    return sum(len(v) for v in by_mesh.values())


def plant_trees():
    trees = load("trees.json")
    models = load("tree_models.json") if exists("tree_models.json") else []
    if not models:
        plant_placeholders(trees)
        return
    actor = new_actor("OTG_Trees")
    planted = 0
    # Unreal's broadleaf trees where there are any; the game's models for the rest
    ue = ue_broadleaf()
    if ue:
        log("Using %d Unreal tree models for broadleaf trees" % len(ue))
        broad = [t for t in trees if t.get("kind") not in CONIFERS]
        planted += plant_ue_broadleaf(actor, broad, ue)
        trees = [t for t in trees if t.get("kind") in CONIFERS]
    cones = [c for c in ue_broadleaf(UE_CONIFER_FOLDERS, None) if c[0].get_name().startswith(UE_CONIFER_NAMES) and c[1] > 300]
    if cones and trees:
        log("Using %d Unreal conifer models" % len(cones))
        # (pines get the pine models and the rest the spruces, where there are both)
        pines = [c for c in cones if "pine" in c[0].get_name().lower()]
        spruces = [c for c in cones if "pine" not in c[0].get_name().lower()]
        for want, pool in (("pine", pines or spruces), (None, spruces or pines)):
            group = [t for t in trees if (t.get("kind") in {"pine", "loblolly", "redcedar", "douglasfir", "ponderosa"}) == (want == "pine")]
            if group:
                planted += plant_ue_broadleaf(actor, group, pool)
        trees = []
    masters = (tree_master("M_TreeLeaves", True), tree_master("M_TreeBark", False))
    by_variant = {}
    for t in trees:
        by_variant.setdefault(t.get("variant"), []).append(t)
    for md in models:
        vi, group = md["variant"], by_variant.get(md["variant"], [])
        if not group:
            continue
        meshes = static_meshes(import_file(os.path.join(EXPORT_DIR, md["file"]), "%s/Trees/tree_%d" % (CONTENT, vi)))
        if not meshes:
            warn("Tree model %s didn't import" % md["file"])
            continue
        # (the importer's units: scale so the model is as tall as the game's, in centimetres)
        lo, hi = mesh_box(meshes)
        f = (md["height"] * 100.0) / max(1e-3, hi[2] - lo[2])
        try:
            dress_tree(meshes, md, "%s/Trees/tree_%d" % (CONTENT, vi), masters)
        except Exception:
            warn("Tree %d materials: %s" % (vi, traceback.format_exc()))
        for mesh in meshes:
            add_lods(mesh)
        xs = [xf(at(t["x"], t["y"], t["z"] - 15), t.get("yaw", 0), t["sx"] * f, t["sy"] * f, t["sz"] * f) for t in group]
        for k, mesh in enumerate(meshes):
            add_instances(actor, mesh, xs, "%s_%d_%d" % (md["kind"], vi, k), TREE_CULL_CM)
        planted += len(group)
        log("Trees: %s (model %d) x %d" % (md["kind"], vi, len(group)))
    log("Planted %d trees from %d models" % (planted, len(models)))


def plant_placeholders(trees):
    """Placeholders sized like the game's trees: conifers a cone, broadleaf trees a trunk and a
    round crown."""
    cone = unreal.load_asset("/Engine/BasicShapes/Cone")
    sphere = unreal.load_asset("/Engine/BasicShapes/Sphere")
    cyl = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    con, crowns, trunks = [], [], []
    for t in trees:
        h, r = max(300, t["h"]), max(100, t["r"])
        if t.get("kind") in CONIFERS:
            con.append(xf(at(t["x"], t["y"], t["z"] + h * 0.55), 0, r * 2 / 100, r * 2 / 100, h * 0.9 / 100))
            trunks.append(xf(at(t["x"], t["y"], t["z"] + h * 0.1), 0, 0.25, 0.25, h * 0.2 / 100))
        else:
            crowns.append(xf(at(t["x"], t["y"], t["z"] + h * 0.62), 0, r * 2 / 100, r * 2 / 100, h * 0.6 / 100))
            trunks.append(xf(at(t["x"], t["y"], t["z"] + h * 0.2), 0, 0.3, 0.3, h * 0.4 / 100))
    actor = new_actor("OTG_Trees")
    for mesh, xs, label in ((cone, con, "Conifers"), (sphere, crowns, "Crowns"), (cyl, trunks, "Trunks")):
        if xs:
            add_instances(actor, mesh, xs, label)
    log("Planted %d placeholder trees (no tree models in the export)" % len(trees))


# ------------------------------------------------------------------ water

# Water: the game's own water surfaces (exact shapes and levels) with Unreal's Single Layer Water
# shading - absorption with depth, scattering, refraction, reflections, as the Water plugin draws
# water - rather than the Water plugin's lake and river bodies (True), whose water zone needs more
# setting up than a script can do reliably.
USE_WATER_BODIES = False
# How the water takes up light per metre (red, green, blue): red goes first, so deep water turns
# blue-green; and how much it scatters back (green: a golf-course pond, a little murky). (Unreal's
# water measures depth in centimetres: the material takes these x 0.01.)
WATER_ABSORPTION = (0.9, 0.45, 0.6)
WATER_SCATTERING = (0.012, 0.026, 0.016)
WATER_RIPPLES = 0.55  # how rough the water is in a gust: 0 a mirror .. 1 the full ripple picture
WATER_CALM = 0.12     # .. and between gusts
# Running water: where the water's surface slopes (a stream, falling with the land) its own normal
# leans downstream - the material reads which way and how fast from that (ponds, being flat, don't
# run). STREAM_SLOPE: the slope at which it's fully running; STREAM_SPEED: metres a second at full
# run; STREAM_TILE_M: the ripple picture's size; STREAM_RIPPLE: how rough running water is
STREAM_SLOPE = 0.025
STREAM_SPEED = 1.1
STREAM_TILE_M = 3.5
STREAM_RIPPLE = 0.35
# A stream is shallow and clear, a little amber with silt (blue goes first, not red as in a deep
# pond), so its stones show through: its own absorption and scattering, per metre
STREAM_ABSORPTION = (0.35, 0.4, 0.6)
STREAM_SCATTERING = (0.12, 0.11, 0.08)
# ripple layers: (metres across, metres a second, direction in degrees)
WATER_RIPPLE_LAYERS = ((7.0, 0.28, 20.0), (2.4, 0.17, -35.0), (0.8, 0.09, 75.0))


def build_water():
    """The course's ponds and streams (see USE_WATER_BODIES)."""
    if USE_WATER_BODIES and exists("water_bodies.json"):
        try:
            if build_water_bodies():
                return
        except Exception:
            warn("Unreal water bodies failed, using the water mesh instead:\n" + traceback.format_exc())
    build_water_mesh()


def first_ok(obj, names, value):
    """Set the first of several property names this Unreal version has."""
    for n in names:
        try:
            obj.set_editor_property(n, value)
            return n
        except Exception:
            pass
    return None


def build_water_bodies():
    bodies = load("water_bodies.json")
    if not bodies:
        log("No water on this course")
        return True
    if not hasattr(unreal, "WaterBodyLake"):
        warn("The Water plugin isn't enabled (Edit > Plugins > Water)")
        return False
    for old in actors.get_all_level_actors():
        if old.get_actor_label().startswith(("OTG_Lake", "OTG_River", "OTG_WaterZone", "OTG_Water")):
            actors.destroy_actor(old)
    # One water zone over the whole landscape (Unreal draws water bodies through a zone)
    size = meta["sizeMetres"] * 100
    zone = actors.spawn_actor_from_class(unreal.WaterZone, at(size / 2, size / 2, 0))
    zone.set_actor_label("OTG_WaterZone")
    first_ok(zone, ("zone_extent",), unreal.Vector2D(size * 1.05, size * 1.05))
    lakes = rivers = 0
    for i, b in enumerate(bodies):
        pts = b["points"]
        river = b["type"] == "river"
        cls = unreal.WaterBodyRiver if river else unreal.WaterBodyLake
        first = pts[0]
        a = actors.spawn_actor_from_class(cls, at(first["x"], first["y"], first["z"]))
        a.set_actor_label("OTG_%s_%d" % ("River" if river else "Lake", i))
        # the game's terrain already has the water carved in: the water mustn't reshape it
        comp = None
        try:
            comp = a.get_water_body_component()
        except Exception:
            pass
        for target in filter(None, (comp, a)):
            first_ok(target, ("affects_landscape", "b_affects_landscape"), False)
        spline = a.get_water_spline()
        if river:
            avg_w = sum(q["w"] for q in pts) / len(pts)
            try:
                d = spline.get_editor_property("water_spline_defaults")
                first_ok(d, ("default_width",), float(avg_w))
                first_ok(d, ("default_depth",), 150.0)
                spline.set_editor_property("water_spline_defaults", d)
            except Exception:
                warn("River width not set: " + traceback.format_exc().splitlines()[-1])
        spline.clear_spline_points(False)
        for q in pts:
            spline.add_spline_point(at(q["x"], q["y"], q["z"]), unreal.SplineCoordinateSpace.WORLD, False)
        if not river:
            spline.set_closed_loop(True, False)
        spline.update_spline()
        if river:
            set_river_widths(a, pts)
            rivers += 1
        else:
            lakes += 1
        # (nudge the actor so the editor rebuilds the water's shape and mesh)
        a.set_actor_location(a.get_actor_location(), False, False)
    # The Water plugin adds a "water brush" that carves the landscape round every water body
    # (flattening the banks to the water's level, which also makes every pond look a few centimetres
    # deep). The game's terrain already has the water carved in, so the brush goes: the landscape's
    # own heights come back, and the water its real depth.
    removed = 0
    for x in actors.get_all_level_actors():
        if "WaterBrushManager" in x.get_class().get_name() or "WaterBrushManager" in x.get_actor_label():
            actors.destroy_actor(x)
            removed += 1
    # (and the landscape edit layer it carved into, named "Water"; the base layer is the terrain)
    try:
        land = find_landscape()
        for name in ("Water",):
            if land and hasattr(land, "delete_layer"):
                land.delete_layer(name)
                removed += 1
    except Exception:
        pass
    if removed:
        log("Water: removed the water brush, so the landscape keeps its own heights")
    log("Water: %d lakes and %d rivers (Unreal water bodies)" % (lakes, rivers))
    return True


def set_river_widths(actor, pts):
    """Each river point its own width (the river's metadata); left at the average if not possible."""
    try:
        md = actor.get_editor_property("water_spline_metadata")
        curve = md.get_editor_property("river_width")
        cps = curve.get_editor_property("points")
        for k, q in enumerate(pts[:len(cps)]):
            cp = cps[k]
            cp.set_editor_property("out_val", float(q["w"]))
            cps[k] = cp
        curve.set_editor_property("points", cps)
        md.set_editor_property("river_width", curve)
    except Exception:
        pass


def build_water_mesh():
    # (anything an earlier run made with the Water plugin goes: its lakes, rivers, zone and brush)
    for old in actors.get_all_level_actors():
        lab, cls = old.get_actor_label(), old.get_class().get_name()
        if lab.startswith(("OTG_Lake", "OTG_River", "OTG_WaterZone")) or "WaterBrushManager" in cls or cls in ("WaterZone",):
            actors.destroy_actor(old)
    if not exists("water.glb"):
        log("No water on this course")
        return
    info = load("water.json")
    meshes = static_meshes(import_file(os.path.join(EXPORT_DIR, "water.glb"), CONTENT + "/Water"))
    if not meshes:
        warn("Water didn't import")
        return
    mesh = meshes[0]
    # Nanite can't draw Single Layer Water (it falls back to an opaque surface, hiding the bed and
    # the water's depth): the water mesh is an ordinary one
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if ns.get_editor_property("enabled"):
            ns.set_editor_property("enabled", False)
            mesh.set_editor_property("nanite_settings", ns)
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    except Exception:
        warn("Water mesh: Nanite not turned off:\n" + traceback.format_exc())
    lo, hi = mesh_box([mesh])
    # Line the import up with where the water should be: try each quarter turn, mirrored or not,
    # with the scale from the sizes, and keep the one whose bounds match best
    want_lo = (info["min"]["x"], info["min"]["y"], info["min"]["z"])
    want_hi = (info["max"]["x"], info["max"]["y"], info["max"]["z"])
    best = None
    import math
    for mirror in (1, -1):
        for yaw in (0, 90, 180, 270):
            c, s = round(math.cos(math.radians(yaw))), round(math.sin(math.radians(yaw)))
            corners = []
            for x in (lo[0], hi[0]):
                for y in (lo[1], hi[1]):
                    mx = x * mirror
                    corners.append((mx * c - y * s, mx * s + y * c))
            ex = max(p[0] for p in corners) - min(p[0] for p in corners)
            ey = max(p[1] for p in corners) - min(p[1] for p in corners)
            scale = ((want_hi[0] - want_lo[0]) / max(1e-3, ex) + (want_hi[1] - want_lo[1]) / max(1e-3, ey)) / 2
            err = abs(ex * scale - (want_hi[0] - want_lo[0])) + abs(ey * scale - (want_hi[1] - want_lo[1]))
            if best is None or err < best[0]:
                best = (err, mirror, yaw, scale, min(p[0] for p in corners), min(p[1] for p in corners))
    err, mirror, yaw, scale, minx, miny = best
    loc = at(want_lo[0] - minx * scale, want_lo[1] - miny * scale, want_lo[2] - lo[2] * scale + 3)
    for old in actors.get_all_level_actors():
        if old.get_actor_label() == "OTG_Water":
            actors.destroy_actor(old)
    a = spawn_mesh(mesh, loc)
    a.set_actor_label("OTG_Water")
    a.set_actor_rotation(unreal.Rotator(0, 0, yaw), False)
    a.set_actor_scale3d(unreal.Vector(scale * mirror, scale, scale))
    try:
        a.static_mesh_component.set_material(0, water_material())
        first_ok(a.static_mesh_component, ("disallow_nanite",), True)
    except Exception:
        warn("Water material not set:\n" + traceback.format_exc())
    log("Water: %d triangles (lined up: turn %d, %s, scale %.3g, fit error %.0f cm)" % (
        info["triangles"], yaw, "mirrored" if mirror < 0 else "not mirrored", scale, err))


def water_material():
    """Single Layer Water: the shading Unreal's own water uses - the water takes up light with depth
    (WATER_ABSORPTION) and scatters a little back (WATER_SCATTERING), refracts what's beneath and
    reflects the sky. Two layers of ripples drift different ways, so the pattern doesn't repeat."""
    mat = new_material("M_Water")
    first_ok(mat, ("shading_model",), unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    # (both sides: where a stream runs down a slope its triangles can face the other way)
    mat.set_editor_property("two_sided", True)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v, x, y):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    def const3(rgb, x, y):
        c = E(unreal.MaterialExpressionConstant3Vector, x, y)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def op(cls, a, b, x, y, a_out="", b_out=""):
        n = E(cls, x, y)
        mel.connect_material_expressions(a, a_out, n, "A")
        mel.connect_material_expressions(b, b_out, n, "B")
        return n

    mel.connect_material_property(const3((0.0, 0.0, 0.0), -400, 0), "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(const(0.02, -400, 120), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(const(1.0, -400, 200), "", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(const(0.0, -400, 280), "", unreal.MaterialProperty.MP_METALLIC)
    # the water itself
    out = E(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, -200, 500)

    def pin(node, names):
        for n in names:
            if mel.connect_material_expressions(node, "", out, n):
                return True
        warn("Water: no '%s' input on the water output" % names[0])
        return False

    per_cm = lambda rgb: tuple(c * 0.01 for c in rgb)   # (per metre, as written above, to per centimetre)
    pin(const3(per_cm(WATER_SCATTERING), -500, 450), ("Scattering Coefficients", "ScatteringCoefficients"))
    pin(const3(per_cm(WATER_ABSORPTION), -500, 550), ("Absorption Coefficients", "AbsorptionCoefficients"))
    pin(const(0.1, -500, 650), ("Phase G", "PhaseG"))
    # (what the Substrate water below reads: the final normal and roughness, and how much it runs)
    final = {"normal": None, "rough": None, "run": None}
    # Ripples, moving as a pond's do in a breeze: the game's ripple picture at three sizes
    # (WATER_RIPPLE_LAYERS: metres across, metres a second, which way), added together - and the
    # wind isn't even over a pond: a much larger, slower copy of the picture, read as a patchwork
    # of gusts, sets how rough the water is from place to place, between WATER_CALM (mirror-calm
    # patches) and WATER_RIPPLES
    try:
        nt = import_texture(os.path.join(GAME_TEXTURES, "water_normal.jpg"), "T_water_normal", "normal")
        wp = E(unreal.MaterialExpressionWorldPosition, -2000, 900)
        xy = E(unreal.MaterialExpressionComponentMask, -1800, 900)
        xy.set_editor_property("r", True)
        xy.set_editor_property("g", True)
        mel.connect_material_expressions(wp, "", xy, "")

        def layer(size_m, speed_ms, angle_deg, y, sampler=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL):
            import math
            div = E(unreal.MaterialExpressionDivide, -1600, y)
            mel.connect_material_expressions(xy, "", div, "A")
            mel.connect_material_expressions(const(size_m * 100.0, -1800, y + 100), "", div, "B")
            pan = E(unreal.MaterialExpressionPanner, -1400, y)
            v = speed_ms / size_m   # (texture widths a second)
            pan.set_editor_property("speed_x", v * math.cos(math.radians(angle_deg)))
            pan.set_editor_property("speed_y", v * math.sin(math.radians(angle_deg)))
            mel.connect_material_expressions(div, "", pan, "Coordinate")
            n = E(unreal.MaterialExpressionTextureSample, -1200, y)
            n.set_editor_property("texture", nt)
            n.set_editor_property("sampler_type", sampler)
            mel.connect_material_expressions(pan, "", n, "UVs")
            return n

        total = None
        for k, (size, speed, ang) in enumerate(WATER_RIPPLE_LAYERS):
            n = layer(size, speed, ang, 900 + k * 260)
            total = n if total is None else op(unreal.MaterialExpressionAdd, total, n, -1000, 900 + k * 260, "" if k > 1 else "RGB", "RGB")
        # gusts: the picture 60 m across and drifting, its slope one way (-1..1) read as 0..1
        gust = layer(60.0, 1.2, 25.0, 1800)
        gk = E(unreal.MaterialExpressionSaturate, -900, 1800)
        mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply,
                                            op(unreal.MaterialExpressionSubtract, gust, const(-0.05, -1100, 1900), -1000, 1800, "R", ""),
                                            const(2.5, -1000, 1950), -950, 1850), "", gk, "")
        strength = E(unreal.MaterialExpressionLinearInterpolate, -800, 1700)
        mel.connect_material_expressions(const(WATER_CALM, -900, 1650), "", strength, "A")
        mel.connect_material_expressions(const(WATER_RIPPLES, -900, 1700), "", strength, "B")
        mel.connect_material_expressions(gk, "", strength, "Alpha")
        calm = E(unreal.MaterialExpressionLinearInterpolate, -700, 1000)
        mel.connect_material_expressions(const3((0.0, 0.0, float(len(WATER_RIPPLE_LAYERS))), -900, 1150), "", calm, "A")
        mel.connect_material_expressions(total, "", calm, "B")
        mel.connect_material_expressions(strength, "", calm, "Alpha")
        nrm = E(unreal.MaterialExpressionNormalize, -600, 1000)
        mel.connect_material_expressions(calm, "", nrm, "")
        # ---- running water (streams): which way and how fast, from the surface's own slope
        try:
            vn = E(unreal.MaterialExpressionVertexNormalWS, -2000, 2300)
            vxy = E(unreal.MaterialExpressionComponentMask, -1850, 2300)
            vxy.set_editor_property("r", True)
            vxy.set_editor_property("g", True)
            mel.connect_material_expressions(vn, "", vxy, "")
            vlen = E(unreal.MaterialExpressionLength, -1700, 2400)
            mel.connect_material_expressions(vxy, "", vlen, "")
            flow_dir = op(unreal.MaterialExpressionDivide, vxy, op(unreal.MaterialExpressionMax, vlen, const(1e-4, -1700, 2500), -1600, 2450), -1500, 2300)
            run = E(unreal.MaterialExpressionSaturate, -1400, 2400)   # (0 still .. 1 running)
            mel.connect_material_expressions(op(unreal.MaterialExpressionDivide, vlen, const(STREAM_SLOPE, -1600, 2550), -1500, 2500), "", run, "")
            # two copies of the ripples carried downstream, half a cycle apart, each faded out as
            # it jumps back (so the current runs on for ever without a visible reset)
            tm = E(unreal.MaterialExpressionTime, -1900, 2700)
            cycle = op(unreal.MaterialExpressionMultiply, tm, const(0.6, -1900, 2800), -1750, 2700)
            ph0 = E(unreal.MaterialExpressionFrac, -1600, 2700)
            mel.connect_material_expressions(cycle, "", ph0, "")
            ph1 = E(unreal.MaterialExpressionFrac, -1600, 2800)
            mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, cycle, const(0.5, -1750, 2900), -1700, 2800), "", ph1, "")
            base_uv = op(unreal.MaterialExpressionDivide, xy, const(STREAM_TILE_M * 100.0, -1750, 3000), -1600, 3000)
            # (a cycle's drift: the water's speed over 0.6 cycles a second, in texture widths)
            reach = op(unreal.MaterialExpressionMultiply, flow_dir, op(unreal.MaterialExpressionMultiply, run, const(STREAM_SPEED / 0.6 / STREAM_TILE_M, -1500, 3150), -1400, 3100), -1300, 3050)

            def carried(ph, offset, y):
                shift = op(unreal.MaterialExpressionMultiply, reach, ph, -1200, y)
                uv = op(unreal.MaterialExpressionSubtract, op(unreal.MaterialExpressionAdd, base_uv, const(offset, -1200, y + 80), -1100, y + 40), shift, -1000, y)
                t = E(unreal.MaterialExpressionTextureSample, -850, y)
                t.set_editor_property("texture", nt)
                t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
                mel.connect_material_expressions(uv, "", t, "UVs")
                return t
            fa = carried(ph0, 0.0, 3300)
            fb = carried(ph1, 0.37, 3500)
            blend = E(unreal.MaterialExpressionAbs, -900, 3700)
            mel.connect_material_expressions(op(unreal.MaterialExpressionSubtract, op(unreal.MaterialExpressionMultiply, ph0, const(2.0, -1100, 3750), -1000, 3700), const(1.0, -1000, 3800), -950, 3700), "", blend, "")
            flowing = E(unreal.MaterialExpressionLinearInterpolate, -700, 3400)
            mel.connect_material_expressions(fa, "RGB", flowing, "A")
            mel.connect_material_expressions(fb, "RGB", flowing, "B")
            mel.connect_material_expressions(blend, "", flowing, "Alpha")
            # (running water is rougher than a pond: the flowing ripples' slopes made steeper)
            steep = op(unreal.MaterialExpressionMultiply, flowing, const3((STREAM_RIPPLE, STREAM_RIPPLE, 1.0), -700, 3550), -550, 3450)
            mix_n = E(unreal.MaterialExpressionLinearInterpolate, -450, 1100)
            mel.connect_material_expressions(nrm, "", mix_n, "A")
            mel.connect_material_expressions(steep, "", mix_n, "B")
            mel.connect_material_expressions(run, "", mix_n, "Alpha")
            nrm2 = E(unreal.MaterialExpressionNormalize, -350, 1100)
            mel.connect_material_expressions(mix_n, "", nrm2, "")
            mel.connect_material_property(nrm2, "", unreal.MaterialProperty.MP_NORMAL)
            final["normal"], final["run"] = nrm2, run
            # and its sheen broken up a little where it runs
            rough = E(unreal.MaterialExpressionLinearInterpolate, -450, 120)
            mel.connect_material_expressions(const(0.02, -600, 80), "", rough, "A")
            mel.connect_material_expressions(const(0.14, -600, 160), "", rough, "B")
            mel.connect_material_expressions(run, "", rough, "Alpha")
            mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
            final["rough"] = rough
            # and clearer, shallower-looking water where it runs (the bed shows through)
            for k, (pond, stream, names) in enumerate((
                    (WATER_ABSORPTION, STREAM_ABSORPTION, ("Absorption Coefficients", "AbsorptionCoefficients")),
                    (WATER_SCATTERING, STREAM_SCATTERING, ("Scattering Coefficients", "ScatteringCoefficients")))):
                mixc = E(unreal.MaterialExpressionLinearInterpolate, -350, 450 + k * 100)
                mel.connect_material_expressions(const3(per_cm(pond), -500, 750 + k * 100), "", mixc, "A")
                mel.connect_material_expressions(const3(per_cm(stream), -500, 800 + k * 100), "", mixc, "B")
                mel.connect_material_expressions(run, "", mixc, "Alpha")
                pin(mixc, names)
        except Exception:
            warn("Running water skipped:\n" + traceback.format_exc())
            mel.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
            final["normal"] = nrm
    except Exception:
        warn("Water ripples skipped:\n" + traceback.format_exc())
    # rain on the water: rings spreading where the drops land, as heavy as the rain (MPC_Weather)
    if final["normal"] is not None:
        try:
            rc = E(unreal.MaterialExpressionCustom, -700, 4000)
            rc.set_editor_property("code", RIPPLE_HLSL)
            rc.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
            rc.set_editor_property("description", "Rain rings")
            ins = []
            for n in ("P", "T", "Cell"):
                ci = unreal.CustomInput()
                ci.set_editor_property("input_name", n)
                ins.append(ci)
            rc.set_editor_property("inputs", ins)
            mel.connect_material_expressions(E(unreal.MaterialExpressionWorldPosition, -900, 4000), "", rc, "P")
            mel.connect_material_expressions(E(unreal.MaterialExpressionTime, -900, 4100), "", rc, "T")
            mel.connect_material_expressions(const(70.0, -900, 4200), "", rc, "Cell")
            rain = weather_param(mat, "Rain", -700, 4300)
            rings = op(unreal.MaterialExpressionMultiply, rc, rain, -500, 4000)
            n2 = E(unreal.MaterialExpressionNormalize, -300, 4000)
            mel.connect_material_expressions(op(unreal.MaterialExpressionAdd, final["normal"], rings, -400, 4000), "", n2, "")
            mel.connect_material_property(n2, "", unreal.MaterialProperty.MP_NORMAL)
            final["normal"] = n2
        except Exception:
            warn("Rain rings skipped:\n" + traceback.format_exc())
    # With Substrate (this project) a material made by script keeps the conversion Unreal made when
    # it was new - Default Lit, black, a mirror - so the water output above goes unused and the
    # water is opaque. The water is wired to Substrate's own Single Layer Water instead: its colour
    # from the scattering over the extinction, both per centimetre, the stream's where it runs.
    if hasattr(unreal, "MaterialExpressionSubstrateSingleLayerWaterBSDF"):
        try:
            slw = E(unreal.MaterialExpressionSubstrateSingleLayerWaterBSDF, 0, 800)

            def wire(node, names, out=""):
                for n in names:
                    if mel.connect_material_expressions(node, out, slw, n):
                        return True
                warn("Water: no '%s' input on Substrate's water" % names[0])
                return False

            def water_coeffs(scat, absorb):
                ext = tuple((sc + ab) * 0.01 for sc, ab in zip(scat, absorb))
                alb = tuple(sc / max(1e-6, sc + ab) for sc, ab in zip(scat, absorb))
                return alb, ext

            pond = water_coeffs(WATER_SCATTERING, WATER_ABSORPTION)
            stream = water_coeffs(STREAM_SCATTERING, STREAM_ABSORPTION)
            for k, names in enumerate((("Water Albedo", "WaterAlbedo"), ("Water Extinction", "WaterExtinction"))):
                if final["run"] is not None:
                    v = E(unreal.MaterialExpressionLinearInterpolate, -150, 800 + k * 120)
                    mel.connect_material_expressions(const3(pond[k], -300, 800 + k * 120), "", v, "A")
                    mel.connect_material_expressions(const3(stream[k], -300, 850 + k * 120), "", v, "B")
                    mel.connect_material_expressions(final["run"], "", v, "Alpha")
                else:
                    v = const3(pond[k], -300, 800 + k * 120)
                wire(v, names)
            wire(const(0.1, -150, 1050), ("Water Phase G", "WaterPhaseG"))
            wire(const(0.5, -150, 1100), ("Specular",))
            wire(final["rough"] or const(0.02, -150, 1150), ("Roughness",))
            if final["normal"] is not None:
                wire(final["normal"], ("Normal",))
            if not mel.connect_material_property(slw, "", unreal.MaterialProperty.MP_FRONT_MATERIAL):
                warn("Water: Substrate's water not connected to the front material")
            else:
                log("Water: Substrate Single Layer Water")
        except Exception:
            warn("Substrate water skipped:\n" + traceback.format_exc())
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


SEA_DEEP = ((0.03, 0.11, 0.15), (1.6, 0.55, 0.45))      # (scattering, absorption per metre) offshore: deep blue-green, the bed hidden
SEA_SHALLOW = ((0.035, 0.15, 0.14), (1.1, 0.38, 0.36))     # .. and in the last few metres to the beach: lighter, turquoise
SEA_SWELL = 1.3   # how much the swells tilt the surface (x the web version's)


def sea_material():
    """The sea beside a seaside course (OTGRuntimeCourse.cpp's BuildSea, the web version's
    oceanMaterial): Single Layer Water, deep blue-green offshore and turquoise in the shallows,
    thick enough that the bed doesn't show; three swells rolling in (SwellDir: the way they travel)
    that die down near the shore; lines of surf rolling in over the last 45 m and breaking into
    white water; a band of foam along the beach. Per point, from its uvs: metres to the shore (U)
    and the sea bed's depth (V, unused for now)."""
    mat = new_material("M_Sea")
    first_ok(mat, ("shading_model",), unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    # (the normal worked out below is the world's: the surface is flat, facing up)
    first_ok(mat, ("tangent_space_normal",), False)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v, x, y):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    def const3(rgb, x, y):
        c = E(unreal.MaterialExpressionConstant3Vector, x, y)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def custom(code, out_type, inputs, x, y):
        c = E(unreal.MaterialExpressionCustom, x, y)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out_type)
        ins = []
        for n, node, out in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        for n, node, out in inputs:
            mel.connect_material_expressions(node, out, c, n)
        return c

    def mask(node, chans, x, y, out=""):
        m = E(unreal.MaterialExpressionComponentMask, x, y)
        for ch in "rgba":
            m.set_editor_property(ch, ch in chans)
        mel.connect_material_expressions(node, out, m, "")
        return m

    wp = E(unreal.MaterialExpressionWorldPosition, -2200, 0)
    tm = E(unreal.MaterialExpressionTime, -2200, 150)
    tc = E(unreal.MaterialExpressionTextureCoordinate, -2200, 300)
    shore = mask(tc, "r", -2000, 300)
    swell = E(unreal.MaterialExpressionVectorParameter, -2200, 450)
    swell.set_editor_property("parameter_name", "SwellDir")
    swell.set_editor_property("default_value", unreal.LinearColor(0, 1, 0, 0))
    F2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
    # ripples: the game's ripple picture at two sizes, drifting (as the web version's sea)
    nt = import_texture(os.path.join(GAME_TEXTURES, "water_normal.jpg"), "T_water_normal", "normal")
    ripples = []
    for k, code in enumerate(("return P.xy / 1400.0 + T * float2(0.012, 0.007);",
                              "return P.xy / 1400.0 * 0.37 + T * float2(-0.009, 0.011);")):
        uv = custom(code, F2, [("P", wp, ""), ("T", tm, "")], -1800, 600 + k * 250)
        t = E(unreal.MaterialExpressionTextureSample, -1500, 600 + k * 250)
        t.set_editor_property("texture", nt)
        t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        mel.connect_material_expressions(uv, "", t, "UVs")
        ripples.append(t)
    # the surface's normal (xyz) and how much foam is on it (w)
    sea = custom(
        "float2 q = P.xy / 100.0;\n"
        "float calm = smoothstep(4.0, 60.0, D);\n"
        "float2 s0 = normalize(SW.xy + float2(1e-5, 0));\n"
        "float2 dirs[3] = { s0, normalize(float2(s0.x * 0.9 - s0.y * 0.44, s0.y * 0.9 + s0.x * 0.44)), normalize(float2(s0.x * 0.9 + s0.y * 0.44, s0.y * 0.9 - s0.x * 0.44)) };\n"
        "float Ls[3] = { 46.0, 27.0, 15.0 };\n"
        "float As[3] = { 0.42, 0.22, 0.1 };\n"
        "float2 sl = 0;\n"
        "for (int i = 0; i < 3; i++) {\n"
        "  float k = 6.2831853 / Ls[i], c = sqrt(9.81 / k);\n"
        "  float ph = k * (dot(dirs[i], q) - c * T);\n"
        "  sl += dirs[i] * cos(ph) * calm * As[i] * k;\n"
        "}\n"
        "sl *= SWELL;\n"
        "float far = smoothstep(150.0, 900.0, length(P - C) / 100.0);\n"
        "sl *= 1.0 - 0.5 * far;\n"
        "float2 rn = (RA.xy + RB.xy) * (0.12 - 0.06 * calm) * (1.0 - 0.75 * far);\n"
        "float3 n = normalize(float3(-sl.x + rn.x, -sl.y + rn.y, 1.0));\n"
        "float froth = (RA.x + RB.y) * 0.5 + 0.5;\n"
        "float wander = sin(q.x * 0.031 + q.y * 0.017) * 2.5 + sin(q.x * 0.011 - q.y * 0.027 + 1.3) * 3.0;\n"
        "float ph = frac((D + wander) / 15.0 + T * 0.1);\n"
        "float crest = smoothstep(0.91, 0.975, ph) * (1.0 - smoothstep(0.975, 1.0, ph)) * (1.0 - smoothstep(10.0, 45.0, D));\n"
        "float surf = crest * smoothstep(lerp(0.5, 0.68, smoothstep(10.0, 45.0, D)), 0.85, froth);\n"
        "float beach = (1.0 - smoothstep(1.5, 6.0, D)) * smoothstep(0.35, 0.7, froth + sin(T * 0.9 + D * 0.8) * 0.25);\n"
        "return float4(n, saturate(beach + surf));",
        unreal.CustomMaterialOutputType.CMOT_FLOAT4,
        [("P", wp, ""), ("C", E(unreal.MaterialExpressionCameraPositionWS, -2200, 750), ""), ("T", tm, ""), ("D", shore, ""), ("SW", swell, ""), ("RA", ripples[0], "RGB"), ("RB", ripples[1], "RGB"),
         ("SWELL", const(SEA_SWELL, -1800, 1200), "")], -1100, 300)
    normal = mask(sea, "rgb", -800, 250)
    foam = mask(sea, "a", -800, 400)
    # shallow (1) .. deep (0): over the last 35 m to the beach
    shallow = custom("return 1.0 - smoothstep(4.0, 35.0, D);", unreal.CustomMaterialOutputType.CMOT_FLOAT1, [("D", shore, "")], -1100, 700)
    rough = E(unreal.MaterialExpressionLinearInterpolate, -600, 500)
    mel.connect_material_expressions(const(0.04, -800, 500), "", rough, "A")
    mel.connect_material_expressions(const(0.7, -800, 560), "", rough, "B")
    mel.connect_material_expressions(foam, "", rough, "Alpha")

    def water_coeffs(scat, absorb):
        ext = tuple((sc + ab) * 0.01 for sc, ab in zip(scat, absorb))
        alb = tuple(sc / max(1e-6, sc + ab) for sc, ab in zip(scat, absorb))
        return alb, ext

    deep, shal = water_coeffs(*SEA_DEEP), water_coeffs(*SEA_SHALLOW)
    coeffs = []
    for k in range(2):
        v = E(unreal.MaterialExpressionLinearInterpolate, -400, 800 + k * 120)
        mel.connect_material_expressions(const3(deep[k], -600, 800 + k * 120), "", v, "A")
        mel.connect_material_expressions(const3(shal[k], -600, 850 + k * 120), "", v, "B")
        mel.connect_material_expressions(shallow, "", v, "Alpha")
        coeffs.append(v)
    white = const3((0.85, 0.88, 0.86), -400, 100)
    # (the old water output, without Substrate)
    mel.connect_material_property(white, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(foam, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    # (the water output: the shading model needs one - the ray-traced shaders read it - even where
    # Substrate's water below is what's drawn)
    out = E(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, -200, 1400)
    for node, names in ((const3(tuple(c * 0.01 for c in SEA_DEEP[0]), -400, 1400), ("Scattering Coefficients", "ScatteringCoefficients")),
                        (const3(tuple(c * 0.01 for c in SEA_DEEP[1]), -400, 1500), ("Absorption Coefficients", "AbsorptionCoefficients")),
                        (const(0.1, -400, 1600), ("Phase G", "PhaseG"))):
        if not any(mel.connect_material_expressions(node, "", out, n) for n in names):
            warn("Sea: no '%s' input on the water output" % names[0])
    if hasattr(unreal, "MaterialExpressionSubstrateSingleLayerWaterBSDF"):
        try:
            slw = E(unreal.MaterialExpressionSubstrateSingleLayerWaterBSDF, 0, 500)

            def wire(node, names, out=""):
                for n in names:
                    if mel.connect_material_expressions(node, out, slw, n):
                        return True
                warn("Sea: no '%s' input on Substrate's water" % names[0])
                return False

            wire(white, ("Base Color", "BaseColor"))
            wire(foam, ("Top Material Opacity", "TopMaterialOpacity"))
            wire(coeffs[0], ("Water Albedo", "WaterAlbedo"))
            wire(coeffs[1], ("Water Extinction", "WaterExtinction"))
            wire(const(0.1, -200, 1100), ("Water Phase G", "WaterPhaseG"))
            wire(const(0.5, -200, 1150), ("Specular",))
            wire(rough, ("Roughness",))
            wire(normal, ("Normal",))
            if not mel.connect_material_property(slw, "", unreal.MaterialProperty.MP_FRONT_MATERIAL):
                warn("Sea: Substrate's water not connected to the front material")
            else:
                log("Sea: Substrate Single Layer Water")
        except Exception:
            warn("Substrate sea skipped:\n" + traceback.format_exc())
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


# ------------------------------------------------------------------ built things

def line_up(meshes, info):
    """Where an imported model in the export's frame goes: (location, yaw, mirror, scale), found by
    matching its bounds to the bounds the export wrote (each quarter turn, mirrored or not)."""
    import math
    lo, hi = mesh_box(meshes)
    want_lo = (info["min"]["x"], info["min"]["y"], info["min"]["z"])
    want_hi = (info["max"]["x"], info["max"]["y"], info["max"]["z"])
    best = None
    for mirror in (1, -1):
        for yaw in (0, 90, 180, 270):
            c, sn = round(math.cos(math.radians(yaw))), round(math.sin(math.radians(yaw)))
            corners = [((x * mirror) * c - y * sn, (x * mirror) * sn + y * c) for x in (lo[0], hi[0]) for y in (lo[1], hi[1])]
            ex = max(q[0] for q in corners) - min(q[0] for q in corners)
            ey = max(q[1] for q in corners) - min(q[1] for q in corners)
            scale = ((want_hi[0] - want_lo[0]) / max(1e-3, ex) + (want_hi[1] - want_lo[1]) / max(1e-3, ey)) / 2
            err = abs(ex * scale - (want_hi[0] - want_lo[0])) + abs(ey * scale - (want_hi[1] - want_lo[1]))
            if best is None or err < best[0]:
                best = (err, mirror, yaw, scale, min(q[0] for q in corners), min(q[1] for q in corners))
    err, mirror, yaw, scale, minx, miny = best
    loc = at(want_lo[0] - minx * scale, want_lo[1] - miny * scale, want_lo[2] - lo[2] * scale)
    return loc, yaw, mirror, scale, err


def mod_model_materials():
    """The three materials models out of mods are drawn in (OTGModModels.cpp sets their pictures and
    numbers): solid, cut out by its picture's see-through parts, and glass. Seen from both sides: plenty
    of models have walls that face the wrong way"""
    mp = unreal.MaterialProperty
    out = unreal.CustomMaterialOutputType
    for name, blend in (("M_ModModel", unreal.BlendMode.BLEND_OPAQUE), ("M_ModModelCut", unreal.BlendMode.BLEND_MASKED),
                        ("M_ModModelGlass", unreal.BlendMode.BLEND_TRANSLUCENT)):
        mat = new_material(name)
        mat.set_editor_property("two_sided", True)
        mat.set_editor_property("blend_mode", blend)
        glass = blend == unreal.BlendMode.BLEND_TRANSLUCENT
        if glass:
            mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)

        def expr(cls, x, y):
            return mel.create_material_expression(mat, cls, x, y)

        def pic(param, y):
            # (white till one is set. A picture of numbers is made without sRGB, so this reads it as it is)
            s = expr(unreal.MaterialExpressionTextureSampleParameter2D, -1100, y)
            s.set_editor_property("parameter_name", param)
            s.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
            s.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
            s.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
            return s

        def number(param, value, y):
            s = expr(unreal.MaterialExpressionScalarParameter, -1100, y)
            s.set_editor_property("parameter_name", param)
            s.set_editor_property("default_value", value)
            return s

        def colour(param, value, y):
            s = expr(unreal.MaterialExpressionVectorParameter, -1100, y)
            s.set_editor_property("parameter_name", param)
            s.set_editor_property("default_value", value)
            return s

        def custom(code, kind, args, y):
            node = expr(unreal.MaterialExpressionCustom, -500, y)
            node.set_editor_property("code", code)
            node.set_editor_property("output_type", kind)
            ports = []
            for key, _, _ in args:
                p = unreal.CustomInput()
                p.set_editor_property("input_name", key)
                ports.append(p)
            node.set_editor_property("inputs", ports)
            for key, src, pin in args:
                if not mel.connect_material_expressions(src, pin, node, key):
                    warn("%s: %s not connected" % (name, key))
            return node

        rg = expr(unreal.MaterialExpressionTextureCoordinate, -1100, 250)
        rg.set_editor_property("coordinate_index", 1)
        ba = expr(unreal.MaterialExpressionTextureCoordinate, -1100, 350)
        ba.set_editor_property("coordinate_index", 2)
        base, tint = pic("BasePic", -600), colour("BaseTint", unreal.LinearColor(1, 1, 1, 1), -300)
        mr, metal, rough = pic("MetalRoughPic", 500), number("Metal", 0.0, 800), number("Rough", 1.0, 900)
        bump, bump_on = pic("BumpPic", 1000), number("Bump", 0.0, 1300)
        glow, glow_tint = pic("GlowPic", 1400), colour("Glow", unreal.LinearColor(0, 0, 0, 0), 1700)
        # (half as light: the game's sun and exposure draw a colour a good deal lighter than its picture)
        mel.connect_material_property(custom("return min(P.rgb*T.rgb*float3(RG.xy,BA.x),1)*.5;", out.CMOT_FLOAT3,
            [("P", base, "RGB"), ("T", tint, ""), ("RG", rg, ""), ("BA", ba, "")], -600), "", mp.MP_BASE_COLOR)
        mel.connect_material_property(custom("return M*P.b;", out.CMOT_FLOAT1, [("P", mr, "RGB"), ("M", metal, "")], 500), "", mp.MP_METALLIC)
        mel.connect_material_property(custom("return max(R*P.g,.06);", out.CMOT_FLOAT1, [("P", mr, "RGB"), ("R", rough, "")], 750), "", mp.MP_ROUGHNESS)
        # (glTF's normal maps have green up, Unreal's down)
        mel.connect_material_property(custom("float2 n=(P.xy*2-1)*float2(B,-B); return normalize(float3(n,sqrt(saturate(1-min(dot(n,n),.98)))));",
            out.CMOT_FLOAT3, [("P", bump, "RGB"), ("B", bump_on, "")], 1000), "", mp.MP_NORMAL)
        mel.connect_material_property(custom("return P.rgb*T.rgb;", out.CMOT_FLOAT3, [("P", glow, "RGB"), ("T", glow_tint, "")], 1400), "", mp.MP_EMISSIVE_COLOR)
        if blend != unreal.BlendMode.BLEND_OPAQUE:
            args = [("P", base, "A"), ("T", tint, "A"), ("BA", ba, "")]
            if glass:
                mel.connect_material_property(custom("return saturate(P*T*BA.y);", out.CMOT_FLOAT1, args, 0), "", mp.MP_OPACITY)
            else:
                # (set against its own cutoff, so the material's stays a third)
                args.append(("C", number("Cut", 0.5, 450), ""))
                mel.connect_material_property(custom("return P*T*BA.y-C+.3333;", out.CMOT_FLOAT1, args, 0), "", mp.MP_OPACITY_MASK)
        mel.recompile_material(mat)
        unreal.EditorAssetLibrary.save_loaded_asset(mat)
    mod_tree_materials()
    log("Materials for models out of mods saved")


# (a mod's tall grass, against its picture: lit from above and through, it's drawn this much darker to read as it)
MOD_GRASS_LIGHT = 0.36


def mod_tree_materials():
    """The two materials a mod's tree is drawn in: M_ModTreeBark (anything solid) and M_ModTreeLeaf (cut out
    by its picture). Lit as M_ModModel; the leaves let light through, take a tree's own leaf colour and can
    be seen through (per-instance data 0-2 and 3), as M_TreeLeaves. And M_ModGrass, a mod's tall grass: like
    the leaves, its colour turned by the grass designer (Turn), not seen through"""
    mp = unreal.MaterialProperty
    out = unreal.CustomMaterialOutputType
    for name in ("M_ModTreeBark", "M_ModTreeLeaf", "M_ModGrass"):
        grass = name == "M_ModGrass"
        leaf = grass or name.endswith("Leaf")
        mat = new_material(name)
        mat.set_editor_property("two_sided", True)
        if leaf:
            mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
            first_ok(mat, ("shading_model",), unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)

        def expr(cls, x, y, **kw):
            e = mel.create_material_expression(mat, cls, x, y)
            for k, v in kw.items():
                e.set_editor_property(k, v)
            return e

        def pic(param, y):
            return expr(unreal.MaterialExpressionTextureSampleParameter2D, -1100, y, parameter_name=param,
                        texture=unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"),
                        sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
                        sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)

        def number(param, value, y):
            return expr(unreal.MaterialExpressionScalarParameter, -1100, y, parameter_name=param, default_value=value)

        def uv(i, y):
            return expr(unreal.MaterialExpressionTextureCoordinate, -1100, y, coordinate_index=i)

        def custom(code, kind, args, y):
            node = expr(unreal.MaterialExpressionCustom, -500, y, code=code, output_type=kind)
            ports = []
            for key, _, _ in args:
                p = unreal.CustomInput()
                p.set_editor_property("input_name", key)
                ports.append(p)
            node.set_editor_property("inputs", ports)
            for key, src, pin in args:
                if not mel.connect_material_expressions(src, pin, node, key):
                    warn("%s: %s not connected" % (name, key))
            return node

        rg, ba = uv(1, 250), uv(2, 350)
        base = pic("BasePic", -600)
        tint = expr(unreal.MaterialExpressionVectorParameter, -1100, -300, parameter_name="BaseTint", default_value=unreal.LinearColor(1, 1, 1, 1))
        glow_tint = expr(unreal.MaterialExpressionVectorParameter, -1100, 1700, parameter_name="Glow", default_value=unreal.LinearColor(0, 0, 0, 0))
        args = [("P", base, "RGB"), ("T", tint, ""), ("RG", rg, ""), ("BA", ba, "")]
        code = "min(P.rgb*T.rgb*float3(RG.xy,BA.x),1)*.5"
        if grass:
            args.append(("Turn", expr(unreal.MaterialExpressionVectorParameter, -1100, -100, parameter_name="Turn",
                                      default_value=unreal.LinearColor(0, 1, 1, 0)), ""))
            # (x a turn of its hue, y how strong, z how bright; a turn about the grey axis, so any colour will do.
            # Less light than the leaves of a tree: open grass is lit from all over)
            code = ("float3 c=" + code + "*float3(1.1,1.02,.8); float a=Turn.x*6.2832; float3 k=.57735;"
                    "c=c*cos(a)+cross(k,c)*sin(a)+k*dot(k,c)*(1-cos(a)); float g=dot(c,float3(.2126,.7152,.0722));"
                    "return saturate(lerp(g.xxx,max(c,0),Turn.y)*Turn.z)*%g*lerp(.3,1,smoothstep(0,.6,U.x/max(U.y,.03)))" % MOD_GRASS_LIGHT)
            args.append(("U", uv(3, 1500), ""))   # (darker at its foot, in the shade of the rest)
        elif leaf:
            args.append(("Own", expr(unreal.MaterialExpressionPerInstanceCustomData3Vector, -1100, -100, data_index=0), ""))
            # (warmer, as LEAF_TINT has the game's own: the sky's light turns a leaf's green to blue)
            code += "*float3(1.15,1.02,.72)*max(Own+1,0)"
        col = custom(("%s;" if grass else "return %s;") % code, out.CMOT_FLOAT3, args, -600)
        mel.connect_material_property(col, "", mp.MP_BASE_COLOR)
        mel.connect_material_property(custom("return max(R*P.g,%s);" % (".8" if grass else ".4" if leaf else ".5"), out.CMOT_FLOAT1,
            [("P", pic("MetalRoughPic", 500), "RGB"), ("R", number("Rough", 1.0, 900), "")], 750), "", mp.MP_ROUGHNESS)
        # (grass: hardly any shine - the sky's on thousands of blades washed their colour out to white)
        mel.connect_material_property(expr(unreal.MaterialExpressionConstant, -500, 900, r=.05 if grass else .3), "", mp.MP_SPECULAR)
        # (grass: both sides of a blade lit as its front, which faces half up. A back's normal is turned over by
        # the engine, to face the ground: turned back here)
        bumps = [("P", pic("BumpPic", 1000), "RGB"), ("B", number("Bump", 0.0, 1300), "")]
        if grass:
            bumps.append(("Side", expr(unreal.MaterialExpressionTwoSidedSign, -1100, 1350), ""))
        mel.connect_material_property(custom("float2 n=(P.xy*2-1)*float2(B,-B); return normalize(float3(n,sqrt(saturate(1-min(dot(n,n),.98)))))%s;" % ("*Side" if grass else ""),
            out.CMOT_FLOAT3, bumps, 1000), "", mp.MP_NORMAL)
        mel.connect_material_property(custom("return P.rgb*T.rgb;", out.CMOT_FLOAT3, [("P", pic("GlowPic", 1400), "RGB"), ("T", glow_tint, "")], 1400), "", mp.MP_EMISSIVE_COLOR)
        if leaf:
            mel.connect_material_property(custom("return C*float3(%g,%g,%g);" % ((.45, .5, .25) if grass else LEAF_THROUGH), out.CMOT_FLOAT3, [("C", col, "")], 200), "", mp.MP_SUBSURFACE_COLOR)
            # (far off, its picture's smaller sizes blur leaf and gap together: against one cutoff a card is then
            # all there or all gone. So there, as many of its pixels are drawn as it has leaf, scattered and
            # blended by the upscaler)
            cut = [("P", base, "A"), ("T", tint, "A"), ("BA", ba, ""), ("UV", uv(0, 420), ""),
                   ("S", number("PicSide", 0.0, 600), ""), ("C", number("Cut", 0.5, 450), "")]
            if grass:   # (and thinned out, not cut off, where it's drawn to)
                cut.append(("Fade", expr(unreal.MaterialExpressionPerInstanceFadeAmount, -1100, 480), ""))
            mel.connect_material_property(custom(
                "float a=P*T*BA.y;\n#if PIXELSHADER\nfloat2 dx=ddx(UV)*S,dy=ddy(UV)*S;\n"
                "float m=.5*log2(max(max(dot(dx,dx),dot(dy,dy)),1e-6));\n"
                "float n=InterleavedGradientNoise(Parameters.SvPosition.xy,GetShadowReplaceState()?0:View.StateFrameIndexMod8);\n"
                "C=lerp(C,.04+.8*n,saturate(m*.5-.75));\n" + ("if(n>Fade*1.02-.01) return 0;\n" if grass else "") + "#endif\nreturn a-C+.3333;",
                out.CMOT_FLOAT1, cut, 0), "", mp.MP_OPACITY_MASK)
        # the wind, as the game's own trees. How high up a point is comes with the mesh (its 4th texture
        # coordinates, m): for these instances "local" is the whole lot of them, not each tree
        up = expr(unreal.MaterialExpressionConstant3Vector, -2200, 1300, constant=unreal.LinearColor(0, 0, 100, 1))
        tr = expr(unreal.MaterialExpressionTransform, -2050, 1300,
                  transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                  transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        mel.connect_material_expressions(up, "", tr, "")
        # (grass: bent by a share of its height at its tip, however tall)
        height = custom("return max(U.x,0)*length(Z)%s;" % ("*rsqrt(max(U.y,.03))" if grass else ""), out.CMOT_FLOAT1, [("U", uv(3, 1400), ""), ("Z", tr, "")], 1300)
        wind = (wind_offset(mat, height, GRASS_BEND / 100.0, 0.25, GRASS_WAVE_CM) if grass
                else wind_offset(mat, height, LEAF_SWAY / 1000000.0, 0.0, flutter_rate=4.0, sway=0.4))
        mel.connect_material_property(wind, "", mp.MP_WORLD_POSITION_OFFSET)
        if not grass and not see_through(mat):
            warn("%s: not see-through" % name)
        mel.recompile_material(mat)
        unreal.EditorAssetLibrary.save_loaded_asset(mat)


def tee_materials():
    """Shared tee furniture, a dimpled urethane cover and local turf decals."""
    mp = unreal.MaterialProperty
    out = unreal.CustomMaterialOutputType

    def expr(cls, x, y):
        return mel.create_material_expression(mat, cls, x, y)

    def custom(code, output, args, x, y):
        node = expr(unreal.MaterialExpressionCustom, x, y)
        node.set_editor_property("code", code)
        node.set_editor_property("output_type", output)
        ports = []
        for name, src in args:
            p = unreal.CustomInput()
            p.set_editor_property("input_name", name)
            ports.append(p)
        node.set_editor_property("inputs", ports)
        for name, src in args:
            mel.connect_material_expressions(src, "", node, name)
        return node

    def scalar(value, prop, y):
        c = expr(unreal.MaterialExpressionConstant, -250, y)
        c.set_editor_property("r", value)
        mel.connect_material_property(c, "", prop)

    def save():
        mel.recompile_material(mat)
        unreal.EditorAssetLibrary.save_loaded_asset(mat)

    def mod_picture(on):
        """A player's own picture (OTGMods.h), off until the game sets it: its sample, its switch"""
        s = expr(unreal.MaterialExpressionTextureSampleParameter2D, -1000, -700)
        s.set_editor_property("parameter_name", "Picture")
        s.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
        s.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        if not on:
            return s
        k = expr(unreal.MaterialExpressionScalarParameter, -1000, -550)
        k.set_editor_property("parameter_name", on)
        k.set_editor_property("default_value", 0.0)
        return s, k

    # (a mod's flag: its picture on the cloth. The game's own is a plain colour)
    mat = new_material("M_ModFlag")
    mel.connect_material_property(mod_picture(None), "RGB", mp.MP_BASE_COLOR)
    scalar(.8, mp.MP_ROUGHNESS, 290)
    scalar(.25, mp.MP_SPECULAR, 400)
    save()

    mat = new_material("M_GolfBall")
    mat.set_editor_property("tangent_space_normal", False)
    tint = expr(unreal.MaterialExpressionVectorParameter, -1000, -400)
    tint.set_editor_property("parameter_name", "Color")
    tint.set_editor_property("default_value", unreal.LinearColor(.84, .84, .82, 1))
    radial = custom("return normalize(Pos-Centre);", out.CMOT_FLOAT3, [
        ("Pos", expr(unreal.MaterialExpressionWorldPosition, -1400, 0)),
        ("Centre", expr(unreal.MaterialExpressionObjectPositionWS, -1400, 230))], -1080, 0)
    # The nearest two staggered latitude rings cover every point, including
    # the poles. Work in sphere space so there is no texture seam.
    detail = custom("""
const float pi = 3.14159265;
const float rings = 18;
float pixels = max(length(ddx(N)),length(ddy(N)));
float fade = 1-smoothstep(.033,.15,pixels);
float lat = acos(clamp(N.z,-1,1))*rings/pi;
float lon = atan2(N.y,N.x+.0000001)/(2*pi);
float best = -2;
float3 axis = N;
[unroll] for(int j=0;j<2;j++){
    float row = min(rings,floor(lat)+j);
    float theta = pi*row/rings;
    float count = max(1.,round(32*sin(theta)));
    float shift = .5*frac(row*.5)*2;
    float angle = (round(lon*count-shift)+shift)*2*pi/count;
    float3 u = float3(cos(angle)*sin(theta),sin(angle)*sin(theta),cos(theta));
    if(dot(N,u)>best){ best=dot(N,u); axis=u; }
}
float r = sqrt(max(0.,2-2*best))/.085;
float bowl = saturate(1-r*r);
float3 normal = normalize(N + (axis-N*best)*(6.7*fade*bowl));
return float4(normal,fade*bowl*bowl);
""", out.CMOT_FLOAT4, [("N", radial)], -740, 0)
    skin, skin_on = mod_picture("SkinOn")
    cover = custom("""
float3 base = Tint.rgb*.36*(1-.27*D.w)*(.61+.39*smoothstep(-1.,-.15,N.z));
float aa = max(fwidth(N.y),.001);
float ink = (1-smoothstep(.012,.012+aa,abs(N.y)))*(1-smoothstep(.52,.55,abs(N.x)));
ink *= smoothstep(.65,.8,N.z)*(1-smoothstep(.023,.11,aa));
float3 made = lerp(base,float3(.012,.027,.045),ink*.91);
// (a mod's picture round it, in the side's colour, with the same dimples and shade)
float3 skin = Skin.rgb*Tint.rgb/.85*.42*(1-.27*D.w)*(.61+.39*smoothstep(-1.,-.15,N.z));
return lerp(made,skin,SkinOn);
""", out.CMOT_FLOAT3, [("Tint", tint), ("N", radial), ("D", detail), ("Skin", skin), ("SkinOn", skin_on)], -390, -300)
    norm = custom("return D.xyz;", out.CMOT_FLOAT3, [("D", detail)], -390, 40)
    mel.connect_material_property(cover, "", mp.MP_BASE_COLOR)
    mel.connect_material_property(norm, "", mp.MP_NORMAL)
    scalar(.285, mp.MP_ROUGHNESS, 290)
    scalar(.48, mp.MP_SPECULAR, 400)
    save()

    mat = new_material("M_TeeFinish")
    mat.set_editor_property("two_sided", True)
    rg = expr(unreal.MaterialExpressionTextureCoordinate, -1200, 0)
    blue = expr(unreal.MaterialExpressionTextureCoordinate, -1200, 200)
    blue.set_editor_property("coordinate_index", 1)
    finish = custom("""
float3 c = float3(RG.xy,B.x);
float3 p = P*.01;
float3 a = abs(N);
float2 uv = a.z>.7 ? p.xy : float2(a.y>a.x ? p.x:p.y,p.z);
float wood = step(c.g*1.35,c.r)*step(c.b*2.0,c.r)*step(.03,c.r);
float2 w = uv*float2(128,296);
float2 fw = fwidth(w);
float3 h = frac(floor(w).xyx*float3(.1031,.103,.0973));
h += dot(h,h.yzx+33.33);
float fleck = frac((h.x+h.y)*h.z);
float grain = sin(uv.y*460+2.8*sin(uv.x*8+uv.y*15)+sin(uv.y*89));
grain = grain*.67 + .33*sin(uv.y*928+5*grain+sin(uv.x*76));
float wear = saturate(.34+.28*N.z+.21*sin(uv.x*17+uv.y*12)+.18*cos(uv.y*31-uv.x*9));
float filterFine = 1-smoothstep(.24,1.,max(fw.x,fw.y));
float scuff = smoothstep(.91,.99,fleck)*wear*filterFine;
float3 aged = lerp(c,c.ggg*1.2,.17*wear)+wear*.0018;
aged *= 1+.22*wood*grain*(1-smoothstep(.4,1.6,fw.y))+.19*(fleck-.5)*filterFine;
return lerp(aged,float3(.073,.051,.032),scuff*.43);
""", out.CMOT_FLOAT3, [("RG", rg), ("B", blue),
        ("P", expr(unreal.MaterialExpressionWorldPosition, -1200, 410)),
        ("N", expr(unreal.MaterialExpressionVertexNormalWS, -1200, 630))], -690, 0)
    mel.connect_material_property(finish, "", mp.MP_BASE_COLOR)
    scalar(.76, mp.MP_ROUGHNESS, 310)
    scalar(.29, mp.MP_SPECULAR, 440)
    save()

    mat = new_material("M_TeeWear")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    # R selects a torn divot, sand fill, foot traffic, or contact shade.
    # Project only colour, preserving the underlying turf normals and wetness.
    wear = custom("""
float2 p = UV.xy*2-1;
float2 q = p + Style.b*73.7;
float value = 0;
float weight = .62;
[unroll] for(int i=0;i<3;i++){
    q = mul(float2x2(1.93,-1.54,1.54,1.93),q);
    float2 f = frac(q); f=f*f*(3-2*f);
    float4 h = dot(floor(q),float2(131,247))+float4(0,131,247,378);
    h = frac(sin(h)*4375.55);
    value += weight*lerp(lerp(h.x,h.y,f.x),lerp(h.z,h.w,f.x),f.y);
    weight *= .48;
}
float2 cell = floor(p*float2(37,71));
float grain = frac(52.982*frac(dot(cell,float2(.06711,.00584))));
float aa = max(fwidth(p.x),fwidth(p.y));
grain = lerp(grain,.5,smoothstep(.015,.09,aa));
float d = length(p);
if (Style.r>.85) return float4(.002,.0016,.001,Style.g*exp(-4*d*d)*(1-smoothstep(.8,1.,d)));
if (Style.r>.55) {
    float fade = 1-smoothstep(.02,.90,d+.68*(value-.5));
    return float4(lerp(float3(.009,.006,.003),float3(.028,.020,.010),value),fade*Style.g*.82);
}
float shape = length(float2((p.x+.07*sin(7*p.y+Style.b*12))*(1+.24*p.y),p.y));
float edge = shape+.65*(value-.5)+.23*(grain-.5);
float opacity = (1-smoothstep(.48-aa*.5,.77+aa*.5,edge))*(1-smoothstep(.82,1.,d));
float3 soil = lerp(float3(.003,.002,.001),float3(.021,.012,.006),value);
float3 sand = lerp(float3(.019,.014,.008),float3(.066,.050,.031),value);
float3 tint = lerp(soil,sand,step(.22,Style.r)*(1-smoothstep(.43,.72,edge)));
tint *= (.56+.88*grain)*(.80+.20*smoothstep(-.7,.45,p.y));
return float4(tint,opacity*Style.g*(.77+.23*grain));
""", out.CMOT_FLOAT4, [("UV", expr(unreal.MaterialExpressionTextureCoordinate, -1000, 0)),
        ("Style", expr(unreal.MaterialExpressionDecalColor, -1000, 240))], -620, 0)
    for code, kind, prop, y in (("return D.rgb;", out.CMOT_FLOAT3, mp.MP_BASE_COLOR, 0),
                                ("return D.a;", out.CMOT_FLOAT1, mp.MP_OPACITY, 210)):
        node = custom(code, kind, [("D", wear)], -320, y)
        mel.connect_material_property(node, "", prop)
    save()
    log("Tee furniture, turf wear and golf ball materials saved")


def root_bark_material():
    """The root mesh unwraps the grain along each bend. Optional shrub pack."""
    folder = "/Game/GV_FreeShrubsPack/Textures/Shrubs/Bark_A/T_Bark_A_"
    if not all(unreal.EditorAssetLibrary.does_asset_exist(folder + key) for key in ("diffuse", "normal")):
        return
    mat = new_material("M_RootBark")

    def sample(key, sampler, y):
        tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -650, y)
        tex.set_editor_property("texture", unreal.load_asset(folder + key))
        tex.set_editor_property("sampler_type", sampler)
        return tex

    bark = sample("diffuse", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 0)
    # This pack stores the normal as a linear colour texture. Decode the
    # signed tangent components here without modifying the shared asset.
    normal = sample("normal", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, 400)
    grain = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -320, 0)
    grain.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    grain.set_editor_property("code", """
float value = dot(Bark,float3(.31,.58,.11));
return lerp(Bark,value.xxx,.58)*float3(.72,.69,.55);
""")
    port = unreal.CustomInput()
    port.set_editor_property("input_name", "Bark")
    grain.set_editor_property("inputs", [port])
    mel.connect_material_expressions(bark, "RGB", grain, "Bark")
    mel.connect_material_property(grain, "", unreal.MaterialProperty.MP_BASE_COLOR)
    relief = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -320, 490)
    relief.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    relief.set_editor_property("code", """
float2 slope = (Map.rg * 2 - 1) * .68;
return float3(slope, sqrt(saturate(1 - dot(slope,slope))));
""")
    port = unreal.CustomInput()
    port.set_editor_property("input_name", "Map")
    relief.set_editor_property("inputs", [port])
    mel.connect_material_expressions(normal, "RGB", relief, "Map")
    mel.connect_material_property(relief, "", unreal.MaterialProperty.MP_NORMAL)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 270)
    rough.set_editor_property("r", .94)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def marsh_wind(mat):
    """Bend instanced shoreline plants using the same gusts as the flag."""
    E = lambda cls, y: mel.create_material_expression(mat, cls, -1150, y)
    wind = E(unreal.MaterialExpressionCollectionParameter, 640)
    wind.set_editor_property("collection", wind_collection())
    wind.set_editor_property("parameter_name", "Wind")
    # The component origin is shared by the whole course. Transform the
    # individual clump's pivot so height includes each instance's scale.
    zero = E(unreal.MaterialExpressionConstant3Vector, 820)
    root = E(unreal.MaterialExpressionTransformPosition, 950)
    root.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE)
    root.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    mel.connect_material_expressions(zero, "", root, "")
    fields = [("Breeze", wind), ("RootPos", root), ("PosWS", E(unreal.MaterialExpressionWorldPosition, 1130)),
              ("EyePos", E(unreal.MaterialExpressionCameraPositionWS, 1280)),
              ("Seconds", E(unreal.MaterialExpressionTime, 1430)), ("Seed", E(unreal.MaterialExpressionPerInstanceRandom, 1580))]
    node = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -650, 900)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    node.set_editor_property("code", """
// World centimetres. Fade out before the component stops evaluating WPO.
float h = max(0., PosWS.z - RootPos.z);
float speed = max(0., Breeze.z);
float fade = 1. - smoothstep(1900., 3400., distance(EyePos.xyz, RootPos.xyz));
float strength = fade * saturate(1.42 * speed / (speed + 7.));
float2 down = Breeze.xy;
float2 across = float2(-down.y, down.x);
// A wave crosses neighbouring plants together. Speed changes its amplitude,
// never the elapsed time, so a gust cannot jump the animation ahead.
float wave = sin(Seconds * 1.48 - dot(RootPos.xy, down) * .0025);
float sway = sin(Seconds * 2.23 + Seed * 6.283185);
float ripple = sin(Seconds * 4.1 + Seed * 13. + dot(PosWS.xy - RootPos.xy, float2(.032, .021)));
float2 lean = down * (.133 + .036 * wave + .021 * sway + .006 * ripple)
            + across * (.014 * sway + .005 * ripple);
// Use the same lean along the cane so leaves remain attached to the stem.
// Lower the tips slightly as they lean to keep their apparent length.
lean *= strength;
return min(h, 310.) * float3(lean, -.5 * dot(lean, lean));
""")
    ports = []
    for name, _ in fields:
        port = unreal.CustomInput()
        port.set_editor_property("input_name", name)
        ports.append(port)
    node.set_editor_property("inputs", ports)
    for name, source in fields:
        if not mel.connect_material_expressions(source, "", node, name):
            raise RuntimeError("Missing marsh wind input " + name)
    # Use the resting silhouette for the shadow map. The corresponding
    # mesh components can keep their cached shadow pages through gusts.
    shadow = mel.create_material_expression(mat, unreal.MaterialExpressionShadowReplace, -340, 900)
    if not (mel.connect_material_expressions(node, "", shadow, "Default")
            and mel.connect_material_expressions(zero, "", shadow, "Shadow")
            and mel.connect_material_property(shadow, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)):
        raise RuntimeError("Missing marsh wind offset")
    mat.set_editor_property("max_world_position_offset_displacement", 62.0)


def prop_material(kind):
    """Paths: asphalt (or gravel) with the game's asphalt grain and its normal map; everything else its own colours
    (per vertex, from the game)."""
    name = "M_Prop_" + kind
    mat = new_material(name)
    mat.set_editor_property("two_sided", True)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v, x, y):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    dry_finish = None
    if kind.startswith("path"):
        tint = PATH_TINT if kind == "path" else (0.42, 0.355, 0.27)
        tex = import_texture(PATH_ASPHALT_COLOR if kind == "path" else ASPHALT_COLOR, "T_path_asphalt_color" if kind == "path" else "T_asphalt_color")
        wp = E(unreal.MaterialExpressionWorldPosition, -1200, 0)
        xy = E(unreal.MaterialExpressionComponentMask, -1000, 0)
        xy.set_editor_property("r", True)
        xy.set_editor_property("g", True)
        mel.connect_material_expressions(wp, "", xy, "")
        div = E(unreal.MaterialExpressionDivide, -800, 0)
        mel.connect_material_expressions(xy, "", div, "A")
        mel.connect_material_expressions(const(ASPHALT_TILE_M * 100.0, -1000, 150), "", div, "B")
        t = E(unreal.MaterialExpressionTextureSample, -600, 0)
        t.set_editor_property("texture", tex)
        mel.connect_material_expressions(div, "", t, "UVs")
        try:
            nt = E(unreal.MaterialExpressionTextureSample, -600, 500)
            nt.set_editor_property("texture", import_texture(ASPHALT_NORMAL, "T_asphalt_normal", "normal"))
            nt.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
            mel.connect_material_expressions(div, "", nt, "UVs")
            mel.connect_material_property(nt, "RGB", unreal.MaterialProperty.MP_NORMAL)
        except Exception:
            warn("Path asphalt's normal map skipped:" + chr(10) + traceback.format_exc())
        c = E(unreal.MaterialExpressionConstant3Vector, -600, 250)
        c.set_editor_property("constant", unreal.LinearColor(tint[0] / 0.208, tint[1] / 0.208, tint[2] / 0.208, 1))
        mul = E(unreal.MaterialExpressionMultiply, -400, 0)
        mel.connect_material_expressions(t, "RGB", mul, "A")
        mel.connect_material_expressions(c, "", mul, "B")
        col_node, col_out = mul, ""
        rough = 0.85
    else:
        # (the vertex colours, from the UVs colours_in_uvs put them in)
        rg = E(unreal.MaterialExpressionTextureCoordinate, -800, 0)
        b = E(unreal.MaterialExpressionTextureCoordinate, -800, 100)
        b.set_editor_property("coordinate_index", 1)
        bm = E(unreal.MaterialExpressionComponentMask, -650, 100)
        bm.set_editor_property("r", True)
        mel.connect_material_expressions(b, "", bm, "")
        vc = E(unreal.MaterialExpressionAppendVector, -400, 0)
        mel.connect_material_expressions(rg, "", vc, "A")
        mel.connect_material_expressions(bm, "", vc, "B")
        col_node, col_out = vc, ""
        rough = 0.35 if kind == "car" else 0.85
        if kind == "building" and RUNTIME:
            # Tags and local dimensions come from OTGArchitecture.h. Keep
            # trim smooth, and filter the pattern before a joint gets smaller
            # than a pixel. Unfitted blocks still carry only their colours.
            wp = E(unreal.MaterialExpressionWorldPosition, -1050, 550)
            n = E(unreal.MaterialExpressionVertexNormalWS, -1050, 740)
            eye = E(unreal.MaterialExpressionCameraVectorWS, -1050, 900)
            dimensions = E(unreal.MaterialExpressionTextureCoordinate, -1050, 1080)
            dimensions.set_editor_property("coordinate_index", 2)
            code = """
float3 P = WP.xyz*.01;
float3 N = normalize(Normal.xyz);
float3 U = abs(N.z)>.999 ? float3(1,0,0) : normalize(float3(-N.y,N.x,0));
float3 V = cross(N,U);
float2 m = float2(dot(P,U),dot(P,V));
float kind = round(Tag.y);
float2 fw = max(fwidth(m),.0002);
float px = max(fw.x,fw.y);
float2 paneAA = max(fwidth(Dim),.0001);
float2 xz = float2(m.x,P.z);
float2 patinaUV = P.xy*.43+float2(.18,-.27)*P.z;
""" + hlsl_value_noise("age", "patinaUV", "ageK") + hlsl_value_noise(
                "runoff", "xz*float2(5.6,.37)", "dripK") + hlsl_value_noise(
                "grain", "m*37.", "poreK") + """
float pores = (grain-.5)*(1.-smoothstep(.009,.042,px));
float3 albedo = Base.rgb;
float rough = .77;
if (kind==9.) {
    // A narrow reveal, upper sash, shaded jambs and a reflection of
    // the sky above the horizon. Small differences between interior blinds.
    float2 border = min(Dim,1.-Dim);
    float2 frame = 1.-smoothstep(.012-paneAA,.024+paneAA,border);
    float tint = saturate((Base.g-.016)*44.);
    float3 ray = reflect(-ViewDir.xyz,N);
    float sky = smoothstep(-.08,.24,ray.z+.028*(runoff-.5));
    float rim = pow(1.-saturate(abs(dot(N,ViewDir.xyz))),4.);
    float blind = step(.58,tint)*smoothstep(.61+.21*tint,.65+.21*tint,Dim.y);
    float strip = (1.-smoothstep(.005,.035,abs(Dim.y-.72)))*(1.-smoothstep(.01,.09,paneAA.y));
    float3 room = lerp(float3(.007,.011,.014),float3(.069,.054,.033),blind);
    float3 reflected = lerp(float3(.012,.022,.018),float3(.101,.162,.207),sky);
    float3 glass = lerp(room,reflected,.26+.42*rim+.11*tint)+Base.rgb*.36;
    glass *= .62+.38*smoothstep(0.,.14,min(border.x,1.-Dim.y));
    float bars = max(strip,max(frame.x,frame.y))*(1.-smoothstep(.07,.26,max(paneAA.x,paneAA.y)));
    return float4(lerp(glass,float3(.021,.022,.021),bars),lerp(.153,.54,bars));
}
if (kind>=1. && kind<=5.) {
    float damp = 1.-smoothstep(.12,1.22,Dim.x+.36*(age-.5)+.12*pores);
    float eave = 1.-smoothstep(.1,1.05,Dim.y);
    float streak = smoothstep(.57,.91,runoff)*(1.-smoothstep(.05,.38,fw.x));
    float sheltered = saturate(.48-.41*N.x-.24*N.y);
    albedo *= 1.-.27*damp-.185*eave-.105*streak*(.44+eave+damp);
    albedo *= lerp(float3(1,1,1),float3(.69,.77,.60),damp*sheltered*age);
    if (kind<2.5) {
        // Cut limestone and brick have different coursing and mortar.
        float brick = step(1.5,kind);
        float2 block = lerp(float2(.54,.25),float2(.226,.078),brick);
        float2 uv = m/block;
        uv.x += .5*frac(floor(uv.y)*.5)*2.;
        float2 cell = floor(uv);
        float3 h = frac(cell.xyx*float3(.1031,.1030,.0973));
        h += dot(h,h.yzx+33.33);
        float fleck = frac((h.x+h.y)*h.z);
        float2 edge = (.5-abs(frac(uv)-.5))*block;
        float2 joint = 1.-smoothstep(.003-.5*fw,.009+.5*fw,edge);
        float filterWeight = 1.-smoothstep(.28,1.15,px/block.y);
        float3 mortar = lerp(albedo*.57,float3(.19,.161,.129),brick);
        albedo = lerp(albedo*(1.+filterWeight*.30*(fleck-.5)),mortar,max(joint.x,joint.y)*filterWeight*.84);
        rough=.91-.12*damp;
    } else if (kind!=4.) {
        float lap = 1.-step(4.5,kind);
        float span = lerp(.29,.157,lap);
        float course = frac(lerp(m.x,m.y,lap)/span);
        float coverage = 1.-smoothstep(.18,.95,px/span);
        float groove = smoothstep(.78,.99,course);
        float ridge = 1.-smoothstep(.026,.10,abs(course-.09));
        albedo *= 1.+coverage*(.125*ridge-.34*groove);
        rough=.735;
    } else rough=.89;
} else if (kind>=6. && kind<=8.) {
    float tile = step(7.5,kind);
    float seams = 1.-smoothstep(.17,.52,abs(7.-kind));
    float2 uv=m/lerp(float2(.325,.177),float2(.218,.341),tile);
    uv.x+=.5*(1.-tile)*step(.5,frac(floor(uv.y)*.5));
    float2 cell=floor(uv);
    float variation=frac(52.982*frac(dot(cell,float2(.06711,.00584))));
    float2 d=frac(uv);
    float2 edge=min(d,1.-d);
    float groove=1.-smoothstep(.012,.061,min(edge.x,edge.y));
    float ridge=cos(d.x*6.283)*tile;
    float cover=1.-smoothstep(.035,.18,px);
    float shingle=.24*(variation-.5)-.25*groove+.19*ridge-.18*smoothstep(.78,.99,d.y);
    float fold=frac(m.x/.47);
    float metal=.28*(1.-smoothstep(.008,.036,abs(fold-.043)))-.36*(1.-smoothstep(.01,.06,abs(fold-.094)));
    albedo*=1.+cover*lerp(shingle,metal,seams);
    albedo*=1.+.26*(age-.48)-.105*smoothstep(.6,.88,runoff);
    rough=lerp(.81,.48,seams);
} else if (kind==10.) rough=.51;
else if (kind==11.) rough=.84;
albedo*=1.+.13*(age-.5)+.16*pores;
return float4(max(albedo,0.),saturate(rough+.08*pores+.06*(age-.5)));
"""
            def surface_node(body, out, args, x, y):
                node = E(unreal.MaterialExpressionCustom, x, y)
                node.set_editor_property("output_type", out)
                node.set_editor_property("code", body)
                ports = []
                for name, _ in args:
                    port = unreal.CustomInput()
                    port.set_editor_property("input_name", name)
                    ports.append(port)
                node.set_editor_property("inputs", ports)
                for name, source in args:
                    if not mel.connect_material_expressions(source, "", node, name):
                        raise RuntimeError("Missing building shader input " + name)
                return node
            out = unreal.CustomMaterialOutputType
            finish = surface_node(code, out.CMOT_FLOAT4, [("Base", vc), ("WP", wp), ("Normal", n),
                ("ViewDir", eye), ("Tag", b), ("Dim", dimensions)], -550, 570)
            col_node = surface_node("return F.rgb;", out.CMOT_FLOAT3, [("F", finish)], -270, 520)
            dry_finish = surface_node("return F.a;", out.CMOT_FLOAT1, [("F", finish)], -270, 840)
    # (wet in rain: paths darker and shining - asphalt glistens - roofs and walls darker)
    try:
        col_node, rough_node = wet_surface(mat, col_node, col_out, dry_finish or const(rough, -400, 300), 0.55 if kind.startswith("path") else 0.75,
                                           0.12 if kind.startswith("path") else min(rough, 0.3))
        col_out = ""
    except Exception:
        warn("Wet %s skipped:\n%s" % (kind, traceback.format_exc()))
        rough_node = const(rough, -400, 300)
    mel.connect_material_property(col_node, col_out, unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough_node, "", unreal.MaterialProperty.MP_ROUGHNESS)
    if kind == "marsh":
        marsh_wind(mat)
    if kind == "car":
        mel.connect_material_property(const(0.3, -400, 400), "", unreal.MaterialProperty.MP_METALLIC)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def colours_in_uvs(src):
    """A copy of a glTF binary whose vertex colours are also in its UV channels (red and green in the
    first, blue in the second; the materials read them there): an importer may drop vertex colours
    (the game project's does), never UVs. Returns the copy's path (the same file name, in a temp
    folder), or src when there's nothing to copy."""
    import struct, tempfile
    data = open(src, "rb").read()
    jlen, _ = struct.unpack_from("<II", data, 12)
    gj = json.loads(data[20:20 + jlen].decode("utf-8"))
    boff = 20 + jlen
    blen, _ = struct.unpack_from("<II", data, boff)
    bin_ = bytearray(data[boff + 8:boff + 8 + blen])
    comp = {5126: ("f", 4, 1.0), 5123: ("H", 2, 65535.0), 5121: ("B", 1, 255.0)}
    changed = False
    for mesh in gj.get("meshes", []):
        for prim in mesh.get("primitives", []):
            at = prim.get("attributes", {})
            if "COLOR_0" not in at or "TEXCOORD_0" in at or "TEXCOORD_1" in at:
                continue
            acc = gj["accessors"][at["COLOR_0"]]
            view = gj["bufferViews"][acc["bufferView"]]
            fmt, size, scale = comp[acc["componentType"]]
            n = 4 if acc["type"] == "VEC4" else 3
            stride = view.get("byteStride") or size * n
            start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
            uv0, uv1 = [], []
            for i in range(acc["count"]):
                c = struct.unpack_from("<%d%s" % (n, fmt), bin_, start + i * stride)
                c = [x / scale for x in c] if acc["componentType"] != 5126 else list(c)
                uv0 += [c[0], c[1]]
                uv1 += [c[2], 0.0]
            for k, vals in ((0, uv0), (1, uv1)):
                while len(bin_) % 4:
                    bin_.append(0)
                off = len(bin_)
                bin_ += struct.pack("<%df" % len(vals), *vals)
                gj["bufferViews"].append({"buffer": 0, "byteOffset": off, "byteLength": len(vals) * 4})
                gj["accessors"].append({"bufferView": len(gj["bufferViews"]) - 1, "componentType": 5126, "count": acc["count"], "type": "VEC2"})
                at["TEXCOORD_%d" % k] = len(gj["accessors"]) - 1
            changed = True
    if not changed:
        return src
    while len(bin_) % 4:
        bin_.append(0)
    gj["buffers"][0]["byteLength"] = len(bin_)
    js = json.dumps(gj).encode("utf-8")
    js += b" " * (-len(js) % 4)
    folder = os.path.join(tempfile.gettempdir(), "OTG_Props")
    os.makedirs(folder, exist_ok=True)
    out = os.path.join(folder, os.path.basename(src))
    with open(out, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bin_)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(bin_), 0x004E4942) + bytes(bin_))
    return out


PATH_SINK_CM = -4


def build_props():
    """Cart paths, bridges, buildings and cars, as the game builds them."""
    if not exists("props.json"):
        log("No buildings, paths or cars in this export (export the course again)")
        return
    for old in actors.get_all_level_actors():
        if old.get_actor_label().startswith("OTG_Prop"):
            actors.destroy_actor(old)
    for info in load("props.json"):
        kind = info["kind"]
        meshes = static_meshes(import_file(colours_in_uvs(os.path.join(EXPORT_DIR, info["file"])), "%s/Props/%s" % (CONTENT, kind)))
        if not meshes:
            warn("%s didn't import" % info["file"])
            continue
        loc, yaw, mirror, scale, err = line_up(meshes, info)
        mat = prop_material(kind)
        for k, mesh in enumerate(meshes):
            for i in range(len(mesh.get_editor_property("static_materials"))):
                mesh.set_material(i, mat)
            # (a path a little into the ground: the ground has the path painted in, so where the
            # mesh dips under it the path carries on, and it never floats over the grass)
            a = spawn_mesh(mesh, loc + unreal.Vector(0, 0, PATH_SINK_CM if kind.startswith("path") else 0))
            a.set_actor_label("OTG_Prop_%s_%d" % (kind, k))
            a.set_actor_rotation(unreal.Rotator(0, 0, yaw), False)
            a.set_actor_scale3d(unreal.Vector(scale * mirror, scale, scale))
        log("Built: %s, %d triangles (fit %.0f cm)" % (kind, info["triangles"], err))


# ------------------------------------------------------------------ boulders

BOULDER_KINDS = 6         # different stones (boulders.json picks one for each)
BOULDER_TINT = (0.95, 0.9, 0.82)   # x the rock texture (warmer, less blue)
BOULDER_MOSS = (0.035, 0.05, 0.02)  # on their tops, here and there
BOULDER_CULL_CM = (35000, 45000)


def rock_mesh(seed):
    """A stone a metre across: a sphere pushed out in a few broad lumps and cut by a few flat
    faces (as a broken, weathered stone is), as positions, normals, colours and triangles. The
    colour's red is how far out each point is (the material darkens the hollows)."""
    import math, random
    rnd = random.Random(seed)
    t = (1 + 5 ** 0.5) / 2
    verts = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
             (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    verts = [tuple(c / math.sqrt(sum(x * x for x in v)) for c in v) for v in verts]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
             (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(3):
        cache, nf = {}, []

        def mid(a, b):
            k = (min(a, b), max(a, b))
            if k not in cache:
                m = [(verts[a][i] + verts[b][i]) / 2 for i in range(3)]
                ln = math.sqrt(sum(x * x for x in m))
                verts.append(tuple(x / ln for x in m))
                cache[k] = len(verts) - 1
            return cache[k]
        for a, b, c in faces:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = nf

    def rdir():
        z = rnd.uniform(-1, 1)
        a = rnd.uniform(0, math.tau)
        r = math.sqrt(1 - z * z)
        return (r * math.cos(a), r * math.sin(a), z)
    lumps = [(rdir(), rnd.uniform(0.08, 0.22), rnd.uniform(2.0, 5.0)) for _ in range(8)]
    cuts = [(rdir(), rnd.uniform(0.72, 0.9)) for _ in range(rnd.randint(3, 6))]
    stretch = (rnd.uniform(0.85, 1.25), rnd.uniform(0.75, 1.1), 1.0)
    pts, outs = [], []
    for v in verts:
        r = 0.85
        for d, a, k in lumps:
            r += a * max(0.0, sum(v[i] * d[i] for i in range(3))) ** k
        # (a little roughness)
        r += 0.025 * math.sin(v[0] * 13 + seed) * math.sin(v[1] * 11) * math.sin(v[2] * 17 + seed * 2)
        for d, c in cuts:
            dd = sum(v[i] * d[i] for i in range(3))
            if dd > 0:
                r = min(r, c / dd)
        p = [v[i] * r * stretch[i] for i in range(3)]
        pts.append(p)
        outs.append(r)
    # (to a metre across, in glTF's frame: y up)
    span = max(max(p[i] for p in pts) - min(p[i] for p in pts) for i in range(3))
    pts = [(p[0] / span, p[2] / span, p[1] / span) for p in pts]
    nrm = [[0.0, 0.0, 0.0] for _ in pts]
    for a, b, c in faces:
        u = [pts[b][i] - pts[a][i] for i in range(3)]
        w = [pts[c][i] - pts[a][i] for i in range(3)]
        n = (u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0])
        cen = [pts[a][i] + pts[b][i] + pts[c][i] for i in range(3)]
        if sum(n[i] * cen[i] for i in range(3)) < 0:
            n = (-n[0], -n[1], -n[2])
        for k in (a, b, c):
            for i in range(3):
                nrm[k][i] += n[i]
    pos, nn, col, idx = [], [], [], []
    lo, hi = min(outs), max(outs)
    for p, n, r in zip(pts, nrm, outs):
        ln = math.sqrt(sum(x * x for x in n)) or 1.0
        pos += list(p)
        nn += [n[0] / ln, n[1] / ln, n[2] / ln]
        col += [(r - lo) / max(1e-6, hi - lo), rnd.random(), 0.0, 1.0]
    # (each triangle wound counter-clockwise seen from outside, as glTF's front faces are)
    for a, b, c in faces:
        u = [pts[b][i] - pts[a][i] for i in range(3)]
        w = [pts[c][i] - pts[a][i] for i in range(3)]
        n = (u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0])
        cen = [pts[a][i] + pts[b][i] + pts[c][i] for i in range(3)]
        idx += [a, b, c] if sum(n[i] * cen[i] for i in range(3)) > 0 else [a, c, b]
    return pos, nn, col, idx


def region_vector(mat, name, rgb, x, y):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*rgb, 1))
    return node


def regional_stone(mat, colour):
    # No global material collection. Two courses can have different palettes.
    shade = region_vector(mat, "RegionalStone", (1, 1, 1), -540, -260)
    blend = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, 0)
    mel.connect_material_expressions(colour, "", blend, "A")
    mel.connect_material_expressions(shade, "", blend, "B")
    mel.connect_material_property(blend, "", unreal.MaterialProperty.MP_BASE_COLOR)


def boulder_material():
    tex = import_texture(os.path.join(GAME_TEXTURES, "rock_color.jpg"), "T_rock_color")
    mat = new_material("M_Boulder")
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v, x, y):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    def const3(rgb, x, y):
        c = E(unreal.MaterialExpressionConstant3Vector, x, y)
        c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        return c

    def op(cls, a, b, x, y, a_out="", b_out=""):
        n = E(cls, x, y)
        mel.connect_material_expressions(a, a_out, n, "A")
        mel.connect_material_expressions(b, b_out, n, "B")
        return n

    def mask(src, chans, x, y):
        m = E(unreal.MaterialExpressionComponentMask, x, y)
        for ch in "rgba":
            m.set_editor_property(ch, ch in chans)
        mel.connect_material_expressions(src, "", m, "")
        return m

    # the rock texture laid on from three sides (triplanar), each weighted by how much the surface faces it
    wp = op(unreal.MaterialExpressionDivide, E(unreal.MaterialExpressionWorldPosition, -1600, 0), const(180.0, -1600, 100), -1450, 0)
    vn = E(unreal.MaterialExpressionVertexNormalWS, -1600, 400)
    total = None
    wsum = None
    for k, (uvc, nc) in enumerate((("rg", "b"), ("rb", "g"), ("gb", "r"))):
        t = E(unreal.MaterialExpressionTextureSample, -1100, k * 250)
        t.set_editor_property("texture", tex)
        mel.connect_material_expressions(mask(wp, uvc, -1300, k * 250), "", t, "UVs")
        a = E(unreal.MaterialExpressionAbs, -1300, 400 + k * 80)
        mel.connect_material_expressions(mask(vn, nc, -1450, 400 + k * 80), "", a, "")
        w = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, a, a, -1200, 400 + k * 80), op(unreal.MaterialExpressionMultiply, a, a, -1200, 440 + k * 80), -1100, 400 + k * 80)
        c = op(unreal.MaterialExpressionMultiply, t, w, -900, k * 250, "RGB", "")
        total = c if total is None else op(unreal.MaterialExpressionAdd, total, c, -800, k * 250)
        wsum = w if wsum is None else op(unreal.MaterialExpressionAdd, wsum, w, -1000, 400 + k * 80)
    rock = op(unreal.MaterialExpressionDivide, total, wsum, -700, 0)
    # warmer and greyer, darker in the hollows (vertex colour red, carried in the first UVs), each
    # stone a little lighter or darker (green)
    uv0 = E(unreal.MaterialExpressionTextureCoordinate, -1100, 700)
    out_ = mask(uv0, "r", -950, 700)
    rnd_ = mask(uv0, "g", -950, 760)
    cav = E(unreal.MaterialExpressionLinearInterpolate, -800, 700)
    mel.connect_material_expressions(const(0.55, -950, 820), "", cav, "A")
    mel.connect_material_expressions(const(1.0, -950, 860), "", cav, "B")
    mel.connect_material_expressions(out_, "", cav, "Alpha")
    var = op(unreal.MaterialExpressionAdd, const(0.8, -950, 920), op(unreal.MaterialExpressionMultiply, rnd_, const(0.4, -950, 980), -850, 940), -750, 920)
    lumc = E(unreal.MaterialExpressionDotProduct, -600, 200)
    mel.connect_material_expressions(rock, "", lumc, "A")
    mel.connect_material_expressions(const3((0.33, 0.34, 0.33), -700, 250), "", lumc, "B")
    grey = E(unreal.MaterialExpressionLinearInterpolate, -500, 100)
    mel.connect_material_expressions(rock, "", grey, "A")
    mel.connect_material_expressions(lumc, "", grey, "B")
    mel.connect_material_expressions(const(0.6, -600, 300), "", grey, "Alpha")
    col = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, grey, const3(BOULDER_TINT, -500, 300), -400, 100), cav, -300, 200), var, -200, 200)
    # moss on the tops, patchy (the texture's own light and dark, much larger)
    up = mask(vn, "b", -1450, 1100)
    moss_k = E(unreal.MaterialExpressionSmoothStep, -500, 1100)
    mel.connect_material_expressions(const(0.55, -650, 1150), "", moss_k, "Min")
    mel.connect_material_expressions(const(0.9, -650, 1200), "", moss_k, "Max")
    mel.connect_material_expressions(up, "", moss_k, "Value")
    big = E(unreal.MaterialExpressionTextureSample, -1100, 1300)
    big.set_editor_property("texture", tex)
    mel.connect_material_expressions(op(unreal.MaterialExpressionDivide, mask(wp, "rg", -1300, 1300), const(5.0, -1300, 1400), -1200, 1300), "", big, "UVs")
    patch = E(unreal.MaterialExpressionSmoothStep, -800, 1300)
    mel.connect_material_expressions(const(0.085, -950, 1350), "", patch, "Min")
    mel.connect_material_expressions(const(0.11, -950, 1400), "", patch, "Max")
    mel.connect_material_expressions(big, "R", patch, "Value")
    moss = op(unreal.MaterialExpressionMultiply, moss_k, patch, -350, 1200)
    final = E(unreal.MaterialExpressionLinearInterpolate, -100, 300)
    mel.connect_material_expressions(col, "", final, "A")
    mel.connect_material_expressions(const3(BOULDER_MOSS, -250, 400), "", final, "B")
    mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, moss, const(0.85, -250, 1300), -200, 1250), "", final, "Alpha")
    regional_stone(mat, final)
    mel.connect_material_property(const(0.85, -200, 500), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(const(0.3, -200, 560), "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def boulder_meshes():
    import tempfile
    mat = boulder_material()
    meshes = []
    for k in range(BOULDER_KINDS):
        tmp = os.path.join(tempfile.gettempdir(), "OTG_Boulder_%d.glb" % k)
        write_glb(tmp, *rock_mesh(101 + k * 17))
        found = static_meshes(import_file(tmp, CONTENT + "/Boulders", "SM_Boulder_%d" % k))
        mesh = ([m for m in found if m.get_name() == "SM_Boulder_%d" % k] or found or [None])[0]
        if mesh:
            for i in range(len(mesh.get_editor_property("static_materials"))):
                mesh.set_material(i, mat)
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        meshes.append(mesh)
    return meshes


def place_boulders():
    """Boulders along the creeks and by the ponds (boulders.json, from the web version's derive-layers.js)."""
    if not exists("boulders.json"):
        log("No boulders (the web version's derive-layers.js makes boulders.json)")
        return
    stones = load("boulders.json")
    a = new_actor("OTG_Boulders")
    if not stones:
        return
    import tempfile
    mat = boulder_material()
    meshes = []
    for k in range(BOULDER_KINDS):
        tmp = os.path.join(tempfile.gettempdir(), "OTG_Boulder_%d.glb" % k)
        write_glb(tmp, *rock_mesh(101 + k * 17))
        found = static_meshes(import_file(tmp, CONTENT + "/Boulders", "SM_Boulder_%d" % k))
        mesh = ([m for m in found if m.get_name() == "SM_Boulder_%d" % k] or found or [None])[0]
        if mesh:
            for i in range(len(mesh.get_editor_property("static_materials"))):
                mesh.set_material(i, mat)
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        meshes.append(mesh)
    groups = {}
    for x, y, z, d, yaw, flat, kind in stones:
        s = d / 100.0
        groups.setdefault(kind % BOULDER_KINDS, []).append(xf(at(x, y, z), yaw, s, s, s * flat))
    n = 0
    for k, xfs in groups.items():
        if meshes[k]:
            add_instances(a, meshes[k], xfs, "Boulders_%d" % k, BOULDER_CULL_CM)
            n += len(xfs)
    log("Boulders: %d stones" % n)


# ------------------------------------------------------------------ tees and pins

def mark_holes():
    """A flat box on every tee and a flagstick on every pin, labelled 'Hole 3 Blue tee' etc."""
    holes = load("holes.json")
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    cyl = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    for old in actors.get_all_level_actors():
        if old.get_actor_label().startswith("OTG_Hole"):
            actors.destroy_actor(old)
    n = 0
    for h in holes:
        for kind, p in (h.get("tees") or {}).items():
            if not p:
                continue
            a = spawn_mesh(cube, at(p["x"], p["y"], p["z"] + 2))
            a.set_actor_scale3d(unreal.Vector(0.4, 0.4, 0.04))
            a.set_actor_label("OTG_Hole%d %s tee" % (h["number"], kind))
            a.tags = [unreal.Name("OTG_TeeMarker")]  # (the game hides these and puts out its own)
            n += 1
        for day, p in (h.get("pins") or {}).items():
            if not p:
                continue
            a = spawn_mesh(cyl, at(p["x"], p["y"], p["z"] + 115))
            a.set_actor_scale3d(unreal.Vector(0.03, 0.03, 2.3))
            a.set_actor_label("OTG_Hole%d %s pin" % (h["number"], day))
            a.tags = [unreal.Name("OTG_PinMarker")]
            n += 1
    log("Marked %d tees and pins on %d holes" % (n, len(holes)))


# ------------------------------------------------------------------ build

# Graphics memory for textures (MB). The Megascans trees and the course photo need more than
# Unreal's default ("TEXTURE STREAMING POOL OVER BUDGET": textures load blurry). Applied now and saved
# in the project's config, so it holds after a restart. Lower it (3000) on an 8 GB graphics card.
TEXTURE_POOL_MB = 4000


def set_texture_pool():
    unreal.SystemLibrary.execute_console_command(None, "r.Streaming.PoolSize %d" % TEXTURE_POOL_MB)
    try:
        ini = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_config_dir()), "DefaultEngine.ini")
        text = open(ini, encoding="utf-8").read() if os.path.exists(ini) else ""
        line = "r.Streaming.PoolSize=%d" % TEXTURE_POOL_MB
        if line in text:
            return
        import re
        text = re.sub(r"(?m)^r\.Streaming\.PoolSize=.*\n?", "", text)
        head = "[/Script/Engine.RendererSettings]"
        text = text.replace(head, head + "\n" + line, 1) if head in text else text.rstrip() + "\n\n" + head + "\n" + line + "\n"
        open(ini, "w", encoding="utf-8").write(text)
        log("Texture pool set to %d MB (saved in %s)" % (TEXTURE_POOL_MB, ini))
    except Exception:
        warn("Texture pool not saved to the config: " + traceback.format_exc().splitlines()[-1])


_TURF_PREVIEW_CODE = None


def turf_preview_material():
    """The course editor's Grass tab preview of a surface's grass as the game lays it, from a few steps up:
    its main grass (Tex) and up to two more mixed in (Tex2, Tex3, where the patch noise is over Mix2, Mix3 -
    2: none), read so it doesn't repeat - the ground material's own code (build_ground), drawn flat in the
    interface, as seen standing on it. Tiles: how high up, in metres; Pan moves over the ground (in 2.5 m tiles), its z the view's width over its height.
    Each grass over the main grass's average colour, as the game colours them all to the course's green"""
    if not _TURF_PREVIEW_CODE:
        raise RuntimeError("the ground material's grass code wasn't made")
    mat = new_material("M_TurfMixPreview")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    c = E(unreal.MaterialExpressionCustom, -300, 0)
    c.set_editor_property("code", _TURF_PREVIEW_CODE)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    names = ["Tex", "Tex2", "Tex3", "UV", "M2", "M3"]
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    turf = unreal.load_asset(CONTENT + "/Textures/T_rough_baked_color")
    for k, n in enumerate(("Tex", "Tex2", "Tex3")):
        t = E(unreal.MaterialExpressionTextureObjectParameter, -700, k * 120)
        t.set_editor_property("parameter_name", n)
        if turf:
            t.set_editor_property("texture", turf)
        t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        mel.connect_material_expressions(t, "", c, n)
    for k, n in enumerate(("Mix2", "Mix3")):
        m = E(unreal.MaterialExpressionScalarParameter, -700, 400 + k * 60)
        m.set_editor_property("parameter_name", n)
        m.set_editor_property("default_value", 2.0)
        mel.connect_material_expressions(m, "", c, "M" + n[-1])
    tiles = E(unreal.MaterialExpressionScalarParameter, -1100, 550)
    tiles.set_editor_property("parameter_name", "Tiles")
    tiles.set_editor_property("default_value", 1.6)
    pan = E(unreal.MaterialExpressionVectorParameter, -1100, 650)
    pan.set_editor_property("parameter_name", "Pan")
    pan.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    uv = E(unreal.MaterialExpressionCustom, -700, 600)
    # (the ground seen across, as standing on it: T metres up, looking 35 degrees down, 50 degrees wide - the
    # blades close by at the bottom, further off at the top, about 6 T away)
    uv.set_editor_property("code",
        "float2 s = float2((UV.x - 0.5) * max(P.z, 0.1), 0.5 - UV.y) * 2 * 0.466;\n"
        "float cp = 0.819, sp = 0.574;\n"
        "float3 d = float3(s.x, cp + s.y * sp, -sp + s.y * cp);\n"
        "float t = T / max(-d.z, 0.02);\n"
        "return d.xy * t / 2.5 + P.xy;")
    uv.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    ins = []
    for n in ("UV", "T", "P"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    uv.set_editor_property("inputs", ins)
    mel.connect_material_expressions(E(unreal.MaterialExpressionTextureCoordinate, -1100, 450), "", uv, "UV")
    mel.connect_material_expressions(tiles, "", uv, "T")
    mel.connect_material_expressions(pan, "", uv, "P")
    mel.connect_material_expressions(uv, "", c, "UV")
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def far_detail_sample(mat, uv, x, y):
    # Farcrest's seamless ridged normals (RG), fine grain (B) and broad patches (A).
    sample = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
    sample.set_editor_property("texture", unreal.load_asset("/Farcrest/Textures/T_FC_Detail"))
    sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    sample.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    mel.connect_material_expressions(uv, "", sample, "UVs")
    return sample


def coastal_nodes(mat):
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    wp = E(unreal.MaterialExpressionWorldPosition, -1800, 0)

    def custom(code, args, x, y, output=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
        node = E(unreal.MaterialExpressionCustom, x, y)
        node.set_editor_property("code", code)
        node.set_editor_property("output_type", output)
        inputs = []
        for name, _, _ in args:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", name)
            inputs.append(ci)
        node.set_editor_property("inputs", inputs)
        for name, src, pin in args:
            mel.connect_material_expressions(src, pin, node, name)
        return node

    return E, wp, custom


def surf_material():
    """Moving crests, impact and backwash on the strip built in OTGCoast.cpp."""
    mat = new_material("M_Surf")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    E, wp, custom = coastal_nodes(mat)
    tm = E(unreal.MaterialExpressionTime, -1800, 150)
    coast = E(unreal.MaterialExpressionTextureCoordinate, -1800, 300)
    bed = E(unreal.MaterialExpressionTextureCoordinate, -1800, 450)
    bed.set_editor_property("coordinate_index", 1)
    inputs = [("P", wp, ""), ("T", tm, ""), ("Coast", coast, ""), ("Bed", bed, "")]
    # The crest moves towards decreasing distance. Its arrival at zero
    # starts both the impact on a rock and a much slower sheet on sand.
    wave = """
float2 p = P.xy*.01;
float d = Coast.x, rock = saturate(Coast.y), h = max(0.,Bed.x);
float clock = T/7.6 + dot(p,float2(-.010,.008))
            + .115*sin(dot(p,float2(.077,.044))+.22*T)
            + .049*sin(dot(p,float2(-.14,.105))-.31*T) + .016*sin(.43*p.x+.17*p.y);
float energy = .68 + .20*sin(dot(p,float2(.087,-.045))-.37*T)
                   + .12*sin(.267*p.y+.136*p.x+.63*T);
float age = frac(clock+.065);
float impact = smoothstep(.0,.09,age)*(1.-smoothstep(.09,.32,age));
float uprush = 1.-pow(1.-saturate(age/.34),2.);
float wash = uprush*(1.-smoothstep(.34,.96,age));
// The wave slows as it shoals. A short steep front leaves a longer wake.
float phase = frac(clock + .074*max(d,0.)/(1.+.027*max(d,0.)) + .28)-.28;
float crest = smoothstep(-.095,.0,phase)*(1.-smoothstep(.0,.19,phase));
float swell = energy*crest*smoothstep(-.6,1.4,d)*(1.-smoothstep(6.,13.,d));
float hit = rock*impact*energy*(1.-smoothstep(0.,2.4,abs(d)));
"""
    motion = custom(wave + """
float lift = .47*swell + .76*hit + .055*wash*(1.-rock)*saturate(1.-abs(d)/6.);
return float3(0,0,100.*lift);
""", inputs, -850, -230)
    mel.connect_material_property(motion, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    # Two scales of drifting, sheared noise. Use height on vertical rock
    # so the wash breaks up there too.
    noise = []
    for i, expr in enumerate(("p/19. + float2(.016,-.025)*T",
                              "float2(.8*p.x+.6*p.y,.8*p.y-.6*p.x)/5.1 + float2(-.036,.051)*T")):
        uv = custom("float2 p=P.xy*.01+max(0.,Bed.x)*float2(.18,.47); return " + expr + ";",
                    [inputs[0], inputs[1], inputs[3]], -1470, 650+i*260, unreal.CustomMaterialOutputType.CMOT_FLOAT2)
        sample = far_detail_sample(mat, uv, -1140, 650+i*260)
        noise.append(("Fine" if i else "Broad", sample, "RGB"))
    colour = custom(wave + """
float n = Broad.b-.5, f = Fine.b-.5;
float churn = .7*n+.42*f + .23*(Fine.r+Broad.g-1.);
float lacing = smoothstep(.04,.19,abs(churn));
float spray = hit*saturate(.60+2.3*churn);
float offshore = smoothstep(-.2,1.,d)*(1.-smoothstep(6.,12.,d));
float arrival = phase + n*.098 + f*.044;
float breaker = smoothstep(-.035,.006,arrival)*(1.-smoothstep(.006,.21,arrival));
float froth = breaker*offshore*smoothstep(.37,.94,energy + .87*n);
// The advancing tongue reaches further over a gentle beach. Its upper
// edge thins on the return, leaving scattered bubbles on the wet sand.
float rise = lerp(.53*wash,1.85*impact+.48*wash,rock)*energy;
float reach = lerp(7.6*wash,1.4*impact+1.15*wash,rock)*energy;
float edge = min(d+reach, (rise-h)*lerp(10.,2.,rock)) + n*.83 + f*.37;
float sheet = smoothstep(-.20,.14,edge)*(1.-smoothstep(.1,1.5,d));
float lip = (1.-smoothstep(.09,1.02,abs(edge)))*smoothstep(.01,.12,age)*(1.-smoothstep(.4,.94,age));
float spent = (1.-smoothstep(.8,5.8,d))*smoothstep(-.3,.4,d);
float trail = smoothstep(.02,.21,age)*(1.-smoothstep(.21,.85,age));
float suds = spent*(.06+.54*trail+.33*impact)*(.29+.68*lacing);
float beach = (1.-rock)*sheet;
// A thin darker film persists just behind the receding edge of the
// swash. Fade it before the next wave and keep it off the high beach.
float wet = (1.-rock)*smoothstep(-2.6,.15,edge)*(1.-smoothstep(-.5,.4,d))
          * smoothstep(.28,.50,age)*(1.-smoothstep(.72,1.,age))*(1.-smoothstep(.29,.56,h));
float foam = saturate(froth*(.65+.83*churn) + suds + spray
           + beach*(.22*lip+.15*lacing+.06*wash)
           + sheet*(lip*.52 + (.055+.36*lacing)*(.51+.49*wash+.6*churn)));
float film = max(.21*wet,sheet*(.12+.14*wash)+beach*.075) + .14*swell*offshore;
float3 water = lerp(float3(.008,.043,.053),float3(.037,.125,.131),swell);
float3 white = float3(.27,.34,.34)*(.81+.65*f+.53*n);
float3 rgb = lerp(water,white,smoothstep(.12,.76,foam));
return float4(rgb,min(.86,foam*.88+film)*(1.-smoothstep(2.1,2.7,h)));
""", inputs + noise, -630, 420, unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    for channels, prop, y in (("rgb", unreal.MaterialProperty.MP_BASE_COLOR, 200),
                              ("a", unreal.MaterialProperty.MP_OPACITY, 420)):
        part = E(unreal.MaterialExpressionComponentMask, -300, y)
        for ch in "rgba":
            part.set_editor_property(ch, ch in channels)
        mel.connect_material_expressions(colour, "", part, "")
        mel.connect_material_property(part, "", prop)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def hill_rock_material(coast=False):
    """Triplanar stone with soil on hills or a wet sand transition on the coast."""
    mat = new_material("M_Coast" if coast else "M_HillRock")
    mat.set_editor_property("tangent_space_normal", False)
    E, wp, custom = coastal_nodes(mat)
    normal = E(unreal.MaterialExpressionVertexNormalWS, -1800, 200)
    mask = E(unreal.MaterialExpressionTextureCoordinate, -1800, 400)

    def coords(expr, y):
        return custom("return " + expr + ";", [("WP", wp, "")], -1480, y,
                      unreal.CustomMaterialOutputType.CMOT_FLOAT2)

    # Two scales of ridges plus the existing stone photo projected from three
    # sides. The projection keeps texture on the steepest faces and ledge lips.
    broad = far_detail_sample(mat, coords("WP.xy / 15600.", 0), -1150, 0)
    fine = far_detail_sample(mat, coords("float2(.8*WP.x+.6*WP.y,.8*WP.y-.6*WP.x)/3300.", 260), -1150, 260)
    stone = unreal.load_asset(CONTENT + "/Textures/T_rock_color")
    args = [("WP", wp, ""), ("N", normal, ""), ("Mask", mask, ""),
            ("Large", broad, "RGB"), ("Small", fine, "RGB")]
    samples = []
    for i, axes in enumerate(("yz", "xz", "xy")):
        y = 520 + 260*i
        sample = E(unreal.MaterialExpressionTextureSample, -1150, y)
        sample.set_editor_property("texture", stone)
        sample.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        mel.connect_material_expressions(coords("WP." + axes + " / 1650.", y), "", sample, "UVs")
        samples.append(("Tex" + "XYZ"[i], sample, "RGB"))

    rock = """
float3 w = N*N;
w *= w;
float3 tex = (w.x*TexX + w.y*TexY + w.z*TexZ) / max(.01,w.x+w.y+w.z);
float grain = clamp(dot(tex,float3(.3,.59,.11)) / .075, .32, 1.9);
float ridge = Large.b - .5;
float chips = Small.b - .5;
// Dark broken seams along the tilted rock beds, fading below pixel size.
float bed = dot(WP,float3(.15,-.08,1))*.01;
float layer = bed*.36 + 1.65*ridge + .46*chips;
float seam = 1-smoothstep(.025,.19,abs(frac(layer)-.5));
seam *= 1-smoothstep(.15,.54,fwidth(layer));
float tone = saturate(.20 + .46*Mask.x + .80*ridge + .5*chips);
"""
    if coast:
        height = E(unreal.MaterialExpressionTextureCoordinate, -1800, 660)
        height.set_editor_property("coordinate_index", 1)
        sand = E(unreal.MaterialExpressionTextureSample, -1150, 1400)
        sand.set_editor_property("texture", unreal.load_asset(CONTENT + "/Textures/T_sand_color"))
        mel.connect_material_expressions(coords("WP.xy / 350.", 1400), "", sand, "UVs")
        samples.extend([("HeightM", height, ""), ("Sand", sand, "RGB")])
        rock += """
// The tide leaves a dark apron under pale, weathered ledges. UV1.x is
// height above still water, independent of the course's world origin.
float wet = 1-smoothstep(.18,1.55,HeightM.x + .42*chips + .34*ridge);
float3 cliff = lerp(float3(.025,.021,.016),float3(.176,.139,.106),tone);
// Let bedding disappear in the fractured portions of the face.
cliff *= (.31 + .69*grain) * (1-.19*seam*smoothstep(-.2,.2,ridge)) * (1-.56*wet);
float grit = clamp(dot(Sand,float3(.3,.59,.11)) / .42, .55, 1.45);
float3 beach = lerp(float3(.30,.249,.18),float3(.121,.096,.074),wet);
beach *= .74 + .26*grit + .10*chips + .11*ridge;
float cover = smoothstep(.26,.75,Mask.y + .48*chips + .15*(grain-1));
return lerp(cliff,beach,cover);
"""
    else:
        rock += """
float3 cliff = lerp(float3(.010,.012,.011),float3(.069,.071,.064),tone);
cliff *= (.49 + .51*grain) * (1-.43*seam);
float soil = smoothstep(.22,.78,Mask.y + .56*chips + .18*(grain-1));
float3 earth = lerp(float3(.029,.021,.013),float3(.089,.059,.030),
                    saturate(.43 + ridge + chips + .24*(grain-1)));
return lerp(cliff,earth,soil);
"""
    colour = custom(rock, args + samples, -540, 0)
    regional_stone(mat, colour)
    # On steep coastal walls the survey triangles can be several metres
    # tall. Use the continuous slope normal and keep the stone's fine relief.
    base_normal = "float3 base = normalize(N);" if coast else """
float3 face = cross(ddx(WP),ddy(WP));
face *= (face.z < 0 ? -1 : 1) * rsqrt(max(dot(face,face),1.e-10));
float3 base = normalize(lerp(N,face,.42-.32*Mask.y));
"""
    bump = custom(base_normal + """
float2 f = 2*Small.rg-1;
float2 relief = .49*(2*Large.rg-1) + .31*float2(.8*f.x-.6*f.y,.6*f.x+.8*f.y);
float3 offset = float3(relief,0) * (1-.67*Mask.y);
return normalize(base + offset - dot(offset,base)*base);
""", args, -540, 420)
    mel.connect_material_property(bump, "", unreal.MaterialProperty.MP_NORMAL)
    for prop, value, y in ((unreal.MaterialProperty.MP_ROUGHNESS, .96, 740),
                           (unreal.MaterialProperty.MP_SPECULAR, .12, 860)):
        node = E(unreal.MaterialExpressionConstant, -500, y)
        node.set_editor_property("r", value)
        mel.connect_material_property(node, "", prop)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def mountain_light(mat, wp, cam):
    """Shared by mountain ground and the trees rooted on it."""
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def expression(code, kind, args, x, y):
        node = E(unreal.MaterialExpressionCustom, x, y)
        node.set_editor_property("code", code)
        node.set_editor_property("output_type", kind)
        inputs = []
        for name, _, _ in args:
            arg = unreal.CustomInput()
            arg.set_editor_property("input_name", name)
            inputs.append(arg)
        node.set_editor_property("inputs", inputs)
        for name, source, pin in args:
            mel.connect_material_expressions(source, pin, node, name)
        return node

    centre = E(unreal.MaterialExpressionVectorParameter, -2550, -2000)
    centre.set_editor_property("parameter_name", "TerrainOriginM")
    scale = E(unreal.MaterialExpressionScalarParameter, -2550, -1810)
    scale.set_editor_property("parameter_name", "HorizonScale")
    scale.set_editor_property("default_value", 0.)
    # Invert the survey's quadratic spacing, with the outermost survey
    # points at texel centres. The survey may be wider than the last photo.
    coord = expression("""
float2 q = WP.xy * .01 - Origin.xy;
return .5 + .5 * sign(q) * sqrt(abs(q)) * Scale;
""", unreal.CustomMaterialOutputType.CMOT_FLOAT2,
                       [("WP", wp, ""), ("Origin", centre, ""), ("Scale", scale, "")], -2150, -1750)
    sun = E(unreal.MaterialExpressionSkyAtmosphereLightDirection, -1680, -1170)
    normal = E(unreal.MaterialExpressionVertexNormalWS, -1680, -1050)
    over = weather_param(mat, "Overcast", -1680, -2250)
    args = [("WP", wp, ""), ("CP", cam, ""), ("Origin", centre, ""), ("Scale", scale, ""),
            ("Sun", sun, ""), ("N", normal, ""), ("Over", over, "")]
    for i, name in enumerate(("Axes", "Diagonals")):
        tex = param_sample(mat, "Horizon" + name, coord, -1680, -1930 + i*340,
                           unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        tex.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
        args.extend([(name, tex, "RGB"), (name + "A", tex, "A")])
    lighting = expression("""
// Slopes towards E,S,W,N and SE,SW,NW,NE. Project the horizontal
// light vector onto the two compass bearings flanking the sun.
float4 a = 2*float4(Axes, AxesA);
float4 b = 2*float4(Diagonals, DiagonalsA);
float4 v = max(0, float4(Sun.xy,-Sun.xy));
float4 diagonal = min(v,v.yzwx);
float4 axial = v - diagonal - diagonal.wxyz;
float skyline = dot(a,axial) + 1.414214*dot(b,diagonal);
float daylight = smoothstep(.01,.17,Sun.z)*(1-.92*Over);
float shade = smoothstep(-.08,.13,skyline-Sun.z)*daylight;
// High ground on opposing sides blocks skylight even under cloud.
float shelter = dot(min(a.xy,a.zw)+min(b.xy,b.zw),float2(.25,.25));
float hollow = smoothstep(.015,.31,shelter);
float light = (1-.23*hollow)*(1-.49*shade);
float glint = smoothstep(.24,.93,dot(normalize(N),Sun))*daylight*(1-shade);
// Keep a thin veil in low valleys. High ridges see less of the dense
// lower air. Unreal's atmosphere and weather fog still act on both.
float d = length(WP-CP)*.01;
float low = 1-smoothstep(60,1050,WP.z*.01-Origin.z);
float mist = smoothstep(500,6300,d)*(.005 + .015*low + .009*hollow);
mist += smoothstep(4000,37000,d)*lerp(.43,.66,low);
float warm = daylight*(1-smoothstep(.10,.59,Sun.z));
// The air between hills picks up low sun. Shelter keeps valley wisps
// below the exposed skyline, especially when looking toward the light.
float forward = saturate(dot(normalize(WP-CP),Sun));
float pool = smoothstep(440,4100,d)*low*hollow;
float veil = .6+.4*sin(dot(WP.xy,float2(.000033,.000061)) + WP.z*.00012);
mist += pool*(.026+.074*warm)*veil + warm*.062*pow(forward,8)*smoothstep(650,8500,d);
glint *= 1+.55*warm;
return Scale > 0 ? float4(light,glint,mist*(1+.28*Over),warm) : float4(1,0,0,0);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT4, args, -1150, -1690)
    return lighting, scale, centre


FAR_ROCK_MEAN = 0.0899   # T_rock_color's average brightness (linear)


def far_land_material():
    """The land round the course out to 40 km (OTGRuntimeCourse.cpp's BuildRealFarLand): its satellite
    photos, up to three squares round the course, each sharper over less ground (Photo0 the nearest).
    World coordinates run over the widest (Photo2); Zoom0 and Zoom1 say how much bigger it is than the
    other two. Each spot takes the sharpest photo covering it, fading into the next one out over the
    outer band of its square to soften changes in exposure and resolution."""
    mat = new_material("M_FarLand")
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def scalar(name, v, x, y):
        p = E(unreal.MaterialExpressionScalarParameter, x, y)
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", v)
        return p

    def custom(code, out_type, inputs, x, y):
        c = E(unreal.MaterialExpressionCustom, x, y)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out_type)
        ins = []
        for n in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        return c

    # At 80 km across, half-precision mesh UVs can miss the actual hillside by
    # tens of metres. Project in metres and keep UV0 for valley and shore masks.
    wp = E(unreal.MaterialExpressionWorldPosition, -2150, 0)
    centre = E(unreal.MaterialExpressionVectorParameter, -2150, 200)
    centre.set_editor_property("parameter_name", "PhotoCentreM")
    uv = custom("return 0.5 + (WP.xy * 0.01 - Centre.xy) / Width;",
                unreal.CustomMaterialOutputType.CMOT_FLOAT2, ["WP", "Centre", "Width"], -1650, 0)
    mel.connect_material_expressions(wp, "", uv, "WP")
    mel.connect_material_expressions(centre, "", uv, "Centre")
    mel.connect_material_expressions(scalar("PhotoWidthM", 80000.0, -2150, 350), "", uv, "Width")
    zooms = [scalar("Zoom0", 1.0, -1400, 200), scalar("Zoom1", 1.0, -1400, 300)]
    uvs = []
    for k, z in enumerate(zooms):
        c = custom("return (UV - 0.5) * Z + 0.5;", unreal.CustomMaterialOutputType.CMOT_FLOAT2, ["UV", "Z"], -1150, 200 + k * 150)
        mel.connect_material_expressions(uv, "", c, "UV")
        mel.connect_material_expressions(z, "", c, "Z")
        uvs.append(c)
    uvs.append(uv)
    # Use the very same footprint and crossfade for the image and its
    # woodland, meadow and bare ground weights (OTGCourseFarLand.cpp).
    def layers(prefix, sampler, y, mips=None):
        result = custom("""
float e0 = max(abs(U0.x - 0.5), abs(U0.y - 0.5));
float e1 = max(abs(U1.x - 0.5), abs(U1.y - 0.5));
float3 c = lerp(C2, C1, 1 - smoothstep(0.41, 0.5, e1));
return lerp(c, C0, 1 - smoothstep(0.41, 0.5, e0));
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["C0", "C1", "C2", "U0", "U1"], -500, y)
        for k, u in enumerate(uvs):
            s = param_sample(mat, prefix + str(k), u, -850, y + k * 300, sampler)
            if mips:
                s.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_LEVEL)
                s.set_editor_property("const_mip_value", mips[k])
            s.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
            mel.connect_material_expressions(s, "RGB", result, "C%d" % k)
        for k in range(2):
            mel.connect_material_expressions(uvs[k], "", result, "U%d" % k)
        return result

    blend = layers("Photo", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 0)
    # Reuse the photo pyramids for a broad exposure reference (roughly
    # 200-300 m across on the standard 12, 32 and 80 km exports).
    neighbourhood = layers("Photo", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -3050, (6, 4, 3))
    ground_cover = layers("LandCover", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -950)
    sites = param_sample(mat, "LandUse", uvs[0], -1720, 3800, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    sites.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
    # Different rotations and scales keep the small pattern from repeating over
    # the face of a mountain. Texture mips filter out detail below a pixel.
    fine_uv = custom("return WP.xy / 15400.0;", unreal.CustomMaterialOutputType.CMOT_FLOAT2,
                     ["WP"], -1650, 950)
    broad_uv = custom("return float2(dot(WP.xy, float2(.8,.6)), dot(WP.xy, float2(-.6,.8))) / 108000.0;",
                      unreal.CustomMaterialOutputType.CMOT_FLOAT2, ["WP"], -1650, 1200)
    for coord in (fine_uv, broad_uv):
        mel.connect_material_expressions(wp, "", coord, "WP")
    fine = far_detail_sample(mat, fine_uv, -1350, 950)
    broad = far_detail_sample(mat, broad_uv, -1350, 1250)
    cliff_uv = custom("return float2(dot(WP.xy,float2(.6,-.8)),dot(WP.xy,float2(.8,.6))) / 42500.;",
                      unreal.CustomMaterialOutputType.CMOT_FLOAT2, ["WP"], -1650, 2650)
    mel.connect_material_expressions(wp, "", cliff_uv, "WP")
    cliff = far_detail_sample(mat, cliff_uv, -1350, 2650)
    # BuildWoodland paints the crowns' shade over a 12 km square about the
    # course. Independent of the number and resolution of satellite layers.
    cover_uv = custom("return 0.5 + (WP.xy * .01 - Centre.xy) / 12000.0;",
                      unreal.CustomMaterialOutputType.CMOT_FLOAT2, ["WP", "Centre"], -1650, 2300)
    mel.connect_material_expressions(wp, "", cover_uv, "WP")
    mel.connect_material_expressions(centre, "", cover_uv, "Centre")
    cover = param_sample(mat, "Canopy", cover_uv, -1350, 2300, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    cover.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
    cam = E(unreal.MaterialExpressionCameraPositionWS, -1350, 1600)
    terrain = E(unreal.MaterialExpressionTextureCoordinate, -1350, 1750)
    normal = E(unreal.MaterialExpressionVertexNormalWS, -1350, 1900)
    detail = scalar("Detail", 1.0, -1350, 2050)

    def part(node, mask, x, y):
        m = E(unreal.MaterialExpressionComponentMask, x, y)
        for channel in "rgba":
            m.set_editor_property(channel, channel in mask.lower())
        mel.connect_material_expressions(node, "", m, "")
        return m

    # A pattern laid on from above is drawn out into long smears down a cliff. On steep ground the
    # detail is projected from the two sides instead, its relief turned into the mesh's tangents.
    detail_map = E(unreal.MaterialExpressionTextureObject, -1700, 3150)
    detail_map.set_editor_property("texture", unreal.load_asset("/Farcrest/Textures/T_FC_Detail"))
    detail_map.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    def upright(flat, tile, y):
        node = custom("""
float3 n = normalize(N);
float steep = smoothstep(.40,.68,length(n.xy));
float3 p = WP / Tile;
float3 dx = ddx(p), dy = ddy(p);
float4 result = float4(Flat,FlatA);
[branch] if (steep > 0) {
    float2 w = pow(abs(n.xy),3);
    w /= max(w.x+w.y,.0001);
    float4 a = Tex.SampleGrad(Material.Wrap_WorldGroupSettings,p.yz,dx.yz,dy.yz);
    float4 b = Tex.SampleGrad(Material.Wrap_WorldGroupSettings,p.xz+.37,dx.xz,dy.xz);
    // Averaging the two sides flattens the pattern: give the contrast back.
    float4 side = a*w.x + b*w.y;
    side.ba = saturate(.5+(side.ba-.5)*rsqrt(dot(w,w)));
    float2 ra = 2*a.rg-1, rb = 2*b.rg-1;
    float3 relief = float3(0,ra.x,ra.y)*w.x + float3(rb.x,0,rb.y)*w.y;
    float3 t = normalize(float3(1,0,0)-n*n.x), u = normalize(cross(n,t));
    side.rg = .5+.5*float2(dot(relief,t),dot(relief,u));
    result = lerp(result,side,steep);
}
return result;
""", unreal.CustomMaterialOutputType.CMOT_FLOAT4, ["Flat", "FlatA", "WP", "N", "Tex", "Tile"], -1100, y)
        size = E(unreal.MaterialExpressionConstant, -1300, y + 120)
        size.set_editor_property("r", tile)
        for expr, out, name in ((flat, "RGB", "Flat"), (flat, "A", "FlatA"), (wp, "", "WP"), (normal, "", "N"),
                                (detail_map, "", "Tex"), (size, "", "Tile")):
            mel.connect_material_expressions(expr, out, node, name)
        return {k: part(node, k, -900, y + i * 60) for i, k in enumerate(("RGB", "B", "A"))}

    fine3, broad3, cliff3 = upright(fine, 15400., 3200), upright(broad, 108000., 3450), upright(cliff, 42500., 3700)
    # Weathered rock at two sizes, from above or the sides by the slope: 1 on average (R). G: the
    # tilted beds, drawn out along them; B: the gullies, drawn out down the face (both 0 to 1).
    rock_map = E(unreal.MaterialExpressionTextureObject, -1700, 3350)
    rock_map.set_editor_property("texture", unreal.load_asset(CONTENT + "/Textures/T_rock_color"))
    rock_map.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    rock_tex = custom("""
float3 n = normalize(N);
float3 w = pow(abs(n),4);
w /= w.x+w.y+w.z;
float3 dx = ddx(WP), dy = ddy(WP);
float2 size = float2(1./26300.,1./5900.);
float2 sum = 0;
[unroll] for (int i = 0; i < 2; i++) {
    float k = size[i];
    float3 p = WP*k + .31*i;
    float3 x = dx*k, y = dy*k;
    [branch] if (w.x > .04) sum[i] += w.x*dot(Tex.SampleGrad(Material.Wrap_WorldGroupSettings,p.yz,x.yz,y.yz).rgb,float3(.3,.59,.11));
    [branch] if (w.y > .04) sum[i] += w.y*dot(Tex.SampleGrad(Material.Wrap_WorldGroupSettings,p.xz,x.xz,y.xz).rgb,float3(.3,.59,.11));
    [branch] if (w.z > .04) sum[i] += w.z*dot(Tex.SampleGrad(Material.Wrap_WorldGroupSettings,p.xy,x.xy,y.xy).rgb,float3(.3,.59,.11));
}
sum /= max(dot(w,step(.04,w)),.01)*ROCK_MEAN;
float rock = clamp(pow(max(sum.x,.01),1.2)*pow(max(sum.y,.01),.7),.35,2.1);
float2 cuts = .5;
[branch] if (n.z < .97) {
    float2 side = pow(abs(n.xy),3);
    side /= max(side.x+side.y,.0001);
    float3 q = float3(WP.xy, WP.z+dot(WP.xy,float2(.27,-.19)));
    float3 qx = ddx(q), qy = ddy(q);
    float2 along = float2(1./310000.,1./27000.), down = float2(1./36000.,1./290000.);
    float4 a = 0, b = 0;
    [branch] if (side.x > .05) {
        a += side.x*Fold.SampleGrad(Material.Wrap_WorldGroupSettings,q.yz*along,qx.yz*along,qy.yz*along);
        b += side.x*Fold.SampleGrad(Material.Wrap_WorldGroupSettings,q.yz*down,qx.yz*down,qy.yz*down);
    }
    [branch] if (side.y > .05) {
        a += side.y*Fold.SampleGrad(Material.Wrap_WorldGroupSettings,q.xz*along+.21,qx.xz*along,qy.xz*along);
        b += side.y*Fold.SampleGrad(Material.Wrap_WorldGroupSettings,q.xz*down+.43,qx.xz*down,qy.xz*down);
    }
    float whole = 1./max(dot(side,step(.05,side)),.01);
    float2 raw = float2(.6*a.b+.4*a.a,.6*b.b+.4*b.a)*whole;
    cuts = lerp(.5,saturate(.5+1.7*(raw-.5)),smoothstep(.24,.50,length(n.xy)));
}
return float3(rock,cuts);
""".replace("ROCK_MEAN", "%.4f" % FAR_ROCK_MEAN), unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["WP", "N", "Tex", "Fold"], -1100, 3950)
    for expr, name in ((wp, "WP"), (normal, "N"), (rock_map, "Tex"), (detail_map, "Fold")):
        mel.connect_material_expressions(expr, "", rock_tex, name)
    # Rock in the mountain's own shade is lit by the sky alone and comes out blue in the photo, the
    # colour of water. On a slope it's stone: its brightness kept, the cast taken off (A: how much).
    unshaded = custom("""
// (and high over the course, level or not: a saddle in the shade is no lake)
float steep = max(smoothstep(.14,.32,length(normalize(N).xy)),smoothstep(180,420,WP.z*.01-Origin.z));
float blue = smoothstep(.03,.17,(C.b-C.r)/max(C.g,.02));
// (leaves and grass give back little blue; stone in the shade as much as green)
float leafy = 1-smoothstep(.46,.68,C.b/max(C.g,.012));
float shaded = Enable*steep*blue*(1-leafy);
return float4(lerp(C,dot(C,float3(.3,.59,.11))*float3(.76,.73,.68),shaded),shaded);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT4, ["C", "N", "Enable", "WP", "Origin"], -420, 60)
    for expr, name in ((blend, "C"), (normal, "N"), (detail, "Enable"), (wp, "WP"), (centre, "Origin")):
        mel.connect_material_expressions(expr, "", unshaded, name)
    ground_photo, shaded = part(unshaded, "RGB", -380, 160), part(unshaded, "A", -380, 220)
    # Evaluate water and built-up ground before the photo is graded.
    # Low, level ground and colour must agree. The central map fades at
    # the photo boundary and the wider photos still contribute waterways.
    land_use = custom("""
float grade = length(normalize(N).xy);
float rise = WP.z*.01-Origin.z;
float e = max(abs(UV.x-.5),abs(UV.y-.5));
float local = Ready*(1-smoothstep(.435,.5,e));
float dryland = Enable*Mask.y*smoothstep(125,480,length(WP-CP)*.01);
float low = 1-smoothstep(220,450,rise);
float level = 1-smoothstep(.065,.24,grade);
float blue = smoothstep(.015,.097,C.b-C.r)*smoothstep(.012,.09,C.g-C.r)
           * smoothstep(.23,.56,C.b/max(C.g,.01))*(1-smoothstep(.42,.75,C.r));
float water = max(blue*.93,Site.r*local)*level*(1-smoothstep(180,420,rise));
float road = smoothstep(.035,.56,Site.g)*local*low*(1-smoothstep(.12,.35,grade));
float town = Site.b*local*low*level;
return float4(water,road,town,Shadow*local)*dryland;
""", unreal.CustomMaterialOutputType.CMOT_FLOAT4,
                      ["Site", "Shadow", "Ready", "UV", "WP", "CP", "N", "C", "Mask", "Enable", "Origin"], -750, 3790)
    for expr, out, name in ((sites, "RGB", "Site"), (sites, "A", "Shadow"),
                            (scalar("HasSites", 0., -1580, 4120), "", "Ready"), (uvs[0], "", "UV"),
                            (wp, "", "WP"), (cam, "", "CP"), (normal, "", "N"), (blend, "", "C"),
                            (terrain, "", "Mask"), (detail, "", "Enable"), (centre, "", "Origin")):
        mel.connect_material_expressions(expr, out, land_use, name)
    haze_col = E(unreal.MaterialExpressionVectorParameter, -700, 2100)
    haze_col.set_editor_property("parameter_name", "Haze")
    haze_col.set_editor_property("default_value", unreal.LinearColor(0.32, 0.38, 0.46, 1))
    light, horizon_scale, _ = mountain_light(mat, wp, cam)
    # Use the ungraded photograph for all terrain and snow decisions.
    masks = custom("""
float d = length(WP - CP) * .01;
float green = smoothstep(.055,.41,(C.g-max(C.r,C.b))/max(C.g,.012));
float grade = length(normalize(N).xy);
// (water lies level: a blue slope is something else)
float water = smoothstep(.24,.51,C.b/max(.008,C.g)) * smoothstep(.012,.09,C.b-C.r) * (1-smoothstep(.08,.24,grade));
float trees = green * (1-smoothstep(.075,.31,C.g));
float3 local = float3(trees,green-trees,1-green);
float3 cover = lerp(local,Map,.79*Ready*(1-Shaded));
float bare = cover.b * (1-.65*green);
float rugged = grade + .17*(Patch-.5) + .14*(Grain-.5);
// Clipped highlights lose the colour cue. Preserve light snow while
// carrying the rough underlying face through it on steep terrain.
float bright = smoothstep(.51,.84,min(C.r,min(C.g,C.b)));
float rock = max(smoothstep(.20,.59,rugged)*smoothstep(.10,.82,bare),
                 bright*smoothstep(.29,.64,rugged)*.93);
float wood = saturate(cover.r*1.10) * (1-rock);
float grass = saturate(cover.g) * (1-rock);
float land = saturate(wood + grass + rock + .9*bare*smoothstep(.09,.31,grade));
// A slope is never left to the bare photo, stretched as it is down the hill.
float hill = smoothstep(.20,.40,grade);
land = max(land,hill);
float near = max(smoothstep(160,850,d),hill*smoothstep(40,190,d));
float amount = Enable * Mask.y * near * land * (1-water);
return float4(wood,rock,amount,grass);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT4,
                   ["WP", "CP", "C", "N", "Patch", "Grain", "Mask", "Enable", "Map", "Ready", "Shaded"], -750, 1150)
    mel.connect_material_expressions(shaded, "", masks, "Shaded")
    mel.connect_material_expressions(ground_cover, "", masks, "Map")
    has_cover = scalar("HasLandCover", 0., -990, 910)
    mel.connect_material_expressions(has_cover, "", masks, "Ready")
    for expr, out, name in ((wp, "", "WP"), (cam, "", "CP"), (ground_photo, "", "C"), (normal, "", "N"),
                            (broad3["A"], "", "Patch"), (fine3["B"], "", "Grain"), (terrain, "", "Mask"), (detail, "", "Enable")):
        mel.connect_material_expressions(expr, out, masks, name)
    # UV1.x rises through the elevation band identified by SummitSnow. The
    # local photo must also support snow, even on the tallest peaks.
    summit = E(unreal.MaterialExpressionTextureCoordinate, -1350, 3000)
    summit.set_editor_property("coordinate_index", 1)
    snow = custom("""
float bright = smoothstep(.26,.82,min(C.r,min(C.g,C.b)));
float cool = 1 - smoothstep(.13,.52,C.r-C.b);
float photo = bright * (.27+.73*cool);
float high = High.x;
float grade = length(normalize(N).xy);
float hold = 1 - smoothstep(.43,.88,grade);
float fold = Patch-.5;
float ledge = Cliff-.5;
float drift = .40*fold + .31*ledge + .17*(Grain-.5) + .24*Mask.x;
float accumulation = .56*high + .39*photo + .28*hold + drift;
float depth = smoothstep(.54,.86,accumulation) * smoothstep(.03,.39,high);
float scrub = saturate(1 - 1.7*(Cover.r+Cover.g));
return Enable * Ready * Mask.y * scrub * smoothstep(.02,.36,photo) * depth;
""", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  ["C", "N", "High", "Mask", "Cover", "Enable", "Ready", "Patch", "Cliff", "Grain"], -740, 2780)
    for expr, out, name in ((ground_photo, "", "C"), (normal, "", "N"), (summit, "", "High"), (terrain, "", "Mask"),
                            (ground_cover, "", "Cover"), (detail, "", "Enable"), (has_cover, "", "Ready"), (broad3["A"], "", "Patch"),
                            (cliff3["B"], "", "Cliff"), (fine3["B"], "", "Grain")):
        mel.connect_material_expressions(expr, out, snow, name)
    mul = custom("""
float d = length(WP - CP) * .01;
float3 c = C * B;
float g = dot(c, float3(.3,.59,.11));
c = lerp(g.xxx, c, S);
// Compress baked lighting, especially on bright valley floors. The broad
// reference eases exposure differences across the source mosaic. Keep
// some local contrast so roads, fields and tree lines remain legible.
float slope = length(normalize(Normal).xy);
float water = smoothstep(.24,.51,C.b/max(.008,C.g)) * smoothstep(.012,.09,C.b-C.r) * (1-smoothstep(.08,.24,slope));
float dry = Enable * Mask.y * (1-water) * smoothstep(90,560,d);
float avg = dot(Mean,float3(.30,.59,.11))*B;
float gain = clamp(sqrt(.11/(.025+avg)),.60,1.46);
float luma = g*gain;
float toneMapped = .009 + .205*luma/(.155+luma);
float3 balanced = (c+.008) * (toneMapped/(g+.008));
float vegetation = saturate(M.x+M.w);
float yellow = smoothstep(.16,.64,(g-c.b)/max(g,.01));
float3 muted = toneMapped * lerp(float3(1.02,1,.95),float3(.88,1.11,.65),vegetation);
balanced = lerp(balanced,muted,.21+.34*yellow);
c = lerp(c,balanced,dry*(1-.44*M.y));
float grain = Fine.b - .5;
float patch = Patch - .5;
float broken = grain * .58 + (Broad.b - .5) * .62 + patch * .36;
float3 meadow = lerp(c, float3(.085,.111,.043)*(.78+.58*Clump), (.62+.33*smoothstep(.2,.4,slope))*M.w);
float3 canopy = lerp(float3(.010,.021,.009), float3(.056,.085,.027), saturate(.38 + 1.4*broken));
// Continue the stand colours beyond the last trees. Reuse the
// existing terrain detail at two scales; preserve the satellite clearings.
float grove = saturate(.34 + .46*Forest.y + 1.25*patch + .83*(Cliff.b-.5));
float alpine = Forest.z > 0 ? smoothstep(Forest.z-325,Forest.z+35,WP.z*.01+86*patch) : 0;
float3 tint = lerp(float3(.63,.80,1.09),float3(1.29,1.13,.76),grove*(1-.55*alpine));
canopy *= lerp(1,tint,Forest.x);
float3 scrub = lerp(float3(.041,.045,.028),float3(.078,.073,.052),saturate(.48+broken));
// At long range the photo carries the unbroken parts of the canopy.
// Follow its woodland confidence even on a level valley floor.
float distant = smoothstep(2650,6600,d) * smoothstep(.42,.93,M.x) * (1-alpine);
float3 wood = lerp(lerp(c,canopy,.74+.20*distant),scrub,.74*alpine);
float3 field = lerp(meadow,wood,M.x);
// Sunlit saplings, straw and exposed soil in the transition to grass.
float edge = smoothstep(.05,.38,M.x)*(1-smoothstep(.47,.89,M.x))*(1-M.y);
float3 verge = lerp(float3(.064,.046,.025),float3(.077,.108,.036),smoothstep(.20,.72,Clump+broken));
field = lerp(field,verge*(.88+.41*broken),.64*edge);
// From a steep camera, the floor between crowns becomes visible.
float overhead = smoothstep(.18,.65,(CP.z-WP.z)/max(1,length(CP-WP)));
float tuft = smoothstep(-.22,.25,grain+.32*patch+.23*(Clump-.5));
field = lerp(field,canopy*(.41+.86*tuft),overhead*M.x*.62*(1-alpine));
// Close the gaps below overlapping crowns. Open meadows retain the aerial colour.
float shade = max(saturate(Cover * (1.12 + .6*grain)) * M.x, distant * (.61+.22*broken));
field = lerp(field, canopy * .60, shade);
// At a distance only the broad masses of litter, shade and moss resolve.
// Keep the same crown footprint as the trees above, leaving meadows open.
float floorWeight = Understory * shade * (1-M.y);
float moss = smoothstep(.32,.73,Clump + .27*Mask.x + .16*patch);
float3 duff = lerp(float3(.033,.019,.009),float3(.022,.038,.012),moss);
field = lerp(field,duff * clamp(.78 + .8*broken,.44,1.15),.61*floorWeight);
// Broken beds of rock follow elevation, tilted across the face. Fade their
// fine bands when several metres of elevation fall within a single pixel.
float bed = dot(WP,float3(.15,-.08,1))*.01;
float fracture = Cliff.b - .5;
float layer = bed/51. + 1.94*patch + .87*fracture + .26*grain;
float seam = (1-smoothstep(.02,.20,abs(frac(layer)-.5))) * (1-smoothstep(.12,.49,fwidth(layer)));
float joint = 1-smoothstep(.014,.12,abs(fracture+.42*grain+.24*patch));
float vertical = dot(WP.xy,float2(.83,.56))*.00019+.84*fracture+.24*patch;
float split = (1-smoothstep(.01,.095,abs(frac(vertical)-.5)))*(1-smoothstep(.12,.64,fwidth(vertical)));
float tone = saturate(.47 + .74*broken + .62*fracture + .95*(Rock.y-.5) + .60*(Rock.z-.5));
// Pale and dark beds tens of metres thick, a few of them standing out.
float band = bed/178. + .55*patch + .22*fracture;
float beds = smoothstep(.22,.42,abs(frac(band)-.5)) * (1-smoothstep(.2,.7,fwidth(band)));
float3 stone = lerp(float3(.042,.044,.045),float3(.150,.147,.139),saturate(tone+.46*(beds-.5)));
stone *= (1-.43*seam-.27*joint)*(1-.38*split)*lerp(1,Rock.x,.80)*lerp(.70,1.10,smoothstep(.18,.50,Rock.z));
// Patches of earth at the foot of the rock and within the sheltered folds.
float soil = smoothstep(.13,.45,patch + .42*grain + .35*Mask.x) * (1-.78*M.y);
stone = lerp(stone, float3(.074,.046,.024)*(.82+broken),soil);
// The photo says how pale the rock is there, not what it looks like: its pixels are
// metres wide from above and tens of metres down a cliff.
float photo = dot(C,float3(.3,.59,.11));
float3 outcrop = stone * lerp(.74,1.55,smoothstep(.04,.80,photo));
// Loose, bare ground between the rock and the plants, broken up the same way.
float loose = saturate(1-M.x-M.w-M.y)*smoothstep(.12,.34,slope);
float3 rubble = lerp(float3(.072,.066,.054),float3(.205,.195,.172),smoothstep(.05,.75,photo))
              * lerp(1,Rock.x,.55) * (1+.5*broken) * lerp(.80,1.10,Rock.z);
// High grass is short and dry, broken by the ground under it.
float upland = smoothstep(.2,.45,slope);
field = lerp(field,dot(field,float3(.3,.59,.11))*float3(1.10,1.02,.62),upland*(.25+.35*alpine)*(1-M.x));
field *= lerp(1,Rock.x*lerp(.72,1.12,Rock.z)*.88,.62*upland);
field = lerp(field,rubble,.85*loose);
float3 surface = lerp(field,outcrop,M.y);
// Angular talus collects in sheltered folds below steep, barren faces.
float grade = slope;
float scree = smoothstep(.12,.46,grade)*(1-smoothstep(.52,.8,grade))
              *saturate(Mask.x*1.5+.26+fracture)*(1-saturate(M.x+M.w));
surface = lerp(surface,stone*clamp(1.18+1.35*grain+.32*joint,.5,1.8),.74*scree);
surface *= max(.48,1 + broken*(.32 + .52*M.x + .42*M.y) + .24*(Clump-.5));
surface *= 1 - .25*Mask.x;
c = lerp(c,surface,M.z);
// Bare ground on a valley floor, with separate tonal ranges for roads,
// paved yards and roof shadows. Keep woodland and bright rock distinct.
float earth = dry*(1-smoothstep(.09,.35,grade))*saturate(1-M.x-M.w-M.y)*smoothstep(.045,.23,g);
float3 dirt = lerp(float3(.045,.038,.026),float3(.133,.122,.09),saturate(.47+broken));
c = lerp(c,dirt,.74*earth);
c = lerp(c,float3(.052,.056,.047)*(.92+.38*broken),.82*Use.b);
c = lerp(c,float3(.038,.041,.041)*(.94+.20*grain),.94*Use.g);
c *= 1-.66*Use.a;
// Aerial colour drives depth and hue. Grazing views reflect more sky.
float fresnel = pow(1-saturate((CP.z-WP.z)/max(length(CP-WP),1)),4);
float3 deep = lerp(float3(.005,.043,.052),float3(.008,.13,.115),smoothstep(.035,.50,C.g));
float3 river = lerp(deep,float3(.085,.17,.22),.25*fresnel);
float shore = smoothstep(.04,.36,Use.r)*(1-smoothstep(.38,.82,Use.r));
c = lerp(c,lerp(float3(.034,.048,.023),dirt,.38),.62*shore);
c = lerp(c,river*(.97+.18*grain+.16*patch),smoothstep(.13,.85,Use.r));
// Soften the small fractures under the snow and keep the larger folds.
float3 powder = float3(.73,.79,.86) * clamp(.96 + .19*broken - .16*Mask.x,.68,1.06);
c = lerp(c,powder,Snow);
// Terrain occlusion also reaches the snow. A sunlit, exposed rib
// picks up more warm light than soil in a seam.
float rib = M.y * (1-Snow) * (1-.65*joint) * (1-.7*seam);
float3 sunlit = 1 + Light.y * rib * float3(.29,.22,.14);
c *= lerp(1, Light.x * sunlit,dry);
float farAir = smoothstep(1500,36000,d);
float air = smoothstep(420,13800,d);
float3 haze = lerp(H,float3(.51,.385,.29),Light.w);
c = lerp(c, dot(c,float3(.3,.59,.11)).xxx, .24 * air * Enable);
return lerp(c,haze,HM * (HasHorizon > 0 ? Light.z : farAir));
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                 ["C", "B", "S", "WP", "CP", "H", "HM", "Fine", "Broad", "Patch", "Clump", "M", "Mask", "Enable", "Cover", "Cliff", "Snow", "Mean", "Light", "HasHorizon", "Understory", "Forest", "Use", "Normal", "Rock"], -300, 0)
    mel.connect_material_expressions(rock_tex, "", mul, "Rock")
    mel.connect_material_expressions(land_use, "", mul, "Use")
    mel.connect_material_expressions(normal, "", mul, "Normal")
    forest = E(unreal.MaterialExpressionVectorParameter, -720, 3270)
    forest.set_editor_property("parameter_name", "ForestMix")
    forest.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    mel.connect_material_expressions(forest, "", mul, "Forest")
    mel.connect_material_expressions(scalar("Understory", 0., -600, 825), "", mul, "Understory")
    mel.connect_material_expressions(neighbourhood, "", mul, "Mean")
    mel.connect_material_expressions(light, "", mul, "Light")
    mel.connect_material_expressions(horizon_scale, "", mul, "HasHorizon")
    mel.connect_material_expressions(snow, "", mul, "Snow")
    mel.connect_material_expressions(cliff3["RGB"], "", mul, "Cliff")
    mel.connect_material_expressions(cover, "R", mul, "Cover")
    for expr, out, name in ((ground_photo, "", "C"), (wp, "", "WP"), (cam, "", "CP"), (fine3["RGB"], "", "Fine"),
                            (broad3["RGB"], "", "Broad"), (broad3["A"], "", "Patch"), (fine3["A"], "", "Clump"),
                            (masks, "", "M"), (terrain, "", "Mask"), (detail, "", "Enable")):
        mel.connect_material_expressions(expr, out, mul, name)
    mel.connect_material_expressions(scalar("Bright", 0.62, -550, 350), "", mul, "B")
    mel.connect_material_expressions(scalar("Saturation", 0.8, -550, 480), "", mul, "S")
    mel.connect_material_expressions(haze_col, "", mul, "H")
    mel.connect_material_expressions(scalar("HazeMax", 0.75, -450, 800), "", mul, "HM")
    bump = custom("""
float2 n = (Broad.rg * 2 - 1);
n = float2(.8*n.x - .6*n.y, .6*n.x + .8*n.y);
float2 f = Fine.rg * 2 - 1;
float2 r = Cliff.rg*2-1;
r = float2(.6*r.x+.8*r.y,-.8*r.x+.6*r.y);
float amount = M.z * (1 - .70*smoothstep(6500,26000,length(WP-CP)*.01));
float2 relief = n*(.07+.62*M.y) + f*(.09+.29*M.x+.39*M.y) + r*.78*M.y;
float2 result = lerp(amount*relief,.24*n+.10*r,Snow);
result = lerp(result,.026*f+.016*n,smoothstep(.15,.78,Use.r));
return normalize(float3(result,1));
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["Fine", "Broad", "M", "WP", "CP", "Cliff", "Snow", "Use"], -300, 1250)
    mel.connect_material_expressions(land_use, "", bump, "Use")
    mel.connect_material_expressions(snow, "", bump, "Snow")
    mel.connect_material_expressions(cliff3["RGB"], "", bump, "Cliff")
    for expr, out, name in ((fine3["RGB"], "", "Fine"), (broad3["RGB"], "", "Broad"), (masks, "", "M"),
                            (wp, "", "WP"), (cam, "", "CP")):
        mel.connect_material_expressions(expr, out, bump, name)
    if RUNTIME:
        mul, bump = terrain_margin(mat, mul, bump, fine)
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(bump, "", unreal.MaterialProperty.MP_NORMAL)
    rough = custom("return lerp(1,.59,smoothstep(.16,.83,Use.r));",
                   unreal.CustomMaterialOutputType.CMOT_FLOAT1, ["Use"], -250, 300)
    mel.connect_material_expressions(land_use, "", rough, "Use")
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = custom("return .2-.14*Use.r;", unreal.CustomMaterialOutputType.CMOT_FLOAT1, ["Use"], -250, 400)
    mel.connect_material_expressions(land_use, "", spec, "Use")
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def far_buildings_material():
    """Low-detail, single-batch town blocks. UV0 carries face type and palette."""
    mat = new_material("M_FarBuildings")
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    uv = E(unreal.MaterialExpressionTextureCoordinate, -1500, 0)
    wp = E(unreal.MaterialExpressionWorldPosition, -1500, 250)
    cam = E(unreal.MaterialExpressionCameraPositionWS, -1500, 450)
    light, _, _ = mountain_light(mat, wp, cam)
    colour = E(unreal.MaterialExpressionCustom, -630, 0)
    colour.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    colour.set_editor_property("code", """
float seed = UV.y;
float3 roof = lerp(float3(.041,.047,.046),float3(.101,.091,.077),seed);
roof = lerp(roof,float3(.089,.037,.022),smoothstep(.87,.94,seed));
float3 wall = lerp(float3(.102,.095,.085),float3(.202,.187,.161),frac(seed*7.53));
float d = length(WP-CP)*.01;
float2 uv = float2(dot(WP.xy,float2(.0037,.0043))+seed,WP.z/lerp(298.,366.,seed));
float2 w = abs(frac(uv)-.5);
float filterW = 1.-smoothstep(.24,.8,max(fwidth(uv.x),fwidth(uv.y)));
float window = (1-smoothstep(.18,.27,w.x))*(1-smoothstep(.22,.31,w.y))*filterW;
float aspect = frac(seed*41.752);
wall *= lerp(float3(.79,.83,.81),float3(1.11,1.01,.86),aspect);
roof *= .83+.28*frac(seed*68.37);
wall = lerp(wall,float3(.021,.033,.046),window*(1-smoothstep(650,2000,d)));
float3 base = lerp(wall,roof,UV.x)*Light.x;
return lerp(base,lerp(float3(.32,.38,.46),float3(.51,.385,.29),Light.w),.75*Light.z);
""")
    args = [("UV", uv), ("WP", wp), ("CP", cam), ("Light", light)]
    inputs = []
    for name, _ in args:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    colour.set_editor_property("inputs", inputs)
    for name, src in args:
        mel.connect_material_expressions(src, "", colour, name)
    mel.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = E(unreal.MaterialExpressionConstant, -350, 400)
    rough.set_editor_property("r", .83)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def far_woods_material():
    """Three instanced crown shapes share the mountain detail and horizon maps."""
    mat = new_material("M_FarWoods")
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("dithered_lod_transition", True)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    uv = E(unreal.MaterialExpressionTextureCoordinate, -1500, 0)
    stand = E(unreal.MaterialExpressionTextureCoordinate, -1500, 670)
    stand.set_editor_property("coordinate_index", 1)
    wp = E(unreal.MaterialExpressionWorldPosition, -1500, 250)
    cam = E(unreal.MaterialExpressionCameraPositionWS, -1500, 450)
    scale = E(unreal.MaterialExpressionMultiply, -1150, 0)
    scale.set_editor_property("const_b", .21)
    mel.connect_material_expressions(uv, "", scale, "A")
    noise = far_detail_sample(mat, scale, -950, 0)
    light, _, _ = mountain_light(mat, wp, cam)
    seed = E(unreal.MaterialExpressionPerInstanceRandom, -1500, 860)
    side = E(unreal.MaterialExpressionTwoSidedSign, -1500, 1000)
    crowns = E(unreal.MaterialExpressionCustom, -600, 0)
    crowns.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    crowns.set_editor_property("code", """
float d = length(WP-CP)*.01;
float broad = step(1.5,Stand.x);
float bark = step(Stand.x,-.5);
float h = saturate(UV.y);
float warmth = saturate(.12+.53*Seed+.15*Stand.x);
float3 tip = lerp(float3(.016,.036,.026),float3(.044,.069,.033),warmth);
tip = lerp(tip,float3(.048,.076,.035)*(.78+.44*Seed),broad);
float shade = saturate(.17+.35*h+.24*Stand.y+1.08*(Grain-.5));
float3 c = lerp(float3(.004,.009,.005),tip,shade);
c = lerp(c,float3(.033,.023,.015),bark);
c = lerp(c * Light.x, lerp(float3(.32,.38,.46),float3(.51,.385,.29),Light.w),.75*Light.z);
// Close up: sprays of leaves about 55 cm across, and leaves of 17 cm in them, each with its own
// tone and tilt. Each size fades out before it is smaller than a pixel, so far crowns stay whole.
struct FLeaves
{
    // Distance to the nearest of the jittered points in a turned lattice, and that point's own hash
    float4 Near(float3 p)
    {
        p = float3(dot(p,float3(.36,.48,-.80)),dot(p,float3(-.80,.60,0)),dot(p,float3(.48,.64,.60)));
        float3 base = floor(p-.5);
        float4 best = float4(0,0,0,9);
        for (int k=0; k<8; ++k)
        {
            float3 cell = base+float3(k&1,(k>>1)&1,k>>2);
            float3 h = frac(cell*float3(.1031,.1030,.0973));
            h += dot(h,h.yxz+33.33);
            h = frac((h.xxy+h.yxx)*h.zyx);
            float3 away = p-cell-.5-.6*(h-.5);
            float thin = dot(away,normalize(h-.4999));   // (flat, each turned its own way)
            float r = dot(away,away)+1.7*thin*thin;
            if (r<best.w) best = float4(h,r);
        }
        return float4(best.xyz,sqrt(best.w));
    }
} Leaves;
float sprays = (1-smoothstep(350,1000,d))*(1-bark);
float leaf = (1-smoothstep(110,330,d))*(1-bark);
float4 S = float4(.5,.5,.5,.45), L = S;
BRANCH if (sprays>0) S = Leaves.Near(WP.xyz/55.);
BRANCH if (leaf>0) L = Leaves.Near(WP.xyz/17.);
float rim = S.w+.42*leaf*(L.w-.45);
float tone = sprays*(.55*(S.y-.5)-1.1*(rim-.45))+leaf*(.62*(L.y-.5)+.16-.62*smoothstep(.44,.74,L.w));
c *= clamp(1+tone,.3,1.75);
// The far side of a crown, seen through its gaps, is in its own shade
c *= lerp(1,Side<0 ? .5 : 1,sprays);
Tilt = float3(sprays*.75*(S.xz-.5)+leaf*.8*(L.xz-.5),1)*float3(1,1,Side);
// Gaps between sprays, more of them out at the branch ends
float open = sprays*saturate(Stand.y)*(.35+.65*S.z);
float alpha = 1-smoothstep(.40,.60,open*smoothstep(.38,.72,rim)*1.35);
alpha *= 1-smoothstep(8300+700*Seed,10500,d);
return float4(c,alpha);
""")
    args = [("UV", uv, ""), ("Grain", noise, "B"), ("WP", wp, ""), ("CP", cam, ""),
            ("Light", light, ""), ("Stand", stand, ""), ("Seed", seed, ""), ("Side", side, "")]
    inputs = []
    tilt = unreal.CustomOutput()
    tilt.set_editor_property("output_name", "Tilt")
    tilt.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    crowns.set_editor_property("additional_outputs", [tilt])
    for name, _, _ in args:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    crowns.set_editor_property("inputs", inputs)
    for name, source, pin in args:
        mel.connect_material_expressions(source, pin, crowns, name)
    for channels, prop, y in (("rgb", unreal.MaterialProperty.MP_BASE_COLOR, 0),
                              ("a", unreal.MaterialProperty.MP_OPACITY_MASK, 200)):
        mask = E(unreal.MaterialExpressionComponentMask, -350, y)
        for ch in "rgba":
            mask.set_editor_property(ch, ch in channels)
        mel.connect_material_expressions(crowns, "", mask, "")
        mel.connect_material_property(mask, "", prop)
    # (its z is the side's sign: both faces of a crown lit as its outside, not the inner one black)
    mel.connect_material_property(crowns, "Tilt", unreal.MaterialProperty.MP_NORMAL)
    rough = E(unreal.MaterialExpressionConstant, -350, 400)
    rough.set_editor_property("r", 1.0)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = E(unreal.MaterialExpressionConstant, -350, 500)
    spec.set_editor_property("r", 0.0)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# The Simple (cartoon) quality's ground (FOTGCourseGround::PrepareGround picks it): each surface a flat
# colour by its mask, no photo or textures, a thin dark line round the mown grass, sand, water and paths,
# the mowing stripes kept - a dozen texture reads a pixel, and nothing else
TOON_COLOURS = {
    "rough": (0.07, 0.18, 0.03), "native": (0.15, 0.19, 0.045), "fairway": (0.12, 0.31, 0.04),
    "fringe": (0.13, 0.34, 0.042), "tee": (0.13, 0.34, 0.045), "green": (0.15, 0.40, 0.05),
    "bunker": (0.80, 0.64, 0.34), "path": (0.40, 0.38, 0.34), "road": (0.11, 0.11, 0.12),
    "water": (0.04, 0.17, 0.30), "stream": (0.04, 0.17, 0.30),
}
TOON_ORDER = ("native", "fairway", "fringe", "tee", "green", "bunker", "path", "road", "stream", "water")   # (each over the ones before)
TOON_LINED = ("fairway", "green", "tee", "bunker", "water", "stream", "path")
TOON_LINE_M = 0.22      # (the outline's width either side of the edge)
TOON_LINE_DARK = 0.45   # (how much darker the ground is on it)


def build_toon_ground():
    mat = new_material("M_CourseGround_Toon")
    cup_opening(mat)
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)

    def const(v, x, y):
        c = E(unreal.MaterialExpressionConstant, x, y)
        c.set_editor_property("r", v)
        return c

    def const3(rgb, x, y):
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

    # 0..1 over the whole land (as build_ground's: the level's origin its north-west corner)
    wp = E(unreal.MaterialExpressionWorldPosition, -2400, 0)
    xy = E(unreal.MaterialExpressionComponentMask, -2300, 0)
    for ch in "rgba":
        xy.set_editor_property(ch, ch in "rg")
    mel.connect_material_expressions(wp, "", xy, "")
    size = E(unreal.MaterialExpressionScalarParameter, -2400, 60)
    size.set_editor_property("parameter_name", "LandSizeM")
    size.set_editor_property("default_value", float(meta["sizeMetres"]))
    big = op(unreal.MaterialExpressionDivide, xy, op(unreal.MaterialExpressionMultiply, size, const(100.0, -2400, 120), -2300, 60), -2200, 0)
    S = unreal.MaterialSamplerType
    half = EDGE_SOFT_M / (4.0 * 3.0)
    line = TOON_LINE_M / 6.0   # (the masks: 1/6 of a unit a metre, 0.5 on the outline)
    col = const3(TOON_COLOURS["rough"], -1000, -200)
    edges = None
    for i, k in enumerate(TOON_ORDER):
        y = 200 + i * 260
        raw = param_sample(mat, "Mask_" + k, big, -2000, y, S.SAMPLERTYPE_LINEAR_GRAYSCALE)
        ss = E(unreal.MaterialExpressionSmoothStep, -1800, y)
        mel.connect_material_expressions(const(0.5 - half, -1950, y - 50), "", ss, "Min")
        mel.connect_material_expressions(const(0.5 + half, -1950, y + 50), "", ss, "Max")
        mel.connect_material_expressions(raw, "R", ss, "Value")
        col = lerp(col, const3(TOON_COLOURS[k], -1300, y), ss, -1100, y)
        if k in TOON_LINED:
            # (near the outline: 1 on it, 0 a line's width off either side)
            d = E(unreal.MaterialExpressionAbs, -1700, y + 120)
            mel.connect_material_expressions(op(unreal.MaterialExpressionSubtract, raw, const(0.5, -1850, y + 150), -1750, y + 120, "R"), "", d, "")
            near = E(unreal.MaterialExpressionSmoothStep, -1600, y + 120)
            mel.connect_material_expressions(const(line, -1700, y + 180), "", near, "Min")
            mel.connect_material_expressions(const(line * 0.4, -1700, y + 220), "", near, "Max")
            mel.connect_material_expressions(d, "", near, "Value")
            edges = near if edges is None else op(unreal.MaterialExpressionMax, edges, near, -1450, y + 120)
        if k == "green":
            green_w = ss
        if k in ("fairway", "tee", "green"):
            mown = ss if k == "fairway" else op(unreal.MaterialExpressionMax, mown, ss, -1450, y + 60)
    # mowing stripes on the fairways, tees and greens
    try:
        mow = mow_axis(mat, big, -1800, 3200)
        f = mow_shade(mat, mow, green_w)
        col = op(unreal.MaterialExpressionMultiply, col, lerp(const(1.0, -900, 3200), f, mown, -800, 3200), -700, 0)
    except Exception:
        warn("Cartoon ground: no mowing stripes:\n" + traceback.format_exc())
    if edges is not None:
        dark = lerp(const(1.0, -900, 3400), const(1.0 - TOON_LINE_DARK, -900, 3450), edges, -800, 3400)
        col = op(unreal.MaterialExpressionMultiply, col, dark, -600, 0)
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(const(0.95, -400, 400), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(const(0.2, -400, 500), "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("Cartoon ground material made")


TOON_WATER = (0.02, 0.11, 0.22)        # (looking down into it)
TOON_WATER_EDGE = (0.07, 0.24, 0.40)   # (and towards the far bank: a little lighter, the sky in it)


def build_toon_water():
    """The Simple (cartoon) quality's water (FOTGCourseWater::UpdateTidewright puts it on every pond,
    creek and sea): opaque, one colour, lighter at a glancing look - no waves, reflections or depth"""
    mat = new_material("M_Water_Toon")
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    deep = E(unreal.MaterialExpressionConstant3Vector, -700, 0)
    deep.set_editor_property("constant", unreal.LinearColor(TOON_WATER[0], TOON_WATER[1], TOON_WATER[2], 1))
    edge = E(unreal.MaterialExpressionConstant3Vector, -700, 120)
    edge.set_editor_property("constant", unreal.LinearColor(TOON_WATER_EDGE[0], TOON_WATER_EDGE[1], TOON_WATER_EDGE[2], 1))
    fr = E(unreal.MaterialExpressionFresnel, -700, 240)
    fr.set_editor_property("exponent", 3.0)
    col = E(unreal.MaterialExpressionLinearInterpolate, -450, 0)
    mel.connect_material_expressions(deep, "", col, "A")
    mel.connect_material_expressions(edge, "", col, "B")
    mel.connect_material_expressions(fr, "", col, "Alpha")
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    for prop, v, y in ((unreal.MaterialProperty.MP_ROUGHNESS, 0.35, 400), (unreal.MaterialProperty.MP_SPECULAR, 0.4, 480)):
        c = E(unreal.MaterialExpressionConstant, -400, y)
        c.set_editor_property("r", v)
        mel.connect_material_property(c, "", prop)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("Cartoon water material made")


def build_toon_solid():
    """The Simple (cartoon) quality's trees, bushes and rocks (OTGCourseToon.cpp): one flat colour, each
    instance's own (its custom data 0-2), dull, no textures"""
    mat = new_material("M_Toon_Solid")
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    ch = []
    for i in range(3):
        d = E(unreal.MaterialExpressionPerInstanceCustomData, -900, i * 120)
        d.set_editor_property("data_index", i)
        ch.append(d)
    rg = E(unreal.MaterialExpressionAppendVector, -700, 0)
    mel.connect_material_expressions(ch[0], "", rg, "A")
    mel.connect_material_expressions(ch[1], "", rg, "B")
    rgb = E(unreal.MaterialExpressionAppendVector, -550, 0)
    mel.connect_material_expressions(rg, "", rgb, "A")
    mel.connect_material_expressions(ch[2], "", rgb, "B")
    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    for prop, v, y in ((unreal.MaterialProperty.MP_ROUGHNESS, 0.9, 400), (unreal.MaterialProperty.MP_SPECULAR, 0.2, 480)):
        c = E(unreal.MaterialExpressionConstant, -400, y)
        c.set_editor_property("r", v)
        mel.connect_material_property(c, "", prop)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("Cartoon shapes material made")


# The outline round things (AOTGRound's look volume, in the Simple (cartoon) quality): a post process
# that darkens the picture where the depth jumps - the edge of a tree, the ball, the flag against what's
# behind - but not along a slope, whose depth changes evenly (the second difference, against the depth)
TOON_OUTLINE_EDGE = 0.04     # (how big a jump, as a share of the depth, makes a line)
TOON_OUTLINE_DARK = 0.75     # (how dark the line is)
TOON_OUTLINE_FAR_CM = 30000  # (fading out by here: the far woods would be all line)


def build_toon_outline():
    mat = new_material("M_Toon_Outline")
    E = lambda cls, x, y: mel.create_material_expression(mat, cls, x, y)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    try:
        mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    except Exception:
        warn("Outline: blendable location left as it is: " + traceback.format_exc().splitlines()[-1])
    # (the picture, and the depth - a scene texture node in the graph lets the code below read it)
    scene = E(unreal.MaterialExpressionSceneTexture, -900, 0)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    depth = E(unreal.MaterialExpressionSceneTexture, -900, 200)
    depth.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_SCENE_DEPTH)
    c = E(unreal.MaterialExpressionCustom, -600, 0)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("code", """
float2 uv = GetDefaultSceneTextureUV(Parameters, 1);
float2 t = View.BufferSizeAndInvSize.zw;
float d = SceneTextureLookup(uv, 1, false).r;
float dl = SceneTextureLookup(uv + float2(-t.x, 0), 1, false).r;
float dr = SceneTextureLookup(uv + float2(t.x, 0), 1, false).r;
float du = SceneTextureLookup(uv + float2(0, -t.y), 1, false).r;
float dd = SceneTextureLookup(uv + float2(0, t.y), 1, false).r;
float lap = max(abs(dl + dr - 2 * d), abs(du + dd - 2 * d)) / max(d, 1);
float edge = saturate((lap - Edge) / Edge) * (1 - saturate(d / Far));
return Colour * (1 - Dark * edge);
""")
    ins = []
    for n_ in ("Colour", "Edge", "Dark", "Far"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n_)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    mel.connect_material_expressions(scene, "Color", c, "Colour")
    for n_, v, y in (("Edge", TOON_OUTLINE_EDGE, 300), ("Dark", TOON_OUTLINE_DARK, 380), ("Far", float(TOON_OUTLINE_FAR_CM), 460)):
        k = E(unreal.MaterialExpressionConstant, -800, y)
        k.set_editor_property("r", v)
        mel.connect_material_expressions(k, "", c, n_)
    mel.connect_material_expressions(depth, "Color", E(unreal.MaterialExpressionComponentMask, -700, 600), "")   # (kept in the graph)
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("Cartoon outline material made")


TOON_FALLBACK_TRIANGLES = 0.2   # (the share of a shape's triangles drawn where Nanite isn't there: DirectX 11)


def build_toon_meshes():
    """The cartoon trees' and bushes' shapes (OTGCourseToon.cpp): the engine's sphere, cone and cylinder
    as Nanite meshes. A big course has a hundred thousand of them (Majestic Springs: 55,000 leaf blobs,
    46,000 bushes), and the engine's 960-triangle sphere drawn the ordinary way, every one at full detail,
    cost 2.9 ms of the graphics card's time a frame there. Without Nanite (DirectX 11) a fifth of the
    triangles are drawn."""
    for shape in ("Sphere", "Cone", "Cylinder"):
        dst = "%s/SM_Toon_%s" % (CONTENT, shape)
        if unreal.EditorAssetLibrary.does_asset_exist(dst):
            unreal.EditorAssetLibrary.delete_asset(dst)
        mesh = unreal.EditorAssetLibrary.duplicate_asset("/Engine/BasicShapes/%s.%s" % (shape, shape), dst)
        if not mesh:
            warn("Cartoon %s not made" % shape)
            continue
        ns = mesh.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", True)
        try:
            ns.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
            ns.set_editor_property("fallback_percent_triangles", TOON_FALLBACK_TRIANGLES)
        except Exception:
            warn("Cartoon %s: fallback left as it is (%s)" % (shape, traceback.format_exc().splitlines()[-1]))
        mesh.set_editor_property("nanite_settings", ns)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        log("Cartoon %s: %d triangles, Nanite %s (%d)" % (shape, mesh.get_num_triangles(0),
            mesh.get_editor_property("nanite_settings").get_editor_property("enabled"), mesh.get_num_nanite_triangles()))


TOON_STEPS = (("Cartoon ground material", lambda: build_toon_ground()), ("Cartoon water material", lambda: build_toon_water()),
              ("Cartoon shapes material", lambda: build_toon_solid()), ("Cartoon shapes", lambda: build_toon_meshes()),
              ("Cartoon outline material", lambda: build_toon_outline()))


def build_runtime_assets():
    """Game-assets mode: everything an exported course is built from at run time."""
    import time
    t0 = time.time()
    if os.environ.get("OTG_ONLY") == "marsh":
        prop_material("marsh")
        log("Marsh wind material saved")
        return
    if os.environ.get("OTG_ONLY") == "ground":
        build_ground(None)
        log("Ground material saved")
        return
    if os.environ.get("OTG_ONLY") == "living":
        tee_materials()
        build_ground(None)
        script = os.path.join(os.environ["OTG_SCRIPT_DIR"], "make_turf.py")
        with open(script, encoding="utf-8") as f:
            exec(compile(f.read(), script, "exec"), globals())
        log("Living course materials saved")
        return
    if os.environ.get("OTG_ONLY") == "region":
        build_ground(None)
        boulder_material()
        hill_rock_material()
        hill_rock_material(coast=True)
        log("Regional terrain materials saved")
        return
    if os.environ.get("OTG_ONLY") == "tee":
        tee_materials()
        return
    if os.environ.get("OTG_ONLY") == "mods":
        mod_model_materials()
        return
    if os.environ.get("OTG_ONLY") == "species":
        for species in TURF_SPECIES:
            ground_maps("OTG_" + species, ".jpg")
        log("Grass species textures saved")
        return
    if os.environ.get("OTG_ONLY") == "turf":
        passing_cloud_material()
        root_bark_material()
        for kind in ("bark", "leaves"):
            tree_parent_material(kind)
        build_ground(None)
        # Only material graphs changed. Keep the existing blade meshes.
        script = os.path.join(os.environ.get("OTG_SCRIPT_DIR", os.path.dirname(os.path.abspath(__file__))), "make_turf.py")
        with open(script, encoding="utf-8") as f:
            exec(compile(f.read(), script, "exec"), globals())
        log("Ground, mown turf and rough materials saved")
        return
    if os.environ.get("OTG_ONLY") == "buildings":
        house_materials()
        house_brick_material()
        prop_material("building")
        far_buildings_material()
        log("Building materials saved")
        return
    if os.environ.get("OTG_ONLY") == "scenery":
        prop_material("building")
        far_land_material()
        far_woods_material()
        log("Scenery materials saved")
        return
    if os.environ.get("OTG_ONLY") == "woodland":
        far_land_material()
        far_woods_material()
        far_buildings_material()
        log("Woodland and distant land materials saved")
        return
    if os.environ.get("OTG_ONLY") == "forest":
        build_ground(None)
        far_land_material()
        log("Forest floor and distant land materials saved")
        return
    if os.environ.get("OTG_ONLY") == "hillrock":
        hill_rock_material()
        log("Hillside rock material saved")
        return
    if os.environ.get("OTG_ONLY") == "surf":
        surf_material()
        log("Surf material saved")
        return
    if os.environ.get("OTG_ONLY") == "coast":
        hill_rock_material(coast=True)
        surf_material()
        log("Coast material saved")
        return
    if os.environ.get("OTG_ONLY") == "farland":
        far_land_material()
        far_woods_material()
        far_buildings_material()
        hill_rock_material()
        log("Far land, woodland and hillside rock materials saved")
        return
    # (OTG_ONLY=toon: just the cartoon quality's pieces, for trying them out)
    if os.environ.get("OTG_ONLY") == "toon":
        for name, fn in TOON_STEPS:
            step(name, fn)
        unreal.EditorAssetLibrary.save_directory(CONTENT)
        return
    step("Passing cloud shadows", passing_cloud_material)
    step("Ground material", lambda: build_ground(None))
    step("House materials", house_materials)
    step("Brick material", house_brick_material)
    step("Putting cup", cup_material)
    step("Grass mix preview", turf_preview_material)
    for name, fn in TOON_STEPS:
        step(name, fn)
    for kind in TURF_GRASS:
        step("Turf " + kind, lambda kind=kind: make_turf_type(kind))
    def trees():
        n = 0
        for mesh, _ in ue_broadleaf() + ue_broadleaf(UE_CONIFER_FOLDERS, None):
            for sm in mesh.get_editor_property("static_materials"):
                if tree_standin(sm.get_editor_property("material_interface")):
                    n += 1
        log("Tree stand-ins: %d" % len(_tree_standins))
    step("Tree stand-ins", trees)
    step("Trees see-through", see_through_trees)
    step("Boulders", boulder_meshes)
    step("Water material", water_material)
    step("Sea material", sea_material)
    step("Far land material", far_land_material)
    step("Distant woodland material", far_woods_material)
    step("Distant buildings material", far_buildings_material)
    step("Hillside rock material", hill_rock_material)
    step("Coast material", lambda: hill_rock_material(coast=True))
    step("Surf material", surf_material)
    step("Root bark", root_bark_material)
    step("Tee surfaces", tee_materials)
    step("Models out of mods", mod_model_materials)
    for kind in ("path", "path_gravel", "building", "car", "bridge", "marsh"):
        step("Prop material " + kind, lambda kind=kind: prop_material(kind))
    wind_collection()
    unreal.EditorAssetLibrary.save_directory(CONTENT)
    log("Game assets for exported courses made in %s (%.0f s)" % (CONTENT, time.time() - t0))


def build():
    if RUNTIME:
        build_runtime_assets()
        return
    set_texture_pool()
    land = find_landscape()
    if not land:
        print_landscape_settings()
        log("No landscape in this level yet: import heightmap.png with the settings above, then run this script again.")
        return
    measure_offset(land)
    import time
    for key, name, fn in (("ground", "Ground", lambda: build_ground(land)), ("trees", "Trees", plant_trees),
                          ("water", "Water", build_water), ("boulders", "Boulders", place_boulders),
                          ("props", "Buildings, paths, cars", build_props),
                          ("markers", "Tees and pins", mark_holes)):
        if not BUILD.get(key):
            log("%s: skipped (BUILD)" % name)
            continue
        t0 = time.time()
        step(name, fn)
        log("%s took %.0f s" % (name, time.time() - t0))
    unreal.EditorAssetLibrary.save_directory(CONTENT)
    log("Done. Tee 1: look for 'OTG_Hole1 ... tee' in the Outliner.")


build()
