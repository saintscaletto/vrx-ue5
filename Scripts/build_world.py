"""Build the VRX-UE5 Sydney Regatta scene.

This is the reproducible scene builder: it wipes the level and recreates the
world from code, so the map is never hand-edited into an unrepeatable state.
Run headless:

    UnrealEditor VRXUE5.uproject -run=pythonscript -script="Scripts/build_world.py"
"""

import os
import sys

import unreal

# Allow importing vrx_build_lib when the script is run from a different cwd.
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.append(SCRIPT_DIR)

import course_objects  # noqa: E402
import vrx_build_lib as vrx  # noqa: E402

# Gazebo spherical coordinates of the VRX world (from vrx_gz/worlds/sydney_regatta.sdf).
ORIGIN_LAT = -33.724223
ORIGIN_LON = 150.679736
ORIGIN_ALT = 0.0


def import_sydney_mesh():
    """Import the converted Sydney Regatta glTF, if the asset cache is populated."""
    glb = os.environ.get(
        "VRX_SYDNEY_GLB",
        os.path.expanduser("~/sim_ws/assets_cache/gltf/sydney_regatta__sydney_regatta.glb"),
    )
    if not os.path.exists(glb):
        vrx.warn("Sydney mesh not found at {} - building water-only scene".format(glb))
        return []

    destination = "/Game/VRX/Environment"
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", glb)
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("destination_name", "SM_SydneyRegatta")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = task.get_editor_property("imported_object_paths")
    vrx.log("import result: {}".format(imported))

    # The glTF contains one mesh per material, all sharing the same node transform.
    # Every part must be spawned, otherwise the venue loses its docks and buildings.
    meshes = []
    for path in imported:
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            asset = unreal.EditorAssetLibrary.load_asset(path)
            if isinstance(asset, unreal.StaticMesh):
                if str(asset.get_name()).startswith(SKIP_PREFIXES):
                    vrx.log("skipping part {}".format(asset.get_name()))
                    continue
                meshes.append((path, asset))
    return meshes


# Material instance name -> source texture file. The glTF importer creates one material
# per model material but leaves the BaseColorTexture parameter empty, so the venue
# renders as flat white until the textures are wired up here.
TEXTURE_MAP = {
    "Terrain": "Terrain.png",
    "DockDark": "DockDark.png",
    "Dock": "Dock.png",
    "MetalGalvanized": "MetalGalvanized.png",
    "Windows_Dark": "Windows_Dark.png",
    "Windows": "Windows_Dark.png",
    "RoofCorrugated": "RoofCorrugated.png",
    "Wall": "Wall_05.png",
    "Paint": "Wall_05.png",
    "Tree": "TreeDiffuse.png",
    "TreeDiffuse": "TreeDiffuse.png",
}

TEXTURE_DIR = "/Game/VRX/Textures"

# Parts of the source model that are not placed in the scene.
#
# The Gazebo venue draws its trees as intersecting camera-facing quads with alpha
# cut-outs. Imported through glTF they become opaque cards with black leaves, and
# fixing that properly means rebuilding foliage from scratch. The trees are being
# redone separately, so the imported ones are left out of the scene until then.
# Matched by prefix: the importer appends a numeric suffix when a name is taken
# ("TreeDiffuse" -> "TreeDiffuse1"), so an exact-name set silently stops filtering.
SKIP_PREFIXES = ("TreeDiffuse", "Tree")


def import_textures():
    """Import the Gazebo model textures and return them keyed by file stem."""
    source_dir = os.path.expanduser(
        "~/sim_ws/assets_cache/fuel/sydney_regatta/materials/textures")
    if not os.path.isdir(source_dir):
        vrx.warn("texture directory not found: {}".format(source_dir))
        return {}

    tasks = []
    for filename in sorted(os.listdir(source_dir)):
        if not filename.lower().endswith(".png"):
            continue
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", os.path.join(source_dir, filename))
        task.set_editor_property("destination_path", TEXTURE_DIR)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)

    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    textures = {}
    for filename in sorted(os.listdir(source_dir)):
        if not filename.lower().endswith(".png"):
            continue
        stem = os.path.splitext(filename)[0]
        path = "{}/{}".format(TEXTURE_DIR, stem)
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            textures[filename] = unreal.EditorAssetLibrary.load_asset(path)

    vrx.log("imported {} textures".format(len(textures)))
    return textures


