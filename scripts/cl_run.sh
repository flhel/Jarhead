#!/bin/bash
# Runs the continual-learning protocol (--protocol=2) for seeds 1..N and prints
# its RESULT line, per-phase CL and CLP lines and RET lines, tagged with a label (cl_agg.awk).
#
# Usage: scripts/cl_run.sh <exe> <out_dir> <label> <n_seeds> [extra Jarhead args...]
E="$1"; OUT="$2"; LABEL="$3"; N="$4"; shift 4
for seed in $(seq 1 "$N"); do
  "$E" --protocol=2 --log_ticks=0 --seed="$seed" --out_dir="$OUT" --run_name="cl_${LABEL}_s${seed}" "$@" \
    | grep -E '^(RESULT|CL|CLP|RET),' | sed -E "s/^(RESULT|CL|CLP|RET),/\1,label=${LABEL},/"
done
