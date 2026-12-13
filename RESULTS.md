# Results log

Short summaries of experiment sweeps. The raw outputs (`results/`) are git-ignored and
can be regenerated with the commands given (runs are seeded).

## v1 summary (2026-12-13)

**Charts:** [`docs/v1_results.html`](docs/v1_results.html) (self-contained; rebuild with
`scripts/make_viz.sh` after rerunning the experiments).

- **Savings: yes, through the dormant pool.** A forgotten pattern comes back much faster than
  it was first learned, and on its old neurons. In the A/B/A main configuration the savings are
  84× (overlap 0) and 5.6× (overlap 0.5) with the pool. With delete there are no savings at
  overlap 0 (1.0×), and at overlap 0.5 A is never relearned [R8], [R9].
- **It holds over many patterns.** After 11 new patterns learned without rehearsal, A returns
  in ~22 ticks instead of ~232 with delete (overlap 0; cos_ref 0.94 vs 0.09). The same holds
  for H and M, which were dropped later [R10].
- **The pool's capacity sets how far back this works, not time.** Savings last exactly as long
  as a pattern's traces are in the pool. With a smaller pool, FIFO eviction removes the oldest
  traces first, and those patterns relearn like delete [R10].
- **Each mechanism earns its place** (ablation [R9]):
  - the energy budget is needed for learning at all;
  - homeostasis keeps patterns separable;
  - the shadow trigger keeps noise from reactivating traces;
  - IDF is required when patterns share inputs.
  - Protection has no measurable effect while free neurons exist.
- **Limits:**
  - Without rehearsal, every new pattern overwrites the most recently forgotten neurons.
  - With rehearsal, capacity is ~6–8 patterns (512 neurons, k 16); after that no new pattern
    is learned and the old codes blur [R10].

**First v2 idea: evict by importance, not age.** The pool now evicts the oldest trace (FIFO), so
the earliest-learned pattern loses its savings first, however well it was learned or how often
it came back. Instead, evict the trace with the lowest importance, e.g. its consolidated
weight (`w_peak`) or how often it has been reactivated. The return test with
`--pool_capacity=2048` is the ready-made comparison: does A survive while rarely-used traces
are evicted?

---

## 2026-12-12 — Protection by "forgotten consolidated weight" (`protect_src`)

> **Correction (later the same day):** in these runs B was never actually learned. Its input
> weights had been depressed to ~0.001 during phase 1, so B evoked only ~50 spikes per
> presentation. `area(all)` here measures A against B's residual noise response, not against
> a B assembly. See "B learning and the corrected A/B collision" below.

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

> **Correction (later the same day):** in these runs B was never actually learned. Its input
> weights had been depressed to ~0.001 during phase 1, so B evoked only ~50 spikes per
> presentation. `area(all)` here measures A against B's residual noise response, not against
> a B assembly. See "B learning and the corrected A/B collision" below.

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

---

## 2026-12-12 — B learning and the corrected A/B collision

**B-learning measure.** B's presentations in phase 2 are judged by the same bar as A in phase
1: margin vs distractors C, D, target = 0.8 × A's own end-of-phase-1 margin (RESULT fields
`t2_d`, `lrn2_d`, `own2_d`; table from `scripts/b_agg.awk`). "Where B lands" splits B's last
phase-2 response into spikes from A's original assembly, from neurons not selective for any
pattern at the end of phase 1 ("free"), and from neurons that are forgetting (protection
weight >= 10% of `protect_w`); the groups overlap.

**Finding 1: B was never learned.** With the previous defaults, B reached the criterion in 0 of
8 runs in every condition (pool or delete, protect_src 0 or 2, overlap 0 or 0.5). At overlap 0,
B's end margin vs C, D was −0.22 to −0.28, and B evoked ~50 hidden spikes per presentation
(A, C: ~2800). Cause: the post-triggered input rule weakens every silent input on each post
spike. B's inputs are silent throughout phase 1, so their weights fell from 0.05–0.15 to a
mean of 0.001. Since B then drives no neuron, its synapses cannot grow (and exploration's
new 0.05 synapses are pruned).

**Two fixes, each on its own** (8 seeds, overlap 0, homeo_ratio 200, `results/bfix/`):
- (a) `w_in_floor=0.03`: never-consolidated input synapses are held at >= 0.03, enforced in
  the maintenance pass; consolidated synapses can still fall below it and go dormant.
- (b) `ltd_gate=0.01`: depression in the input rule is scaled by
  clamp((rate_avg[pre] − input_noise) / 0.01, 0, 1).

| pool, overlap 0 | base | floor (a) | gate (b) |
|---|---|---|---|
| B reaches criterion in phase 2 | 0/8 | 8/8, 2129 ticks | 8/8, 1051 ticks |
| A ticks to criterion in phase 1 | 1899 | 1895 | 2019 |
| A's end-of-phase-1 margin (selectivity) | 0.95 | 0.92 | 0.96 |
| A faded at the probe | 8/8 | 8/8 | **2/8** |
| savings vs C,D / area(C,D) | 115 / 0.97 | 80 / 0.88 | 151 / 0.95 |
| area(all) | 0.73 | 0.27 | 0.44 |
| B's spikes from A's assembly / free / forgetting | 8% / 0% / 13% | 90% / 0% / 84% | 83% / 1% / 50% |

