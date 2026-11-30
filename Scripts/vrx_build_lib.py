"""Shared helpers for the VRX-UE5 editor automation scripts.

Run from UnrealEditor with:
    UnrealEditor VRXUE5.uproject -run=pythonscript -script="Scripts/build_world.py"
"""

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


def make_ocean(actor_subsystem, extent_cm=200000.0, sea_state=None):
    """Create a Water Zone plus an ocean surface driven by the VRX spectrum generator."""
    sea_state = sea_state or {}

    zone = spawn(actor_subsystem, unreal.WaterZone, label="VRX_WaterZone")
    zone.set_editor_property("zone_extent", unreal.Vector2D(extent_cm, extent_cm))

    ocean = spawn(actor_subsystem, unreal.WaterBodyOcean, label="VRX_Ocean")
    if ocean is None:
        error("could not spawn WaterBodyOcean")
        return None, zone

    # The ocean component carries the collision / spline extents.
    ocean_component = ocean.get_component_by_class(unreal.WaterBodyOceanComponent)
    if ocean_component:
        ocean_component.set_editor_property(
            "ocean_extents", unreal.Vector2D(extent_cm, extent_cm)
        )

    waves = unreal.new_object(unreal.GerstnerWaterWaves, outer=ocean)
    generator = unreal.new_object(unreal.VRXOceanWaveGenerator, outer=waves)

    generator.set_editor_property(
        "significant_wave_height", float(sea_state.get("significant_wave_height_cm", 90.0))
    )
    generator.set_editor_property("peak_period", float(sea_state.get("peak_period_s", 5.5)))
    generator.set_editor_property(
        "wind_direction_deg", float(sea_state.get("wind_direction_deg", 35.0))
    )
    generator.set_editor_property(
        "directional_spread_deg", float(sea_state.get("directional_spread_deg", 40.0))
    )
    generator.set_editor_property("num_waves", int(sea_state.get("num_waves", 32)))
    generator.set_editor_property("chop", float(sea_state.get("chop", 0.85)))
    generator.set_editor_property("seed", int(sea_state.get("seed", 1337)))

    waves.set_editor_property("gerstner_wave_generator", generator)
    ocean.set_editor_property("water_waves", waves)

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
