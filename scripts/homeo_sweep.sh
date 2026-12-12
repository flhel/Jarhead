#!/bin/bash
# Homeostasis-speed sweep for the A/B/A experiment: pool vs delete, for
# several homeo_ratio values (homeostasis runs once per homeo_ratio ticks;
# larger = slower) plus homeostasis off. Pool and delete use the same
# protection (the default protect_src), so they differ only in storage.
# delete_ps0 is an extra reference: delete with the old protection
# (dormant weight only, i.e. no protection at all in delete mode).
# Writes all RESULT lines to <out_dir>/homeo_sweep.txt and prints the
# aggregate table.
#
# Usage: scripts/homeo_sweep.sh <exe> <out_dir> [n_seeds=8] [extra Jarhead args...]
# Condition args come AFTER the extra args, so they always win (e.g. the
# reference row keeps --protect_src=0 even if extra args set protect_src).
E="$1"; OUT="$2"; N="${3:-8}"; shift 3 2>/dev/null || shift $#
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$OUT"
RES="$OUT/homeo_sweep.txt"; : > "$RES"
for cond in "pool:--forget_mode=2" "delete:--forget_mode=1" "delete_ps0:--forget_mode=1 --protect_src=0"; do
  name="${cond%%:*}"; args="${cond#*:}"
  bash "$DIR/aba_run.sh" "$E" "$OUT" "${name}_homeo_off" "$N" "$@" $args --homeostasis=0 >> "$RES"
  for hr in 25 50 100 200 400 800; do
    bash "$DIR/aba_run.sh" "$E" "$OUT" "${name}_ratio_${hr}" "$N" "$@" $args --homeo_ratio=$hr >> "$RES"
  done
done
awk -f "$DIR/aba_agg.awk" "$RES"
