"""Place the VRX course objects at their Gazebo world poses.

The authoritative poses live in ``vrx_gz/worlds/sydney_regatta.sdf``; they are copied
here verbatim (metres, radians, ENU roll/pitch/yaw) so the level can be rebuilt from
code. The Sydney terrain is placed at Unreal (0, 0, 20) with no rotation and imports
correctly oriented, so the world mapping is plain X->X, Y->Y, Z->Z with metres scaled
to centimetres. That mapping is not assumed: it is checked against the imported
terrain, because the venue poses (the ground stations in particular) only make sense
if their z lands a few centimetres above the ground under them.

Mesh orientation was measured rather than guessed. The Fuel Collada models are Z-up
or Y-up depending on the exporter, but Unreal's glTF importer normalises all of them
to Z-up, so the imported bounds already stand every model on its base:

    SM_Post          z 0.0 .. 109.7 cm      SM_Tent           z 0.0 .. 321.4 cm
    SM_Antenna       z -0.4 .. 188.5 cm     SM_FoldableTable  z 1.2 .. 68.4 cm
    SM_MB_MarkerBuoy z -57.3 .. 60.9 cm     SM_MB_RoundBuoy   z -25.5 .. 25.0 cm

Only the buoys are centred on their origin (they float, so the SDF pose is the
waterline); everything else has its origin at the base and needs no vertical offset.
"""

import math
import os

import unreal

import vrx_build_lib as vrx

COURSE_DIR = "/Game/VRX/Course"
COURSE_MATERIAL_DIR = COURSE_DIR + "/Materials"

# Converted Fuel models, produced by Scripts/fetch_course_assets.sh and
# Scripts/convert_meshes.sh.
GLTF_DIR = os.path.expanduser("~/sim_ws/assets_cache/gltf")

LABEL_PREFIX = "VRX_Course_"

# key: (glb file, destination asset name, uniform scale)
SOURCES = {
    "marker_buoy": ("mb_marker_buoy_red__mb_marker_buoy.glb", "SM_MB_MarkerBuoy", 1.0),
    "round_buoy": ("mb_round_buoy_orange__mb_round_buoy.glb", "SM_MB_RoundBuoy", 1.0),
    "post": ("post__post.glb", "SM_Post", 1.0),
    "antenna": ("antenna__antenna.glb", "SM_Antenna", 1.0),
    "tent": ("tent__tent.glb", "SM_Tent", 1.0),
    "table": ("foldable_table__foldable_table.glb", "SM_FoldableTable", 1.0),
    # The chair is authored at ten times life size; foldable_chair/model.sdf applies
    # a <scale>0.1 0.1 0.1</scale> to the visual, so the same scale is applied here.
    "chair": ("foldable_chair__foldable_chair.glb", "SM_FoldableChair", 0.1),
}

# Gazebo poses from sydney_regatta.sdf: name, x, y, z (m), roll, pitch, yaw (rad).
BUOYS = (
    ("mb_marker_buoy_red", -528.0, 191.0, 0.0, 0.0, 0.0, 0.0),
    ("mb_marker_buoy_black", -528.0, 190.0, 0.0, 0.0, 0.0, 0.0),
    ("mb_marker_buoy_green", -528.0, 189.0, 0.0, 0.0, 0.0, 0.0),
    ("mb_marker_buoy_white", -528.0, 188.0, 0.0, 0.0, 0.0, 0.0),
    ("mb_round_buoy_orange", -528.0, 187.0, 0.0, 0.0, 0.0, 0.0),
    ("mb_round_buoy_black", -528.0, 186.0, 0.0, 0.0, 0.0, 0.0),
)

# The posts that moor the WAM-V along the dock.
POSTS = (
    ("post_0", -535.916809, 154.362869, 0.675884, -0.17182, 0.030464, -0.005286),
    ("post_1", -527.48999, 153.854782, 0.425844, -0.1365, 0.0, 0.0),
    ("post_2", -544.832825, 156.671951, 0.499025, -0.162625, 0.0, 0.0),
)

