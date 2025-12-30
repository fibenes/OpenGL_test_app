#!/usr/bin/env bash
set -euo pipefail

# ---------------------------------------------
# Short OpenGL-only benchmark runner for OpenGL_test
# Usage:
#   ./run_benchmarks_opengl_short.sh [output_dir]
#
# If output_dir is omitted, uses the script directory.
# ---------------------------------------------

# Resolve script directory (works even when called via symlink)
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"

# Output directory: 1st arg or script directory
OUT_BASE="${1:-$SCRIPT_DIR}"
mkdir -p "$OUT_BASE"

# Where is the executable?
# - if you run this from build dir, you can set EXE="./OpenGL_test"
# - if you keep it next to script, set EXE="$SCRIPT_DIR/OpenGL_test"
EXE="${EXE:-$SCRIPT_DIR/OpenGL_test}"

if [[ ! -x "$EXE" ]]; then
  echo "ERROR: Executable not found or not executable: $EXE" >&2
  echo "Tip: export EXE=/path/to/OpenGL_test or place OpenGL_test next to this script." >&2
  exit 1
fi

# ---------------------------------------------
# Config knobs (edit as needed)
# ---------------------------------------------
RES="1280x720"          # keep fixed for comparability
VSYNC="0"               # 0 = off (recommended for throughput benchmarks)
SEED="12345"            # deterministic runs
WARMUP="1"              # seconds
DURATION="4"            # seconds (measured window)

# GPU timing via glFinish (upper bound).
# 0 = off, 1 = on
GPU_TIMING="1"

# Renderers to test (OpenGL only)
RENDERERS=(gl_legacy gl_adv)

# Workloads:
#  - rubik: n^3 cubes (heavier workload)
WORKLOADS=(rubik)

# Motion modes from your app:
MODES=(dynamic)

# n-lists (remember total cubes = n^3!)
N_LIST_RUBIK=(5 7 9 11 13 15 17 19 21 23 25 27 29 31 33 35 37 39 41 43 45 47 49)

# How many repeats per configuration
REPEATS=1

# ---------------------------------------------
# Helpers
# ---------------------------------------------
timestamp() { date +"%Y%m%d_%H%M%S"; }

run_one() {
  local renderer="$1"
  local workload="$2"
  local mode="$3"
  local n="$4"
  local out_dir="$5"
  local rep="$6"

  local args=()
  args+=( "--renderer=$renderer" )
  args+=( "--benchmark" )
  args+=( "--mode=$mode" )
  args+=( "--n=$n" )
  args+=( "--duration=$DURATION" )
  args+=( "--warmup=$WARMUP" )
  args+=( "--seed=$SEED" )
  args+=( "--vsync=$VSYNC" )
  args+=( "--res=$RES" )
  args+=( "--output-dir=$out_dir" )

  # workload switch
  if [[ "$workload" == "wire" ]]; then
    args+=( "--wire-cube=1" )
  else
    args+=( "--wire-cube=0" )
  fi

  # gpu timing (GL only in this script).
  if [[ "$GPU_TIMING" == "1" ]]; then
    args+=( "--gpu-timing=1" )
  else
    args+=( "--gpu-timing=0" )
  fi

  echo ">>> [$rep/$REPEATS] renderer=$renderer workload=$workload mode=$mode n=$n  (cubes=$((n*n*n)))"
  "$EXE" "${args[@]}"
}

# ---------------------------------------------
# Main
# ---------------------------------------------
RUN_ID="bench_$(timestamp)"
OUT_DIR="$OUT_BASE/$RUN_ID"
mkdir -p "$OUT_DIR"

# Write a tiny manifest for traceability
cat > "$OUT_DIR/manifest.txt" <<EOF_MANIFEST
run_id=$RUN_ID
exe=$EXE
res=$RES
vsync=$VSYNC
seed=$SEED
warmup=$WARMUP
duration=$DURATION
gpu_timing=$GPU_TIMING
renderers=${RENDERERS[*]}
workloads=${WORKLOADS[*]}
modes=${MODES[*]}
n_list_rubik=${N_LIST_RUBIK[*]}
repeats=$REPEATS
EOF_MANIFEST

echo "Output dir: $OUT_DIR"
echo "Starting benchmarks..."

for workload in "${WORKLOADS[@]}"; do
  N_LIST=("${N_LIST_RUBIK[@]}")

  for renderer in "${RENDERERS[@]}"; do
    for mode in "${MODES[@]}"; do
      for n in "${N_LIST[@]}"; do

        # Per-config subdir (nice for navigation)
        CFG_DIR="$OUT_DIR/${workload}/${renderer}/${mode}/n${n}"
        mkdir -p "$CFG_DIR"

        for ((rep=1; rep<=REPEATS; rep++)); do
          run_one "$renderer" "$workload" "$mode" "$n" "$CFG_DIR" "$rep"
        done

      done
    done
  done
done

echo "Done. Results stored in: $OUT_DIR"
