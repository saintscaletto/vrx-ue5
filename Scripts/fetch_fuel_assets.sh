#!/usr/bin/env bash
# Fetch Gazebo Fuel assets for the VRX-UE5 project.
#
# Usage:  Scripts/fetch_fuel_assets.sh [output_dir]
#
# Default output dir: ~/sim_ws/assets_cache/fuel
# Fuel is served over a slow CDN for some regions, so files are fetched with
# several parallel connections and resumes are supported (re-running is safe).
set -uo pipefail

OUT="${1:-$HOME/sim_ws/assets_cache/fuel}"
FUEL="https://fuel.gazebosim.org/1.0/OpenRobotics/models"
JOBS="${JOBS:-8}"
RETRIES="${RETRIES:-40}"

# model_name:version
MODELS=(
  "sydney_regatta:3"
)

mkdir -p "$OUT"

fetch_one() {
  local url="$1" dest="$2" tries=0
  mkdir -p "$(dirname "$dest")"
  while [ "$tries" -lt "$RETRIES" ]; do
    # -C - resumes; --retry handles transient CDN drops
    if curl -sS --fail --max-time 300 -C - --retry 3 --retry-delay 2 \
            -o "$dest" "$url" 2>/dev/null; then
      return 0
    fi
    tries=$((tries + 1))
    sleep 1
  done
  echo "FAILED: $url" >&2
  return 1
}
export -f fetch_one
export RETRIES

for entry in "${MODELS[@]}"; do
  model="${entry%%:*}"
  version="${entry##*:}"
  root="$OUT/$model"
  mkdir -p "$root"

  echo "== $model v$version =="
  curl -sS --fail "$FUEL/$model/$version/files" -o "$root/.file_tree.json" || {
    echo "cannot list $model" >&2; continue; }

  # Flatten the Fuel file_tree JSON into a newline separated file list.
  python3 - "$root/.file_tree.json" > "$root/.files.txt" <<'PY'
import json, sys
def walk(node, prefix=""):
    path = f"{prefix}{node['name']}"
    if node.get("children"):
        for child in node["children"]:
            yield from walk(child, path + "/")
    else:
        yield path
tree = json.load(open(sys.argv[1]))["file_tree"]
for node in tree:
    for path in walk(node):
        print(path)
PY

  echo "  files: $(wc -l < "$root/.files.txt")"
  # Parallel fetch, preserving relative paths.
  ( cd "$root" && cat .files.txt | xargs -P "$JOBS" -I{} \
      bash -c 'fetch_one "$0/{}" "$PWD/{}"' "$FUEL/$model/$version/files" )
  echo "  done: $(du -sh "$root" | cut -f1)"
done

echo "Assets in: $OUT"
