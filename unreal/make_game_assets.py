# The game's own assets (not a course's), made headless in the game project: run by make_assets.ps1
# before packaging (and with -Assets on its own). Into /Game/OpenTeeGolf/Game, cooked with the base
# game (DefaultGame.ini DirectoriesToAlwaysCook).
#
#   M_Rain: rain streaks - see-through, lit by nothing, fading in and out along each streak (the
#           round draws the streaks round the camera: AOTGRound, rain)
#   M_GreenHeat: the slope heatmap over a green or fairway - the vertices' colour, see-through, lit as the
#           ground is, clear round the cup (FOTGRoundSlopeGrid::BuildHeatmap)
#   NS_WaterSplash and its materials: a ball going into the water (make_splash.py)

import os
import re
import unreal

FOLDER = "/Game/OpenTeeGolf/Game"
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("[OpenTeeGolf assets] " + msg)


def material(name):
    path = FOLDER + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def green_heat():
    m = material("M_GreenHeat")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    m.set_editor_property("two_sided", True)
    E = lambda cls, x, y: mel.create_material_expression(m, cls, x, y)
    mp = unreal.MaterialProperty
    colour = E(unreal.MaterialExpressionVertexColor, -700, 0)
    mel.connect_material_property(colour, "", mp.MP_BASE_COLOR)
    for value, prop, y in ((1.0, mp.MP_ROUGHNESS, 100), (0.0, mp.MP_SPECULAR, 160)):
        c = E(unreal.MaterialExpressionConstant, -300, y)
        c.set_editor_property("r", value)
        mel.connect_material_property(c, "", prop)
    op = E(unreal.MaterialExpressionScalarParameter, -700, 250)
    op.set_editor_property("parameter_name", "Opacity")
    op.set_editor_property("default_value", 0.16)   # (the grass still shows through)
    # (the cup's middle, cm, and how far round it is left clear)
    cup = E(unreal.MaterialExpressionVectorParameter, -700, 350)
    cup.set_editor_property("parameter_name", "Cup")
    cup.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    wp = E(unreal.MaterialExpressionWorldPosition, -700, 550)
    wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    # (drawn a little nearer the eye, along the way it looks, the farther off the more: far down a
    # fairway a centimetre over the ground is lost in the ground's own drawing. It doesn't move on screen)
    eye = E(unreal.MaterialExpressionCameraPositionWS, -700, 700)
    to_eye = E(unreal.MaterialExpressionSubtract, -500, 700)
    mel.connect_material_expressions(eye, "", to_eye, "A")
    mel.connect_material_expressions(wp, "", to_eye, "B")
    share = E(unreal.MaterialExpressionConstant, -500, 820)
    share.set_editor_property("r", 0.004)
    nearer = E(unreal.MaterialExpressionMultiply, -350, 700)
    mel.connect_material_expressions(to_eye, "", nearer, "A")
    mel.connect_material_expressions(share, "", nearer, "B")
    mel.connect_material_property(nearer, "", mp.MP_WORLD_POSITION_OFFSET)
    node = E(unreal.MaterialExpressionCustom, -350, 300)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    node.set_editor_property("code", "return smoothstep(0.42, 0.58, A) * Opacity * smoothstep(R - 0.4, R + 0.4, length(P.xy - Cup.xy));")
    # (A: how far inside the turf's edge, 0.5 on it, a metre from 0 to 1 - cut there, over 15 cm as the ground's is)
    inputs = []
    args = (("A", colour, "A"), ("Opacity", op, ""), ("Cup", cup, ""), ("R", cup, "A"), ("P", wp, ""))
    for name, _, _ in args:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    node.set_editor_property("inputs", inputs)
    for name, src, pin in args:
        if not mel.connect_material_expressions(src, pin, node, name):
            raise RuntimeError("M_GreenHeat: %s not connected" % name)
    mel.connect_material_property(node, "", mp.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    log("M_GreenHeat made")


def rain():
    m = material("M_Rain")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    for prop in ("used_with_nanite", "used_with_instanced_static_meshes"):
        try:
            m.set_editor_property(prop, True)
        except Exception:
            pass
    E = lambda cls, x, y: mel.create_material_expression(m, cls, x, y)
    tint = E(unreal.MaterialExpressionVectorParameter, -600, 0)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(0.75, 0.78, 0.82, 1))
    mel.connect_material_property(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # opacity: the parameter, times a fade along the streak (V: 0 at its top, 1 at its bottom) and
    # across it (U)
    op = E(unreal.MaterialExpressionScalarParameter, -600, 200)
    op.set_editor_property("parameter_name", "Opacity")
    op.set_editor_property("default_value", 0.35)
    uv = E(unreal.MaterialExpressionTextureCoordinate, -900, 300)
    v = E(unreal.MaterialExpressionComponentMask, -750, 300)
    v.set_editor_property("g", True)
    mel.connect_material_expressions(uv, "", v, "")
    u = E(unreal.MaterialExpressionComponentMask, -750, 400)
    u.set_editor_property("r", True)
    mel.connect_material_expressions(uv, "", u, "")
    # across: 1 - |2u - 1|
    two = E(unreal.MaterialExpressionConstant, -750, 500)
    two.set_editor_property("r", 2.0)
    mul = E(unreal.MaterialExpressionMultiply, -650, 450)
    mel.connect_material_expressions(u, "", mul, "A")
    mel.connect_material_expressions(two, "", mul, "B")
    one = E(unreal.MaterialExpressionConstant, -650, 550)
    one.set_editor_property("r", 1.0)
    sub = E(unreal.MaterialExpressionSubtract, -550, 450)
    mel.connect_material_expressions(mul, "", sub, "A")
    mel.connect_material_expressions(one, "", sub, "B")
    ab = E(unreal.MaterialExpressionAbs, -450, 450)
    mel.connect_material_expressions(sub, "", ab, "")
    across = E(unreal.MaterialExpressionOneMinus, -350, 450)
    mel.connect_material_expressions(ab, "", across, "")
    f1 = E(unreal.MaterialExpressionMultiply, -250, 300)
    mel.connect_material_expressions(v, "", f1, "A")
    mel.connect_material_expressions(across, "", f1, "B")
    f2 = E(unreal.MaterialExpressionMultiply, -150, 250)
    mel.connect_material_expressions(op, "", f2, "A")
    mel.connect_material_expressions(f1, "", f2, "B")
    mel.connect_material_property(f2, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    log("M_Rain made")


def course_level():
    """L_Course: the level an exported course is built in at run time (AOTGRuntimeCourse): the basic
    template's sky, sun, sky light, fog and clouds, as a course pack's level has them; no floor."""
    path = FOLDER + "/L_Course"
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    if not les.new_level_from_template(path, "/Engine/Maps/Templates/Template_Default"):
        les.new_level(path)
    for a in actors.get_all_level_actors():
        if a.get_actor_label().lower().startswith("floor"):
            actors.destroy_actor(a)
    les.save_current_level()
    log("L_Course made")


# The scenery in pieces of its own (pakchunk<n> files), so the game's download is several files
# under GitHub's 2 GB limit and an update fetches only the pieces that changed: the game itself is
# chunk 0; each tree folder gets a label putting what's cooked from it, and all that uses, in its
# chunk. The tree folders aren't in git, so the labels are made here, before every release.
# KiteDemo (the heather, wildflowers, Scots pine, hill oak and rocks: OTGKiteDemo.h) is chunk 5.
# Each label names its assets one by one (not "everything in my folder"): the labels count in the
# cook (DefaultGame.ini: not editor-only), so a folder-wide one would cook the whole pack. What's
# named is what DefaultGame.ini's DirectoriesToAlwaysCook has in the pack, and for Megaplant the
# spruce's and pine's SM_ meshes (the trees the game draws: OTGRuntimeCourse.cpp ConiferFolders) -
# not its folders, whose skeletal trees and branches and procedural-vegetation sources are only for
# editing, and were half its download.
# Greenleaf's Free Shrubs Pack is chunk 6: only its nine whole shrubs (*_full_*, OTGKiteDemo.h gv_shrubs
# and gv_bushes) - its leaf and branch parts, mannequin demo and overview map aren't drawn.
# Ultra Dynamic Sky (a Fab pack, sold separately: OTGSkyUds.cpp) is chunk 7: its sky and weather
# Blueprints, and all they use - the game finds them by path, so nothing else would cook them. Only the
# released game carries it, cooked; a build without the pack has the Meridian sky.
# Easy Waterscape (a Fab pack, sold separately: OTGWaterEws.cpp) is chunk 8: its water actor and the two
# presets the game picks (the sea's and the ponds'), found by path. Its demo levels, buoy and mountain
# aren't drawn. A build without the pack has Tidewright's sea and ponds.
# The golf turf pack (Content/GolfTurf: each surface's own grass and the banks' sand - build_course.py GOLF_TURF)
# is chunk 9: its textures and its grass tufts (with their blade material: OTGGrassKinds.cpp gt_*) - its own
# ground materials, landscape layers and demo levels aren't used.
SCENERY_CHUNKS = (("/Game/EuropeanBeech", 1), ("/Game/EuropeanHornbeam", 2), ("/Game/Megaplant_Library", 3), ("/Game/Fab", 4), ("/Game/KiteDemo", 5),
                  ("/Game/GV_FreeShrubsPack", 6), ("/Game/UltraDynamicSky", 7), ("/Game/EasyWaterscape", 8),
                  ("/Game/GolfTurf", 9))
# (folder: the folders its assets are named from, and which of them by class and name)
# The Fab grass surfaces (Content/Fab/Megascans/Surfaces) cook only their 2K colour, normal and ORM maps:
# the turf textures the grass designer picks from (build_course.py TURF_SLOTS) - not their 4K copies,
# which the 2048 cap would only shrink, nor their own materials
FAB_PROP_FOLDERS = ("/Game/Fab/Megascans/3D/Japanese_Stone_Bridge_ve1hfee", "/Game/Fab/Megascans/3D/Modular_Wooden_Fence_xfrobaziy")
FAB_PROP_MESHES = ("ve1hfee_tier_1", "xfrobaziy_LOD0_TIER1_000", "xfrobaziy_LOD0_TIER1_001")
FAB_MATERIALS = ("MI_ufflcabew",)   # (Swimming_Pool_Tiles_ufflcabew: OTGPools.cpp)
NAMED_ASSETS = {"/Game/Megaplant_Library": (("/Game/Megaplant_Library/Tree_Norway_Spruce", "/Game/Megaplant_Library/Tree_Baltic_Pine"), lambda c, n: c == "StaticMesh" and n.startswith("SM_")),
                "/Game/GV_FreeShrubsPack": (("/Game/GV_FreeShrubsPack/Meshes/Shrubs",), lambda c, n: c == "StaticMesh" and "_full_" in n),
                # (and the bird calls the round plays by name: OTGRoundSounds.cpp)
                "/Game/UltraDynamicSky": (("/Game/UltraDynamicSky/Blueprints", "/Game/UltraDynamicSky/Sound/Environment/Forest_Example/Waves/Birds"),
                                          lambda c, n: n in ("Ultra_Dynamic_Sky", "Ultra_Dynamic_Weather") or (c == "SoundWave" and n.startswith("Bird_"))),
                "/Game/EasyWaterscape": (("/Game/EasyWaterscape/Blueprints", "/Game/EasyWaterscape/Presets"), lambda c, n: n in ("BP_EasyWaterscape", "GentleSea", "CalmLake")),
                # (and the Fab props the bridge designer puts up: the stone arch, the wooden fence - OTGCourseBridges.cpp;
                # and the swimming pools' tiles, OTGPools.cpp: the material, which brings its own maps)
                "/Game/Fab": (("/Game/Fab/Megascans/Surfaces",) + FAB_PROP_FOLDERS,
                              lambda c, n: (c == "Texture2D" and n in fab_turf_maps()) or (c == "StaticMesh" and n in FAB_PROP_MESHES)
                              or (c == "MaterialInstanceConstant" and n in FAB_MATERIALS)),
                "/Game/GolfTurf": (("/Game/GolfTurf/Textures", "/Game/GolfTurf/Grass"),
                                   lambda c, n: (c == "Texture2D" and n.startswith("T_GT_")) or (c == "StaticMesh" and n.startswith("SM_GT_Tuft_")))}
FAB_SURFACE_MAP = re.compile(r"^T_(.+)_([24])K_(B|N|ORM)$")
FAB_SURFACES = "/Game/Fab/Megascans/Surfaces"
_fab_turf = None


def fab_turf_maps():
    """The grass surfaces' maps the game uses, by asset name: each surface's 4K colour, normal and ORM
    when it has all three, else its 2K ones (OTGCourseGrass.cpp TurfTextureMaps picks the same)."""
    global _fab_turf
    if _fab_turf is not None:
        return _fab_turf
    by = {}
    if eal.does_directory_exist(FAB_SURFACES):
        for path in eal.list_assets(FAB_SURFACES, recursive=True, include_folder=False):
            m = FAB_SURFACE_MAP.match(path.split(".")[-1])
            # (only the grasses and sands: the Grass tab's surfaces and bunker sands - not asphalt or tiles)
            folder = path.split("/")[5] if len(path.split("/")) > 5 else ""
            if m and any(w in folder for w in ("Grass", "Turf", "Sand")):
                by.setdefault(m.group(1), {}).setdefault(m.group(2), {})[m.group(3)] = path.split(".")[-1]
    _fab_turf = set()
    for sizes in by.values():
        for k in ("4", "2"):
            if len(sizes.get(k, {})) == 3:
                _fab_turf.update(sizes[k].values())
                break
    return _fab_turf


def always_cooked():
    ini = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_config_dir()), "DefaultGame.ini")
    out = []
    for line in open(ini, encoding="utf-8-sig"):
        line = line.strip()
        if line.startswith("+DirectoriesToAlwaysCook=") and 'Path="' in line:
            out.append(line.split('Path="')[1].split('"')[0])
    return out


