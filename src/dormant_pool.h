#ifndef JARHEAD_DORMANT_POOL_H
#define JARHEAD_DORMANT_POOL_H

#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "network.h"

/*
 * Leaky memory: decay, consolidation, dormant pool and reactivation.
 * Applies to input->hidden AND hidden->hidden synapses.
 *
 * Every decay_interval ticks a maintenance pass visits every active synapse:
 *   1. Consolidation: w_peak is a slow running maximum of the weight:
 *          if w > w_peak:  w_peak += consolidation_rate * (w - w_peak)
 *      It only rises when the weight stays high for a while, and never falls,
 *      so it remembers what the synapse had learned.
 *   2. Decay: a synapse unused for more than decay_delay ticks (last_active,
 *      set by learning on pre/post co-activity) loses decay_rate of its weight.
 *      Consolidated: by default w_peak >= pool_min_peak (fixed). With
 *      cons_rel > 0 the bar is relative to the neuron: w_peak >= cons_rel *
 *      (largest w_peak onto that neuron, incl. its dormant traces), but at
 *      least cons_min. Needed with IDF weighting, where learned weights stay
 *      well below the fixed 0.2 so almost nothing consolidated and nothing
 *      was ever forgotten (RESULTS.md). Every check goes through
 *      pool_consolidated().
 *   3. Dormancy: a CONSOLIDATED synapse (see above) whose
 *      weight is below dormant_thresh (for any reason: decay or depression)
 *      leaves its slot. Depending on forget_mode:
 *        0 none:   nothing is removed (weights may still decay towards 0)
 *        1 delete: removed for good
 *        2 pool:   stored in the dormant pool with its w_peak
 *      Synapses that never consolidated stay active at their low weight in
 *      every mode: they let other patterns recruit the neuron later.
 *      Exception (explore = 1, exploration.h): a weak synapse that never
 *      consolidated and stayed unused for probation_ticks is pruned.
 *      pool_min_peak must sit clearly above dormant_thresh AND at or above
 *      the largest initial weight (default 0.2 = w_rec_max). Measured: with
 *      0.06, synapses whose w_peak came from their random initial weight
 *      churned endlessly (depressed by learning -> dormant -> restored to
 *      the initial weight -> depressed again; ~35k events per 60k ticks).
 *      With 0.2 only weights raised by learning qualify (~50 events).
 *
 * Reactivation (forget_mode 2), checked every tick. Two triggers:
 *   react_trigger 0 (post spike): a hidden neuron fires and a dormant trace
 *      onto it has an active pre neuron (trace[pre] >= react_trace_min).
 *      Problem (measured): once all of a neuron's pattern synapses are
 *      dormant, the pattern no longer drives it, it never fires for the
 *      pattern, and its traces are never reactivated.
 *   react_trigger 1 (shadow drive, default): every hidden neuron has a
 *      "shadow potential" that receives the DORMANT weights of its traces
 *      whenever their pre neuron spikes, and leaks like the membrane:
 *          shadow[post] = shadow[post] * v_decay + sum of dormant w of spiking pres
 *      It is only computed, never delivered to the membrane: it is the drive
 *      the neuron WOULD get if its dormant synapses were active. When
 *      shadow[post] >= shadow_frac * threshold[post], the traces onto post
 *      whose pre is active (spiked now, or trace[pre] >= react_trace_min)
 *      are reactivated and the shadow potential is reset to 0.
 *      shadow_frac must sit far above what input NOISE produces. Measured
 *      (disjoint patterns, A withheld 24k ticks): shadow_frac 1 let noise
 *      reactivate A's traces 339 times during the withhold, so A was never
 *      forgotten; at 3 there were none, while real A input reached ~8x
 *      threshold and restored the original assembly at once (default 3).
 *      shadow_ref 1 (default): "threshold" in this test is the neuron's
 *      threshold at the time its traces went dormant (weight-averaged over
 *      its traces), not the current one. Measured with the current one:
 *      fast homeostasis (homeo_ratio 25) lowered thresholds so far that noise
 *      reactivated 295-452 A traces during the withhold.
 * If the pre neuron's slot block is full, the weakest active synapse in it is
 * replaced, provided it is weaker than the weight being restored; the
 * displaced synapse goes to the pool if it consolidated, else it is deleted.
 * Pruning (exploration) only ever looks at ACTIVE synapses in the slot
 * blocks, never at dormant traces; traces leave the pool only by
 * reactivation or by eviction from a full pool.
 * A reactivated synapse gets weight max(react_scale * w_peak, dormant_thresh)
 * and keeps its w_peak.
 *
 * Reserved-neuron protection weight (homeostasis.h, protect_w):
 *   protect_src 0: dorm_w[i], the total dormant weight onto neuron i. It only
 *      grows once traces actually go dormant, which in the A/B/A protocol is
 *      ~13k ticks after B starts recruiting A's quiet neurons: too late.
 *   protect_src 1: forgot_w[i], the "forgotten consolidated weight":
 *          sum over ACTIVE synapses onto i with w_peak >= pool_min_peak that
 *              are unused (tick - last_active > decay_delay) of max(0, w_peak - w)
 *          + dorm_w[i]
 *      A synapse counts more and more while it decays and with its full
 *      w_peak once dormant, so the signal starts with the decay (after
 *      decay_delay) and has no jump at dormancy. The "unused" gate keeps
 *      ordinary LTD fluctuations on active neurons out. With forget_mode 1
 *      (delete) only the decaying part exists and drops to 0 when the
 *      synapse is deleted. Recomputed in every maintenance pass.
 *   protect_src 2: "disuse": like 1, but an active consolidated synapse
 *      counts as soon as it stops being used, not when it starts to decay:
 *          w_peak * clamp((tick - last_active - protect_grace) / protect_ramp, 0, 1)
 *      protect_grace keeps synapses of a pattern that is still shown (A
 *      returns every few presentations) out; with the defaults the ramp
 *      reaches full w_peak at 3000 ticks, when decay starts.
 *
 * Pool storage: a fixed array of entries. Free slots form a list; the stored
 * entries form an age list (oldest first), one list per post neuron and one
 * list per pre neuron (for the shadow drive). Lists link entries by array
 * index (-1 = end), not by pointer, in the same style as the rest of the
 * network. When the pool is full, the oldest entry is evicted (freed for good).
 */
