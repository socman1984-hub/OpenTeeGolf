# SPDX-License-Identifier: MIT
# The splash a ball throws up going into the water, made headless in the game project (make_game_assets.py
# runs this; on its own: OTG_SCRIPT_DIR set, -run=pythonscript). Into /Game/OpenTeeGolf/Game:
#
#   M_WaterDroplet: lit, glassy drops of water, on the engine's sphere
#   M_WaterSpray:   a soft, pale drop on a sprite, for the fine spray and the mist
#   M_WaterFoam:    the froth left where the ball went in, thinning in patches and popping as it ages
#   M_WaterRing:    the rings that spread from it (ours, not uopengolf's), on the game's own mesh
#   NS_WaterSplash: a crown of drops and fine spray leaning the way the ball was going, the jet that rises
#                   as the hole closes, a fast ball's mist and the froth. Its shape comes from the game,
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
FOAM = "M_WaterFoam"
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
# The froth's plane is 100 cm across at scale 1 (User.FoamScale).
PLANE = "/Engine/BasicShapes/Plane.Plane"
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
    "Crown": ("User.CrownCount", "User.CrownSpeed", 0.0, 0.6, CROWN_AXIS, 35.0, 10.0, (0.4, 1.3)),
    "Jet": ("User.JetCount", "User.JetSpeed", 0.12, 0.45, "float3(0.0, 0.0, 1.0)", 3.0, 0.0, (0.6, 1.6)),
}
USER_FLOATS = ("User.CrownCount", "User.CrownSpeed", "User.Lean", "User.FineSprayCount", "User.FineSpraySpeed", "User.JetCount",
               "User.JetSpeed", "User.MistCount", "User.FoamScale")
USER_VECTORS = (("User.Direction", (1.0, 0.0, 0.0)), ("User.Wind", (0.0, 0.0, 0.0)))
# Fine spray: sprite sizes (cm, before streaking along the flight) and how pale each is; it is many of them together
# that read white.
FINE_SPRAY_SIZE_CM = (0.5, 1.3)
FINE_SPRAY_ALPHA = 0.5
# Mist: a few faint, broad puffs that slow quickly in the air and drift with the wind.
MIST_SIZE_CM = (20.0, 45.0)
MIST_ALPHA = 0.025
MIST_DRAG_PER_S = 3.0
# Froth: how long it lasts and how fast it drifts with the surface, a share of the wind (m/s to cm/s).
FOAM_LIFE_S = (2.2, 3.0)
FOAM_DRIFT = 3.0

# A soft round drop on a sprite: opaque in the middle, gone at the edge.
SPRAY_DROP_HLSL = r"""
float R = length(UV * 2.0 - 1.0);
return pow(saturate(1.0 - R), 1.5);
"""