def named_assets(folder):
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    out = []
    for d in always_cooked():
        if d == folder or d.startswith(folder + "/"):
            for a in ar.get_assets_by_path(d, recursive=True):
                if str(a.asset_class_path.asset_name) != "PrimaryAssetLabel":
                    out.append(str(a.package_name))
    folders, wanted = NAMED_ASSETS.get(folder, ((), None))
    for f in folders:
        for a in ar.get_assets_by_path(f, recursive=True):
            if wanted(str(a.asset_class_path.asset_name), str(a.asset_name)):
                out.append(str(a.package_name))
    return [eal.load_asset(p) for p in sorted(set(out))]


def scenery_chunks():
    for folder, chunk in SCENERY_CHUNKS:
        if not eal.does_directory_exist(folder):
            unreal.log_warning("[OpenTeeGolf assets] No %s: its chunk is skipped" % folder)
            continue
        # (a label's name is its id: each its own)
        name = "OTG_Chunk%d" % chunk
        for old in (folder + "/OTG_ChunkLabel", folder + "/" + name):
            if eal.does_asset_exist(old):
                eal.delete_asset(old)
        label = tools.create_asset(name, folder, unreal.PrimaryAssetLabel, unreal.DataAssetFactory())
        rules = label.get_editor_property("rules")
        rules.set_editor_property("chunk_id", chunk)
        rules.set_editor_property("cook_rule", unreal.PrimaryAssetCookRule.ALWAYS_COOK)
        rules.set_editor_property("apply_recursively", True)
        label.set_editor_property("rules", rules)
        named = named_assets(folder)
        label.set_editor_property("label_assets_in_my_directory", False)
        label.set_editor_property("explicit_assets", named)
        eal.save_loaded_asset(label)
        log("%s: chunk %d, %d assets named" % (folder, chunk, len(named)))
        if not named:
            unreal.log_warning("[OpenTeeGolf assets] %s: nothing named for its chunk" % folder)


