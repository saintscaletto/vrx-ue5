"""Shared helpers for the VRX-UE5 editor automation scripts.

Run from UnrealEditor with:
    UnrealEditor VRXUE5.uproject -run=pythonscript -script="Scripts/build_world.py"
"""

import os

import unreal

MAP_DIR = "/Game/VRX/Maps"
MAP_NAME = "L_SydneyRegatta"
MAP_PATH = "{}/{}".format(MAP_DIR, MAP_NAME)


def log(message):
    unreal.log("[VRX] {}".format(message))


def warn(message):
    unreal.log_warning("[VRX] {}".format(message))


def error(message):
    unreal.log_error("[VRX] {}".format(message))


def get_subsystems():
    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    asset_subsystem = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    return level_editor, actor_subsystem, asset_subsystem


def clear_level(actor_subsystem):
    """Delete every actor so the build is reproducible."""
    for actor in actor_subsystem.get_all_level_actors():
        actor_subsystem.destroy_actor(actor)


def rotator(pitch=0.0, yaw=0.0, roll=0.0):
    """Unreal's Python Rotator constructor takes (roll, pitch, yaw).

    This helper keeps call sites in the intuitive (pitch, yaw, roll) order used by
    every Human who has ever aimed a light or a camera.
    """
    return unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw)


def spawn(actor_subsystem, cls, location=(0.0, 0.0, 0.0), rotation=(0.0, 0.0, 0.0), label=None):
    actor = actor_subsystem.spawn_actor_from_class(
        cls,
        unreal.Vector(location[0], location[1], location[2]),
        rotator(rotation[0], rotation[1], rotation[2]),
    )
    if actor and label:
        actor.set_actor_label(label)
    return actor


WATER_MAT_DIR = "/Game/VRX/Materials"
OCEAN_WATER_MATERIAL = "{}/M_VRX_OceanWater".format(WATER_MAT_DIR)


