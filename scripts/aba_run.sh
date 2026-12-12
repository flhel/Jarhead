#!/bin/bash
# Runs the A/B/A protocol for seeds 1..N and prints one RESULT line per run,
# tagged with a label (used by aba_agg.awk to group runs).
#
# Usage: scripts/aba_run.sh <exe> <out_dir> <label> <n_seeds> [extra Jarhead args...]
# Example: scripts/aba_run.sh cmake-build-release/Jarhead.exe results pool 8 --forget_mode=2
E="$1"; OUT="$2"; LABEL="$3"; N="$4"; shift 4
for seed in $(seq 1 "$N"); do
  "$E" --protocol=1 --log_ticks=0 --seed="$seed" --out_dir="$OUT" --run_name="aba_${LABEL}_s${seed}" "$@" \
    | grep '^RESULT' | sed "s/^RESULT/RESULT,label=${LABEL}/"
done
