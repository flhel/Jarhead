# B-learning table from RESULT lines (scripts/aba_run.sh): mean ± sd per label.
# Usage: awk -f scripts/b_agg.awk results_file
#
# B in phase 2 is judged by the same bar as A in phase 1 (margin vs C,D,
# target = crit_frac * A's own end-of-phase-1 margin):
#   t1 / t2   ticks to criterion, A in phase 1 / B in phase 2 (runs that reached)
#   rch2      runs where B reached the criterion in phase 2
#   lrn1/lrn2 learning area: mean end margin over the first 10 presentations
#   own1/own2 end-of-phase margin (mean of last 3), A phase 1 / B phase 2
#   own2_a    B's end margin vs all patterns incl. A's old code
#   from_A / from_free / from_prot  share of B's last phase-2 spikes coming from
#             A's original assembly / neurons not selective at the end of phase 1 /
#             neurons that are forgetting (groups overlap)
#   n_free    hidden neurons not selective for A, C or D at the end of phase 1
BEGIN { FS = "," }
/^RESULT/ {
  delete v
  for (i = 2; i <= NF; i++) { split($i, kv, "="); v[kv[1]] = kv[2] }
  k = v["label"]; if (!(k in seen)) { seen[k] = 1; order[++nk] = k }
  n[k]++
  if (v["t1_d"] > 0) acc(k, "t1", v["t1_d"])
  if (v["t2_d"] > 0) { acc(k, "t2", v["t2_d"]); rch[k]++ }
  acc(k, "l1", v["lrn1_d"]); acc(k, "l2", v["lrn2_d"])
  acc(k, "o1", v["own_d"]); acc(k, "o2", v["own2_d"]); acc(k, "o2a", v["own2_a"])
  acc(k, "nf", v["n_free"])
  if (v["b_from_a"] >= 0) { acc(k, "ba", v["b_from_a"]); acc(k, "bf", v["b_from_free"]); acc(k, "bp", v["b_from_prot"]) }
}
function acc(k, name, x) { S[k, name] += x; Q[k, name] += x * x; C[k, name]++ }
function ms(k, name,   c, m, sd) {
  c = C[k, name]; if (!c) return sprintf("%-13s", "    -")
  m = S[k, name] / c; sd = Q[k, name] / c - m * m; sd = sqrt(sd > 0 ? sd : 0)
  return sprintf(m >= 10 ? "%6.0f±%-6.0f" : "%6.2f±%-6.2f", m, sd)
}
END {
  printf "%-24s %3s | %-13s %-13s %4s | %-13s %-13s | %-13s %-13s %-13s | %-13s %-13s %-13s %-13s\n", "label", "n", \
    "t1 (A, ph1)", "t2 (B, ph2)", "rch2", "lrn1 (A)", "lrn2 (B)", "own1 (A)", "own2 (B)", "own2_a (B)", \
    "from_A", "from_free", "from_prot", "n_free"
  for (i = 1; i <= nk; i++) {
    k = order[i]
    printf "%-24s %3d | %s %s %4d | %s %s | %s %s %s | %s %s %s %s\n", k, n[k], ms(k, "t1"), ms(k, "t2"), rch[k], \
      ms(k, "l1"), ms(k, "l2"), ms(k, "o1"), ms(k, "o2"), ms(k, "o2a"), ms(k, "ba"), ms(k, "bf"), ms(k, "bp"), ms(k, "nf")
  }
}
