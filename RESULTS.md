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

---

## 2026-12-12 — Protection from disuse (`protect_src=2`) and threshold floor (`protect_floor`)

**Question.** With `protect_src=1` the protection only starts when decay starts
(~3k ticks after A's last use), and A's thresholds already drop before that. Does
protection that starts at *disuse* close the remaining A/B collision? If drift remains,
does a hard floor help more than a larger divisor?

    protect_src 2: forgot[i] = Σ over active consolidated synapses onto i of
                   w_peak * clamp((tick - last_active - protect_grace) / protect_ramp, 0, 1)
                   + dorm_w[i]                 (protect_grace 1000, protect_ramp 2000)
    protect_floor: while forgot[i] >= 0.1 * protect_w, threshold lowering stops at
                   protect_floor * (threshold the neuron had before it started forgetting)

**Setup.** `--protocol=1`, exploration on, 8 seeds per row, `scripts/homeo_sweep.sh` with
`--protect_src={1,2}`, `--pattern_overlap={0,0.5}`, and `--protect_src=2
--protect_floor={0.8,0.9}`. Outputs: `results/disuse_ps{1,2}_ov{0,0.5}.table`,
`results/fl08_ov0.table`, `results/fl09_ov0.table`, `results/fl08_ov0.5.table`.

**Pool, overlap 0, `area(all)` (collision measure) and `rch(all)`**

| homeo_ratio | protect 1 | disuse | disuse + floor 0.8 | disuse + floor 0.9 |
|---|---|---|---|---|
| 25  | 0.51 (5/8) | 0.66 (6/8) | 0.69 (7/8) | **0.73 (8/8)** |
| 50  | 0.57 (3/8) | 0.69 (7/8) | 0.69 (6/8) | 0.72 (7/8) |
| 100 | 0.63 (4/8) | 0.72 (7/8) | 0.72 (7/8) | 0.72 (7/8) |
| 200 | 0.69 (7/8) | 0.73 (7/8) | 0.73 (7/8) | 0.73 (7/8) |
| 800 | 0.73 (8/8) | 0.75 (8/8) | 0.75 (8/8) | 0.75 (8/8) |
| off | 0.74 (8/8) | | | |

Relearning vs distractors (`area(C,D)` 0.95–0.97) and code preservation (`cos_ref`
0.95–0.98) are unchanged; noise reactivations stay 0.

**Other observations.**
- At the default ratio 200, disuse protection alone reaches the homeostasis-off level;
  the floor only acts with fast homeostasis (it never binds at ratio >= 100).
- Delete (same protection): area(all) at ratio 25 is 0.52 with disuse protection
  (delete without protection: 0.65); the floor does not change delete.
- Capacity: hidden neurons with no protection weight at the probe drop from ~165 to
  ~125 ± 37 with disuse protection. No harm visible in the measures above; B's own
  learning is not measured yet (next step).
- **Overlap 0.5:** area(all) is ~0.08–0.16 in every condition, *including homeostasis
  off* (0.16), and neither disuse protection nor the floor changes it. That collision
  comes from the shared inputs (coding), not from threshold drift.
- **k = 8 dead-neuron check** (protocol 0, `--k_winners=8`, quiet neurons = rate < 10% of
  target, 3 seeds, end of 60k ticks): homeostasis off 31–42; ratio 100: 2–9; ratio 200:
  14–22 for protect_src 0, 1, 2 and with floor 0.8 alike. Protection does not block
  reviving dead neurons (they have no consolidated synapses). The slower homeostasis
  does leave more quiet neurons, partly because the default `target_rate` 0.03 is above
  the k = 8 budget limit (0.0208); with `--target_rate=0.015`, ratio 200 gives 5–7.

**Decisions (owner).** Defaults now `protect_src=2`, `protect_floor=0.9`,
`homeo_ratio=200` (unchanged).

**Next.** Measure B's learning in phase 2 (does protection cost B anything?), make
`target_rate` scale with the budget, and try IDF-style input weighting for overlap 0.5.
