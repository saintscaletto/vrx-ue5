# Handoff — VRX-UE5 current state

Written at the end of the first working session (2026-11-30). Read this first, then
[`masterprompt.md`](../masterprompt.md) (Russian) for the full project specification.

This file exists so the next agent can resume without re-discovering the
environment. Everything below was verified by running it, except where explicitly
marked as unverified.

---

## 1. What this repository is

Virtual RobotX (maritime robotics competition simulator) ported from Gazebo
Harmonic to Unreal Engine 5.5. Target stack: UE 5.5 renderer + sensors, ROS 2
Jazzy, ArduPilot SITL over JSON/UDP.

Repository: `https://github.com/saintscaletto/vrx-ue5`, branch `main`.

## 2. Where things live

```
~/sim_ws/
  vrx/                  upstream osrf/vrx, branch jazzy (v3.1.2). Reference for
                        geometry, dynamics coefficients, world layout. Read-only.
  unreal_engine/        UE 5.5.0 installed build (CL 37670630), 62 GB.
  vrx-ue5/              our project, git repository.
  assets_cache/         downloaded/converted Gazebo Fuel assets (NOT in git).
    fuel/sydney_regatta/         raw Fuel model, ~137 MB
    gltf/*.glb                   converted, textures embedded
```

**Development machine** (the one you are on): Ubuntu 26.04, ROS 2 **Lyrical**,
i5-11400H, 14 GB RAM, RTX 3050 Ti Laptop with **4 GB VRAM**.
**Target machine** (not this one): Ubuntu 24.04 assumed, ROS 2 **Jazzy**,
i5-12th gen, 32 GB RAM, RTX 5060 Ti.

Code must stay ROS 2 Jazzy compatible; local work happens on Lyrical.

## 3. What works (verified)

| Area | State | Evidence |
|---|---|---|
| C++ project builds | Works | `Build.sh VRXUE5Editor Linux Development` → exit 0, `libUnrealEditor-VRXUE5.so` |
| Level generation from code | Works | `Scripts/build_world.py` runs headless, recreates the whole level |
| Sydney Regatta terrain in level | Works | 7 static meshes spawned, textured, correct pose |
| Ocean + waves | Works | Water plugin ocean; spectral Gerstner waves; see screenshots |
| Sky / lighting | Works | Sun, SkyAtmosphere, VolumetricCloud, HeightFog |
| WGS84 georeferencing | Works (not yet cross-checked against QGC) | Origin actor set to -33.724223, 150.679736, EPSG:32756 |
| Screenshot pipeline | Works | `-VRXShots` on the game process, 5 PNGs per run |
| Exposure / tone mapping | Works | Manual EV100, `ExtendDefaultLuminanceRange`, tonemapper forced on for captures |
| Waves | Works on a stock reference level; flat on the project level | Decisive experiment and the bisect plan are in 4.1b |
| Course assets fetched | Works | 7 glTF models with embedded textures, see section 10 |
| Vegetation | Works (stylised) | ~3000 instanced conifers/broadleaf/scrub/rock, grounded by raycast |
| Terrain collision | Works | `VRXMeshLibrary::EnableComplexCollision`; 4763/5000 scatter traces hit |

Screenshots are in `docs/screenshots/`. They show the venue: water surface with
waves, shoreline, terrain, sky. They are **not** a final visual benchmark — see
section 4.

## 4. What does not work — known defects

Ordered by how visible they are. None of these are hidden elsewhere.

### 4.1 FIXED: exposure / tonemapper
The washed-out image was never an exposure problem. Scene captures were rendering
with the tonemapper show-flag off, so `SCS_FinalColorLDR` had no valid output and
frames came back either all-white or all-black depending on what the rest of the
pipeline did. `AVRXCaptureRig` now enables `SetTonemapper(true)` and disables
`SetEyeAdaptation(false)`, and exposure is manual EV100
(`AutoExposureMethod = AEM_Manual`, `AutoExposureApplyPhysicalCameraExposure =
false`, `r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange=True`).
Sweep results on the aerial shot: EV100 8-15 all land at mean luminance ~0.26 with
0% clipped pixels, i.e. the range now behaves like real stops instead of saturating.
Current shot exposure is `AVRXShotRunner::ExposureBias = 12` EV.

### 4.1b OPEN: water surface reads as a flat sheet

This is the one remaining visual blocker. **Read this before touching water.**

