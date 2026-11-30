#!/usr/bin/env bash
# Fetch and convert the Gazebo Fuel course assets used by the VRX Sydney
# Regatta world, so they can be placed in the Unreal level.
#
# Why this exists
#   * Fuel's CDN is slow per connection, so files are pulled with several
#     parallel, resumable curl connections (same approach as fetch_fuel_assets.sh).
#   * Unreal Engine 5.5 has no Collada importer, so .dae is converted to .glb
#     with assimp (same approach as convert_meshes.sh). assimp must run with the
#     working directory set to the *mesh* directory: Collada stores texture paths
#     relative to the model (../materials/textures, or a sibling .png).
#   * --embed-textures is required on top of convert_meshes.sh's flags: without
#     it assimp 5.x writes the texture path as a glTF image "uri", so the .glb
#     stays dependent on ../../materials/textures and Unreal imports it blank.
#     This script fails a model whose textures did not end up in a bufferView.
#
# Usage:  Scripts/fetch_course_assets.sh
#
# Env:
#   OUT             Fuel cache root      (default ~/sim_ws/assets_cache/fuel)
#   GLTF_OUT        .glb output dir      (default ~/sim_ws/assets_cache/gltf)
#   ASSIMP          assimp binary        (default: assimp from PATH, else a local
#                                         portable build under /tmp/tools/root)
#   ASSIMP_LIBDIR   dir with assimp's shared libs (default: matching local build)
#   JOBS            parallel downloads   (default 10)
#   RETRIES         per-file curl tries  (default 40)
#
# Re-running is safe: complete files are skipped, partial ones resume from
# .part, and a .glb is only rebuilt when its .dae is newer.
set -uo pipefail

OUT="${OUT:-$HOME/sim_ws/assets_cache/fuel}"
GLTF_OUT="${GLTF_OUT:-$HOME/sim_ws/assets_cache/gltf}"
JOBS="${JOBS:-10}"
RETRIES="${RETRIES:-40}"
FUEL="https://fuel.gazebosim.org/1.0/OpenRobotics/models"

# assimp is not always on PATH here; /tmp/tools/root is a portable unpack used
# elsewhere in this workspace, so fall back to it rather than failing outright.
ASSIMP="${ASSIMP:-}"
ASSIMP_LIBDIR="${ASSIMP_LIBDIR:-}"
if [ -z "$ASSIMP" ]; then
  if command -v assimp >/dev/null 2>&1; then
    ASSIMP="assimp"
  elif [ -x /tmp/tools/root/usr/bin/assimp ]; then
    ASSIMP="/tmp/tools/root/usr/bin/assimp"
    ASSIMP_LIBDIR="${ASSIMP_LIBDIR:-/tmp/tools/root/usr/lib/x86_64-linux-gnu}"
  else
    ASSIMP="assimp"
  fi
fi

# Models the sydney_regatta world includes directly (name, or name:version).
MODELS=(
  mb_marker_buoy_red
  mb_marker_buoy_black
  mb_marker_buoy_green
  mb_marker_buoy_white
  mb_round_buoy_orange
  mb_round_buoy_black
  post
  antenna
  ground_station
)

# ground_station is a pure <include> composition (no geometry of its own), so it
# is only placeable once its parts are converted as well. Fetched as well; they
# ship their mesh under mesh/ (singular), which the glob below covers.
COMPOSITION_DEPS=(
  tent
  foldable_table
  foldable_chair
)

ALL_MODELS=("${MODELS[@]}" "${COMPOSITION_DEPS[@]}")

mkdir -p "$OUT" "$GLTF_OUT"

log() { printf '%s\n' "$*"; }
err() { printf '%s\n' "$*" >&2; }

# --- download -------------------------------------------------------------

fetch_one() {
  local url="$1" dest="$2" part="$2.part" rc=0 tries=0
  mkdir -p "$(dirname "$dest")"
  [ -s "$dest" ] && return 0          # already complete
  while [ "$tries" -lt "$RETRIES" ]; do
    # -C - resumes from the .part file; --retry handles transient CDN drops.
    curl -sS --fail --max-time 300 -C - --retry 3 --retry-delay 2 \
         -o "$part" "$url" 2>/dev/null
    rc=$?
    if [ "$rc" -eq 0 ]; then
      mv -f "$part" "$dest"
      return 0
    fi
    # 33/36: the server cannot satisfy the requested range, i.e. the .part file
    # is already the whole object (interrupted between curl and mv last time).
    if { [ "$rc" -eq 33 ] || [ "$rc" -eq 36 ]; } && [ -s "$part" ]; then
      mv -f "$part" "$dest"
      return 0
    fi
    tries=$((tries + 1))
    sleep 1
  done
  err "FAILED: $url"
  return 1
}
export -f fetch_one
export RETRIES