# Easy Waterscape's water meshes out of ray tracing. Its Blueprint holds its legacy water surface
# (SM_waterMesh_A_LOD0-3, millions of triangles) even in the clipmap and custom mesh modes the game
# uses, and each mesh that supports ray tracing keeps its ray tracing geometry in memory all the time:
# ~190 MB, the warning over the budget's fifth on screen. The game keeps the water itself out of ray
# tracing anyway (OTGWater.cpp UpdateTidewright). Only the flag: the meshes aren't rebuilt otherwise
def ews_no_ray_tracing():
    folder = "/Game/EasyWaterscape/System/StaticMeshes"
    if not eal.does_directory_exist(folder):
        return
    n = 0
    for p in eal.list_assets(folder, recursive=True, include_folder=False):
        m = eal.load_asset(p)
        if isinstance(m, unreal.StaticMesh) and m.get_editor_property("support_ray_tracing"):
            m.set_editor_property("support_ray_tracing", False)
            eal.save_loaded_asset(m, False)
            n += 1
    log("Easy Waterscape: %d water meshes out of ray tracing" % n)


def fab_usage():
    """The Megascans plants (Content/Fab) are drawn as instances (OTGGrass.cpp), and their materials
    - the far billboards' above all - must say they may be: without it Unreal draws them with its
    default material, dark smudges across the meadows. Their base materials get the flag (Fab's
    content isn't in git, so it's set here each time)."""
    if not eal.does_directory_exist("/Game/Fab"):
        return
    done = set()
    # (and the Fab props the bridge designer puts up in rows: the wooden fence - OTGCourseBridges.cpp)
    paths = list(eal.list_assets("/Game/Fab/Megascans/Plants", recursive=True, include_folder=False))
    for f in FAB_PROP_FOLDERS:
        if eal.does_directory_exist(f):
            paths += eal.list_assets(f, recursive=True, include_folder=False)
    for path in paths:
        if not path.split(".")[-1].startswith("MI_"):
            continue
        mi = eal.load_asset(path)
        base = mi.get_base_material() if mi else None
        if not base or base.get_path_name() in done:
            continue
        done.add(base.get_path_name())
        changed = False
        for flag in ("used_with_instanced_static_meshes",):
            if not base.get_editor_property(flag):
                base.set_editor_property(flag, True)
                changed = True
        if changed:
            unreal.MaterialEditingLibrary.recompile_material(base)
            eal.save_loaded_asset(base)
        log("Fab material %s: instanced ok%s" % (base.get_name(), " (set)" if changed else ""))