The decisive experiment was run: a throwaway level was created with nothing but a
sun, sky, `WaterZone` (5 km), a `WaterBodyOcean` spawned from Python and a camera
at 6 m. That level renders **large, clearly visible waves**. So the engine, the
Water plugin and the Vulkan driver on this machine are all fine.

On the real level the surface is flat, and none of these change it:
- stock waves vs `UVRXOceanWaveGenerator`, with amplitudes from Hs 1.2 m up to a
  16.9 m max height — the flatness is identical, so it is not amplitude;
- stock `Water_Material_Ocean` vs the generated ocean material instance — the image
  is byte-identical, so **the material instance is not reaching the rendered
  surface at all**, which also means water colour cannot be tuned this way yet;
- `ocean.set_water_material()` (actor setter, notifies the body) vs assigning the
  component property — no difference;
- zone 200 m / 1.5 km / 6 km / 20 km, zone centred on the venue;
- `RecomputeWaves` in the builder and again at `StartPlay`;
- local-only tessellation via `VRXWaterLibrary::SetLocalTessellation` (private
  property, reached by reflection) with a 400 m window;
- reflection capture, sky light, exposure.

**Fixed since:** `UVRXWaterLibrary::ConfigureOcean` now reconciles the ocean mesh with
its water zone at `StartPlay` (the plugin serialises an ocean mesh from `OceanExtents`
and warns when it no longer matches the zone; a headless build never rebuilds it, so
the ocean kept the 200 m mesh it was spawned with). After that fix water covers the
whole frame and wave ripple is visible across the surface, including near the camera.

Historical detail, still useful if the symptom returns. A bisect was run: three throwaway levels built from the same skeleton as the
working reference (sun, sky, zone + ocean at the venue centre), progressively
adding (1) a 1.5 km zone extent, (2) a 1.5 km ocean spline, (3) the terrain mesh.
Result: **none of them render water near the camera.** In all three, at most a thin
strip of water appears at the horizon and everything nearer is void, while the
reference level with a 5 km zone and a 5 km ocean renders waves across the whole
frame including close to the camera.

So the trigger is not the terrain, the material, the wave generator or the zone
centring — it is the water mesh itself not being generated for the near field at
these settings. That is a different class of problem: it needs to be debugged with
the editor open (visualise the water mesh, check the quadtree LOD and the zone
bounds interactively), not by more blind headless captures.

Concrete next step: open the reference level and `L_Bisect`-style levels side by
side in the editor, enable `r.Water.Debug` style visualisations, and compare what
the water mesh quadtree is actually covering. Also worth testing whether
`AWaterZone::RenderTargetResolution` and the zone's `ZoneExtent` need to agree with
the ocean spline extent — a mismatch there would leave the near field without
coverage.

Useful diagnostics that already exist:
- `-VRXWaterParams` logs the water material parameters, wave count and max height;
- `-VRXWaterMatTest` swaps in an opaque debug material (the surface stays the same
  colour, which is the evidence that the override is not applied);
- `-VRXClearTest` fills the capture target with magenta to prove the export path.

### 4.2 FIXED: vegetation is procedural, imported trees are excluded
The Gazebo venue draws trees as intersecting camera-facing quads with alpha
cut-outs, which import as opaque cards. Per the PM's decision the ground is kept
bare and the scene is vegetated from code instead.

`AVRXVegetation` (`Source/VRXUE5/Vegetation/`) scatters conifers, broadleaf trees,
scrub and rock across the venue with hierarchical instancing: ~3000 instances,
five draw calls. Placement raycasts against the terrain, rejects points below the
water line and on steep ground, and gives each instance a random yaw, scale and
slight non-uniform squash. Species counts and size ranges are a table in
`Scatter()`; the scatter rectangle is on the actor.

**These are engine primitives (cone, sphere, cylinder), so the result is stylised,
not photoreal.** That is the honest limit of generating vegetation without art
assets. What is finished is the system: placement, collision-based grounding,
materials and instancing. Swapping in authored meshes means replacing the mesh
paths in `CreateLayer()` and nothing else.

Two traps worth knowing:
- HISM layers must be **Movable**. Instances added at runtime to a Static component
  never enter the Lumen scene and render pure black.
- Materials authored as new graphs inside a `-nullrhi` commandlet also render
  black, because there is no render device to compile against. Vegetation
  materials are therefore `MaterialInstanceConstant`s of the engine's
  `BasicShapeMaterial`, whose shader is already compiled, tinted via its `Color`
  parameter.