# The antenna is the one model in the world without an instance name.
ANTENNA = ("antenna", -531.063721, 147.668579, 1.59471, -0.068142, 0.0, -0.1)

GROUND_STATIONS = (
    ("ground_station_0", -540.796448, 146.493744, 1.671421, -0.00834, 0.01824, 1.301726),
    ("ground_station_1", -537.622681, 145.827896, 1.681931, -0.00603, 0.018667, 1.301571),
    ("ground_station_2", -534.550537, 144.9104, 1.720474, -0.004994, 0.020798, 1.301492),
)

# ground_station/model.sdf children: key, name, x, y, z (m), roll, pitch, yaw (rad).
# The tent sits at the model origin; the tables and chairs are laid out around it.
GROUND_STATION_PARTS = (
    ("tent", "tent", 0.0, 0.0, 0.0, 0.0, 0.0, 0.0),
    ("table", "table_a", 0.5, 0.9, 0.0, 0.0, 0.0, 0.0),
    ("table", "table_b", 1.0, -0.5, 0.0, 0.0, 0.0, 1.57),
    ("chair", "chair_a", 0.2, 0.0, 0.0, 0.0, 0.0, 1.57),
    ("chair", "chair_b", 0.2, -0.8, 0.0, 0.0, 0.0, 1.57),
    ("chair", "chair_c", -0.6, 0.8, 0.0, 0.0, 0.0, 1.57),
)

# The four marker buoys share one mesh and differ only in model.sdf diffuse colour,
# and so do the two round buoys. Red and orange keep their imported textured material;
# the rest are tinted through material instances of the engine's BasicShapeMaterial.
# A material graph authored inside a -nullrhi commandlet compiles with no render device
# and renders black, so no new material graphs are built here.
TINTS = {
    "mb_marker_buoy_black": ("MI_VRX_BuoyBlack", (0.02, 0.02, 0.02)),
    "mb_marker_buoy_green": ("MI_VRX_BuoyGreen", (0.0627, 0.4392, 0.2588)),
    "mb_marker_buoy_white": ("MI_VRX_BuoyWhite", (0.95, 0.95, 0.95)),
    "mb_round_buoy_black": ("MI_VRX_RoundBuoyBlack", (0.02, 0.02, 0.02)),
    # Diagnostic override for the textured models: set VRX_TINT_ALL_BUOYS=1 to tint the
    # red and orange buoys too, which isolates the material from the placement.
    "mb_marker_buoy_red": ("MI_VRX_BuoyRed", (0.7921, 0.0039, 0.0274)),
    "mb_round_buoy_orange": ("MI_VRX_RoundBuoyOrange", (0.9921, 0.1882, 0.0)),
}