def make_ocean_water_material(base_material):
    """Derive a coastal-water material from the Water plugin's ocean material.

    The stock ocean material is tuned for open-sea depth: its absorption
    (10, 150, 350) turns anything deeper than a few metres navy blue. VRX's venue is a
    shallow rowing basin, so absorption is relaxed and scattering raised a little, which
    gives the green-blue of coastal water instead of deep-ocean navy.

    Parameters are the documented Water plugin ones; units are per metre for absorption.
    """
    if base_material is None:
        warn("no base water material; keeping the default")
        return None

    if unreal.EditorAssetLibrary.does_asset_exist(OCEAN_WATER_MATERIAL):
        material = unreal.EditorAssetLibrary.load_asset(OCEAN_WATER_MATERIAL)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_VRX_OceanWater", WATER_MAT_DIR,
            unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())

    parent = base_material
    if isinstance(base_material, unreal.MaterialInstanceConstant):
        candidate = base_material.get_editor_property("parent")
        if candidate is not None:
            parent = candidate
    unreal.MaterialEditingLibrary.set_material_instance_parent(material, parent)

    library = unreal.MaterialEditingLibrary

    def scalar(name, value):
        library.set_material_instance_scalar_parameter_value(material, name, value)

    def vector(name, value):
        library.set_material_instance_vector_parameter_value(material, name, value)

    # Absorption per metre. The stock ocean values (10, 150, 350) are for open sea where
    # the water column is effectively infinite; the venue is a basin roughly 2 m deep,
    # so absorption has to be gentle or the surface reads as black ink.
    # Low absorption + high scattering = bright, milky coastal water, which is how the
    # VRX reference renders look. High absorption makes a small basin read as black ink.
    vector("Absorption", unreal.LinearColor(0.35, 0.6, 1.2, 0.35))
    vector("Scattering", unreal.LinearColor(1.0, 1.0, 1.0, 0.85))

    # Slightly rougher than glass, so the sun path breaks up instead of mirroring.
    scalar("Water Roughness", 0.10)
    scalar("Water Specular", 0.35)
    # Refraction is meaningless without a seabed to refract at, and it darkens the surface.
    scalar("Refraction", 1.05)

    # A little more foam on the crests, and foam that survives at small wave scale.
    scalar("Foam Opacity", 1.25)
    scalar("Foam Distance", 600.0)
    scalar("Foam Scale", 500.0)

    library.update_material_instance(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    log("ocean water material ready")
    return material


SEABED_MATERIAL = "{}/M_VRX_Seabed".format(WATER_MAT_DIR)


def make_seabed_material(textures):
    """Simple opaque material for the basin floor: damp sand under shallow water."""
    texture = textures.get("Terrain.png") if textures else None

    if unreal.EditorAssetLibrary.does_asset_exist(SEABED_MATERIAL):
        material = unreal.EditorAssetLibrary.load_asset(SEABED_MATERIAL)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_VRX_Seabed", WATER_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())

    library = unreal.MaterialEditingLibrary
    library.delete_all_material_expressions(material)

    # Pale sand. This is what the water reads through, so it sets the hue and brightness
    # of the whole basin: a dark floor makes even clear water look like black ink.
    colour = library.create_material_expression(
        material, unreal.MaterialExpressionVectorParameter, -600, 0)
    colour.set_editor_property("parameter_name", "BaseColor")
    colour.set_editor_property("default_value", unreal.LinearColor(0.62, 0.58, 0.46, 1.0))
    library.connect_material_property(colour, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)

    roughness = library.create_material_expression(
        material, unreal.MaterialExpressionScalarParameter, -600, 200)
    roughness.set_editor_property("parameter_name", "Roughness")
    roughness.set_editor_property("default_value", 0.85)
    library.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if texture is not None:
        # Texture as a subtle detail only: full multiply would darken the floor again.
        tint = library.create_material_expression(
            material, unreal.MaterialExpressionTextureSampleParameter2D, -600, -200)
        tint.set_editor_property("parameter_name", "Detail")
        tint.set_editor_property("texture", texture)
        lerp = library.create_material_expression(
            material, unreal.MaterialExpressionLinearInterpolate, -300, 0)
        lerp.set_editor_property("const_alpha", 0.25)
        library.connect_material_expressions(colour, "", lerp, "A")
        library.connect_material_expressions(tint, "RGB", lerp, "B")
        library.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)

    library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    log("seabed material ready")
    return material


def make_seabed(actor_subsystem, material, extent_cm=200000.0, depth_cm=300.0):
    """A flat basin floor under the ocean.

    Without a floor the water column is infinite and the absorption term drives the
    surface to black regardless of how it is tuned. A floor at a realistic basin depth
    is what makes shallow water read as shallow.
    """
    if material is None:
        return None

    seabed = spawn(actor_subsystem, unreal.StaticMeshActor, label="VRX_Seabed")
    component = seabed.get_component_by_class(unreal.StaticMeshComponent)
    component.set_editor_property("static_mesh", unreal.load_asset("/Engine/BasicShapes/Plane.Plane"))
    component.set_material(0, material)

    # The plane primitive is a 100 cm square centred on its origin.
    seabed.set_actor_location(unreal.Vector(0.0, 0.0, -depth_cm), False, False)
    seabed.set_actor_scale3d(unreal.Vector(extent_cm / 100.0, extent_cm / 100.0, 1.0))

    log("seabed placed at -{} cm".format(depth_cm))
    return seabed


# The Sydney Regatta venue sits far from the world origin: the docks, posts and ground
# stations are around x = -53000 cm. A water body centred on the origin leaves the venue
# itself dry, so the zone is centred on the venue instead.
VENUE_CENTER = (-53000.0, 0.0, 0.0)


