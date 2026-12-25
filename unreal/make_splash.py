# SPDX-License-Identifier: MIT
# The splash a ball throws up going into the water, made headless in the game project (make_game_assets.py
# runs this; on its own: OTG_SCRIPT_DIR set, -run=pythonscript). Into /Game/OpenTeeGolf/Game:
#
#   M_WaterDroplet: lit, glassy drops of water, on the engine's sphere
#   M_WaterSpray:   a soft, pale drop on a sprite, for the fine spray
#   M_WaterRing:    the waves that spread from it (ours, not uopengolf's): the water there, bent by them
#   NS_WaterSplash: a crown of drops and fine spray leaning the way the ball was going, the jet that rises
#                   as the hole closes. Its shape comes from the game,
#                   by the ball's speed and angle (otg::splash::ShapeFor, OTGSplash.h), as user parameters.
#
# From uopengolf's course_water.py (https://github.com/digitalhand/uopengolf, Copyright (c) 2026 uopengolf
# contributors, MIT: see NOTICE.md). Python can't set a Niagara module's inputs: OTGNiagaraTools (C++,
# OpenTeeGolfEditor) does.

import unreal as ue

FOLDER = "/Game/OpenTeeGolf/Game"
MAT = ue.MaterialEditingLibrary
EAL = ue.EditorAssetLibrary
DROPLET = "M_WaterDroplet"
SPRAY = "M_WaterSpray"
RING = "M_WaterRing"
SPLASH = "NS_WaterSplash"
# (as OTGSplash.h has them: it works out from these where and when the drops land)
GRAVITY_CM_S2 = 981.0
DROP_DRAG_PER_S = 0.6

SPLASH_TEMPLATE_SYSTEM = "/Niagara/DefaultAssets/Templates/Systems/DirectionalBurst"
SPLASH_TEMPLATE_EMITTER = "/Niagara/DefaultAssets/Templates/Emitters/DirectionalBurst"
MODULES = "/Niagara/Modules/Update"
SPHERE = "/Engine/BasicShapes/Sphere.Sphere"
SPHERE_RADIUS_CM = 50.0
# A steady per-drop random from its id (the classic shader hash), as an expression can hold no random of its own.
DROP_RANDOM = "frac(sin(float(Particles.UniqueID) * 12.9898) * 43758.5453)"
# The crown's cone: up, leaning the way the ball travels, further for a ball coming in flatter.
CROWN_AXIS = "normalize(float3(0.0, 0.0, 1.0) + User.Lean * User.Direction)"
# Gone where it falls back through the surface.
BELOW_SURFACE = "Particles.Position.z < Engine.Owner.Position.z && Particles.Velocity.z < 0.0"
# Each drop emitter: its count and speed parameters (set per splash), when the drops leave (s), the share of the speed
# the slowest drop leaves with, its cone (axis as HLSL, outer and inner angle from it, deg) and drop radii (cm). The
# kinematics are otg::splash's: a crown 55-80 deg up; a jet straight up, its drops' speeds spread so they rise as a
# column that breaks up at its tip.
DROPS = {
    "Crown": ("User.CrownCount", "User.CrownSpeed", 0.0, 0.6, CROWN_AXIS, 35.0, 10.0, (0.25, 0.95)),
    "Jet": ("User.JetCount", "User.JetSpeed", 0.12, 0.45, "float3(0.0, 0.0, 1.0)", 3.0, 0.0, (0.35, 1.1)),
}
USER_FLOATS = ("User.CrownCount", "User.CrownSpeed", "User.Lean", "User.FineSprayCount", "User.FineSpraySpeed", "User.JetCount",
               "User.JetSpeed")
USER_VECTORS = (("User.Direction", (1.0, 0.0, 0.0)), ("User.Wind", (0.0, 0.0, 0.0)))
# Fine spray: sprite sizes (cm, before streaking along the flight) and how pale each is; it is many of them together
# that read white.
FINE_SPRAY_SIZE_CM = (0.5, 1.3)
FINE_SPRAY_ALPHA = 0.35