# Froth over the particle's life T (0 to 1): the films between bubbles (where the nearest two cells of a jittered grid
# are about as close), thinned in coarse patches that open up as it ages, inside a soft round edge. Seed moves the
# pattern so no two look alike.
FOAM_HLSL = r"""
float2 P = UV * 2.0 - 1.0;
float R = length(P);
float2 G = UV * 22.0 + Seed * 37.0;
float2 I = floor(G);
float2 F = frac(G);
float D1 = 8.0;
float D2 = 8.0;
for (int Y = -1; Y <= 1; ++Y)
{
    for (int X = -1; X <= 1; ++X)
    {
        float2 C = float2(X, Y);
        float2 H = frac(sin(float2(dot(I + C, float2(127.1, 311.7)), dot(I + C, float2(269.5, 183.3)))) * 43758.5453);
        float D = length(C + H - F);
        if (D < D1) { D2 = D1; D1 = D; } else if (D < D2) { D2 = D; }
    }
}
float Film = lerp(0.1, 1.0, 1.0 - smoothstep(0.0, 0.2, D2 - D1));
float2 Q = UV * 3.0 + Seed * 11.0;
float2 Q0 = floor(Q);
float2 Qf = frac(Q);
Qf = Qf * Qf * (3.0 - 2.0 * Qf);
float A = frac(sin(dot(Q0, float2(12.9898, 78.233))) * 43758.5453);
float B = frac(sin(dot(Q0 + float2(1, 0), float2(12.9898, 78.233))) * 43758.5453);
float C2 = frac(sin(dot(Q0 + float2(0, 1), float2(12.9898, 78.233))) * 43758.5453);
float D3 = frac(sin(dot(Q0 + float2(1, 1), float2(12.9898, 78.233))) * 43758.5453);
float Patch = lerp(lerp(A, B, Qf.x), lerp(C2, D3, Qf.x), Qf.y);
float Open = smoothstep(0.15 + T * 0.8, 0.6 + T * 0.8, Patch);
float Edge = smoothstep(0.0, 0.75, 1.0 - R);
return Film * Open * Edge * pow(saturate(1.0 - T), 1.2);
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
    output(drop, vector(drop, "Colour", linear_color("E4EEF0"), "Droplet", 0), ue.MaterialProperty.MP_BASE_COLOR)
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


def foam():
    """M_WaterFoam: the froth left where a ball went in, on a flat mesh particle: lit films between bubbles that thin in
    patches and pop over the particle's life, no two patches alike."""
    froth = material(FOAM)
    froth.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    froth.set_editor_property("translucency_lighting_mode", ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    froth.set_editor_property("used_with_niagara_mesh_particles", True)
    mask = custom(froth, "Froth", FOAM_HLSL, {
        "UV": (node(froth, ue.MaterialExpressionTextureCoordinate, "UV"), ""),
        "T": (node(froth, ue.MaterialExpressionParticleRelativeTime, "Age"), ""),
        "Seed": (node(froth, ue.MaterialExpressionParticleRandom, "Seed"), ""),
    }, ue.CustomMaterialOutputType.CMOT_FLOAT1)
    opacity = node(froth, ue.MaterialExpressionMultiply, "Opacity")
    connect(mask, opacity, "A")
    connect(scalar(froth, "Opacity", 0.45, "Foam", 1), opacity, "B")
    output(froth, vector(froth, "Colour", linear_color("EEF2F0"), "Foam", 0), ue.MaterialProperty.MP_BASE_COLOR)
    output(froth, opacity, ue.MaterialProperty.MP_OPACITY)
    output(froth, scalar(froth, "Roughness", 0.35, "Foam", 2), ue.MaterialProperty.MP_ROUGHNESS)
    output(froth, scalar(froth, "Specular", 0.5, "Foam", 3), ue.MaterialProperty.MP_SPECULAR)
    return finish_material(froth)


def ring():
    """M_WaterRing: the rings a splash sends out, on the game's own mesh: a skin of water whose slope (the mesh's normals)
    mirrors another part of the sky than the flat water round it. UV.y is its opacity. Lit, so it is as bright as the
    day is, under a grey sky too."""
    water = material(RING)
    water.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    water.set_editor_property("translucency_lighting_mode", ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    uv = node(water, ue.MaterialExpressionTextureCoordinate, "UV")
    fade = node(water, ue.MaterialExpressionComponentMask, "Fade", r=False, g=True, b=False, a=False)
    connect(uv, fade, "")
    opacity = node(water, ue.MaterialExpressionMultiply, "Opacity")
    connect(fade, opacity, "A")
    connect(scalar(water, "Opacity", 0.36, "Ring", 1), opacity, "B")
    output(water, vector(water, "Colour", (0.015, 0.03, 0.035, 1.0), "Ring", 0), ue.MaterialProperty.MP_BASE_COLOR)
    output(water, opacity, ue.MaterialProperty.MP_OPACITY)
    output(water, scalar(water, "Roughness", 0.08, "Ring", 2), ue.MaterialProperty.MP_ROUGHNESS)
    output(water, scalar(water, "Specular", 0.3, "Ring", 3), ue.MaterialProperty.MP_SPECULAR)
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

    # Mist: a fast plunge's few faint, broad puffs, slowing quickly in the air and carried off by the wind (an
    # acceleration that, against their drag, brings them to the wind's speed), fading as they go.
    edit.must(tool.add_emitter(system, template, "Mist"), "add Mist")
    edit.burst("Mist", "(int)User.MistCount", 0.02)
    edit.life("Mist", 0.9, 1.6)
    edit.sprite_size("Mist", *MIST_SIZE_CM)
    edit.colour("Mist", MIST_ALPHA)
    edit.cone("Mist", CROWN_AXIS, 50.0, 0.0)
    edit.speed("Mist", "User.CrownSpeed", 0.2)
    edit.air("Mist", 120.0, MIST_DRAG_PER_S)
    edit.no_sprite_stretch("Mist")
    if edit.module("Mist", "ParticleUpdateScript", f"{MODULES}/Forces/AccelerationForce"):
        edit.set("Mist", "ParticleUpdateScript", "AccelerationForce", "Acceleration",
                 f"float3(User.Wind.x, User.Wind.y, 0.0) * {100.0 * MIST_DRAG_PER_S}")
    renderers["Mist"] = edit.sprites("Mist", spray_material, "Unaligned")

    # Froth: one flat patch on the water where the ball went in, drifting with the surface and popping as it ages.
    edit.must(tool.add_emitter(system, template, "Foam"), "add Foam")
    edit.burst("Foam", "(User.FoamScale > 0.0) ? 1 : 0")
    edit.life("Foam", *FOAM_LIFE_S)
    edit.enum("Foam", "ParticleSpawnScript", "InitializeParticle", "Mesh Scale Mode", "Uniform")
    edit.set("Foam", "ParticleSpawnScript", "InitializeParticle", "Mesh Uniform Scale", "User.FoamScale")
    # Just over the surface, so the water does not cut through it.
    edit.set("Foam", "ParticleSpawnScript", "InitializeParticle", "UsePositionOffset", True)
    edit.set("Foam", "ParticleSpawnScript", "InitializeParticle", "Position Offset", ue.Vector(0, 0, 0.6))
    edit.cone("Foam", "normalize(float3(User.Wind.x, User.Wind.y, 0.0001))", 0.0, 0.0)
    edit.set("Foam", "ParticleSpawnScript", "AddVelocity", "Velocity Speed", f"length(float2(User.Wind.x, User.Wind.y)) * {FOAM_DRIFT}")
    edit.air("Foam", 0.0, 0.0)
    edit.no_sprite_stretch("Foam")
    renderers["Foam"] = edit.mesh("Foam", PLANE, material_ref(FOAM), "Default")

    edit.must(tool.compile(system), "compile")
    edit.must(tool.check_graphs(system), "graph links")
    report = "\n".join(f"== {name}\n{tool.describe(system, name)}\nRENDERER {renderers[name]}" for name in renderers)
    save(system)
    return system, edit.issues, report


droplet()
spray()
foam()
ring()
_made, _issues, _report = splash()
for _line in _report.split("\n"):
    ue.log("[OpenTeeGolf splash] " + _line)
if _issues:
    raise RuntimeError("NS_WaterSplash: " + "; ".join(_issues))
ue.log("[OpenTeeGolf assets] NS_WaterSplash made")
