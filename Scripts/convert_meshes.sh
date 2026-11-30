#!/usr/bin/env bash
# Convert Gazebo/Fuel Collada meshes to glTF so Unreal can import them.
#
# Unreal Engine has no Collada importer, but assimp reads .dae and writes .glb,
# which Unreal imports natively through Interchange.
#
# Usage: Scripts/convert_meshes.sh <fuel_cache_dir> <output_dir>
set -euo pipefail

SRC="${1:-$HOME/sim_ws/assets_cache/fuel}"
OUT="${2:-$HOME/sim_ws/assets_cache/gltf}"
ASSIMP="${ASSIMP:-assimp}"

mkdir -p "$OUT"

# Count of images that are referenced by URI instead of being packed into the GLB.
external_images() {
  python3 - "$1" <<'PY'
import json, struct, sys
data = open(sys.argv[1], "rb").read()
if len(data) < 20:
    print(-1)
    raise SystemExit
length = struct.unpack("<I", data[12:16])[0]
doc = json.loads(data[20:20 + length])
images = doc.get("images", [])
print(sum(1 for image in images if "uri" in image))
PY
}

shopt -s nullglob
failures=0
for dae in "$SRC"/*/meshes/*.dae "$SRC"/*/mesh/*.dae; do
  model="$(basename "$(dirname "$(dirname "$dae")")")"
  name="$(basename "$dae" .dae)"
  target="$OUT/${model}__${name}.glb"
  echo "==> $model/$name"

  # -triangulate: Gazebo meshes may contain quads/ngons
  # -gsn: generate smooth normals where missing
  # --embed-textures: without it assimp writes the texture paths as URIs relative to
  #   the model (../materials/textures/...), the GLB then depends on files that Unreal
  #   cannot resolve, and the model imports matte. Verified: default output has
  #   images[].uri, --embed-textures packs them into bufferViews.
  # Run from the mesh directory: Collada stores texture paths relative to the model.
  ( cd "$(dirname "$dae")" && "$ASSIMP" export "$(basename "$dae")" "$target" \
      -fglb2 -triangulate -gsn --embed-textures ) 2>&1 | grep -vE "^\s*$" || true

  if [ ! -f "$target" ]; then
    echo "    FAILED to convert: $dae" >&2
    failures=$((failures + 1))
    continue
  fi

  external="$(external_images "$target")"
  if [ "$external" != "0" ]; then
    echo "    FAILED (textures not embedded, $external external): $target" >&2
    failures=$((failures + 1))
    continue
  fi

  echo "    $(du -h "$target" | cut -f1)  $target"
done

if [ "$failures" -ne 0 ]; then
  echo "$failures mesh(es) failed" >&2
  exit 1
fi
echo "all meshes converted with embedded textures"
