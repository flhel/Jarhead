# Results log

Short summaries of experiment sweeps. The raw outputs (`results/`) are git-ignored and
can be regenerated with the commands given (runs are seeded).

---

## 2026-12-12 — Protection by "forgotten consolidated weight" (`protect_src`)

**Question.** In the A/B/A protocol, B is learned on A's quiet neurons while A is absent
(the "A/B collision"). The old protection slowed threshold lowering by the *dormant*
weight onto a neuron, which only appears ~13k ticks after B starts recruiting. Does it
help to protect by the *forgotten consolidated weight* instead?

    forgot[i] = Σ over active, consolidated (w_peak >= pool_min_peak), unused
                (tick - last_active > decay_delay) synapses onto i of max(0, w_peak - w)
              + dorm_w[i]

**Setup.** `--protocol=1`, overlap 0, exploration on, 8 seeds per row.
Commands (old defaults: `homeo_ratio` 100, `protect_src` 0):

    scripts/homeo_sweep.sh cmake-build-release/Jarhead.exe results/protsrc0 8 --protect_src=0
    scripts/homeo_sweep.sh cmake-build-release/Jarhead.exe results/protsrc1 8 --protect_src=1

Columns as in `scripts/aba_agg.awk`: `area(all)` = mean margin vs all patterns incl. B
over the first 10 return presentations (the collision measure); `rch(all)` = runs that
reached the criterion vs all patterns; `area(C,D)` = the same vs distractors only;
`cos_ref` = code preservation; `react_whld` = noise reactivations of A traces in phase 2.

**Pool: protect_src 0 → 1**

| homeo_ratio | area(all) | rch(all) | area(C,D) | cos_ref | react_whld |
|---|---|---|---|---|---|
| 25  | 0.36 → 0.51 | 1 → 5 | 0.94 → 0.95 | 0.95 → 0.95 | 37.8 → 0 |
| 50  | 0.40 → 0.57 | 0 → 3 | 0.95 → 0.96 | 0.96 → 0.96 | 0 → 0 |
| 100 | 0.50 → 0.63 | 1 → 4 | 0.96 → 0.96 | 0.97 → 0.97 | 0 → 0 |
| 200 | 0.63 → 0.69 | 4 → 7 | 0.97 → 0.96 | 0.97 → 0.97 | 0 → 0 |
| 400 | 0.68 → 0.72 | 5 → 7 | 0.96 → 0.96 | 0.97 → 0.97 | 0 → 0 |
| 800 | 0.71 → 0.73 | 8 → 8 | 0.96 → 0.96 | 0.97 → 0.97 | 0 → 0 |
| off | 0.74        | 8     | 0.95        | 0.97        | 0 |

**Delete: protect_src 0 → 1** (in delete mode `dorm_w` is always 0, so protect_src 0
means no protection at all)

| homeo_ratio | area(all) | rch(all) | cos_ref |
|---|---|---|---|
| 25  | 0.65 → 0.47 | 8 → 8 | 0.65 → 0.49 |
| 50  | 0.42 → 0.32 | 7 → 7 | 0.47 → 0.39 |
| 100 | 0.49 → 0.51 | 5 → 4 | 0.38 → 0.36 |
| 200 | 0.69 → 0.70 | 8 → 7 | 0.33 → 0.31 |
| 400 | 0.74 → 0.75 | 8 → 8 | 0.34 → 0.33 |
| 800 | 0.75 → 0.75 | 8 → 8 | 0.38 → 0.36 |

Exploration off, homeo_ratio 100 (`results/noexpl.table`): pool area(all) 0.52 → 0.66,
rch(all) 2 → 6; delete 0.54 → 0.55.

**Observations.**
- Pool: the collision shrinks at every homeostasis speed; noise reactivations at ratio 25
  drop to 0 (the planned "threshold at last use" fix is not needed). Relearning vs
  distractors and code preservation are unchanged; capacity (unprotected neurons) stays
  ~165 of 256.
- `sav(C,D)` at ratio 25 drops 165 → 98, but this is the ratio of ticks to criterion
  with a 10-tick resolution (t3 = 10 vs 20); `area(C,D)` did not drop.
- Delete is mixed and worse at ratio 25: its protection disappears when the synapse is
  deleted, so A's neurons are guarded for a while and then released.
- Slower homeostasis helps against B overwriting A in every condition; with protect_src 1
  the pool at ratio 200 is close to homeostasis off (0.69 vs 0.74).
- Not solved: with fast homeostasis A's thresholds still drop in the first ~3k ticks of
  phase 2, before decay (and so the protection) starts. Seed 1, ratio 25: A's mean
  threshold 1.24 → 0.83 at the probe with protect_src 1 (0.53 with protect_src 0).

**Decisions (owner).** Defaults now `protect_src=1` for pool AND delete (conditions
differ only in storage), delete with `protect_src=0` reported as a reference row
(`delete_ps0` in `homeo_sweep.sh`), and `homeo_ratio=200` (pool: area(all) 0.69 vs 0.63
at 100, rch 7/8 vs 4/8).

**Next.** Start protection at disuse instead of at decay, so it covers the first ~3k
ticks of phase 2; sweep at overlap 0 and 0.5.
