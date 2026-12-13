# Return phase of protocol 2 (cl_return) from RET and CLP lines (scripts/cl_run.sh):
# mean per label over seeds.
# Usage: awk -f scripts/cl_ret_agg.awk results_file
# RET table, per returned pattern:
#   t1      ticks to criterion when first learned (A: A/B/A phase 1; new: its own phase)
#   tret    ticks to criterion on return (rch = runs that reached it)
#   probe   frozen probe margin just before the return; Z = control pattern's margin
#   m1      margin of the first return presentation
#   cos1    cos_ref of the first return presentation (1 = old code, same neurons)
#   cos10   mean cos_ref over the first 10 return presentations
# CLP table, per phase: pool size at its end, traces evicted / reactivated during
#   it, oldest trace age (ticks), traces from each returned pattern's unique inputs.
BEGIN { FS = "," }
function parse(   i, kv) { delete v; for (i = 2; i <= NF; i++) { split($i, kv, "="); v[kv[1]] = kv[2] } }
function addlabel(L) { if (!(L in seen)) { seen[L] = 1; labels[++nl] = L } }
/^RET,/ {
  parse(); L = v["label"]; addlabel(L); k = L SUBSEP v["pat"]
  if (!((L, v["pat"]) in pseen)) { pseen[L, v["pat"]] = 1; pats[L] = pats[L] v["pat"] }
  n[k]++; S[k, "t1"] += v["t_first"]; S[k, "pr"] += v["probe"]; S[k, "z"] += v["z"]
  S[k, "m1"] += v["m1"]; S[k, "c1"] += v["cos1"]; S[k, "c10"] += v["cos10"]; S[k, "end"] += v["end"]
  if (v["t_ret"] > 0) { r[k]++; S[k, "tr"] += v["t_ret"] }
}
/^CLP,/ {
  parse(); L = v["label"]; addlabel(L); k = L SUBSEP v["phase"]
  if (v["phase"] + 1 > nph[L]) nph[L] = v["phase"] + 1
  pname[k] = v["name"]; m[k]++
  P[k, "pool"] += v["pool"]; P[k, "ev"] += v["evicted"]; P[k, "re"] += v["react"]; P[k, "old"] += v["oldest"]
  for (f in v) if (f ~ /^tr_/) { P[k, f] += v[f]; trn[L] = trn[L] (index(trn[L], f) ? "" : f " ") }
}
END {
  for (l = 1; l <= nl; l++) {
    L = labels[l]
    printf "== %s\n%-3s %6s %9s %6s %6s %6s %5s %5s %6s\n", L, "pat", "t1", "rch", "tret", "probe", "Z", "m1", "cos1", "cos10"
    for (j = 1; j <= length(pats[L]); j++) {
      p = substr(pats[L], j, 1); k = L SUBSEP p; c = n[k]
      printf "%-3s %6.0f %4d/%-4d %6s %6.2f %6.2f %5.2f %5.2f %6.2f\n", p, S[k, "t1"] / c, r[k] + 0, c, \
        (r[k] ? sprintf("%.0f", S[k, "tr"] / r[k]) : "-"), S[k, "pr"] / c, S[k, "z"] / c, S[k, "m1"] / c, \
        S[k, "c1"] / c, S[k, "c10"] / c
    }
    nt = split(trn[L], tf, " ")
    printf "%-3s %6s %7s %6s %8s", "ph", "pool", "evicted", "react", "oldest"
    for (t = 1; t <= nt; t++) printf " %6s", tf[t]
    printf "\n"
    for (p = 0; p < nph[L]; p++) {
      k = L SUBSEP p; c = m[k]; if (!c) continue
      printf "%-3s %6.0f %7.0f %6.0f %8.0f", pname[k], P[k, "pool"] / c, P[k, "ev"] / c, P[k, "re"] / c, P[k, "old"] / c
      for (t = 1; t <= nt; t++) printf " %6.0f", P[k, tf[t]] / c
      printf "\n"
    }
  }
}