The gate stops depressing A's inputs once A is absent (they go quiet too), so A only fades
through slow decay and mostly is **not forgotten** by the probe (pool 2/8, delete 1/8,
overlap 0.5: 0/8). Without forgetting, savings cannot be measured, so the gate breaks the
A/B/A protocol. **Chosen: the floor**, now the default (`w_in_floor=0.03`). Side effect:
never-consolidated input synapses sit at 0.03 = `dormant_thresh`, so exploration no longer
prunes them.

**Finding 2: there are no free neurons.** At the end of phase 1, 0–1 of the 256 hidden
neurons are not selective for A, C or D (~85 each). B can only be coded on neurons that
already belong to a pattern, and A's are the ones that have gone quiet.

**Collision sweep with the floor** (defaults; 8 seeds; `results/floorsweep_ov{0,0.5}.table`):

| overlap 0 | homeo off | ratio 25 | 100 | 200 | 800 |
|---|---|---|---|---|---|
| pool: area(all) | 0.22 | 0.45 | 0.29 | 0.27 | 0.21 |
| pool: savings vs C,D | 95 | 55 | 74 | 80 | 78 |
| pool: cos_ref | 0.94 | 0.88 | 0.92 | 0.93 | 0.95 |
| delete: area(all) | 0.59 | 0.69 | 0.70 | 0.69 | 0.68 |
| delete: savings vs C,D | 8.0 | 8.8 | 7.6 | 7.0 | 6.3 |
| delete: cos_ref | 0.70 | 0.47 | 0.55 | 0.58 | 0.63 |
| B: reaches criterion (all rows) | 8/8 | 8/8 | 8/8 | 8/8 | 8/8 |
| B's spikes from A's assembly (pool) | 88% | 95% | 91% | 90% | 87% |
| B's spikes from forgetting neurons (pool) | 71% | 89% | 87% | 84% | 80% |

Delete without protection (`delete_ps0`) matches delete with protection within noise.

**Corrected interpretation of the A/B collision.**
- The earlier "collision" results (protect_src 1 and 2, protect_floor) measured A against
  B's residual noise spikes landing on A's low-threshold neurons. Protection did reduce
  that, but B never had an assembly of its own then.
- With B learnable, B is coded on A's original assembly (87–95% of its spikes) in **every**
  condition, including homeostasis off and full disuse protection + floor. Threshold
  protection does not stop it. B does not need lower thresholds to recruit A's neurons;
  it recruits them by strengthening its own input synapses onto them, and A's neurons are
  the only ones not busy with C or D.
- This is a trade-off between pool and delete, not a threshold problem:
  - **pool** restores A's *original* assembly fast (savings vs C,D ~80, cos_ref ~0.93), but
    B now lives there, so A and B collide (area(all) ~0.27);
  - **delete** re-codes A on new neurons (savings ~7, cos_ref ~0.58), which keeps A
    separable from B (area(all) ~0.69).
- Slower homeostasis no longer helps; with the pool the collision is now worst with
  homeostasis off (0.22) and least bad at ratio 25 (0.45).
- Overlap 0.5 stays poor for both (A's own margin 0.34–0.41, area(all) 0.07–0.20); B
  reaches the criterion in 1–8 of 8 runs depending on homeostasis speed. That remains a
  coding problem (shared inputs).

**Open.** With no free neurons and threshold protection unable to stop B, preventing the
collision needs either capacity (more hidden neurons or smaller assemblies, so new patterns
find free neurons) or protection at the synapse level (e.g. limit LTP onto neurons that are
forgetting). The paused steps (auto `target_rate`, IDF input weighting) are unblocked now
that B can be learned.

---

## 2026-12-12 — Capacity, synapse-level protection, auto target_rate, IDF

All runs: `--protocol=1`, 8 seeds, defaults (homeo_ratio 200, protect_src 2, protect_floor
0.9, w_in_floor 0.03) unless stated. Tables from `scripts/b_agg.awk` / `scripts/aba_agg.awk`.

**1. Capacity** (`results/cap512/`, overlap 0). 512 hidden neurons with the same k ratio
(k 32) and per-neuron settings scaled (max_out 320, p_recurrent 0.025, pool_capacity 8192,
sprout_rate 0.4); extra condition: 512 neurons with the old k 16 (same absolute assembly size)
and target_rate 0.015 (same fraction of the budget limit).

| network | free neurons after phase 1 | B from A's old / free | own2_a (B vs A's old code) | pool: area(all) / sav(C,D) / cos_ref | delete: area(all) / sav(C,D) |
|---|---|---|---|---|---|
| 256, k 16 | 1.4 | 90% / 0% | 0.15 | 0.27 / 80 / 0.93 | 0.69 / 7 |
| 512, k 32 | 1.8 | 89% / 0% | 0.15 | 0.26 / 82 / 0.94 | 0.67 / 9 |
| 512, k 16, target 0.015 | 20 | 60% / 8% | 0.61 | 0.78 / 61 / 0.90 | 0.78 / 9 |

With the same k ratio every assembly doubles and there are still no free neurons. With the same
absolute assembly size ~20 neurons stay free and the collision mostly disappears (pool 0.78,
keeping its relearning advantage), but B still takes 60% of its spikes from A's old neurons.