def _import_asset(filename, asset_name):
    """Import one converted glTF and return every StaticMesh it produced.

    A single glTF can come back as one mesh or as one mesh per material, so the caller
    has to spawn all of them or lose parts of the model.
    """
    source = os.path.join(GLTF_DIR, filename)
    if not os.path.exists(source):
        vrx.warn("course mesh not found: {}".format(source))
        return []

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", COURSE_DIR)
    task.set_editor_property("destination_name", asset_name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    meshes = []
    for path in task.get_editor_property("imported_object_paths"):
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            continue
        asset = unreal.EditorAssetLibrary.load_asset(path)
        if isinstance(asset, unreal.StaticMesh):
            meshes.append(asset)

    # Deterministic order, so a rebuild produces the same actors in the same order.
    meshes.sort(key=lambda mesh: str(mesh.get_name()))
    return meshes


def import_course_meshes():
    """Import every course model and return them keyed by SOURCES key."""
    meshes = {}
    for key in sorted(SOURCES):
        filename, asset_name, _scale = SOURCES[key]
        parts = _import_asset(filename, asset_name)
        if not parts:
            vrx.error("could not import course mesh {}".format(filename))
            continue
        meshes[key] = parts
        vrx.log("course mesh {}: {}".format(
            key, ", ".join(str(part.get_name()) for part in parts)))
    return meshes


def make_tint(name, colour, roughness=0.55):
    """Create (or refresh) a tinted material instance of BasicShapeMaterial."""
    path = "{}/{}".format(COURSE_MATERIAL_DIR, name)
    material = None
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(material, unreal.MaterialInstanceConstant):
            unreal.EditorAssetLibrary.delete_asset(path)
            material = None

    if material is None:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, COURSE_MATERIAL_DIR, unreal.MaterialInstanceConstant,
            unreal.MaterialInstanceConstantFactoryNew())
    if material is None:
        vrx.error("could not create tint material {}".format(name))
        return None

    library = unreal.MaterialEditingLibrary
    library.set_material_instance_parent(
        material, unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial"))
    library.set_material_instance_vector_parameter_value(
        material, "Color", unreal.LinearColor(*colour))
    library.set_material_instance_scalar_parameter_value(material, "Roughness", roughness)
    library.update_material_instance(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def make_tints():
    """Material instances for the shared buoy meshes, keyed by instance name."""
    materials = {}
    for instance, (name, colour) in sorted(TINTS.items()):
        material = make_tint(name, colour)
        if material is not None:
            materials[instance] = material
    vrx.log("buoy tint materials: {}".format(len(materials)))
    return materials


def _location(pose):
    """Gazebo metres to Unreal centimetres, X->X, Y->Y, Z->Z."""
    return unreal.Vector(pose[0] * 100.0, pose[1] * 100.0, pose[2] * 100.0)


def _rotation(roll, pitch, yaw):
    """Gazebo roll/pitch/yaw in radians to an Unreal rotator in degrees.

    Unreal's Python rotator takes (roll, pitch, yaw) in that argument order and uses
    the same right-handed rotation convention the poses are expressed in, verified
    against the engine: Rotator(yaw=90) turns +X into +Y and Rotator(roll=90) turns
    +Y into +Z.
    """
    return unreal.Rotator(roll=math.degrees(roll), pitch=math.degrees(pitch),
                          yaw=math.degrees(yaw))


def _rotate(offset, roll, pitch, yaw):
    """Rotate a local offset by a Gazebo pose rotation: R = Rz(yaw) Ry(pitch) Rx(roll)."""
    x, y, z = offset
    cr, sr = math.cos(roll), math.sin(roll)
    cp, sp = math.cos(pitch), math.sin(pitch)
    cy, sy = math.cos(yaw), math.sin(yaw)

    x1, y1, z1 = x, y * cr - z * sr, y * sr + z * cr
    x2, y2, z2 = x1 * cp + z1 * sp, y1, -x1 * sp + z1 * cp
    return x2 * cy - y2 * sy, x2 * sy + y2 * cy, z2


def _spawn_parts(actor_subsystem, parts, label, location, rotation, scale=1.0,
                 material=None):
    """Spawn one actor per imported mesh part, all sharing one transform."""
    actors = []
    for index, mesh in enumerate(parts):
        part_label = label if len(parts) == 1 else "{}_{}".format(label, index)
        actor = vrx.spawn(actor_subsystem, unreal.StaticMeshActor, label=part_label)
        if actor is None:
            vrx.error("could not spawn {} for {}".format(part_label, mesh.get_name()))
            continue

        component = actor.get_component_by_class(unreal.StaticMeshComponent)
        component.set_editor_property("static_mesh", mesh)
        if material is not None:
            for slot in range(component.get_num_materials()):
                component.set_material(slot, material)

        actor.set_actor_location(location, False, False)
        actor.set_actor_rotation(rotation, False)
        if scale != 1.0:
            actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
        actors.append(actor)
    return actors


def _report(label, actors, pose):
    for actor in actors:
        location = actor.get_actor_location()
        vrx.log("placed {} '{}' at ({:.1f}, {:.1f}, {:.1f}) cm rot {}".format(
            label, actor.get_actor_label(),
            location.x, location.y, location.z, actor.get_actor_rotation()))
    if not actors:
        vrx.warn("nothing placed for {} (pose {})".format(label, pose))


def place_buoys(actor_subsystem, meshes, materials):
    """The six marker buoys, in the row along x = -528 m."""
    placed = []
    for pose in BUOYS:
        name = pose[0]
        key = "round_buoy" if name.startswith("mb_round") else "marker_buoy"
        # Red and orange keep their textured material unless the diagnostic override
        # is set; the rest are tinted instances of the shared red/orange mesh.
        material = None
        if name in materials and (name not in ("mb_marker_buoy_red", "mb_round_buoy_orange")
                                  or os.environ.get("VRX_TINT_ALL_BUOYS") == "1"):
            material = materials[name]
        actors = _spawn_parts(
            actor_subsystem, meshes.get(key, []), LABEL_PREFIX + name,
            _location((pose[1], pose[2], pose[3])),
            _rotation(pose[4], pose[5], pose[6]),
            scale=SOURCES[key][2], material=material)
        _report("buoy", actors, pose)
        placed.extend(actors)
    return placed


def place_posts(actor_subsystem, meshes):
    """The three mooring posts along the dock."""
    placed = []
    for pose in POSTS:
        actors = _spawn_parts(
            actor_subsystem, meshes.get("post", []), LABEL_PREFIX + pose[0],
            _location((pose[1], pose[2], pose[3])),
            _rotation(pose[4], pose[5], pose[6]),
            scale=SOURCES["post"][2])
        _report("post", actors, pose)
        placed.extend(actors)
    return placed


def place_antenna(actor_subsystem, meshes):
    """The communication mast beside the ground stations."""
    actors = _spawn_parts(
        actor_subsystem, meshes.get("antenna", []), LABEL_PREFIX + ANTENNA[0],
        _location((ANTENNA[1], ANTENNA[2], ANTENNA[3])),
        _rotation(ANTENNA[4], ANTENNA[5], ANTENNA[6]),
        scale=SOURCES["antenna"][2])
    _report("antenna", actors, ANTENNA)
    return actors


def place_ground_stations(actor_subsystem, meshes):
    """The three tents with their tables and chairs.

    Each ground station is a Gazebo model that includes five other models at local
    poses, so the children are placed by rotating their local offsets through the
    station's own pose.
    """
    placed = []
    for station in GROUND_STATIONS:
        name, x, y, z, roll, pitch, yaw = station
        station_rotation = _rotation(roll, pitch, yaw)

        for key, part_name, px, py, pz, proll, ppitch, pyaw in GROUND_STATION_PARTS:
            offset = _rotate((px, py, pz), roll, pitch, yaw)
            location = unreal.Vector((x + offset[0]) * 100.0,
                                     (y + offset[1]) * 100.0,
                                     (z + offset[2]) * 100.0)
            rotation = unreal.MathLibrary.compose_rotators(
                station_rotation, _rotation(proll, ppitch, pyaw))
            actors = _spawn_parts(
                actor_subsystem, meshes.get(key, []),
                "{}{}_{}".format(LABEL_PREFIX, name, part_name),
                location, rotation, scale=SOURCES[key][2])
            _report("ground_station", actors, (name, part_name))
            placed.extend(actors)
    return placed


def place_course(actor_subsystem):
    """Place every course object and return the actors that were spawned."""
    meshes = import_course_meshes()
    if not meshes:
        vrx.error("no course meshes imported; nothing placed")
        return []

    materials = make_tints()

    placed = []
    placed.extend(place_buoys(actor_subsystem, meshes, materials))
    placed.extend(place_posts(actor_subsystem, meshes))
    placed.extend(place_antenna(actor_subsystem, meshes))
    placed.extend(place_ground_stations(actor_subsystem, meshes))

    total = len(actor_subsystem.get_all_level_actors())
    vrx.log("course objects: {} actors placed ({} buoy, {} post, {} antenna, "
            "{} ground station parts); level now has {} actors".format(
                len(placed), len(BUOYS), len(POSTS), 1,
                len(GROUND_STATIONS) * len(GROUND_STATION_PARTS), total))
    return placed