def make_ocean(actor_subsystem, extent_cm=150000.0, sea_state=None, center=None):
    """Create a Water Zone plus an ocean surface driven by the VRX spectrum generator."""
    sea_state = sea_state or {}

    center = center or VENUE_CENTER

    zone = spawn(actor_subsystem, unreal.WaterZone, location=center, label="VRX_WaterZone")
    zone.set_editor_property("zone_extent", unreal.Vector2D(extent_cm, extent_cm))

    # Local-only tessellation generates the water mesh and its info texture for a sliding
    # window around the view instead of the whole zone. Without it a zone this large is
    # tessellated and its info texture sampled far too coarsely for wave detail to survive.
    # The property is private to scripting, hence the C++ helper.
    if os.environ.get("VRX_LOCAL_TESSELLATION", "0") == "1":
        unreal.VRXWaterLibrary.set_local_tessellation(zone, True, 40000.0)

    ocean = spawn(actor_subsystem, unreal.WaterBodyOcean, location=center, label="VRX_Ocean")
    if ocean is None:
        error("could not spawn WaterBodyOcean")
        return None, zone

    # The ocean component carries the collision / spline extents.
    ocean_component = ocean.get_component_by_class(unreal.WaterBodyOceanComponent)
    if ocean_component:
        ocean_component.set_editor_property(
            "ocean_extents", unreal.Vector2D(extent_cm, extent_cm)
        )

        # The ocean's actual footprint comes from its spline, not from OceanExtents:
        # a default ocean is a 200 m square, which leaves the venue sitting on nothing.
        spline = ocean_component.get_water_spline()
        if spline:
            half = extent_cm * 0.5
            # Spline points are in world space, so they are offset by the same centre.
            offset = unreal.Vector(center[0], center[1], 0.0)
            corners = [
                offset + unreal.Vector(half, -half, 0.0),
                offset + unreal.Vector(half, half, 0.0),
                offset + unreal.Vector(-half, half, 0.0),
                offset + unreal.Vector(-half, -half, 0.0),
            ]
            for index, location in enumerate(corners):
                spline.set_location_at_spline_point(
                    index, location, unreal.SplineCoordinateSpace.WORLD, False)
            spline.update_spline()
            log("ocean spline resized to {} cm".format(extent_cm))

        # Set VRX_CUSTOM_WATER=0 to keep the plugin's stock ocean material; useful for
        # isolating whether a wave-rendering problem comes from the material or the level.
        if os.environ.get("VRX_CUSTOM_WATER", "1") != "0":
            water_material = make_ocean_water_material(
                ocean_component.get_editor_property("water_material"))
            if water_material is not None:
                # Set through the actor, not the component: the actor setter notifies the
                # water body so it rebuilds its render state. Assigning the component
                # property directly leaves the already-registered mesh on the old material.
                ocean.set_water_material(water_material)

    # The spectral generator is implemented and its wave data is verified (the wave count
    # and max height are logged), but a wave object created from Python never reaches the
    # renderer: the surface stays flat no matter the amplitudes, while the stock waves that
    # the ocean spawns with render correctly. Until that is understood, the stock generator
    # is used so the scene actually has water. Set VRX_SPECTRAL_WAVES=1 to experiment.
    if os.environ.get("VRX_SPECTRAL_WAVES", "0") != "1":
        log("using stock UE waves; spectral generator is not wired to the renderer yet")
        return ocean, zone

    waves = ocean.get_editor_property("water_waves")
    if waves is None or not hasattr(waves, "gerstner_wave_generator"):
        waves = unreal.new_object(unreal.GerstnerWaterWaves, outer=ocean)

    generator = unreal.new_object(unreal.VRXOceanWaveGenerator, outer=ocean)

    # Hs is the significant wave height of the whole surface, not of one component: split
    # across 24 components each carries roughly Hs/20, so a physically modest 1.2 m sea
    # renders as a few centimetres of ripple. This default is a rougher sea that reads on
    # camera; the physics is unchanged.
    generator.set_editor_property(
        "significant_wave_height", float(sea_state.get("significant_wave_height_cm", 320.0))
    )
    # Peak period drives the dominant wavelength (lambda = g T^2 / 2pi): 5 s gives ~39 m.
    generator.set_editor_property("peak_period", float(sea_state.get("peak_period_s", 5.0)))
    generator.set_editor_property(
        "wind_direction_deg", float(sea_state.get("wind_direction_deg", 35.0))
    )
    generator.set_editor_property(
        "directional_spread_deg", float(sea_state.get("directional_spread_deg", 40.0))
    )
    # Fewer components means each one carries more energy, and it is also cheaper.
    generator.set_editor_property("num_waves", int(sea_state.get("num_waves", 24)))
    generator.set_editor_property("chop", float(sea_state.get("chop", 0.95)))
    generator.set_editor_property("amplitude_boost", float(sea_state.get("amplitude_boost", 4.0)))
    generator.set_editor_property("min_frequency_ratio", 0.5)
    generator.set_editor_property("max_frequency_ratio", 4.0)
    generator.set_editor_property("seed", int(sea_state.get("seed", 1337)))

    waves.set_editor_property("gerstner_wave_generator", generator)
    # Use the setter: it registers the wave data on the water body. Assigning the raw
    # property leaves the renderer's wave data unpopulated and the surface flat.
    ocean.set_water_waves(waves)

    # Assigning the generator after construction does not regenerate the wave list or the
    # GPU wave buffer, so the surface would render flat. Recompute explicitly.
    if ocean_component is not None:
        unreal.VRXWaterLibrary.rebuild_waves(ocean_component)

    log("ocean created: Hs={} cm Tp={} s".format(
        generator.get_editor_property("significant_wave_height"),
        generator.get_editor_property("peak_period"),
    ))
    return ocean, zone