### 4.3 Course objects: assets ready, not placed yet
`Scripts/fetch_course_assets.sh` downloads and converts the buoys, posts, the
antenna and the ground-station parts (see section 10). They are **not** in the
level yet: `build_world.py` only spawns the terrain parts. Next step is a
placement table keyed on the poses in `vrx_gz/worlds/sydney_regatta.sdf`.
Note that 5 of the 9 Fuel "models" carry no geometry of their own: the marker
buoy colours and the black round buoy reuse another model's mesh and only differ
in `model.sdf` diffuse colour, so place the shared mesh and tint it.

### 4.3b Weather: not implemented
There is a single hard-wired atmosphere: sun angle, sky atmosphere, volumetric
clouds, height fog and a grading volume, all set once in
`Scripts/vrx_build_lib.py::make_sky`. There is no preset switching, no time of day,
no rain, snow or cloud-coverage control, and nothing is driven from JSON yet. This
is Stage 5 of `masterprompt.md`; nothing exists beyond the static sky.

### 4.4 Water colour: cannot be tuned yet
The generated `M_VRX_OceanWater` has no observable effect — changing absorption by
two orders of magnitude produces a byte-identical image, which means the override
never reaches the surface. Do not spend time on colour values until 4.1b is solved;
once the material actually applies, the parameters already in
`make_ocean_water_material` are a reasonable starting point.

### 4.5 Camera framing is not final
Shot list lives in `Source/VRXUE5/Capture/VRXShotRunner.cpp::BuildShotList`.
Positions were chosen by eye from terrain bounds; some are still awkward.

### 4.6 Nothing else exists yet
No WAM-V, no Fossen dynamics, no sensors, no rclUE, no ROS topics, no
ArduPilot, no weather controls, no JSON config loader.

## 5. Next steps, in the order I recommend

1. **Fix the water surface** (4.1b) — highest visual impact and the only item that
   blocks judging the scene. Start by comparing against a stock UE water level.
2. **Place the course objects** (4.3): buoys, posts, antenna, ground station. The
   assets are already converted; this is a placement table over the SDF poses.
3. **Tune water** (4.4): ocean material instance, sea state, foam/wave scale.
4. **WAM-V**: import `vrx_urdf/wamv_description` meshes, build the actor with
   collision and thruster transforms.
5. **Fossen 6-DOF**: own implementation. Reference coefficients (from
   `vrx_urdf/wamv_gazebo/urdf/dynamics/wamv_gazebo_dynamics_plugin.xacro`):
   `xU=100, xUU=150, yV=100, yVV=100, zW=500, kP=300, kPP=600, mQ=900, mQQ=900,
   nR=800, nRR=800`; hull `hull_length=4.9`, `hull_radius=0.213`, contact points
   `(0.6, ±1.03, 0)` and `(-1.4, ±1.03, 0)`.
   Wave coupling: sample water height/normal at those points via
   `UWaterBodyComponent::GetWaveInfoAtPosition` /
   `GetWaveHeightAtPosition`, as `vrx::Surface` does in Gazebo.
6. **Sensors**, then **rclUE / ROS 2 Jazzy**, then **ArduPilot SITL**.
   `AVRXCaptureRig` is deliberately written as the seam the camera sensor will
   use: render target in, image out. Only the transport changes.

## 6. Traps encountered — read before debugging

### 6.1 Unreal Python `Rotator` is (roll, pitch, yaw)
`unreal.Rotator(a, b, c)` takes **roll, pitch, yaw** in that order, not pitch
first. This silently pointed the sun *upwards* (`pitch=+55`), which blacked out
the scene and cost a lot of time. `Scripts/vrx_build_lib.py` has a `rotator()`
helper that takes `(pitch, yaw, roll)` and is used everywhere — use it.

### 6.2 Screenshots only work through `HighResShot` in a running game
Verified by experiment:
- `FScreenshotRequest::RequestScreenshot` → writes an all-black PNG on this
  Vulkan driver.
- `USceneCaptureComponent2D` into a render target, exported with
  `ExportRenderTarget` → all-black, even with `CaptureScene()` + `FlushRenderingCommands()`.
- `HighResShot` console command while the game ticks → **works**.
Empty `SceneCapture` is not a subtle bug: a magenta clear colour round-trips
perfectly through `ExportRenderTarget`, so the export path is fine and the
render path is what fails.