# A soft round drop on a sprite: opaque in the middle, gone at the edge.
SPRAY_DROP_HLSL = r"""
float R = length(UV * 2.0 - 1.0);
return pow(saturate(1.0 - R), 1.5);
"""


def asset_path(name):
    return f"{FOLDER}/{name}"


def material(name):
    if EAL.does_asset_exist(asset_path(name)):
        made = ue.load_asset(asset_path(name))
        MAT.delete_all_material_expressions(made)
        return made
    return ue.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, ue.Material, ue.MaterialFactoryNew())


def node(owner, expression_class, desc, **props):
    expression = MAT.create_material_expression(owner, expression_class, 0, 0)
    expression.set_editor_property("desc", desc)
    for key, value in props.items():
        expression.set_editor_property(key, value)
    return expression


def connect(source, target, pin, source_output=""):
    if not MAT.connect_material_expressions(source, source_output, target, pin):
        raise RuntimeError(f"Cannot connect {source.get_name()}.{source_output} to {target.get_name()}.{pin}")


def output(owner, source, prop, source_output=""):
    if not MAT.connect_material_property(source, source_output, prop):
        raise RuntimeError(f"{owner.get_name()}: cannot connect {prop}")


def custom(owner, desc, code, inputs, output_type):
    """A Custom HLSL node; inputs maps a pin's name to (expression, its output's name)."""
    pins = []
    for name in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    expression = node(owner, ue.MaterialExpressionCustom, desc, code=code, output_type=output_type, inputs=pins, description=desc)
    for name, (source, source_output) in inputs.items():
        connect(source, expression, name, source_output)
    return expression


def scalar(owner, name, default, group, sort=0):
    return node(owner, ue.MaterialExpressionScalarParameter, name, parameter_name=name, default_value=default, group=group, sort_priority=sort)


def vector(owner, name, rgba, group, sort=0):
    return node(owner, ue.MaterialExpressionVectorParameter, name, parameter_name=name, default_value=ue.LinearColor(*rgba), group=group, sort_priority=sort)


def linear_color(hex_rgb):
    """(hex colours are sRGB; a material's are linear)"""
    def channel(offset):
        value = int(hex_rgb[offset:offset + 2], 16) / 255.0
        return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4
    return tuple(channel(offset) for offset in (0, 2, 4)) + (1.0,)


def save(asset):
    if not EAL.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"{asset.get_name()} wasn't saved")
    return asset


def finish_material(made):
    MAT.layout_material_expressions(made)
    MAT.recompile_material(made)
    return save(made)