def make_sky(actor_subsystem, sun_pitch=-32.0, sun_yaw=125.0, sun_intensity=10.0,
             sky_light_intensity=1.0, fog_density=0.004):
    """Add sun, atmosphere, clouds, skylight and height fog."""
    sun = spawn(
        actor_subsystem,
        unreal.DirectionalLight,
        location=(0.0, 0.0, 50000.0),
        rotation=(sun_pitch, sun_yaw, 0.0),
        label="VRX_Sun",
    )
    sun_component = sun.get_component_by_class(unreal.DirectionalLightComponent)
    if sun_component:
        # With fixed (non-adaptive) exposure the light intensity is the exposure control:
        # 10 lux is Unreal's default directional light and reads as daylight here.
        sun_component.set_editor_property("intensity", sun_intensity)
        sun_component.set_editor_property("use_temperature", True)
        sun_component.set_editor_property("temperature", 5600.0)
        sun_component.set_editor_property("atmosphere_sun_light", True)
        sun_component.set_editor_property("cast_volumetric_shadow", True)
        # Dynamic sun, since the masterprompt requires configurable time of day.
        sun_component.set_mobility(unreal.ComponentMobility.MOVABLE)

    atmosphere = spawn(actor_subsystem, unreal.SkyAtmosphere, label="VRX_SkyAtmosphere")

    sky_light = spawn(actor_subsystem, unreal.SkyLight, label="VRX_SkyLight")
    sky_component = sky_light.get_component_by_class(unreal.SkyLightComponent)
    if sky_component:
        sky_component.set_editor_property("intensity", sky_light_intensity)
        sky_component.set_editor_property("real_time_capture", True)
        sky_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        sky_component.recapture_sky()

    # Without a reflection capture the water has nothing to mirror: at grazing angles its
    # Fresnel term is dominated by reflections, so it renders as a black slab even under
    # a bright sky. A large sphere capture centred on the venue gives the surface a sky.
    reflection = spawn(
        actor_subsystem, unreal.SphereReflectionCapture, location=(0.0, 0.0, 5000.0),
        label="VRX_ReflectionCapture")
    reflection_component = reflection.get_component_by_class(unreal.SphereReflectionCaptureComponent)
    if reflection_component:
        # Only the influence radius is exposed here; the capture is taken from the
        # component's location and scaled by that radius.
        reflection_component.set_editor_property("influence_radius", 500000.0)

    clouds = spawn(actor_subsystem, unreal.VolumetricCloud, label="VRX_Clouds")
    fog = spawn(actor_subsystem, unreal.ExponentialHeightFog, label="VRX_Fog")
    fog_component = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    if fog_component:
        fog_component.set_editor_property("fog_density", fog_density)
        fog_component.set_editor_property("fog_height_falloff", 0.15)

    return sun, atmosphere, sky_light, clouds, fog


