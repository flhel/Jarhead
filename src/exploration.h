#ifndef JARHEAD_EXPLORATION_H
#define JARHEAD_EXPLORATION_H

#include <stdint.h>

#include "config.h"
#include "dormant_pool.h"
#include "network.h"
#include "rng.h"

/*
 * Random exploration (synaptogenesis), step 5b.
 *
 * Sprouting (here, every tick): sprout_rate new synapses are tried per tick
 * on average (the integer part every tick, the rest as a probability).
 * Each picks a random pre neuron (input or hidden) and a random hidden post
 * neuron. It is skipped if pre == post, if pre -> post already exists as an
 * active synapse or as a dormant trace, or if pre's slot block is full (the
 * per-neuron cap on outgoing synapses). Otherwise a synapse with weight
 * sprout_w is created and marked "sprouted". Its last_active and last_strong
 * are set to now, which starts its probation period.
 *
 * Fate (in the maintenance pass, dormant_pool.c):
 *   - used: Hebbian learning strengthens it like any synapse; once its w_peak
 *     reaches pool_min_peak it counts as "survived" (and can later go dormant
 *     like any consolidated synapse);
 *   - not strengthened: learning depression and decay push it down; once it
 *     has stayed weak (< dormant_thresh) for probation_ticks without ever
 *     consolidating, it is pruned.
 *     The same pruning applies to every never-consolidated synapse, sprouted
 *     or original, so connections nobody uses are recycled.
 * Free slots are reused through the slot blocks: pruning frees a slot,
 * sprouting fills one.
 */
void explore_step(DormantPool *pool, Network *net, const Config *cfg, Rng *rng, uint32_t tick);

#endif