# The KiteDemo pack's folders the game uses (OTGKiteDemo.h; DefaultGame.ini cooks the same ones)
KITE_DIRS = ("Foliage/Flowers/Heather", "Foliage/Flowers/Yarrow", "Foliage/Flowers/Buttercup", "Foliage/Flowers/FieldScabious",
             "Foliage/Ferns", "Foliage/BogMyrtle_01", "Foliage/BogMyrtleBush_01", "Foliage/BogMyrtleBush_02", "Foliage/Grass/FieldGrass",
             "Foliage/Leaves", "Trees/ScotsPine_01", "Trees/ScotsPineTall_01", "Trees/HillTree_02", "Trees/HillTree_Tall_02",
             "Rocks/Medium_Boulder_001", "Rocks/Medium_Boulder_002", "Rocks/River_Rock_01", "Rocks/Boulder_05a",
             "Rocks/LargePlainsBoulder002", "Rocks/Large_Volcanic_Rock_001")


def kite_usage():
    """KiteDemo's plants, trees and rocks are drawn as instances too (OTGRuntimeCourse.cpp), and its
    trees' and rocks' materials don't say they may be (Unreal's grey default instead). Their base
    materials get the flag. KiteDemo isn't in git: done here each time. (Its meshes, made in an
    older Unreal, ask to be saved again - they're rebuilt at each load - but saving one while its
    build is still reading it brings the editor down: left as they are.)"""
    if not eal.does_directory_exist("/Game/KiteDemo"):
        return
    done = set()
    for d in KITE_DIRS:
        folder = "/Game/KiteDemo/Environments/" + d
        if not eal.does_directory_exist(folder):
            unreal.log_warning("[OpenTeeGolf assets] No %s" % folder)
            continue
        for path in eal.list_assets(folder, recursive=True, include_folder=False):
            if eal.find_asset_data(path).asset_class_path.asset_name not in ("Material", "MaterialInstanceConstant"):
                continue
            a = eal.load_asset(path)
            if not isinstance(a, unreal.MaterialInterface):
                continue
            base = a.get_base_material()
            if not base or base.get_path_name() in done:
                continue
            done.add(base.get_path_name())
            if not base.get_editor_property("used_with_instanced_static_meshes"):
                base.set_editor_property("used_with_instanced_static_meshes", True)
                unreal.MaterialEditingLibrary.recompile_material(base)
                eal.save_loaded_asset(base)
                log("KiteDemo material %s: instanced (set)" % base.get_name())
    log("KiteDemo: %d materials checked" % len(done))