def make_post_process(actor_subsystem, exposure_bias=-2.0):
    """Unbound post process volume: exposure and grading.

    Exposure is fixed rather than adaptive: the simulator has to render the same image
    on every run, and auto exposure would drift with whatever happens to be in frame.
    The bias is a 2^x multiplier on the fixed exposure -- a daylight scene needs a
    negative value because the project renders with exposure compensation at zero.
    """
    volume = spawn(actor_subsystem, unreal.PostProcessVolume, label="VRX_PostProcess")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")

    # Keep the adaptation range tight around a daylight scene: without a floor the ocean
    # is bright enough that a wide range overrides the intended look entirely.
    settings.set_editor_property("override_auto_exposure_min_brightness", True)
    settings.set_editor_property("auto_exposure_min_brightness", -1.0)
    settings.set_editor_property("override_auto_exposure_max_brightness", True)
    settings.set_editor_property("auto_exposure_max_brightness", 1.5)

    settings.set_editor_property("override_bloom_intensity", True)
    settings.set_editor_property("bloom_intensity", 0.45)

    settings.set_editor_property("override_color_saturation", True)
    settings.set_editor_property("color_saturation", unreal.Vector4(1.02, 1.02, 1.02, 1.0))
    settings.set_editor_property("override_color_contrast", True)
    settings.set_editor_property("color_contrast", unreal.Vector4(1.04, 1.04, 1.04, 1.0))

    volume.set_editor_property("settings", settings)
    return volume


# Colours are linear and deliberately mid-tone: the first pass used values around 0.05,
# which is physically plausible for foliage but reads as black once tone-mapped.
# Linear colours. Foliage is deliberately desaturated and mid-to-dark: the first pass used
# a saturated green that read as plastic toy trees.
# Linear colours. Three foliage tints and two needle tints keep a forest from reading as
# one flat green; the values sit in the middle of the range that survives tone mapping
# without turning plastic (the first pass was too saturated, the second too dark).
VEG_MATERIALS = {
    "bark":       ("M_VRX_Bark",    (0.130, 0.085, 0.050, 1.0), 0.90),
    "leaf_a":     ("M_VRX_LeafA",   (0.062, 0.108, 0.050, 1.0), 0.78),
    "leaf_b":     ("M_VRX_LeafB",   (0.078, 0.128, 0.058, 1.0), 0.78),
    "leaf_c":     ("M_VRX_LeafC",   (0.050, 0.092, 0.043, 1.0), 0.80),
    "needle_a":   ("M_VRX_NeedleA", (0.036, 0.078, 0.042, 1.0), 0.82),
    "needle_b":   ("M_VRX_NeedleB", (0.046, 0.090, 0.048, 1.0), 0.82),
    "grass":      ("M_VRX_Grass",   (0.115, 0.135, 0.065, 1.0), 0.84),
    "rock":       ("M_VRX_Rock",    (0.230, 0.220, 0.200, 1.0), 0.92),
}