typedef struct {
    uint32_t pre, post;
    float    w;                     /* consolidated weight to restore */
    float    thr;                   /* post neuron's threshold when the trace went dormant */
    uint32_t tick_in;               /* when it went dormant */
    int32_t  prev_age, next_age;    /* age list; next_age doubles as the free-list link */
    int32_t  prev_post, next_post;  /* list of entries with the same post neuron */
    int32_t  prev_pre, next_pre;    /* list of entries with the same pre neuron */
} PoolEntry;

typedef struct {
    uint32_t   capacity, count;
    PoolEntry *e;
    int32_t    free_head;
    int32_t    age_head, age_tail;  /* oldest, newest */
    int32_t   *post_head;           /* per neuron: first entry with that post, or -1 */
    int32_t   *pre_head;            /* per neuron: first entry with that pre, or -1 */
    float     *shadow;              /* per neuron: shadow potential (trigger 1) */
    float     *dorm_w;              /* per neuron: total dormant weight of traces onto it */
    float     *dorm_w_in;           /* per neuron: the same, input traces only (protect_in_only) */
    float     *dorm_wthr;           /* per neuron: sum of w * thr over those traces */
    float     *forgot_w;            /* per neuron: forgotten consolidated weight (see above) */
    float     *in_floor;            /* per neuron: input weight floor (w_in_floor, or
                                       relative: see w_in_floor_rel) */
    float     *in_cnt;              /* scratch for update_in_floor() */
    float     *cons_thr;            /* per neuron: w_peak needed to count as consolidated
                                       (pool_min_peak, or relative: see cons_rel) */
    float     *shadow_peak;         /* per neuron: max shadow/threshold since last
                                       pool_reset_shadow_peak() (diagnostics) */
    uint32_t   n_input;             /* to tell input from recurrent entries */

    /* Cumulative counters (index 0 = input->hidden, 1 = hidden->hidden). */
    uint64_t went_dormant[2];       /* stored in the pool */
    uint64_t pruned[2];             /* removed for good at dormancy */
    uint64_t evicted[2];            /* pushed out of a full pool */
    uint64_t reactivated[2];
    uint64_t react_failed;          /* reactivation blocked: slots full and no weaker synapse */
    uint64_t displaced_pooled;      /* full slots: weakest synapse replaced, it went dormant */
    uint64_t displaced_deleted;     /* full slots: weakest synapse replaced, it was deleted */

    /* Exploration counters (exploration.h; pruning happens in the maintenance pass). */
    uint64_t sprouted;              /* new synapses created */
    uint64_t sprout_survived;       /* sprouted synapses that consolidated (w_peak >= pool_min_peak) */
    uint64_t sprout_pruned;         /* sprouted synapses pruned after probation */
    uint64_t pruned_unused[2];      /* all pruned never-consolidated synapses */
    uint64_t sprout_failed;         /* pair already connected / dormant, or slots full */

    /* Diagnostics for one watched input pattern (set by pool_watch). */
    const uint8_t *watch;           /* n_input mask, or NULL */
    uint64_t  react_watch;          /* reactivations of traces from watched inputs */
    uint32_t *react_watch_post;     /* per neuron: such reactivations onto it */
} DormantPool;

bool pool_init(DormantPool *pool, const Config *cfg, uint32_t n_total, uint32_t n_input);
void pool_free(DormantPool *pool);

/* Count reactivations of traces whose pre neuron is in this input mask. */
void pool_watch(DormantPool *pool, const uint8_t *input_mask);
void pool_reset_shadow_peak(DormantPool *pool, uint32_t n_total);

/* Maintenance pass (consolidation, decay, dormancy). Call every tick; it
 * does work only every decay_interval ticks. */
void memory_maintenance(DormantPool *pool, Network *net, const Config *cfg, uint32_t tick);

/* Reactivation check for this tick's spikes. Call after learning.
 * dry = true: only update the shadow drive and its peak (diagnostics during
 * a frozen probe); nothing is reactivated. */
void memory_reactivate(DormantPool *pool, Network *net, const Config *cfg, uint32_t tick,
                       bool dry);

/* True if a dormant trace pre -> post exists (checked before sprouting). */
bool pool_has(const DormantPool *pool, uint32_t pre, uint32_t post);

/* True if synapse s counts as consolidated: w_peak >= cons_thr[post]. */
static inline bool pool_consolidated(const DormantPool *pool, const Synapse *s) {
    return s->w_peak >= pool->cons_thr[s->post];
}

/* Number of dormant entries whose pre neuron is in the given input pattern
 * (n_input bytes, 1 = active). */
uint32_t pool_count_from_pattern(const DormantPool *pool, const uint8_t *pattern);

#endif
