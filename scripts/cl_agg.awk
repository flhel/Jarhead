# Continual-learning table from CL lines (scripts/cl_run.sh): mean per label and
# phase over seeds.
# Usage: awk -f scripts/cl_agg.awk results_file
#   free    free neurons at the start of the phase (not selective for any learned pattern)
#   rch     runs where the new pattern reached the criterion; t = mean ticks (reached runs)
#   end     new pattern's end margin vs C, D
#   lands   share of its spikes from free / A / B / C,D / older new patterns' neurons
#   Z       margin of the never-learned control pattern over the phase
#   recog   older patterns still recognizable (probe margin > Z), summed over runs
#   old     mean probe margin of the older patterns
BEGIN { FS = "," }
/^CL,/ {
  delete v
  for (i = 2; i <= NF; i++) { split($i, kv, "="); v[kv[1]] = kv[2] }
  k = v["label"] SUBSEP v["phase"]
  if (!((v["label"]) in seenL)) { seenL[v["label"]] = 1; labels[++nl] = v["label"] }
  if (v["phase"] + 1 > nph[v["label"]]) nph[v["label"]] = v["phase"] + 1
  name[k] = v["new"]; n[k]++
  S[k, "free"] += v["n_free"]
  if (v["t_new"] > 0) { r[k]++; S[k, "t"] += v["t_new"] }
  S[k, "end"] += v["own_new"]; S[k, "z"] += v["z"]
  S[k, "lf"] += v["land_free"]; S[k, "la"] += v["land_a"]; S[k, "lb"] += v["land_b"]
  S[k, "lc"] += v["land_cd"]; S[k, "ln"] += v["land_new"]
  ok[k] += v["old_ok"]; on[k] += v["old_n"]; S[k, "old"] += v["old_mean"]
}
END {
  for (l = 1; l <= nl; l++) {
    L = labels[l]
    printf "== %s\n%-3s %5s %4s %6s %6s | %-24s | %6s %9s %6s\n", L, "new", "free", "rch", "t", "end", \
      "lands free/A/B/CD/new %", "Z", "recog", "old"
    for (p = 0; p < nph[L]; p++) {
      k = L SUBSEP p; c = n[k]; if (!c) continue
      printf "%-3s %5.0f %2d/%d %6s %6.2f | %4.0f %4.0f %4.0f %4.0f %4.0f | %6.2f %4d/%-4d %6.2f\n", \
        name[k], S[k, "free"] / c, r[k] + 0, c, (r[k] ? sprintf("%.0f", S[k, "t"] / r[k]) : "-"), \
        S[k, "end"] / c, 100 * S[k, "lf"] / c, 100 * S[k, "la"] / c, 100 * S[k, "lb"] / c, \
        100 * S[k, "lc"] / c, 100 * S[k, "ln"] / c, S[k, "z"] / c, ok[k], on[k], S[k, "old"] / c
    }
  }
}