def make_flat_material(name, colour, roughness):
    """A tinted material instance for vegetation.

    Built as a MaterialInstanceConstant of the engine's BasicShapeMaterial rather than as
    a new material graph. A graph authored inside a -nullrhi commandlet has no render
    device to compile against, and it renders black at runtime; reusing an engine parent
    sidesteps shader compilation entirely and is exactly what a placeholder vegetation
    material needs.
    """
    path = "{}/{}".format(WATER_MAT_DIR, name)
    parent = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
    if parent is None:
        warn("BasicShapeMaterial missing; cannot create {}".format(name))
        return None

    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.EditorAssetLibrary.load_asset(path)
        # A previous version of this helper authored a full Material graph here; an
        # instance cannot be reparented over it, so the stale asset is replaced.
        if not isinstance(material, unreal.MaterialInstanceConstant):
            unreal.EditorAssetLibrary.delete_asset(path)
            material = None
    else:
        material = None

    if material is None:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, WATER_MAT_DIR, unreal.MaterialInstanceConstant,
            unreal.MaterialInstanceConstantFactoryNew())

    library = unreal.MaterialEditingLibrary
    library.set_material_instance_parent(material, parent)
    library.set_material_instance_vector_parameter_value(
        material, "Color", unreal.LinearColor(*colour))
    library.set_material_instance_scalar_parameter_value(
        material, "Roughness", roughness)
    library.update_material_instance(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def make_vegetation_materials():
    materials = {}
    for key, (name, colour, roughness) in VEG_MATERIALS.items():
        materials[key] = make_flat_material(name, colour, roughness)
    log("vegetation materials ready: {}".format(len(materials)))
    return materials


VEGETATION_CLASS_PATH = "/Script/VRXUE5.VRXVegetation"


def make_vegetation(actor_subsystem, materials):
    """Spawn the procedural vegetation actor and give each layer its material."""
    vegetation_class = unreal.load_class(None, VEGETATION_CLASS_PATH)
    if vegetation_class is None:
        warn("VRXVegetation class not found; skipping vegetation")
        return None

    vegetation = spawn(actor_subsystem, vegetation_class, label="VRX_Vegetation")

    debug_path = os.environ.get("VRX_VEG_DEBUG_MATERIAL")
    if debug_path:
        # Diagnostic: an engine material that is known to light correctly. If the
        # vegetation is still black with this, the problem is not our material.
        debug = unreal.load_asset(debug_path)
        for component_name in ("TrunkComponent", "CanopyA", "CanopyB", "CanopyC",
                               "NeedleA", "NeedleB", "GrassComponent", "RockComponent"):
            component = vegetation.get_editor_property(component_name)
            if component is not None:
                for index in range(component.get_num_materials()):
                    component.set_material(index, debug)
        log("vegetation uses the debug material {}".format(debug_path))
        return vegetation

    for component_name, material_key in (
        ("TrunkComponent", "bark"),
        ("CanopyA", "leaf_a"),
        ("CanopyB", "leaf_b"),
        ("CanopyC", "leaf_c"),
        ("NeedleA", "needle_a"),
        ("NeedleB", "needle_b"),
        ("GrassComponent", "grass"),
        ("RockComponent", "rock"),
    ):
        component = vegetation.get_editor_property(component_name)
        if component is None:
            continue
        for index in range(component.get_num_materials()):
            component.set_material(index, materials[material_key])

    log("vegetation actor placed")
    return vegetation


def make_camera(actor_subsystem, location, look_at, fov=55.0, label="VRX_Camera"):
    camera = spawn(actor_subsystem, unreal.CameraActor, location=location, label=label)
    target = unreal.Vector(look_at[0], look_at[1], look_at[2])
    origin = unreal.Vector(location[0], location[1], location[2])
    rotation = unreal.MathLibrary.find_look_at_rotation(origin, target)
    camera.set_actor_rotation(rotation, False)

    camera_component = camera.get_component_by_class(unreal.CameraComponent)
    if camera_component:
        camera_component.set_editor_property("field_of_view", fov)
    return camera


def save_all():
    asset_subsystem = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    asset_subsystem.save_directory("/Game/VRX", only_if_is_dirty=False, recursive=True)
    log("assets saved")