**2. Synapse-level protection** (`protect_ltp=1`, `results/protltp/`): input LTP onto a
forgetting neuron is divided by 1 + protection weight / protect_w.

| | B from A's old / free | own2_a | B ticks to criterion | pool area(all) | pool sav(C,D) |
|---|---|---|---|---|---|
| 256: off → on | 90% → 83% / 0% → 0% | 0.15 → 0.24 | 2129 → 2516 | 0.27 → 0.38 | 80 → 76 |
| 512, k 16: off → on | 59% → 48% / 8% → 9% | 0.61 → 0.74 | 1604 → 1799 | 0.78 → 0.85 | 61 → 69 |

B moves off A's neurons, but onto C/D neurons rather than the free ones (B's assembly is far
larger than the ~20 free neurons). Cost: B learns 10–20% slower, end margin 0.91 → 0.88.
Left off by default (owner decision pending).

**3. Auto target_rate** (`target_rate=0` = auto: `target_frac` × k/n_hidden × on-fraction;
default target_frac 0.72 reproduces 0.03 at k 16, n 256 exactly, verified bit-identical).
- k = 8 dead-neuron check (3 seeds, quiet neurons at the end of 60k ticks): fixed 0.03 gave
  14–22; auto (0.015) gives **1–3**.
- At n 256 a lower fraction does not free neurons (target_frac 0.72 / 0.5 / 0.35: free
  neurons 1.4 / 0.9 / 1.0; pool area(all) 0.27 / 0.30 / 0.34). Free neurons depend on the
  assembly size relative to n_hidden (k), not on the target.

**4. IDF input weighting for overlap 0.5** (`results/idf/`). Per input, a running fraction of
presentations it was active in; factor = min(1, idf_ref / frequency).
- `idf_mode 0` (LTP × factor, as specified): no effect (A's end margin 0.39 → 0.39,
  area(all) 0.11 → 0.13). Shared inputs are never silent, so they still grow to w_max, only
  later (1000 of 1100 shared synapses stay strong).
- `idf_mode 1` (input trace × factor inside the rule, so shared inputs fall below
  post_target and are weakened):

| overlap 0.5, pool | off | mode 1, idf_ref 0.34 | mode 1, idf_ref 0.2 |
|---|---|---|---|
| A's end margin (phase 1) | 0.39 | 0.42 | **0.62** |
| B reaches criterion / ticks | 5/8, 4110 | 8/8, 3515 | **8/8, 1319** |
| B end margin / vs A's old code | 0.35 / 0.10 | 0.44 / 0.12 | **0.83 / 0.27** |
| A on return: area(C,D) / area(all) | 0.27 / 0.11 | 0.43 / 0.21 | **0.81 / 0.63** |
| A faded at the probe | 8/8 | 7/8 | **0/8** |

  No effect at overlap 0 (pool area(all) 0.26 vs 0.27). **But with idf_ref 0.2 A is no longer
  forgotten:** input weights stay low (mean 0.04), only ~180 synapses consolidate (vs ~1200),
  and the never-consolidated ones are held at w_in_floor 0.03, never go dormant and keep
  driving A's neurons (seed 1 probe: all 57 original A neurons fire, 3 dormant traces). The
  savings numbers of that row are therefore not meaningful. IDF stays off by default.

**Open decisions.** (a) protect_ltp on or off; (b) how to keep forgetting working with IDF,
e.g. let the input floor apply only to synapses that never were part of a learned pattern, or
make consolidation relative to the neuron's strongest synapse instead of the fixed 0.2.

---

## 2026-12-12 — Main configuration `main512`; IDF with relative consolidation

**Main configuration.** `--preset=main512`: 512 hidden neurons, k 16, target_rate auto
(0.015), max_out 320, p_recurrent 0.025, pool_capacity 8192, sprout_rate 0.4 (config.c). It
reproduces the earlier "512, k 16, target 0.015" runs bit-identically. Explicit arguments
override a preset.

**Relative consolidation** (`cons_rel`, `cons_min`; off by default). A synapse counts as
consolidated if w_peak >= cons_rel × the largest w_peak onto its neuron (active synapses and
dormant traces), but at least cons_min (0.15, the churn guard: >= max initial weight).
Default runs are bit-identical. On one seed with IDF (overlap 0.5) it raises consolidated A
synapses from 224 to 916 (cons_rel 0.5) and more of them go dormant, **but A still does not
fade** (probe margin 0.74 vs target 0.56; also with w_in_floor 0 or homeostasis off).

**Why A does not fade with IDF.** With IDF the learned input weights stay small (mean ~0.05)
and close to the 0.03 floor, so decay and dormancy have little to remove and A's response
pattern survives. The fade test is also partly confounded: it compares response *shapes*
(cosine) with C and D, and a pattern that is barely learned already scores ~0.4–0.5 (B on its
2nd–4th presentations, overlap 0.5, IDF), close to the fade target (~0.56). A at the probe
(0.74) is clearly above that, so with IDF the network does retain more of A.

**main512, 8 seeds** (`results/main512_idf/`; IDF = idf_ref 0.2, idf_mode 1; rel = cons_rel 0.5):

