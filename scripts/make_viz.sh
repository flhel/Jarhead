#!/bin/bash
# Builds docs/v1_results.html (self-contained, no external files) from
# docs/v1_results.template.html and the result files of the v1 experiments.
# The result lines are embedded as plain text, trimmed to the fields the
# page uses; the page aggregates them over seeds in JavaScript.
#
# Usage: scripts/make_viz.sh [results_dir=results]
#   needs <results>/return/all.txt     (RET + CLP lines, RESULTS [R10] return test)
#         <results>/continual/s1_all.txt (CL lines, schedule 1, [R10])
#         <results>/ablation/ablation.txt (RESULT lines, [R9])
set -e
DIR="$(cd "$(dirname "$0")/.." && pwd)"
RES="${1:-$DIR/results}"
TPL="$DIR/docs/v1_results.template.html"
OUT="$DIR/docs/v1_results.html"
TMP="$(mktemp)"

# keep <tag> lines, only the listed fields (plus the tag), comma-separated
trim() { # $1 = tag, $2 = space-separated field names, stdin = lines
  awk -F, -v tag="$1" -v keep="$2" '
    BEGIN { n = split(keep, k, " "); for (i = 1; i <= n; i++) want[k[i]] = 1 }
    $1 == tag { s = tag; for (i = 2; i <= NF; i++) { split($i, kv, "="); if (kv[1] in want) s = s "," $i } print s }'
}
block() { echo "<script type=\"text/plain\" id=\"$1\">"; cat; echo "</script>"; }

{
  trim RET "label seed pat t_first t_ret probe z cos1 cos10" < "$RES/return/all.txt" | block data-ret
  trim CLP "label seed phase name pool evicted tr_A tr_H tr_M" < "$RES/return/all.txt" | block data-clp
  trim CL "label seed phase new t_new own_new old_mean z" < "$RES/continual/s1_all.txt" | block data-cl1
  trim RESULT "label seed own_d t1_d t3_d probe_d novel_d auc_ref" < "$RES/ablation/ablation.txt" | block data-abl
} > "$TMP"

# replace the marker line in the template with the data blocks
awk -v f="$TMP" '/<!--@DATA@-->/ { while ((getline l < f) > 0) print l; next } { print }' "$TPL" > "$OUT"
rm -f "$TMP"
echo "wrote $OUT ($(wc -c < "$OUT") bytes)"
