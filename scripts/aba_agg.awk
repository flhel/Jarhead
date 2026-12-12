# Aggregates RESULT lines from scripts/aba_run.sh: mean ± sd per label.
# Usage: awk -f scripts/aba_agg.awk results_file
#
# Two margin versions (see experiment.h): d = vs distractors C,D; a = vs all
# patterns incl. B. Per version:
#   sav   savings in ticks to criterion, phase 1 / phase 3 (runs where both reached)
#   rch   runs that reached the criterion in phase 3
#   fad   runs where A had faded at the probe (probe margin < target)
#   fadN  runs where A had faded by the novel-pattern test: probe margin <= the
#         margin of the never-learned pattern F ("-" if there was no F)
#   area  mean end margin over the first 10 return presentations
# react_whld: noise reactivations of A traces during phase 2 (should be 0);
# unprotected: hidden neurons without dormant weight at the probe (capacity).
# Code preservation: cos_ref (similarity to A's original assembly), mean over
# the first 10 return presentations.
BEGIN { FS = "," }
/^RESULT/ {
  delete v
  for (i = 2; i <= NF; i++) { split($i, kv, "="); v[kv[1]] = kv[2] }
  k = v["label"]; if (!(k in seen)) { seen[k] = 1; order[++nk] = k }
  n[k]++
  for (s = 1; s <= 2; s++) {
    x = (s == 1) ? "d" : "a"
    if (v["t1_" x] > 0 && v["t3_" x] > 0) acc(k, "sav_" x, v["t1_" x] / v["t3_" x])
    if (v["t3_" x] > 0) rch[k, x]++
    if (v["probe_" x] < v["target_" x]) fad[k, x]++
    if (("novel_" x) in v && v["novel_" x] > -1.5) { hasN[k, x] = 1; if (v["probe_" x] <= v["novel_" x]) fadN[k, x]++ }
    acc(k, "area_" x, v["auc_" x])
  }
  acc(k, "ref", v["auc_ref"])
  acc(k, "rw", v["react_withhold"])
  if ("unprot_probe" in v) acc(k, "unp", v["unprot_probe"])
}
function nf(k, x) { return hasN[k, x] ? sprintf("%d", fadN[k, x] + 0) : "-" }
function acc(k, name, x) { S[k, name] += x; Q[k, name] += x * x; C[k, name]++ }
function ms(k, name,   c, m, sd) {
  c = C[k, name]; if (!c) return sprintf("%-11s", "    -")
  m = S[k, name] / c; sd = Q[k, name] / c - m * m; sd = sqrt(sd > 0 ? sd : 0)
  return sprintf(m >= 10 ? "%5.1f±%-5.1f" : "%5.2f±%-5.2f", m, sd)
}
END {
  printf "%-22s %3s | %-11s %-3s %-3s %-4s %-11s | %-11s %-3s %-3s %-4s %-11s | %-11s | %-11s %-11s\n", "label", "n", \
    "sav(C,D)", "rch", "fad", "fadN", "area(C,D)", "sav(all)", "rch", "fad", "fadN", "area(all)", "cos_ref", \
    "react_whld", "unprotected"
  for (i = 1; i <= nk; i++) {
    k = order[i]
    printf "%-22s %3d | %s %3d %3d %4s %s | %s %3d %3d %4s %s | %s | %s %s\n", k, n[k], \
      ms(k, "sav_d"), rch[k, "d"], fad[k, "d"], nf(k, "d"), ms(k, "area_d"), \
      ms(k, "sav_a"), rch[k, "a"], fad[k, "a"], nf(k, "a"), ms(k, "area_a"), ms(k, "ref"), \
      ms(k, "rw"), ms(k, "unp")
  }
}