| | ov 0 plain | ov 0 IDF+rel | ov 0.5 plain | ov 0.5 IDF+rel |
|---|---|---|---|---|
| pool: savings vs C,D | 61 | 66 | 8.1 | (345, not meaningful) |
| delete: savings vs C,D | 8.7 | 8.9 | 6.0 | (314, not meaningful) |
| pool / delete: cos_ref | 0.90 / 0.59 | 0.90 / 0.70 | 0.85 / 0.83 | 0.88 / 0.87 |
| pool / delete: A-vs-B area(all) | 0.78 / 0.78 | 0.80 / 0.79 | 0.31 / 0.33 | 0.76 / 0.77 |
| A faded at the probe (pool / delete) | 8 / 8 | 8 / 8 | 8 / 8 | **0 / 0** |
| free neurons after phase 1 | 20 | 20 | 122 | 114 |
| B's spikes from A's old / free / forgetting (pool) | 59% / 8% / 84% | 56% / 8% / 92% | 34% / 29% / 51% | 39% / 36% / 67% |
| B ticks to criterion (pool) | 1604 | 1476 | 3979 | 1554 |
| A's / B's end margin (pool) | 0.94 / 0.95 | 0.94 / 0.94 | 0.55 / 0.52 | 0.69 / 0.84 |

- Overlap 0: IDF + relative consolidation changes nothing meaningful (no shared inputs).
- Overlap 0.5: IDF makes A and B separable (area(all) 0.31 → 0.76) and B learnable 2.5×
  faster, but A is not forgotten in phase 2, so pool and delete behave the same and the
  savings column has no meaning there. Without IDF, A fades and pool/delete savings are small
  (8 / 6).
- At overlap 0.5 ~120 neurons stay free (the shared inputs make assemblies overlap, so fewer
  neurons are claimed); B still takes 34–39% of its spikes from A's old neurons.

**Open.** To test savings with IDF at overlap 0.5, A must be forgotten first: e.g. a longer
phase 2, or a fade criterion relative to a never-seen pattern instead of the fixed 80% of
A's own margin.

---

## 2026-12-12 — Novel-pattern fade test, phase-2 length and input floor under IDF

All runs: `--preset=main512`, overlap 0.5, 8 seeds. "IDF" = idf_ref 0.2, idf_mode 1,
cons_rel 0.5. Outputs: `results/fadelen/`, `results/floorvar/`.

**New fade test (`novel_probe`, on by default).** A fifth pattern F is never learned and is
shown only as two frozen probes: at the start of phase 2 and just before A's probe. F's
margin (its end response vs its start response, minus the similarity to C, D) is the level
of a pattern the network never knew, over the same time gap as A's. A counts as faded
(`fadN`) when A's probe margin <= F's margin. The old test (`fad`: below 80% of A's own
margin) stays as a secondary column. F needs its own inputs, so it exists only when
patterns overlap (at overlap 0 the four patterns use all 64 inputs; there the column shows
"-" and runs are unchanged). Phase 2 is lengthened by the 2 frozen probes, so B, C and D
are shown as often as before.

**Phase-2 length** (pool; delete is the same within noise for the margins):

| phase 2 | plain: A probe / F | plain: fad / fadN | IDF: A probe / F | IDF: fad / fadN |
|---|---|---|---|---|
| 1× (80) | 0.36 / 0.25 | 8 / **0** | 0.74 / 0.45 | 0 / 0 |
| 2× (160) | 0.02 / 0.22 | 8 / **8** | 0.57 / 0.35 | 3 / 0 |
| 3× (240) | −0.03 / 0.18 | 8 / **8** | 0.43 / 0.29 | 8 / 0 |

- The old test was too generous: at 1× it called A forgotten in 8/8 runs without IDF, the
  novel test in 0/8.
- Without IDF, forgetting is slow but complete by 2×. Then savings are clear: the pool
  relearns A in 8/8 runs (savings vs C,D 5.6 at 2×, 13 at 3×; cos_ref 0.81), **delete never
  reaches the criterion in phase 3 (0/8)** (cos_ref 0.60–0.65; area(C,D) pool 0.44–0.48 vs
  delete 0.26).
- With IDF, A's lead over F shrinks (0.29 → 0.22 → 0.14) but A has not faded even at 3×.
- Long phase 2 with the pool: noise reactivations appear (react_whld up to 5.9 with IDF at
  3×) and unprotected neurons drop (IDF 3×: ~44 of 512).

**Input floor under IDF** (`w_in_floor` 0.015 / 0.01, and the new relative floor
`w_in_floor_rel` 0.3 = per neuron min(w_in_floor, 0.3 × mean input weight)):

| IDF, phase 2 2× | floor 0.03 | 0.015 | 0.01 | relative 0.3 |
|---|---|---|---|---|
| A probe / F | 0.57 / 0.35 | 0.48 / 0.26 | 0.51 / 0.32 | 0.51 / 0.15 |
| fad / fadN (pool) | 3 / 0 | 8 / 0 | 8 / 0 | 7 / 0 |
| pool: savings vs C,D / cos_ref / area(all) | 139 / 0.81 / 0.71 | 101 / 0.77 / 0.89 | 108 / 0.79 / 0.90 | 100 / 0.76 / 0.74 |
| delete: savings vs C,D / cos_ref / area(all) | 168 / 0.73 / 0.81 | 17 / 0.53 / 0.86 | 19 / 0.56 / 0.86 | 23 / 0.59 / 0.82 |
| free neurons after phase 1 | 114 | 104 | 99 | 103 |
| B from A's old / free / forgetting (pool) | 42% / 37% / 93% | 46% / 39% / 90% | 46% / 39% / 85% | 55% / 32% / 91% |