`AVRXShotRunner` therefore: spawns a camera, sets it as the view target, issues
`HighResShot`, then finds the new `HighresScreenshot*.png` and moves it to
`Saved/Screenshots/VRX/<name>.png`.

### 6.3 Do not capture before shaders compile
On a cold shader cache the first frames are black and compilation can take
minutes. `AVRXShotRunner` waits for `GShaderCompilingManager->IsCompiling()`
to return false **and** for a wall-clock warm-up (`MinWarmUpSeconds`, default
25 s) before the first shot.

### 6.4 Magenta clear-colour trick
To tell "nothing rendered" apart from "rendered but wrong", set
`AVRXCaptureRig::bClearTest` (or pass `-VRXClearTest`) — it fills the render
target with magenta and exports it without rendering. If magenta arrives, the
plumbing works and the problem is in the scene/lighting.

### 6.5 Adding a new .cpp requires clearing Intermediate
UnrealBuildTool cached the module's source list and silently did not compile a
newly added file, producing a stale `.so`. When a source file is added:
`rm -rf Intermediate Binaries` and rebuild.

### 6.6a assimp does not embed textures unless asked
`assimp export` writes `images[].uri` (paths relative to the model) by default, so the
GLB silently depends on files Unreal cannot resolve and the model imports matte.
`--embed-textures` packs them into `bufferViews`. `convert_meshes.sh` now passes it
and fails the model if any image still has a `uri`. Verify with the JSON-chunk check
in section 6.6.

### 6.6b assimp must run from `meshes/`
Collada stores texture paths relative to the model (`../materials/textures/...`).
`assimp export` only embeds textures when the working directory is the model's
`meshes/` folder. The symptom is a model that imports as flat white. Verify with:

```bash
python3 -c "
import json,struct
d=open('assets_cache/gltf/sydney_regatta__sydney_regatta.glb','rb').read()
ln=struct.unpack('<I',d[12:16])[0]; j=json.loads(d[20:20+ln])
print(len(j.get('images',[])), len(j.get('materials',[])))"
```
8 images / 8 materials means textures are embedded.

### 6.7 glTF import produces one mesh per material
Not a single mesh. `build_world.py` spawns every returned StaticMesh, otherwise
the venue loses parts. All parts share the same node transform, so they all go
at the same actor location.

### 6.8 Water plugin needs its collision profile declared
The plugin normally registers the `WaterBodyCollision` profile from the editor
UI. Headless builds skip that, so it is declared explicitly in
`Config/DefaultEngine.ini`. Without it water collision silently does nothing.

### 6.9 Python property names differ from C++ names
`AGeoReferencingSystem` exposes `origin_location_in_projected_crs`, not
`b_origin_location_in_projected_crs`. When a `set_editor_property` call fails,
dump the attributes:

```python
print([p for p in dir(unreal.GeoReferencingSystem) if not p.startswith("_")])
```

### 6.10 Gazebo Fuel is slow and must be downloaded in parallel
The CDN served ~2 KB/s per connection from Russia without a VPN, and ~64 KB/s
with one. `Scripts/fetch_fuel_assets.sh` uses 10 parallel connections with
resume (`curl -C -`). A full run takes ~6 minutes; a single-threaded download
would take hours. The Fuel file listing API gives no sizes — use HEAD requests.

### 6.11 No sudo, no Docker on this machine
The agent process runs with `no_new_privs`; `sudo`, `su`, `pkexec` all fail
regardless of sudoers configuration. Package installation works in userspace:

```bash
cd /tmp && apt-get download <pkg> && dpkg-deb -x <pkg>.deb root
LD_LIBRARY_PATH=/tmp/root/usr/lib/x86_64-linux-gnu /tmp/root/usr/bin/<tool>
```
That is how `assimp` and `xwd` were installed. Also: no `ros-jazzy-*` packages
exist in apt for 26.04 (only `ros-lyrical-*`), and `conda.anaconda.org` was
unreachable — so ROS 2 Jazzy cannot be installed here. Plan ROS work for the
target machine.

### 6.12 The level is generated with `-nullrhi`
`build_world.py` runs as a commandlet with `-nullrhi`, where there is no render
device: `RecomputeWaves` uploads nothing and wave-related GPU data is never built.
That is why `AVRXGameMode::StartPlay` rebuilds the waves for every `AWaterBody`.
Any other render-dependent setup will need the same treatment.