def wire_textures(textures):
    """Assign base colour textures to the imported material instances."""
    if not textures:
        return

    asset_registry = unreal.AssetRegistryHelpers.get_asset_registry()
    assets = asset_registry.get_assets_by_path("/Game/VRX/Environment", recursive=True)

    wired = 0
    for asset in assets:
        if asset.asset_class_path.asset_name != "MaterialInstanceConstant":
            continue

        name = str(asset.asset_name)
        texture_file = None
        for prefix, filename in TEXTURE_MAP.items():
            if name.startswith(prefix):
                texture_file = filename
                break
        if texture_file is None:
            continue

        texture = textures.get(texture_file)
        if texture is None:
            continue

        instance = unreal.EditorAssetLibrary.load_asset(str(asset.package_name))
        try:
            unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(
                instance, "BaseColorTexture", texture)
            unreal.MaterialEditingLibrary.update_material_instance(instance)
            unreal.EditorAssetLibrary.save_loaded_asset(instance)
            wired += 1
        except Exception as exc:  # noqa: BLE001 - report and continue with the rest
            vrx.warn("could not set texture on {}: {}".format(name, exc))

    vrx.log("textures wired on {} materials".format(wired))


def build():
    level_editor, actor_subsystem, _ = vrx.get_subsystems()

    # --- level -----------------------------------------------------------------
    if unreal.EditorAssetLibrary.does_asset_exist(vrx.MAP_PATH):
        vrx.log("reusing existing level {}".format(vrx.MAP_PATH))
        level_editor.load_level(vrx.MAP_PATH)
    else:
        vrx.log("creating level {}".format(vrx.MAP_PATH))
        level_editor.new_level(vrx.MAP_PATH)

    vrx.clear_level(actor_subsystem)

    # --- environment -----------------------------------------------------------
    meshes = import_sydney_mesh()
    for path, mesh in meshes:
        # glTF meshes import without a body setup, so raycasts against the ground would
        # miss and nothing could be planted on it.
        if hasattr(unreal, "VRXMeshLibrary"):
            unreal.VRXMeshLibrary.enable_complex_collision(mesh)
        part = vrx.spawn(actor_subsystem, unreal.StaticMeshActor,
                         label="VRX_" + mesh.get_name())
        part_component = part.get_component_by_class(unreal.StaticMeshComponent)
        part_component.set_editor_property("static_mesh", mesh)
        # Gazebo pose of the sydney_regatta model in the world is 0 0 0.2.
        part.set_actor_location(unreal.Vector(0.0, 0.0, 20.0), False, False)
    vrx.log("sydney regatta parts: {}".format(len(meshes)))

    textures = import_textures()
    wire_textures(textures)
    # A seabed is implemented but deliberately not placed yet. With a flat opaque floor
    # under a single-layer water surface, the floor renders through the water and hides
    # the waves, which is worse than having no floor at all. See docs/HANDOFF.md.
    # vrx.make_seabed(actor_subsystem, vrx.make_seabed_material(textures))

    vrx.make_vegetation(actor_subsystem, vrx.make_vegetation_materials())

    # --- sea and sky -----------------------------------------------------------
    ocean, zone = vrx.make_ocean(actor_subsystem)
    vrx.make_sky(actor_subsystem)
    vrx.make_post_process(actor_subsystem)

    # --- course ----------------------------------------------------------------
    # Buoys, mooring posts, the antenna mast and the ground stations, at the poses
    # of vrx_gz/worlds/sydney_regatta.sdf.
    course_objects.place_course(actor_subsystem)

    # Player start: the session spawns here, which also makes it the default camera for
    # headless reference renders.
    player_start = vrx.spawn(actor_subsystem, unreal.PlayerStart, label="VRX_PlayerStart")
    player_start.set_actor_location(unreal.Vector(-53000.0, 20000.0, 900.0), False, False)
    player_start.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)

    # Hero camera: low over the water, looking towards the regatta centre.
    vrx.make_camera(
        actor_subsystem,
        location=(-53000.0, 5000.0, 900.0),
        look_at=(-54000.0, 19000.0, 300.0),
        fov=50.0,
    )

    # --- georeferencing --------------------------------------------------------
    # Sydney Regatta sits at 150.68E, 33.72S, which is UTM zone 56 South.
    # Using the projected CRS keeps the world flat (CENTIMETRES) while still giving
    # exact WGS84 <-> world conversions, which is what QGroundControl needs.
    geo = vrx.spawn(actor_subsystem, unreal.GeoReferencingSystem, label="VRX_GeoReferencing")
    geo.set_editor_property("planet_shape", unreal.PlanetShape.FLAT_PLANET)
    geo.set_editor_property("projected_crs", "EPSG:32756")
    geo.set_editor_property("geographic_crs", "EPSG:4326")
    geo.set_editor_property("origin_location_in_projected_crs", False)
    geo.set_editor_property("origin_latitude", ORIGIN_LAT)
    geo.set_editor_property("origin_longitude", ORIGIN_LON)
    geo.set_editor_property("origin_altitude", ORIGIN_ALT)
    vrx.log("georeference origin: {}, {}, {} (EPSG:32756)".format(
        ORIGIN_LAT, ORIGIN_LON, ORIGIN_ALT))

    vrx.save_all()
    level_editor.save_current_level()
    vrx.log("world built")


build()
