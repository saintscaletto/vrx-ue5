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

Screenshots are in `docs/screenshots/`. They show the venue: water surface with
waves, shoreline, terrain, sky. They are **not** a final visual benchmark — see
section 4.

## 4. What does not work — known defects

Ordered by how visible they are. None of these are hidden elsewhere.

### 4.1 Scene is badly overexposed
The whole image is washed out. Attempts so far, all insufficient or ineffective:
- `r.DefaultFeature.AutoExposure=False` → renders at exposure 1.0, blown out.
- `r.EyeAdaptation.ExposureOffset` → no effect while AutoExposure is False.
- `AutoExposureBias` on the unbound PostProcessVolume → no visible effect.
- Current state: AutoExposure=True (Histogram), PostProcessVolume min/max
  brightness clamped to -1.0 / 1.5.

Likely the real fix is to work the exposure together with material brightness,
or to move to a manual-exposure camera (`AutoExposureMethod=AEM_Manual` plus a
sane EV100) **and** confirm it actually reaches the final image. Treat this as
the first visual task. Diagnose with the magenta clear-colour trick described in
section 6.4 — it tells you instantly whether a frame is empty or just bright.

### 4.2 Trees removed from the scene on purpose
The Gazebo venue draws trees as intersecting camera-facing quads with alpha
cut-outs. Through glTF they arrive as opaque cards with black leaves. The PM
decided to redo foliage from scratch rather than patch it, so
`SKIP_PARTS` in `Scripts/build_world.py` excludes `TreeDiffuse1`. Do not
spend time on the imported trees.

### 4.3 Course objects are missing
`sydney_regatta.sdf` also includes docks (2022), marker buoys, round buoys,
posts, an antenna, ground stations, and a projectile from Fuel. None of them are
imported yet. The level is terrain + water only. Extend `MODELS` in
`Scripts/fetch_fuel_assets.sh` and the spawner in `build_world.py`.

### 4.4 Water looks flat and too turquoise
The Water plugin's default ocean material is tropical blue and the wave
amplitude is not very readable at the current scale. Needs a material instance
and a sea-state rework. Related to `UVRXOceanWaveGenerator` tuning.

### 4.5 Camera framing is not final
Shot list lives in `Source/VRXUE5/Capture/VRXShotRunner.cpp::BuildShotList`.
Positions were chosen by eye from terrain bounds; some are still awkward.

### 4.6 Nothing else exists yet
No WAM-V, no Fossen dynamics, no sensors, no rclUE, no ROS topics, no
ArduPilot, no weather controls, no JSON config loader.

## 5. Next steps, in the order I recommend

1. **Fix exposure** (4.1) — the scene cannot be judged until it looks right.
2. **Import the course objects** (4.3): docks, buoys, posts. This is mostly
   mechanical: add Fuel models to the fetch script, extend the spawner to place
   each at its SDF pose.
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

### 6.6 assimp must run from `meshes/`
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

### 6.12 Nanite is unavailable here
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