- No floor variant makes A fade by the novel test, at 1× or 2×. Lowering the floor changes
  A's probe margin only a little (0.57 → 0.48–0.51), so the weight range is **not** what
  keeps A alive under IDF.
- By the old test, the lower floors do "fade" A (8/8 at 2×), and pool vs delete then looks
  like a large savings effect (≈100 vs ≈18) with good A-vs-B separation (0.89 vs 0.86), but
  the novel test says A was not really forgotten, so this is not a valid savings result.
- At 1× the lower floors also improve A's selectivity on return (area(C,D) 0.86 → 0.94).

**Open.** What keeps A's code alive under IDF is still unknown. Candidates to test next:
the threshold protection (A's neurons keep their thresholds while others drift), recurrent
synapses inside A's assembly, or simply slower forgetting (the A–F gap still shrinks with
phase length; 4–5× may suffice).

---

## 2026-12-12 — What keeps A alive under IDF

**Setup.** `--preset=main512`, overlap 0.5, pool, phase 2 at 2× (160 presentations), IDF
(idf_ref 0.2, idf_mode 1, cons_rel 0.5), 4 seeds; one change per row (`results/alive/`).
New diagnostics: a weight audit of A's input synapses onto A's original neurons over phase 2,
split by cause (`aud_*`, network.h `WeightAudit`), and how strongly A's original neurons fire
for B (`a_spikes_b`, `a_frac_b`). New flag `decay_rate_in` (decay rate of input synapses only).

| run | A probe | F | A − F | fadN | A-neuron spikes per B pres. / share firing | A-input weight start → probe | LTD / decay | floor | savings vs C,D | cos_ref | area(all) |
|---|---|---|---|---|---|---|---|---|---|---|---|
| plain (no IDF) | 0.02 | 0.23 | −0.21 | 4/4 | 1006 / 91% | 255 → 152 | 148 / 45 | +68 | 4.4 | 0.80 | 0.32 |
| IDF | 0.55 | 0.36 | 0.19 | 0/4 | 923 / 89% | 157 → 49 | 160 / 37 | +83 | (112) | 0.80 | 0.72 |
| (1) protect_src 0, protect_floor 0 | 0.56 | 0.35 | 0.21 | 0/4 | 906 / 89% | 158 → 51 | 161 / 37 | +84 | (163) | 0.81 | 0.72 |
| (2) recurrent off (p_recurrent 0, a_plus_rec 0) | 0.60 | 0.34 | 0.26 | 0/4 | 952 / 83% | 183 → 59 | 162 / 61 | +93 | (148) | 0.83 | 0.72 |
| (3) phase 2 at 5× | 0.27 | 0.26 | 0.01 | 2/4 | 1045 / 82% | 157 → 28 | 379 / 71 | +305 | 51 | 0.80 | 0.68 |
| (4) decay_rate_in 0.004 (×2) | 0.50 | 0.34 | 0.16 | 0/4 | 890 / 88% | 157 → 44 | 152 / 61 | +96 | (91) | 0.79 | 0.73 |

Savings in parentheses: A had not faded by the novel test, so they are not valid.
In (2), exploration can still sprout a few recurrent synapses at 0.05; they cannot grow.

**Hypothesis rejected:** "with IDF, B overwrites A's neurons less, so A only fades through slow
decay". With IDF, A's original neurons fire for B as much as without (~90% of them, ~900–1000
spikes per B presentation), and depression removes as much A-input weight (160 vs 148); decay
is minor in both (37 vs 45). A's input weight even falls further with IDF (to 31% vs 60%).

- Neither the threshold protection (1) nor recurrent synapses (2) keep A alive.
- Faster input decay (4) helps only a little, because depression, not decay, does most of the
  forgetting.
- Only more time works: at 5× the A–F gap closes (0.01, fadN 2/4). Cost of the long phase 2:
  ~11 noise reactivations per run (0 at 2×) and only ~31 of 512 neurons unprotected (~80 at 2×).

> **Correction ([R8]):** the explanation below was tested with unique-inputs-only probes and is
> wrong: on the same scale IDF keeps far more of A (gap 0.77 vs 0.07).

**Likely explanation (not yet tested):** without IDF, A's response is dominated by the shared
inputs, so once A's own weights are gone A looks like C and D and its margin drops even below
F's. With IDF the shared inputs are weak, so the response to any pattern is driven by its
unique inputs: even the never-learned F scores 0.36, and A's weakened but not yet erased
unique-input weights keep it above that for a long time. The forgetting process is the same;
the margin scale is different.

---

## 2026-12-12 — v1 result, IDF fade criteria, input-only protection

All runs `--preset=main512`, phase 2 at 2× (`--p2_presentations=160`), 8 seeds
(`results/v1/`).

### The v1 savings result (overlap 0.5, no IDF)

Command: `Jarhead --preset=main512 --protocol=1 --pattern_overlap=0.5 --p2_presentations=160
--forget_mode={2,1}`.

