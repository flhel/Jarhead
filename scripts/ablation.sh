#!/bin/bash
# Ablation table for the main configuration: main512, phase 2 at 2x (160
# presentations), pool, no IDF. One mechanism is switched off per row (IDF,
# which is off in the base, is switched ON in its row), at overlap 0 and 0.5.
# Writes all RESULT lines to <out_dir>/ablation.txt and prints the A/B/A
# table (aba_agg.awk) and the B-learning table (b_agg.awk).
#
# Usage: scripts/ablation.sh <exe> <out_dir> [n_seeds=8] [extra Jarhead args...]
E="$1"; OUT="$2"; N="${3:-8}"; shift 3 2>/dev/null || shift $#
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$OUT"
RES="$OUT/ablation.txt"; : > "$RES"
BASE="--preset=main512 --p2_presentations=160 --forget_mode=2"
for ov in 0 0.5; do
  for cond in \
      "full:" \
      "no_budget:--k_winners=0 --target_rate=0.015" \
      "no_homeostasis:--homeostasis=0" \
      "no_pool:--forget_mode=1" \
      "no_shadow:--react_trigger=0" \
      "no_protection:--protect_w=0 --protect_floor=0" \
      "plus_idf:--idf_ref=0.2 --idf_mode=1 --cons_rel=0.5"; do
    name="${cond%%:*}"; args="${cond#*:}"
    # condition args after the extra args, so they always win
    bash "$DIR/aba_run.sh" "$E" "$OUT" "ov${ov}_${name}" "$N" $BASE --pattern_overlap=$ov "$@" $args \
      > "$OUT/ov${ov}_${name}.txt" &
  done
  wait
done
cat "$OUT"/ov0_*.txt "$OUT"/ov0.5_*.txt > "$RES"
awk -f "$DIR/aba_agg.awk" "$RES"
echo
awk -f "$DIR/b_agg.awk" "$RES"
