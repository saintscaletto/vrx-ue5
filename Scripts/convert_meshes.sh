#!/usr/bin/env bash
# Convert Gazebo/Fuel Collada meshes to glTF so Unreal can import them.
#
# Unreal Engine has no Collada importer, but assimp reads .dae and writes .glb
# with embedded textures, which Unreal imports natively through Interchange.
#
# Usage: Scripts/convert_meshes.sh <fuel_cache_dir> <output_dir>
set -euo pipefail

SRC="${1:-$HOME/sim_ws/assets_cache/fuel}"
OUT="${2:-$HOME/sim_ws/assets_cache/gltf}"
ASSIMP="${ASSIMP:-assimp}"

mkdir -p "$OUT"

shopt -s nullglob
for dae in "$SRC"/*/meshes/*.dae; do
  model="$(basename "$(dirname "$(dirname "$dae")")")"
  name="$(basename "$dae" .dae)"
  target="$OUT/${model}__${name}.glb"
  echo "==> $model/$name"
  # -triangulate: Gazebo meshes may contain quads/ngons
  # -gsn: generate smooth normals where missing
  # Run from the model directory: Collada stores texture paths relative to the model
  # (../materials/textures), so the working directory decides whether textures embed.
  ( cd "$(dirname "$dae")" && "$ASSIMP" export "$(basename "$dae")" "$target" -fglb2 -triangulate -gsn ) 2>&1 | grep -vE "^\s*$" || true
  if [ -f "$target" ]; then
    echo "    $(du -h "$target" | cut -f1)  $target"
  else
    echo "    FAILED: $dae" >&2
  fi
done