| | pool | delete |
|---|---|---|
| A forgotten at the probe (novel test fadN / old test fad) | 8/8 / 8/8 | 8/8 / 8/8 |
| A reaches the criterion in phase 3 (vs C, D) | **8/8** | **0/8** |
| savings vs C, D (t1 / t3) | 5.6 ± 3.7 | — (never reached) |
| cos_ref (code preservation) | 0.81 | 0.65 |
| area(C, D) / area(all) on return | 0.44 / 0.31 | 0.27 / 0.26 |
| free neurons after phase 1 | 122 | 121 |
| B's spikes from A's old / free neurons | 41% / 29% | 40% / 28% |

With patterns that share half their inputs and a phase 2 long enough for A to be forgotten by
the novel-pattern test, the dormant pool brings A back with its original code in every run,
while deleting forgotten synapses never relearns A within the 100 return presentations. This
is the clean savings result for v1. A-vs-B separation stays low in both (0.31 / 0.26): at
overlap 0.5 without IDF the network does not separate A from B well.

**IDF** is documented as a separation improvement (A-vs-B 0.31 → 0.72 at 2×, [R5]–[R7]). Its
forgetting cannot be measured with the margin test: with IDF even the never-learned F scores
~0.36, and A stays above F up to ~5× phase 2 [R7].

### Fade criteria for IDF (option 2)

Per run, three fade tests: margin vs F (fadN), weight (A-input weight onto A's original
neurons at the probe < 40% of its value at the start of phase 2, from the weight audit), and
cos (A's probe vs A's original response, cosp_a, <= F's end vs start response, cos_f).

| overlap 0.5, 2× | margin test | weight test (w1/w0) | cos test (A / F) | t3 (ticks to relearn) |
|---|---|---|---|---|
| plain, pool | 8/8 faded | 0/8 (0.57–0.62) | 8/8 (0.65 / 0.84) | 300–2160 |
| plain, delete | 8/8 | 0/8 (0.58–0.63) | 8/8 | never |
| IDF, pool | 0/8 | 8/8 (0.30–0.33) | 0/8 (0.73 / 0.64) | 10–60 |
| IDF, delete | 0/8 | 8/8 (0.30–0.35) | 0/8 | 10–210 |

The weight test disagrees with the behaviour in both directions: it calls plain A "not
forgotten" although delete then never relearns it, and IDF A "forgotten" although even delete
relearns it within 10–210 ticks. Weight loss is not a usable proxy for forgetting, so the
weight-based savings run is **inconclusive**; per the plan, IDF savings fall back to a 6×
phase 2 (below, when done).

### Do recurrent synapses count toward protection? Yes.

The protection weight summed every consolidated synapse onto a neuron, including recurrent
(hidden → hidden) ones and their dormant traces. New flag `protect_in_only=1` counts input
synapses only (pool, 2×):

| | unprotected at probe | area(all) | savings vs C,D | B from A's old / forgetting |
|---|---|---|---|---|
| overlap 0: all synapses → inputs only | 180 → 356 | 0.79 → 0.79 | 84 → 84 | 63% / 92% → 65% / 66% |
| overlap 0.5: all synapses → inputs only | 202 → 415 | 0.31 → 0.32 | 5.6 → 6.8 | 41% / 71% → 42% / 41% |

Counting inputs only roughly doubles the unprotected neurons and changes nothing else: the
recurrent synapses inflated the "protected" count without protecting anything. Left off by
default pending the owner's decision.

### Unique-inputs-only probes: does IDF only change the scale? No.

`--probe_unique=1` adds frozen probes of A and F with their shared inputs removed, at the start
and end of phase 2, and computes their margins like A's probe (`results/uniq/`, pool, 2×,
8 seeds):

| | full patterns: A / F | unique inputs only: A / F | unique-only gap A − F | A > F |
|---|---|---|---|---|
| plain | 0.05 / 0.23 | 0.02 / −0.04 | 0.07 ± 0.14 | 6/8 |
| IDF | 0.58 / 0.36 | 0.58 / −0.19 | **0.77 ± 0.15** | 8/8 |

On the same scale (no shared inputs) IDF keeps far more of A than plain does. The explanation
from [R7] ("same forgetting, only a different margin scale") is **wrong**: with IDF, A's code
lives in its unique inputs, which B does not use, and that part of A survives phase 2 even
though the total A-input weight falls to ~31%.

### IDF savings at 6× phase 2 (fallback; `results/idf6x/`, 8 seeds)

| IDF, phase 2 6× (480) | pool | delete |
|---|---|---|
| A faded (novel test, vs C,D / vs all) | 7/8 / 3/8 | 3/8 / 0/8 |
| savings vs C, D | 68 ± 19 | 16 ± 3 |
| cos_ref | 0.80 | 0.46 |
| area(C,D) / area(all) | 0.81 / 0.68 | 0.69 / 0.69 |
| noise reactivations in phase 2 | 13 ± 10 | 0 |
| unprotected neurons at probe | 16 | 365 |

With the pool, A is forgotten in 7 of 8 runs by the novel test and comes back about 4× faster
than with delete, with its original code (cos_ref 0.80 vs 0.46). Caveat: with delete, A faded
in only 3 of 8 runs, so the delete side is not fully forgotten, which would make delete look
*better*, not worse. Cost of the long phase 2 with the pool: ~13 noise reactivations per run
and almost no unprotected neurons left (16 of 512).