def droplet():
    """M_WaterDroplet: lit, glassy drops of water, on the splash's mesh particles."""
    drop = material(DROPLET)
    drop.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    drop.set_editor_property("translucency_lighting_mode", ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    drop.set_editor_property("used_with_niagara_mesh_particles", True)
    output(drop, vector(drop, "Colour", (0.42, 0.47, 0.48, 1.0), "Droplet", 0), ue.MaterialProperty.MP_BASE_COLOR)
    output(drop, scalar(drop, "Opacity", 0.45, "Droplet", 1), ue.MaterialProperty.MP_OPACITY)
    output(drop, scalar(drop, "Roughness", 0.05, "Droplet", 2), ue.MaterialProperty.MP_ROUGHNESS)
    output(drop, scalar(drop, "Specular", 0.5, "Droplet", 3), ue.MaterialProperty.MP_SPECULAR)
    return finish_material(drop)


def spray():
    """M_WaterSpray: a soft, pale drop on a sprite, lit by the light around it rather than as a surface, so a crowd of
    them reads as fine spray or mist. The particle's colour tints it and its alpha sets how pale each one is."""
    drop = material(SPRAY)
    drop.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    drop.set_editor_property("translucency_lighting_mode", ue.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    drop.set_editor_property("used_with_niagara_sprites", True)
    shape = custom(drop, "Drop", SPRAY_DROP_HLSL, {
        "UV": (node(drop, ue.MaterialExpressionTextureCoordinate, "UV"), ""),
    }, ue.CustomMaterialOutputType.CMOT_FLOAT1)
    particle = node(drop, ue.MaterialExpressionParticleColor, "ParticleColor")
    tint = node(drop, ue.MaterialExpressionMultiply, "Tint")
    connect(vector(drop, "Colour", linear_color("E8EEF0"), "Spray", 0), tint, "A")
    connect(particle, tint, "B", "RGB")
    pale = node(drop, ue.MaterialExpressionMultiply, "Pale")
    connect(shape, pale, "A")
    connect(particle, pale, "B", "A")
    opacity = node(drop, ue.MaterialExpressionMultiply, "Opacity")
    connect(pale, opacity, "A")
    connect(scalar(drop, "Opacity", 1.0, "Spray", 1), opacity, "B")
    output(drop, tint, ue.MaterialProperty.MP_BASE_COLOR)
    output(drop, opacity, ue.MaterialProperty.MP_OPACITY)
    output(drop, scalar(drop, "Roughness", 0.3, "Spray", 2), ue.MaterialProperty.MP_ROUGHNESS)
    return finish_material(drop)


# The wave's slope, broken up: water thrown about is never smooth, and the steeper it is the rougher. P is the place on
# the sheet (decimetres).
RING_ROUGH_HLSL = r"""
N *= N.z < 0.0 ? -1.0 : 1.0;
float2 G = 0.0;
float Scale = 1.3, Weight = 1.0;
// (from afar only what is still a few pixels wide: finer is speckle, and hides the wave)
float Pixel = max(length(ddx(P)), length(ddy(P)));
for (int O = 0; O < 4; ++O)
{
    float2 Q = mul(float2x2(0.8, -0.6, 0.6, 0.8), P) * Scale + O * 17.3;
    float2 I = floor(Q), F = Q - I;
    float2 U = F * F * (3.0 - 2.0 * F), DU = 6.0 * F * (1.0 - F);
    float A = frac(sin(dot(I, float2(127.1, 311.7))) * 43758.5453);
    float B = frac(sin(dot(I + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
    float C = frac(sin(dot(I + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
    float D = frac(sin(dot(I + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
    G += Weight * saturate(1.5 - 4.0 * Pixel * Scale) * DU * (float2(B - A, C - A) + (A - B - C + D) * U.yx);
    Scale *= 2.1;
    Weight *= 0.75;
}
float2 S = -N.xy / max(N.z, 0.2);
S += G * Rough * saturate(length(S) * 1.5);
return normalize(float3(-S, 1.0));
"""

# Where on the screen the bent water's picture comes from. A mirror tipped towards the eye shows what is higher in the
# sky, as the water nearer the eye does; tipped away, what the water further off does. So: look there instead.
RING_BEND_HLSL = r"""
float2 S = N.xy / max(N.z, 0.2);
float2 T = normalize(V.xy + 1e-5);
float Facing = dot(S, T);
float Side = dot(S, float2(T.y, -T.x));
return clamp(float2(Side, Facing) * Bend, -0.18, 0.18);
"""

# That picture, as bright as a surface at this slope mirrors (Schlick's, for water, against the flat water round it):
# a face turned to the eye mirrors little and shows the dark water in it, one turned away shines.
RING_SHADE_HLSL = r"""
float Tipped = 0.02 + 0.98 * pow(1.0 - saturate(dot(N, V)), 5.0);
float Flat = 0.02 + 0.98 * pow(1.0 - saturate(V.z), 5.0);
float Mirror = clamp((Tipped + 0.08) / (Flat + 0.08), 0.3, 1.9);
// (only ever other water, by its height: not the bank, nor something standing in front)
float4 At = Parameters.SvPosition;
float Level = SvPositionToResolvedTranslatedWorld(float4(At.xy, ConvertToDeviceZ(HereDepth), 1.0)).z;
float There = SvPositionToResolvedTranslatedWorld(float4(At.xy + By * View.ViewSizeAndInvSize.xy, ConvertToDeviceZ(BentDepth), 1.0)).z;
float3 Seen = lerp(Bent, Here, smoothstep(2.0, 7.0, abs(There - Level)));
float Dark = saturate(1.0 - Mirror);
return Seen * lerp(1.0, Mirror, Shine) * lerp(float3(1, 1, 1), Water, Dark);
"""


def ring():
    """M_WaterRing: the waves a splash sends out, on the game's own mesh. It paints nothing of its own: it shows the
    water already drawn there, bent and lit by the wave's slope (the mesh's normals), so it is any water, in any light.
    The vertices' alpha is its opacity (their red: 1 for a raindrop's ring). No depth test, as the hollow lies under the flat water's surface: Front does that job."""
    water = material(RING)
    water.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    water.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    water.set_editor_property("two_sided", True)
    water.set_editor_property("disable_depth_test", True)
    # (with the water, before the weather's haze - a post-process - goes over it: drawn after, as see-through things are
    # by default, it wiped the haze off in dark patches. And the picture it shows has the height fog in it already)
    water.set_editor_property("translucency_pass", ue.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    water.set_editor_property("use_translucency_vertex_fog", False)
    normal = custom(water, "Rough", RING_ROUGH_HLSL, {
        "N": (node(water, ue.MaterialExpressionVertexNormalWS, "Normal"), ""), "P": (node(water, ue.MaterialExpressionTextureCoordinate, "Place"), ""),
        "Rough": (scalar(water, "Rough", 0.22, "Ring", 3), ""),
    }, ue.CustomMaterialOutputType.CMOT_FLOAT3)
    eye = node(water, ue.MaterialExpressionCameraVectorWS, "ToEye")
    depth = node(water, ue.MaterialExpressionPixelDepth, "Depth")
    bend = custom(water, "Bend", RING_BEND_HLSL, {"N": (normal, ""), "V": (eye, ""), "Bend": (scalar(water, "Bend", 0.3, "Ring", 1), "")},
                  ue.CustomMaterialOutputType.CMOT_FLOAT2)
    offset = ue.MaterialSceneAttributeInputMode.OFFSET_FRACTION
    bent = node(water, ue.MaterialExpressionSceneColor, "Bent", input_mode=offset)
    connect(bend, bent, "")
    bent_depth = node(water, ue.MaterialExpressionSceneDepth, "BentDepth", input_mode=offset)
    connect(bend, bent_depth, "")
    here = node(water, ue.MaterialExpressionSceneColor, "Here", input_mode=offset)
    here_depth = node(water, ue.MaterialExpressionSceneDepth, "HereDepth", input_mode=offset)
    shade = custom(water, "Shade", RING_SHADE_HLSL, {
        "N": (normal, ""), "V": (eye, ""), "Bent": (bent, ""), "Here": (here, ""), "BentDepth": (bent_depth, ""), "HereDepth": (here_depth, ""), "By": (bend, ""),
        "Water": (vector(water, "Water", (0.75, 0.85, 0.6, 1.0), "Ring", 0), ""), "Shine": (scalar(water, "Shine", 0.75, "Ring", 2), ""),
    }, ue.CustomMaterialOutputType.CMOT_FLOAT3)
    output(water, shade, ue.MaterialProperty.MP_EMISSIVE_COLOR)
    front = custom(water, "Front", "return Alpha * saturate((Scene - Depth + lerp(160.0, 20.0 + Depth * 0.02, Rain)) / lerp(40.0, 15.0, Rain));", {
        "Alpha": (node(water, ue.MaterialExpressionVertexColor, "Alpha"), "A"),
        "Rain": (node(water, ue.MaterialExpressionVertexColor, "Rain"), "R"), "Scene": (here_depth, ""), "Depth": (depth, ""),
    }, ue.CustomMaterialOutputType.CMOT_FLOAT1)
    output(water, front, ue.MaterialProperty.MP_OPACITY)
    return finish_material(water)


class _Splash:
    """Edits to NS_WaterSplash through UOTGNiagaraTools. A setting that fails is collected, not raised, so one
    run reports them all; structural steps (emitters, compile) raise."""

    def __init__(self, system):
        self.tool = ue.OTGNiagaraTools
        self.system = system
        self.issues = []

    def must(self, result, what):
        if result:
            raise RuntimeError(f"NS_WaterSplash {what}: {result}")

    def soft(self, result, what):
        if result:
            self.issues.append(f"{what}: {result}")
        return not result

    def set(self, emitter, script, module, name, value):
        tool, what = self.tool, f"{emitter} {module}.{name}"
        if isinstance(value, str):
            return self.soft(tool.set_expression(self.system, emitter, script, module, name, value), what)
        if isinstance(value, bool):
            return self.soft(tool.set_bool(self.system, emitter, script, module, name, value), what)
        if isinstance(value, int):
            return self.soft(tool.set_int(self.system, emitter, script, module, name, value), what)
        if isinstance(value, float):
            return self.soft(tool.set_float(self.system, emitter, script, module, name, value), what)
        if isinstance(value, ue.LinearColor):
            return self.soft(tool.set_color(self.system, emitter, script, module, name, value), what)
        if isinstance(value, ue.Vector2D):
            return self.soft(tool.set_vector2(self.system, emitter, script, module, name, value), what)
        return self.soft(tool.set_vector(self.system, emitter, script, module, name, value), what)

    def enum(self, emitter, script, module, name, value):
        return self.soft(self.tool.set_enum(self.system, emitter, script, module, name, value), f"{emitter} {module}.{name}")

    def module(self, emitter, script, path):
        asset = ue.load_asset(path)
        if not asset:
            self.issues.append(f"{path} is missing")
            return False
        return self.soft(self.tool.add_module(self.system, emitter, script, asset), f"{emitter} add {path}")

    def life(self, emitter, low, high):
        self.enum(emitter, "ParticleSpawnScript", "InitializeParticle", "Lifetime Mode", "Random")
        self.set(emitter, "ParticleSpawnScript", "InitializeParticle", "Lifetime Min", low)
        self.set(emitter, "ParticleSpawnScript", "InitializeParticle", "Lifetime Max", high)

    def speed(self, emitter, parameter, slowest):
        """Each drop's launch speed, between slowest and all of the parameter's."""
        self.set(emitter, "ParticleSpawnScript", "AddVelocity", "Velocity Speed", f"{parameter} * lerp({slowest}, 1.0, {DROP_RANDOM})")

    def mesh(self, emitter, mesh, material, facing):
        """Draws the emitter's particles as Mesh in Material in place of its sprites."""
        tool, system = self.tool, self.system
        self.must(tool.add_renderer(system, emitter, ue.load_class(None, "/Script/Niagara.NiagaraMeshRendererProperties")), f"{emitter} mesh renderer")
        self.must(tool.remove_renderer(system, emitter, 0), f"{emitter} remove sprites")
        self.soft(tool.set_renderer_properties(system, emitter, 0, '{"Meshes": [{"Mesh": "%s"}], "bOverrideMaterials": true,'
                                               ' "OverrideMaterials": [{"ExplicitMat": "%s"}], "FacingMode": "%s"}'
                                               % (mesh, material, facing)), f"{emitter} mesh renderer settings")
        return tool.get_renderer_properties(system, emitter, 0)

    def sprites(self, emitter, material, alignment):
        """Draws the emitter's sprites in Material, aligned as given (Unaligned faces the camera; VelocityAligned
        streaks them along their flight)."""
        tool, system = self.tool, self.system
        self.soft(tool.set_renderer_properties(system, emitter, 0, '{"Material": "%s", "Alignment": "%s"}' % (material, alignment)),
                  f"{emitter} sprite renderer settings")
        return tool.get_renderer_properties(system, emitter, 0)

    def burst(self, emitter, count, delay=0.0):
        self.set(emitter, "EmitterUpdateScript", "SpawnBurst_Instantaneous", "Spawn Count", count)
        self.set(emitter, "EmitterUpdateScript", "SpawnBurst_Instantaneous", "Spawn Time", delay)

    def cone(self, emitter, axis, angle, inner):
        """angle and inner from the axis; the module's are the cone's whole width, so twice them. And no pull towards the
        axis (its default has some): the rings are drawn where the drops of an even cone come down."""
        self.set(emitter, "ParticleSpawnScript", "AddVelocity", "Cone Axis", axis)
        self.set(emitter, "ParticleSpawnScript", "AddVelocity", "Cone Angle", 2.0 * angle)
        self.set(emitter, "ParticleSpawnScript", "AddVelocity", "Inner Cone Angle", 2.0 * inner)
        self.set(emitter, "ParticleSpawnScript", "AddVelocity", "Distribution Along Cone Axis", 0.0)

    def air(self, emitter, gravity, drag):
        self.set(emitter, "ParticleUpdateScript", "GravityForce", "Gravity", ue.Vector(0, 0, -gravity))
        self.set(emitter, "ParticleUpdateScript", "Drag", "Drag", drag)

    def kill_below_surface(self, emitter):
        if self.module(emitter, "ParticleUpdateScript", f"{MODULES}/Lifetime/KillParticles"):
            self.set(emitter, "ParticleUpdateScript", "KillParticles", "Kill Particles", BELOW_SURFACE)

    def sprite_size(self, emitter, low, high):
        self.enum(emitter, "ParticleSpawnScript", "InitializeParticle", "Sprite Size Mode", "Random Non-Uniform")
        self.set(emitter, "ParticleSpawnScript", "InitializeParticle", "Sprite Size Min", ue.Vector2D(low, low))
        self.set(emitter, "ParticleSpawnScript", "InitializeParticle", "Sprite Size Max", ue.Vector2D(high, high))

    def colour(self, emitter, alpha):
        self.set(emitter, "ParticleSpawnScript", "InitializeParticle", "Color", ue.LinearColor(1.0, 1.0, 1.0, alpha))

    def no_sprite_stretch(self, emitter):
        """Turns off the template's stretching of sprites by speed (meshes and flat patches are sized otherwise)."""
        self.soft(self.tool.set_module_enabled(self.system, emitter, "ParticleUpdateScript", "ScaleSpriteSizeBySpeed", False),
                  f"{emitter} sprite stretch off")


def material_ref(name):
    """The object path of one of this folder's materials, as a renderer takes it."""
    return f"{asset_path(name)}.{name}"


def splash():
    """NS_WaterSplash, rebuilt from the engine's burst templates (see the module docstring). Returns the system, the
    settings that did not take, and each emitter's resulting stack, for the build's report."""
    tool = ue.OTGNiagaraTools
    path = asset_path(SPLASH)
    system = ue.load_asset(path) if EAL.does_asset_exist(path) else None
    if system:
        # Emptied and rebuilt in place: deleting it and making it again in one session would break it (see Clear).
        edit = _Splash(system)
        edit.must(tool.clear(system), "clear")
    else:
        system = tool.create_system(SPLASH, FOLDER, ue.load_asset(SPLASH_TEMPLATE_SYSTEM))
        if not system:
            raise RuntimeError(f"Could not create {path}")
        edit = _Splash(system)
        for emitter in ("LocationBasedRibbon", "DirectionalBurst"):
            edit.must(tool.remove_emitter(system, emitter), f"remove {emitter}")
    for name in USER_FLOATS:
        edit.must(tool.add_user_float(system, name, 0.0), name)
    for name, default in USER_VECTORS:
        edit.must(tool.add_user_vector(system, name, ue.Vector(*default)), name)

    template = ue.load_asset(SPLASH_TEMPLATE_EMITTER)
    drop_material = material_ref(DROPLET)
    spray_material = material_ref(SPRAY)
    renderers = {}
    for name, (count, speed, delay, slowest, axis, angle, inner, radius) in DROPS.items():
        edit.must(tool.add_emitter(system, template, name), f"add {name}")
        edit.burst(name, f"(int){count}", delay)
        # Long enough for any drop: each is gone where it falls back through the surface.
        edit.life(name, 2.5, 3.0)
        edit.enum(name, "ParticleSpawnScript", "InitializeParticle", "Mesh Scale Mode", "Random Uniform")
        edit.set(name, "ParticleSpawnScript", "InitializeParticle", "Mesh Uniform Scale Min", radius[0] / SPHERE_RADIUS_CM)
        edit.set(name, "ParticleSpawnScript", "InitializeParticle", "Mesh Uniform Scale Max", radius[1] / SPHERE_RADIUS_CM)
        edit.cone(name, axis, angle, inner)
        edit.speed(name, speed, slowest)
        # otg::splash works out from the same gravity and drag where and when these drops land.
        edit.air(name, GRAVITY_CM_S2, DROP_DRAG_PER_S)
        # Drops, not paint: the engine sphere in the glassy water material, stretched a little along its flight.
        edit.no_sprite_stretch(name)
        if edit.module(name, "ParticleUpdateScript", f"{MODULES}/Size/ScaleMeshSizeBySpeed"):
            edit.set(name, "ParticleUpdateScript", "ScaleMeshSizeBySpeed", "Min Scale Factor", ue.Vector(1, 1, 1))
            edit.set(name, "ParticleUpdateScript", "ScaleMeshSizeBySpeed", "Max Scale Factor", ue.Vector(1.8, 1, 1))
            edit.set(name, "ParticleUpdateScript", "ScaleMeshSizeBySpeed", "Speed Threshold", 400.0)
        edit.kill_below_surface(name)
        renderers[name] = edit.mesh(name, SPHERE, drop_material, "Velocity")

    # Fine spray: many small, pale drops on the crown's cone, faster than its big ones and streaked along their flight,
    # so the crown reads as a sheet breaking into spray. Small drops feel the air more.
    edit.must(tool.add_emitter(system, template, "FineSpray"), "add FineSpray")
    edit.burst("FineSpray", "(int)User.FineSprayCount")
    edit.life("FineSpray", 2.5, 3.0)
    edit.sprite_size("FineSpray", *FINE_SPRAY_SIZE_CM)
    edit.colour("FineSpray", FINE_SPRAY_ALPHA)
    edit.cone("FineSpray", CROWN_AXIS, 40.0, 12.0)
    edit.speed("FineSpray", "User.FineSpraySpeed", 0.5)
    edit.air("FineSpray", GRAVITY_CM_S2, 1.2)
    edit.set("FineSpray", "ParticleUpdateScript", "ScaleColor", "ScaleA", False)
    edit.set("FineSpray", "ParticleUpdateScript", "ScaleSpriteSizeBySpeed", "Min Scale Factor", ue.Vector2D(1.0, 1.0))
    edit.set("FineSpray", "ParticleUpdateScript", "ScaleSpriteSizeBySpeed", "Max Scale Factor", ue.Vector2D(0.8, 4.0))
    edit.set("FineSpray", "ParticleUpdateScript", "ScaleSpriteSizeBySpeed", "Velocity Threshold", 600.0)
    edit.kill_below_surface("FineSpray")
    renderers["FineSpray"] = edit.sprites("FineSpray", spray_material, "VelocityAligned")

    edit.must(tool.compile(system), "compile")
    edit.must(tool.check_graphs(system), "graph links")
    report = "\n".join(f"== {name}\n{tool.describe(system, name)}\nRENDERER {renderers[name]}" for name in renderers)
    save(system)
    return system, edit.issues, report


droplet()
spray()
ring()
_made, _issues, _report = splash()
for _line in _report.split("\n"):
    ue.log("[OpenTeeGolf splash] " + _line)
if _issues:
    raise RuntimeError("NS_WaterSplash: " + "; ".join(_issues))
ue.log("[OpenTeeGolf assets] NS_WaterSplash made")
