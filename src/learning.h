#ifndef JARHEAD_LEARNING_H
#define JARHEAD_LEARNING_H

#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "network.h"

/*
 * Hebbian learning: trace-based STDP. Call once per tick, right after
 * network_step().
 *
 * Every neuron has a spike trace that jumps by 1 when it fires and then
 * decays by trace_decay per tick, so trace[i] says how recently and how often
 * neuron i fired. When network_step() returns, trace[] covers spikes up to the
 * previous tick and spiked[] marks spikes of the current tick.
 *
 * For a synapse pre -> post:
 *   post fires now, pre fired recently -> pre may have caused it -> LTP
 *   pre fires now, post fired recently -> wrong order            -> LTD
 *
 * Two variants (parameter stdp_soft):
 *   0 additive (default):  LTP  w += a_plus  * trace[pre]
 *                          LTD  w -= a_minus * trace[post]
 *                          then clipped to [0, w_max].
 *      With a_minus > a_plus, pairs that fire together only by chance drift
 *      DOWN and only causally linked pairs grow: synapses compete.
 *   1 soft bounds:         LTP  w += a_plus  * trace[pre]  * (w_max - w)
 *                          LTD  w -= a_minus * trace[post] * w
 *      Smooth, but with uncorrelated firing every weight drifts towards
 *      roughly a_plus / (a_plus + a_minus), so synapses barely compete.
 *
 * Alternative for input->hidden synapses (input_rule = 1, after Diehl & Cook
 * 2015): learning happens only when the POST neuron fires:
 *       w += eta_post * (trace[pre] - post_target),  clipped to [0, w_max]
 * There is no LTD on pre spikes. Inputs active just before the post spike
 * grow, silent inputs shrink. post_target sets the balance point between
 * them (with +1 per spike and trace_decay 0.8, an input firing at rate r
 * has a mean trace of r / 0.2: 1.0 for pattern inputs, 0.05 for noise).
 *
 * Input->hidden synapses (input_rule 0) use a_plus/a_minus, hidden->hidden synapses use
 * a_plus_rec/a_minus_rec. Recurrent synapses need stronger LTD: hidden
 * neurons drive each other, so recurrent pairs almost always see "pre before
 * post"; with equal rates they grow until the network keeps itself active
 * without any input (measured: 215 of 256 neurons firing at the full budget
 * through every gap).
 *
 * Spikes in the same tick do not count: a spike needs one tick to arrive,
 * so it cannot have caused a spike in the same tick.
 * "Use" for decay: last_active = tick when the post neuron fires and
 * trace[pre] >= react_trace_min (pre fired within ~5 ticks), the same
 * co-activity that reactivates a dormant synapse (dormant_pool.h). A looser
 * test (any trace > 0.01) let input noise refresh unused synapses forever.
 *
 * Synapse-level protection (protect_ltp = 1): LTP on INPUT synapses onto a
 * neuron is multiplied by 1 / (1 + prot_w[post] / protect_w), the factor
 * that also slows its threshold lowering (homeostasis.h). A neuron that is
 * forgetting a pattern learns new inputs more slowly, so free neurons win
 * the competition for a new pattern. prot_w: per-neuron protection weight
 * (dorm_w or forgot_w, dormant_pool.h), or NULL. idf_freq: InputIdf.freq
 * (below), or NULL.
 */
void learning_stdp(Network *net, const Config *cfg, uint32_t tick, const float *prot_w,
                   const float *idf_freq);

/*
 * IDF-style input weighting (idf_ref > 0), for overlapping patterns: an input
 * that is active in many patterns tells a neuron little about WHICH pattern
 * is on. Every input neuron keeps a running fraction of recent presentations
 * in which it was active ("frequency", moving average with rate idf_alpha;
 * active = at least 1/4 of the spikes a pattern input is expected to fire).
 * The factor min(1, idf_ref / frequency) is applied in one of two ways:
 *   idf_mode 0: LTP on the input's synapses is multiplied by it. Measured:
 *      shared inputs are never silent, so they still grow to w_max, only later.
 *   idf_mode 1: the input's trace in the input rule is multiplied by it, so a
 *      shared input sits below post_target and is weakened.
 * Inputs unique to one pattern are unaffected in both modes, so neurons tune
 * to what is unique.
 */
typedef struct {
    float    *freq;   /* per input neuron: fraction of recent presentations it was active in */
    uint32_t *count;  /* per input neuron: spikes in the current presentation */
    bool      was_on; /* input_on in the previous tick (detects the end of a presentation) */
} InputIdf;

bool idf_init(InputIdf *idf, uint32_t n_input);
void idf_free(InputIdf *idf);
/* Call every tick after network_step(); updates freq when a presentation ends. */
void idf_observe(InputIdf *idf, const Network *net, const Config *cfg, bool input_on);

#endif