# Resolve the current Fuel version for a model ("latest" unless pinned).
resolve_version() {
  local model="$1" pinned="${2:-}" v
  if [ -n "$pinned" ]; then printf '%s' "$pinned"; return 0; fi
  v=$(curl -sS --fail --max-time 120 "$FUEL/$model" 2>/dev/null |
        python3 -c 'import json,sys; print(json.load(sys.stdin)["version"])' 2>/dev/null)
  [ -n "$v" ] || return 1
  printf '%s' "$v"
}

# Flatten the Fuel file_tree JSON into a newline separated file list.
flatten_tree() {
  python3 - "$1" <<'PY'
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
}

# --- glTF -----------------------------------------------------------------

# Print "<embedded> <external> <materials>" from a .glb JSON chunk.
# embedded = images carried in a bufferView (self-contained), external = images
# still referenced by URI (would not survive the trip into Unreal).
glb_stats() {
  python3 - "$1" <<'PY'
import json, struct, sys
raw = open(sys.argv[1], "rb").read()
if len(raw) < 20 or raw[:4] != b"glTF":
    print("not a glb"); sys.exit(2)
(length,) = struct.unpack("<I", raw[12:16])
doc = json.loads(raw[20:20 + length])
images = doc.get("images", [])
embedded = sum(1 for i in images if "bufferView" in i)
external = sum(1 for i in images if "uri" in i)
print(embedded, external, len(doc.get("materials", [])))
PY
}

