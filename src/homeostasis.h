#ifndef JARHEAD_HOMEOSTASIS_H
#define JARHEAD_HOMEOSTASIS_H

#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "network.h"

/*
 * Homeostasis: slow processes that keep every hidden neuron in a useful
 * operating range. Runs once every homeo_ratio ticks (STDP runs every tick),
 * so homeo_ratio is the speed ratio between Hebbian learning and homeostasis.
 *
 * 1. Adaptive threshold (per hidden neuron):
 *        threshold += eta_thr * (rate_avg - target_rate),  clipped to [thr_min, thr_max]
 *    A silent neuron's threshold sinks until it gets a chance to fire; an
 *    overactive neuron's threshold rises.
 *    rate_avg is the slow moving average from network.c (~1/rate_alpha ticks).
 *    Reserved neurons (protect_w > 0): threshold LOWERING is divided by
 *        1 + protection_weight / protect_w
 *    where protection_weight = total weight of the dormant traces onto the
 *    neuron (protect_src 0), or its forgotten consolidated weight, which
 *    already grows while the synapses decay (protect_src 1) or as soon as
 *    they stop being used (protect_src 2, dormant_pool.h).
 *    A neuron that holds a forgotten pattern therefore keeps its threshold up
 *    and is harder for a new pattern to recruit; the protection fades as its
 *    traces are reactivated or evicted. (Measured without it: B was coded on
 *    A's quiet neurons, and restoring A then made A and B collide.)
 *    Floor (protect_floor > 0): thr_ref[i] follows the threshold while the
 *    neuron is not forgetting (protection weight < 10% of protect_w). Once
 *    it is, lowering stops at protect_floor * thr_ref[i]: a hard limit
 *    instead of a larger divisor.
 *
 * 2. Synaptic scaling (per hidden neuron):
 *    total = sum of incoming weights. By default only input->hidden synapses
 *    count (scale_recurrent = 0): STDP prunes most recurrent weights on
 *    purpose, and including them made scaling refill that lost weight into
 *    the input synapses (measured: noise inputs grew, gap activity tripled);
 *    every incoming weight is multiplied by
 *        1 + eta_scale * (target_total / total - 1)
 *    so the total moves part of the way back to its target, while the
 *    RATIOS between a neuron's inputs (what STDP learned) are kept. Because
 *    the total is fixed, one input can only grow if others shrink: inputs
 *    compete for the neuron.
 */
/*
 * scale_mode 1 ("ceiling", default) only ever scales DOWN: totals above the
 * target shrink, totals below it are left alone. Measured with scale_mode 0
 * (both directions): a withheld pattern's synapses could not decay, because
 * scaling multiplied them back up every update (463 of ~640 strong synapses
 * survived 24k ticks without the pattern, even with zero input noise).
 */
typedef struct {
    float   *target_in; /* per hidden neuron: target total incoming weight */
    float   *in_sum;    /* scratch: current total incoming weight, per neuron */
    float   *thr_ref;   /* per neuron: threshold while it had no protection weight
                           (reference for the protect_floor) */
    uint32_t updates;   /* how many homeostasis updates have run */
} Homeostasis;

/* Records each neuron's initial total incoming weight (used if scale_target = 0). */
bool homeostasis_init(Homeostasis *h, const Network *net, const Config *cfg);
void homeostasis_free(Homeostasis *h);

/* Call every tick after learning; does work only every homeo_ratio ticks.
 * dormant_w: per-neuron protection weight for the reserved-neuron
 * protection (dorm_w or forgot_w from dormant_pool.h, see protect_src), or NULL. */
void homeostasis_step(Homeostasis *h, Network *net, const Config *cfg, uint32_t tick,
                      const float *dormant_w);

#endif