# The Megascans plants' colours (OTGGrass.cpp's kinds), multiplied in by their material's own tint
# ("Tint Base Color" on, "Base Color Tint": 0.5 grey leaves a colour as it is). As they come, each
# plant is its own colour, so each kind's plants get one tint, pulling them to one colour (the rough's
# tufts are the game's own grass now, in the rough's colours: build_course.py's rough_clump):
#   the tall grass: heathland - fescue a muted heather brown with a little mauve, the wild and tundra
#   grass between its drifts an olive green (a bronze olive read as pale yellow clumps from afar)
FAB_TINTS = {
    (0.12, 0.085, 0.09): ("Tall_Grass_rbEkI", "Tall_Grass_rbEkP", "Tall_Grass_rbEla"),
    (0.075, 0.095, 0.05): ("Wild_Grass_vczndjqja", "Tundra_Grass_wk2oaeyqx", "Grass_smdrailr", "Grass_slBm1"),
}


def fab_tints():
    """Fab's content isn't in git, so the tints are set here each time: on each plant's material and
    its billboard's (the same colour far off)."""
    if not eal.does_directory_exist("/Game/Fab"):
        return
    mel = unreal.MaterialEditingLibrary
    for tint, plants in FAB_TINTS.items():
        for plant in plants:
            folder = "/Game/Fab/Megascans/Plants/" + plant
            if not eal.does_directory_exist(folder):
                unreal.log_warning("[OpenTeeGolf assets] No %s: not tinted" % folder)
                continue
            for path in eal.list_assets(folder, recursive=True, include_folder=False):
                if not path.split(".")[-1].startswith("MI_"):
                    continue
                mi = eal.load_asset(path)
                if not isinstance(mi, unreal.MaterialInstanceConstant):
                    continue
                try:
                    mel.set_material_instance_static_switch_parameter_value(mi, "Tint Base Color", True)
                    mel.set_material_instance_vector_parameter_value(mi, "Base Color Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 0.0))
                    # (and the light through the blades, the same way: untinted, a clump lit from
                    # behind still glowed its own yellow)
                    mel.set_material_instance_static_switch_parameter_value(mi, "Tint Translucency", True)
                    mel.set_material_instance_vector_parameter_value(mi, "Translucency Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 0.0))
                    # Match the generated tall grass in direct sun, including the distant billboards.
                    # Fescue amplifies transmitted light up to 5x. Cap only that gain, keeping the
                    # plant's saturation and the grass designer's brightness adjustment.
                    through = mel.get_material_instance_vector_parameter_value(mi, "Translucency Controls")
                    if through.g > 1.2:
                        through.g = 1.2
                        mel.set_material_instance_vector_parameter_value(mi, "Translucency Controls", through)
                    for param in ("Constant Specular", "Specular Leaves", "Specular Branches"):
                        mel.set_material_instance_scalar_parameter_value(mi, param, 0.06)
                    mel.update_material_instance(mi)
                    eal.save_loaded_asset(mi)
                    log("Fab tint %s: %s" % (mi.get_name(), tint))
                except Exception as e:
                    unreal.log_warning("[OpenTeeGolf assets] %s not tinted: %s" % (path, e))


# Greenleaf's shrubs (Content/GV_FreeShrubsPack, OTGKiteDemo.h gv_shrubs / gv_bushes) toned to the trees
# over them: their leaves as made - "Color Intensity" 0.8 under a yellow "Color Tint", glowing through
# at full strength - read as a bright lime hedge under the woods' dark green. (The game's own draw
# settings for them - shadows, no wind - are OTGGrass.cpp's)
GV_LEAF = {"Color Intensity": 0.5, "SSS Color Intensity": 0.55}
GV_LEAF_TINT = (0.78, 0.9, 0.42)


def gv_tints():
    folder = "/Game/GV_FreeShrubsPack/Materials/Shrubs"
    if not eal.does_directory_exist(folder):
        return
    mel = unreal.MaterialEditingLibrary
    n = 0
    for path in eal.list_assets(folder, recursive=True, include_folder=False):
        if "MI_Shrub_Leaf_" not in path:
            continue
        mi = eal.load_asset(path)
        if not isinstance(mi, unreal.MaterialInstanceConstant):
            continue
        try:
            for k, v in GV_LEAF.items():
                mel.set_material_instance_scalar_parameter_value(mi, k, v)
            mel.set_material_instance_vector_parameter_value(mi, "Color Tint", unreal.LinearColor(GV_LEAF_TINT[0], GV_LEAF_TINT[1], GV_LEAF_TINT[2], 0.0))
            mel.update_material_instance(mi)
            eal.save_loaded_asset(mi)
            n += 1
        except Exception as e:
            unreal.log_warning("[OpenTeeGolf assets] %s not toned: %s" % (path, e))
    log("Greenleaf shrub leaves toned: %d" % n)


def grass_icons():
    """The grass biome studio's pictures (unreal/grass_icons/<kind>.png, from grass_icons.ps1): UI
    textures, /Game/OpenTeeGolf/Game/Runtime/GrassIcons/T_GrassIcon_<kind>, which the studio shows beside
    each kind's name (SOTGStudio::Picture). Small and uncompressed-looking: no mips, the UI's group."""
    src = os.path.join(os.environ.get("OTG_SCRIPT_DIR", os.path.dirname(os.path.abspath(__file__))), "grass_icons")
    if not os.path.isdir(src):
        return
    dest = FOLDER + "/Runtime/GrassIcons"
    # (made afresh: a picture dropped from grass_icons goes from the game too)
    if eal.does_directory_exist(dest):
        eal.delete_directory(dest)
    tasks = []
    for f in sorted(os.listdir(src)):
        if not f.lower().endswith(".png"):
            continue
        safe = "".join(c if c.isalnum() else "_" for c in f[:-4])
        t = unreal.AssetImportTask()
        t.filename = os.path.join(src, f)
        t.destination_path = dest
        t.destination_name = "T_GrassIcon_" + safe
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    for t in tasks:
        path = dest + "/" + t.destination_name
        tex = eal.load_asset(path)
        if not tex:
            unreal.log_warning("[OpenTeeGolf assets] grass picture not made: %s" % path)
            continue
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("srgb", True)
        eal.save_loaded_asset(tex)
    log("grass pictures: %d" % len(tasks))


def practice_cards():
    """The main menu's Practice cards' pictures (unreal/practice_cards/<mode>.png, from practice_cards.ps1):
    UI textures, /Game/OpenTeeGolf/Game/Runtime/PracticeCards/T_PracticeCard_<mode>, which the card shows
    (SOTGMainMenu::PracticePicture). The UI's group, no mips, kept sharp."""
    src = os.path.join(os.environ.get("OTG_SCRIPT_DIR", os.path.dirname(os.path.abspath(__file__))), "practice_cards")
    if not os.path.isdir(src):
        return
    dest = FOLDER + "/Runtime/PracticeCards"
    if eal.does_directory_exist(dest):
        eal.delete_directory(dest)
    tasks = []
    for f in sorted(os.listdir(src)):
        if not f.lower().endswith(".png"):
            continue
        safe = "".join(c if c.isalnum() else "_" for c in f[:-4])
        t = unreal.AssetImportTask()
        t.filename = os.path.join(src, f)
        t.destination_path = dest
        t.destination_name = "T_PracticeCard_" + safe
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    for t in tasks:
        path = dest + "/" + t.destination_name
        tex = eal.load_asset(path)
        if not tex:
            unreal.log_warning("[OpenTeeGolf assets] practice card picture not made: %s" % path)
            continue
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("srgb", True)
        eal.save_loaded_asset(tex)
    log("practice card pictures: %d" % len(tasks))


def fab_surfaces():
    """The Fab grass surfaces' maps the game uses (fab_turf_maps: 4K where a surface has them, else 2K) -
    the mown turf's textures (build_course.py TURF_SLOTS) - never streamed: the ground reads them in
    Custom HLSL at world-position UVs, which texture streaming can't measure, so streamed they could sit
    at a low mip and the turf go soft. ~11 MB a surface at 2K, ~45 MB at 4K; only the ones a course uses
    loaded. The 4K ones in TEXTUREGROUP_Project02, which DefaultDeviceProfiles.ini lets cook at 4096 -
    the world's textures are capped at 2048."""
    if not eal.does_directory_exist(FAB_SURFACES):
        return
    wanted = fab_turf_maps()
    n = k4 = 0
    for path in eal.list_assets(FAB_SURFACES, recursive=True, include_folder=False):
        name = path.split(".")[-1]
        if name not in wanted:
            continue
        t = eal.load_asset(path)
        if not isinstance(t, unreal.Texture2D):
            continue
        changed = False
        if not t.get_editor_property("never_stream"):
            t.set_editor_property("never_stream", True)
            changed = True
        # (their mips sharpened - colour and bumps, the ORM's roughness left: the turf seen along the
        # ground reads a smaller mip a few metres out, and the plain average blurred its blades)
        mips = {"B": unreal.TextureMipGenSettings.TMGS_SHARPEN4, "N": unreal.TextureMipGenSettings.TMGS_SHARPEN2}.get(name.rsplit("_", 1)[-1])
        if mips is not None and t.get_editor_property("mip_gen_settings") != mips:
            t.set_editor_property("mip_gen_settings", mips)
            changed = True
        if "_4K_" in name:
            k4 += 1
            if t.get_editor_property("lod_group") != unreal.TextureGroup.TEXTUREGROUP_PROJECT02:
                t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_PROJECT02)
                changed = True
        if changed:
            eal.save_loaded_asset(t)
            n += 1
    log("Fab grass surfaces: %d maps (%d of them 4K), %d changed" % (len(wanted), k4, n))


GOLF_TURF_TEXTURES = "/Game/GolfTurf/Textures"


def golf_turf_surfaces():
    """The golf turf pack's maps (build_course.py GOLF_TURF), as fab_surfaces has the Fab ones: never streamed,
    the colour's and bumps' mips sharpened. Left at the world's 2048 (their sources are 4K): the ground
    starts with six of them, each its own - at 4K that alone was ~400 MB of video memory."""
    if not eal.does_directory_exist(GOLF_TURF_TEXTURES):
        return
    n = total = 0
    for path in eal.list_assets(GOLF_TURF_TEXTURES, recursive=True, include_folder=False):
        t = eal.load_asset(path)
        if not isinstance(t, unreal.Texture2D):
            continue
        total += 1
        changed = False
        if not t.get_editor_property("never_stream"):
            t.set_editor_property("never_stream", True)
            changed = True
        mips = {"BC": unreal.TextureMipGenSettings.TMGS_SHARPEN4, "N": unreal.TextureMipGenSettings.TMGS_SHARPEN2}.get(t.get_name().rsplit("_", 1)[-1])
        if mips is not None and t.get_editor_property("mip_gen_settings") != mips:
            t.set_editor_property("mip_gen_settings", mips)
            changed = True
        if changed:
            eal.save_loaded_asset(t)
            n += 1
    log("Golf turf pack: %d maps, %d changed" % (total, n))


if not eal.does_directory_exist(FOLDER):
    eal.make_directory(FOLDER)
grass_icons()
practice_cards()
fab_usage()
# (the Tidewright water's material uses CalculateLevelOfDetail in Custom HLSL, which ray-tracing
# hit shaders can't: with the game's ray tracing on, the whole material failed and the water drew as
# nothing. Guarded to level 0 there - OTGPackTools::GuardRayTracingLod; already done, it does nothing)
try:
    log("Tidewright ray-tracing guard: %d nodes" % unreal.OTGPackTools.guard_ray_tracing_lod("/Tidewright"))
except Exception as e:
    unreal.log_warning("[OpenTeeGolf assets] Tidewright ray-tracing guard: %s" % e)
fab_tints()
gv_tints()
fab_surfaces()
golf_turf_surfaces()
kite_usage()
rain()
green_heat()
# the clouds: make_sky.py
_sky = os.path.join(os.environ.get("OTG_SCRIPT_DIR", os.path.dirname(os.path.abspath(__file__))), "make_sky.py")
exec(compile(open(_sky, encoding="utf-8").read(), _sky, "exec"), {"__name__": "__main__", "__file__": _sky})
# a ball's splash into the water: make_splash.py
_splash = os.path.join(os.environ.get("OTG_SCRIPT_DIR", os.path.dirname(os.path.abspath(__file__))), "make_splash.py")
exec(compile(open(_splash, encoding="utf-8").read(), _splash, "exec"), {"__name__": "__main__", "__file__": _splash})
course_level()
ews_no_ray_tracing()
scenery_chunks()
# the pieces exported courses are built from at run time: build_course.py in game-assets mode
os.environ["OTG_RUNTIME"] = "1"
os.environ["OTG_CONTENT"] = FOLDER + "/Runtime"
_build = os.path.join(os.environ.get("OTG_SCRIPT_DIR", os.path.dirname(os.path.abspath(__file__))), "build_course.py")
_bg = {"__name__": "__main__", "__file__": _build}
exec(compile(open(_build, encoding="utf-8").read(), _build, "exec"), _bg)
# the game's own turf, every mowing height (make_turf.py: in build_course.py's namespace, its helpers)
_turf = os.path.join(os.environ.get("OTG_SCRIPT_DIR", os.path.dirname(os.path.abspath(__file__))), "make_turf.py")
exec(compile(open(_turf, encoding="utf-8").read(), _turf, "exec"), _bg)
open(os.path.join(os.environ.get("OTG_SCRIPT_DIR", "."), "assets_done.txt"), "w").write("ok")