convert_model() {          # $1 = model dir, $2 = model name -> CVT_MESHES / CVT_FAILS
  local root="$1" model="$2" dae target dir
  shopt -s nullglob
  for dir in "$root/meshes" "$root/mesh"; do
    for dae in "$dir"/*.dae; do
      local name; name="$(basename "$dae" .dae)"
      CVT_MESHES=$((CVT_MESHES + 1))
      target="$GLTF_OUT/${model}__${name}.glb"
      if [ -s "$target" ] && [ "$target" -nt "$dae" ]; then
        log "    = ${model}__${name}.glb (up to date)"
      else
        log "==> ${model}/${name}.dae"
        # Run from the mesh directory: the .dae references textures relatively.
        (
          cd "$dir" || exit 1
          libpath="${ASSIMP_LIBDIR:-}"
          [ -n "${LD_LIBRARY_PATH:-}" ] && libpath="${libpath:+$libpath:}$LD_LIBRARY_PATH"
          [ -n "$libpath" ] && export LD_LIBRARY_PATH="$libpath"
          # -triangulate: Gazebo meshes may contain quads/ngons
          # -gsn: generate smooth normals where missing
          # --embed-textures: without it assimp 5.x writes the texture path as a
          #   glTF image "uri" instead of a bufferView, so the .glb stays
          #   dependent on ../materials/textures and Unreal imports no texture.
          "$ASSIMP" export "$(basename "$dae")" "$target" \
            -fglb2 -triangulate -gsn --embed-textures
        ) >/dev/null 2>&1
        if [ ! -s "$target" ]; then
          err "    FAILED to convert $dae"
          CVT_FAILS=$((CVT_FAILS + 1))
          continue
        fi
        log "    $(du -h "$target" | cut -f1)  $target"
      fi
    done
  done
  shopt -u nullglob
}

# --- main -----------------------------------------------------------------

declare -a SUMMARY=()
FAILED=0

log "Fuel cache: $OUT"
log "glTF out:   $GLTF_OUT"
log "assimp:     $ASSIMP"

for entry in "${ALL_MODELS[@]}"; do
  model="${entry%%:*}"
  pinned=""
  [ "$entry" != "$model" ] && pinned="${entry##*:}"
  root="$OUT/$model"
  mkdir -p "$root"

  version="$(resolve_version "$model" "$pinned")"
  if [ -z "$version" ]; then
    err "== $model: cannot resolve Fuel version"
    SUMMARY+=("$(printf '%-22s %5s %4s %4s %7s  %s' "$model" - - - - "FAILED (no version)")")
    FAILED=$((FAILED + 1))
    continue
  fi
  printf '%s' "$version" > "$root/.fuel_version"
  log "== $model v$version =="

  if ! curl -sS --fail --max-time 120 "$FUEL/$model/$version/files" \
          -o "$root/.file_tree.json"; then
    err "  cannot list $model"
    SUMMARY+=("$(printf '%-22s %5s %4s %4s %7s  %s' "$model" "$version" - - - "FAILED (listing)")")
    FAILED=$((FAILED + 1))
    continue
  fi
  flatten_tree "$root/.file_tree.json" > "$root/.files.txt"

  # Parallel fetch, preserving relative paths (each file goes to .part, then mv).
  ( cd "$root" && xargs -P "$JOBS" -I{} \
      bash -c 'fetch_one "$0/{}" "$PWD/{}"' "$FUEL/$model/$version/files" \
      < .files.txt )

  # Authoritative completeness check: every listed file present and non-empty.
  missing=0
  while IFS= read -r f; do
    [ -s "$root/$f" ] || { err "  missing: $model/$f"; missing=$((missing + 1)); }
  done < "$root/.files.txt"

  files=$(wc -l < "$root/.files.txt" | tr -d ' ')
  if [ "$missing" -ne 0 ]; then
    SUMMARY+=("$(printf '%-22s %5s %4s %4s %7s  %s' "$model" "$version" "$files" - - \
      "FAILED ($missing missing)")")
    FAILED=$((FAILED + 1))
    continue
  fi
  log "  files: $files  ($(du -sh "$root" | cut -f1))"

  CVT_MESHES=0
  CVT_FAILS=0
  convert_model "$root" "$model"

  # Texture expectation: a .dae that ships textures must embed them in the .glb.
  tex_expected=0
  for d in "$root/materials/textures" "$root/meshes" "$root/mesh"; do
    shopt -s nullglob
    set -- "$d"/*.png "$d"/*.jpg "$d"/*.jpeg "$d"/*.tga
    shopt -u nullglob
    tex_expected=$((tex_expected + $#))
  done

  imgs=0; mats=0; ext=0; n_glb=0
  for glb in "$GLTF_OUT/${model}__"*.glb; do
    [ -s "$glb" ] || continue
    n_glb=$((n_glb + 1))
    if ! stats="$(glb_stats "$glb")"; then
      err "    unreadable glb: $glb"
      CVT_FAILS=$((CVT_FAILS + 1))
      continue
    fi
    read -r i x m <<< "$stats"
    imgs=$((imgs + i)); ext=$((ext + x)); mats=$((mats + m))
  done

  status="ok"
  if [ "$CVT_FAILS" -ne 0 ]; then
    status="FAILED (convert)"
    FAILED=$((FAILED + 1))
  elif [ "$ext" -ne 0 ]; then
    status="FAILED (textures not embedded)"
    FAILED=$((FAILED + 1))
  elif [ "$tex_expected" -gt 0 ] && [ "$imgs" -eq 0 ]; then
    status="FAILED (textures not embedded)"
    FAILED=$((FAILED + 1))
  elif [ "$CVT_MESHES" -eq 0 ]; then
    status="no mesh of its own"
  fi

  SUMMARY+=("$(printf '%-22s %5s %4s %4s %7s  %s' \
    "$model" "$version" "$files" "$n_glb" "${imgs}/${mats}" "$status")")

  # Explain the interesting cases: composition models and reused meshes.
  if [ -f "$root/model.sdf" ]; then
    inc=$(grep -oE 'models/[A-Za-z0-9_]+' "$root/model.sdf" 2>/dev/null |
            sed 's|models/||' | sort -u | paste -sd, -)
    [ -n "$inc" ] && log "  note: references Fuel models: $inc"
  fi
done

log ""
log "================ summary ================"
printf '%-22s %5s %4s %4s %7s  %s\n' model ver files glb img/mat status
for row in "${SUMMARY[@]}"; do printf '%s\n' "$row"; done
log "========================================="

if [ "$FAILED" -ne 0 ]; then
  err "$FAILED model(s) failed"
  exit 1
fi
log "All course assets are in $GLTF_OUT"