---

## 2026-12-12 — Ablation table (main512)

`scripts/ablation.sh`: `--preset=main512 --p2_presentations=160 --forget_mode=2`, no IDF, one
mechanism changed per row, overlap 0 and 0.5, 8 seeds (`results/ablation/`). Savings marked
"(—)" are not valid because A had not been forgotten (fadN 0) or never learned.

| row | ov 0: savings vs C,D | ov 0: area(C,D) / area(all) | ov 0: cos_ref | ov 0.5: savings vs C,D | ov 0.5: area(C,D) / area(all) | ov 0.5: fadN | notes |
|---|---|---|---|---|---|---|---|
| full | 84 | 0.94 / 0.79 | 0.91 | 5.6 | 0.44 / 0.31 | 8/8 | |
| no budget (k 0) | 47 | 0.72 / 0.54 | 0.86 | (—) | 0.06 / 0.01 | 8/8 | ov 0.5: nothing is learned (A's own margin 0.04) |
| no homeostasis | 87 | 0.93 / **0.49** | 0.96 | 15 | 0.54 / 0.25 | 8/8 | ov 0: A–B separation collapses (rch(all) 0/8) |
| no pool (delete) | **1.0** | 0.55 / 0.54 | **0.17** | **never (0/8)** | 0.27 / 0.26 | 8/8 | |
| no shadow trigger | 8.8 | 0.85 / 0.58 | 0.65 | (—) | 0.46 / 0.30 | **0/8** | 964 / 360 noise reactivations in phase 2 |
| no protection | 82 | 0.94 / 0.80 | 0.89 | 6.7 | 0.44 / 0.31 | 8/8 | no measurable effect |
| plus IDF | 81 | 0.94 / 0.79 | 0.90 | (—) | 0.84 / 0.71 | 0/8 | ov 0.5: separation, but no forgetting at 2× |

What each mechanism does in main512:
- **Dormant pool:** the savings mechanism. Without it, A has no savings at overlap 0 (1.0)
  and is never relearned at overlap 0.5; its original code is lost (cos_ref 0.17 / 0.65).
- **Shadow trigger:** essential for the pool. Reactivating on post spikes instead lets noise
  reactivate A's traces hundreds of times during phase 2 (964 / 360), so A is not forgotten
  properly and savings drop (84 → 8.8 at overlap 0).
- **Energy budget:** needed for learning at all. Without it A learns slower and less
  selectively at overlap 0, and at overlap 0.5 nothing is learned.
- **Homeostasis:** keeps A and B separable at overlap 0 (area(all) 0.79 vs 0.49 without). At
  overlap 0.5 switching it off slightly *raises* savings (5.6 → 15) and A's selectivity, with
  a few noise reactivations (3.4).
- **Protection** (disuse protection + threshold floor): **no measurable effect** in main512 at
  either overlap (all columns within noise). It was developed in the 256-neuron network when B
  was not yet learnable ([R1]–[R3]); with free neurons and a learnable B it no longer matters.
- **IDF:** no effect at overlap 0; at overlap 0.5 it is a large separation improvement whose
  forgetting needs a much longer phase 2 (see the 6× run above).

---

## 2026-12-13 — Continual learning (protocol 2)

Input config for all runs (16 disjoint patterns fit): `--preset=main512 --n_input=256
--pattern_density=0.0625 --p_input=0.5 --input_noise=0.0025 --p2_presentations=160
--protocol=2`, 4 seeds. After A/B/A, 11 new patterns E…O are introduced one per phase
(`cl_cycles` 20). "IDF" = `--idf_ref=0.2 --idf_mode=1 --cons_rel=0.5`; "protection" =
`--protect_w=0.5 --protect_floor=0.9`. Run with `scripts/cl_run.sh`, tables with
`scripts/cl_agg.awk` / `scripts/cl_ret_agg.awk`.

> **Correction (SI fix):** `close_window()` used to count patterns that were not shown in a
> window as responses of 0, which inflated every neuron's SI. Now only patterns shown in the
> window count. Learning is unchanged, but the derived measures change: v1 seed 1, free neurons
> after phase 1 120 → 219, B's spikes from A's old neurons 46% → 25%. The free-neuron and
> landing numbers in [R3]–[R9] (e.g. "free neurons 122", "B from A's old 41%" in [R8]) are
> therefore too low / too high; an 8-seed recheck is still to do. Savings, margins and cos_ref
> do not use SI and are not affected.

### Without and with rehearsal (`results/continual/tables.txt`)

`cl_schedule 0`: each phase shows only the new pattern + C, D (older ones only as frozen
probes). `cl_schedule 1` (reference): every pattern learned so far + the new one.

| | schedule 0 (no rehearsal) | schedule 1 (rehearsal) |
|---|---|---|
| new patterns reaching the criterion | 11/11 in every config (~230–700 ticks, end margin 0.9–0.99) | the first 2–4, then 0/4 |
| older patterns still recognizable (probe margin > Z) | almost none (0–2 of N) after one phase of disuse | nearly all, but their mean margin falls steadily (ov 0: 0.88 → 0.27) |
| where a new pattern lands | 57–83% on the neurons of earlier new patterns | 50–87% on C, D's neurons |
| free neurons | 1–25 (ov 0) | 0 early; later 70–370 (neurons turn unselective) |

- **Without rehearsal** every new pattern is learned and the older ones fade; new patterns
  recycle the neurons of the most recently forgotten patterns.
- **With rehearsal** the capacity is about 6–8 patterns in total; after that no new pattern is
  learned and the old codes blur.
- **Protection** barely matters. Schedule 0: no retention benefit, and at overlap 0 it halves
  the learning speed (~250 → ~500 ticks). Schedule 1, overlap 0: old margin at the end 0.49 vs
  0.27, F learned 4/4 vs 2/4.
- **IDF:** no effect at overlap 0; at overlap 0.5 it is required (schedule 0: ~240 vs ~2000
  ticks, end margin 0.93 vs 0.6; schedule 1: without IDF not a single new pattern is learned).
- Metric caveat: late in schedule 1 Z's margin is ~0, so "margin > Z" becomes a weak test.

### Return after many new patterns: does the pool bring old patterns back?

After phase O, a return phase (`--cl_return=AHM`) shows A, H and M again, interleaved with
C, D, 20 cycles. A was last trained in A/B/A phase 3 (11 phases earlier), H 7 phases and M 2 phases before the
return. Schedule 0, IDF, 4 seeds (`results/return/all.txt`). "cap 2048" = pool with
`--pool_capacity=2048` instead of 8192, to force evictions.

All three patterns had faded before the return in every config (probe margin −0.10 … −0.50,
below Z's 0.20 … 0.42).

**Ticks to criterion (first learning → return) and code preservation:**

| | pattern | pool | delete | pool, cap 2048 |
|---|---|---|---|---|
| overlap 0 | A (1650 →) | **22**, cos_ref 0.94 | 232, 0.09 | 235, 0.02 |
| | H (~240 →) | **18**, 0.97 | 230, 0.07 | 232, 0.08 |
| | M (~228 →) | **18**, 0.97 | 242, 0.07 | **15**, 0.97 |
| overlap 0.5 | A (3540 →) | **28**, 0.92 | 295, 0.20 | 282, 0.22 |
| | H (~245 →) | 248, 0.67 | 235, 0.47 | 168, 0.74 |
| | M (~230 →) | **82**, 0.83 | 255, 0.35 | **40**, 0.85 |

(cos_ref = cosine of the first return presentation with the pattern's last trained response; all
runs reach the criterion, 4/4.)

- **A** (savings, ratio of means): pool 75× (ov 0) / 126× (ov 0.5), delete 7× / 12×. With the
  pool A comes back with its old code (cos_ref 0.92–0.94); with delete it gets a new one.
- **H and M** were learned in ~1 presentation the first time (~230 ticks, close to the floor of
  ~210: the criterion needs the pattern's previous response, so the first presentation of a new
  pattern can never count). Their savings vs first learning are therefore small by
  construction. The meaningful comparison is pool vs delete on return: at overlap 0 the pool
  recognizes them within the first presentation (18 ticks, cos_ref 0.97), delete needs a
  second presentation (~235) and uses new neurons (cos_ref 0.07).
- At overlap 0.5 H comes back with a partly preserved code (cos_ref 0.67 vs 0.47 with delete)
  but not faster (248 vs 235 ticks).

**Do old traces survive many new patterns?** Pool per phase (mean over seeds; traces counted
from each pattern's unique inputs only):

| | pool at the end of O | evicted in M / N / O | A's traces after H → after O | H's after I → after O | M's after N → after O |
|---|---|---|---|---|---|
| ov 0, pool 8192 | 8192 (full from M on) | 157 / 726 / 778 | 1281 → 686 | 601 → 696 | 690 → 784 |
| ov 0, cap 2048 | 2048 (full from E on) | 806 / 772 / 784 | 135 → **0** (gone during I) | 614 → **0** (gone by M) | 693 → 792 |
| ov 0.5, pool 8192 | 4057 (never full) | 0 / 0 / 0 | 493 → 492 | 118 → 135 | 188 → 237 |
| ov 0.5, cap 2048 | 2048 (full from F on) | 243 / 262 / 264 | 357 → 22 | 114 → 134 | 196 → 250 |

- With the default capacity, A's traces survive 11 new patterns (at overlap 0 the pool fills at
  M and starts evicting the oldest, and A has lost ~46% of its traces by the return; that is
  still enough for 22 ticks and cos_ref 0.94).
- **Savings track trace survival exactly.** With cap 2048 the oldest traces are evicted first:
  A's (and at overlap 0 H's) traces are gone, and those patterns relearn like delete (A 235 /
  282 ticks, cos_ref 0.02 / 0.22). M's traces are still there and M comes back like with the
  full pool (15 / 40 ticks, cos_ref 0.97 / 0.85). At overlap 0.5 H's traces outlive A's, and H
  relearns at least as well as with the full pool.
- During the return phase the pool reactivates many traces (ov 0: ~2400, ov 0.5: ~1000 vs
  10–60 per learning phase).

**Conclusion for v1:** the dormant pool gives savings for any pattern whose traces are still in
the pool, however many patterns were learned in between; savings end when FIFO eviction
removes the traces. Pool capacity, not time, limits how far back the network can relearn
quickly. Delete never keeps the old code.
