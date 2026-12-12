#ifndef JARHEAD_LEARNING_H
#define JARHEAD_LEARNING_H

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
 */
void learning_stdp(Network *net, const Config *cfg, uint32_t tick);

#endif