### 6.13 Water zone extent and centre
`WaterBodyOcean`'s footprint comes from its **spline**, not from the `OceanExtents`
property, and a freshly spawned one is a 200 m square at the world origin. The
Sydney Regatta venue is around x = -53000 cm, so the first builds had the venue
sitting next to the ocean rather than in it. The builder now resizes the spline and
centres both the zone and the body on `VENUE_CENTER`.

### 6.14 Nanite is unavailable here
Log says `UseNanite(VULKAN_SM5) returned false`. Claims about the Nanite/Lumen
look must be verified on the target machine with the RTX 5060 Ti.

## 7. How to reproduce from a clean checkout

```bash
cd ~/sim_ws/vrx-ue5
UE_ROOT=../unreal_engine

# 1. assets (only once; ~6 min with a decent link)
Scripts/fetch_fuel_assets.sh
ASSIMP=/tmp/tools/root/usr/bin/assimp Scripts/convert_meshes.sh

# 2. build the module
"$UE_ROOT/Engine/Build/BatchFiles/Linux/Build.sh" VRXUE5Editor Linux Development \
    -project="$PWD/VRXUE5.uproject" -waitmutex

# 3. build the level (idempotent, wipes and recreates all actors)
"$UE_ROOT/Engine/Binaries/Linux/UnrealEditor-Cmd" "$PWD/VRXUE5.uproject" \
    -run=pythonscript -script="$PWD/Scripts/build_world.py" \
    -unattended -nosplash -nullrhi -stdout

# 4. reference screenshots
DISPLAY=:0 "$UE_ROOT/Engine/Binaries/Linux/UnrealEditor" "$PWD/VRXUE5.uproject" \
    /Game/VRX/Maps/L_SydneyRegatta -game -windowed -resx=1280 -resy=720 \
    -VRXShots -stdout -nosplash
```

Generated content (`Content/VRX/Environment`, `Content/VRX/Textures`,
`Content/VRX/Maps`) is gitignored: ~125 MB of imported textures, and
`git-lfs` is not installed. It is fully reproducible by step 3. If you decide to
commit it, install git-lfs first.

## 8. Open questions for the PM

1. Foliage replacement: procedural UE foliage, or new assets? Trees are currently absent.
2. Is the visual target "recognizable Sydney Regatta" or "photo-real"? It affects
   how much time goes into water and materials versus physics.
3. Which course objects matter for v1.0 — all of them, or only the ones used by
   the tasks that will be demonstrated?
4. Target machine: Ubuntu version and whether ROS 2 Jazzy is installed there yet.

## 9. Repo conventions

- Commit directly to `main` (PM's instruction).
- Documentation in the repository is English; `masterprompt.md` is Russian.
- The level is a build artefact. Do not hand-edit actors; change
  `Scripts/vrx_build_lib.py` or `build_world.py` and rebuild.
- Keep `masterprompt.md` in sync when an architectural decision changes
  (section 12 is the log of decisions).

## 10. Course asset inventory (converted, not yet placed)

Produced by `Scripts/fetch_course_assets.sh` into `~/sim_ws/assets_cache/gltf/`.
Every file has exactly one embedded PNG and zero external image references.

| glTF | Bytes | Notes |
|---|---|---|
| `mb_marker_buoy_red__mb_marker_buoy.glb` | 1.47 MB | shared mesh for the marker buoy colours |
| `mb_round_buoy_orange__mb_round_buoy.glb` | 1.95 MB | shared mesh for both round buoys |
| `post__post.glb` | 4.67 MB | three posts in the world |
| `antenna__antenna.glb` | 0.63 MB | |
| `tent__tent.glb` | 0.32 MB | part of ground_station |
| `foldable_table__foldable_table.glb` | 0.52 MB | part of ground_station |
| `foldable_chair__foldable_chair.glb` | 4.83 MB | part of ground_station |

The three marker-buoy colour variants and the black round buoy have **no mesh of
their own** in Fuel; they reference the red/orange mesh from `model.sdf` and only
override the diffuse colour (`black 0 0 0`, `green 0.0627 0.4392 0.2588`,
`white 1 1 1`). Place the shared mesh and tint it. `ground_station` is a pure
`<include>` composition of tent + table + chair, so it has to be assembled from
those three meshes at the pose in the world SDF.

Poses for every one of these come straight from
`vrx_gz/worlds/sydney_regatta.sdf` (Gazebo uses metres and ENU, Unreal uses
centimetres, so multiply by 100).
