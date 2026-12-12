#ifndef JARHEAD_NETWORK_H
#define JARHEAD_NETWORK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "rng.h"

/*
 * Neurons are identified by an index 0 .. n_total-1.
 *   0 .. n_input-1        input layer (spikes come from the input pattern)
 *   n_input .. n_total-1  hidden LIF neurons
 *
 * "Struct of arrays": instead of an array of Neuron structs, every field is
 * its own array indexed by neuron id (like parallel arrays in Java). Each loop
 * touches only the fields it needs, which keeps the memory access fast.
 */
typedef struct {
    uint32_t n_input;
    uint32_t n_total;

    float    *v;           /* membrane potential */
    float    *threshold;   /* firing threshold (adaptive from step 4 on) */
    float    *i_in;        /* input current collected for the NEXT tick */
    uint16_t *refractory;  /* ticks left in refractory period */
    float    *rate_avg;    /* slow moving average of "spiked" (0/1) = firing rate */
    float    *trace;       /* fast exponential spike trace for STDP; covers spikes up to
                              the PREVIOUS tick (updated at the start of network_step) */
    uint32_t *spike_total; /* spikes since start (for the end-of-run summary) */
    uint8_t  *spiked;      /* 1 if the neuron fired in the current tick */

    /* Address events: ids of the neurons that fired this tick. */
    uint32_t *spike_list;
    uint32_t  n_spikes;
} Neurons;

/*
 * One synapse. The presynaptic neuron is not stored: it is implied by which
 * slot block the synapse sits in (see Synapses).
 */
typedef struct {
    uint32_t post;        /* target neuron index */
    float    w;           /* weight */
    uint32_t last_active; /* tick of last pre/post co-activity (decay waits for disuse) */
    float    w_peak;      /* consolidated weight: slow running max of w (dormant_pool.h) */
    uint32_t last_strong; /* last maintenance tick with w >= dormant_thresh (pruning) */
    uint8_t  sprouted;    /* 0 = original/reactivated, 1 = sprouted (exploration.h),
                             2 = sprouted and already counted as survived */
} Synapse;

/*
 * All synapses in one flat array. Neuron p owns the block of max_out slots
 *     syn[p*max_out] .. syn[p*max_out + max_out - 1],
 * of which the first out_count[p] are in use. Adding = append to the block,
 * removing = move the last used slot into the gap. Both are O(1) and need
 * no malloc.
 */
typedef struct {
    uint32_t  max_out;
    Synapse  *syn;       /* n_total * max_out entries */
    uint16_t *out_count; /* used slots per presynaptic neuron */
} Synapses;

/*
 * A neuron that crossed its threshold this tick and wants to spike.
 * margin = v - threshold: how far above threshold it is. The energy budget
 * lets only the k candidates with the largest margin actually fire.
 */
typedef struct {
    float    margin;
    uint32_t id;
} Candidate;

/*
 * Weight audit (diagnostics): sums up, per cause, how the weights of a chosen
 * set of input synapses change while 'on' is set. Tracked: synapses from an
 * input in pre_mask (n_input bytes) onto a hidden neuron in post_mask
 * (n_total bytes). Used to see whether A's input weights onto A's original
 * neurons fall in phase 2 through depression or through decay (main.c).
 * Each module adds its own changes; with net->audit == NULL nothing is done.
 */
typedef struct {
    const uint8_t *pre_mask;
    const uint8_t *post_mask;
    bool   on;
    double ltp;       /* weight gained by learning (input rule) */
    double ltd;       /* weight lost by learning (depression) */
    double decay;     /* weight lost by decay of unused synapses */
    double scale;     /* weight lost by synaptic scaling */
    double floor;     /* weight added by the input floor */
    double removed;   /* weight still left when the synapse left (dormant or pruned) */
    double react;     /* weight added by reactivation from the dormant pool */
} WeightAudit;

typedef struct {
    Neurons  n;
    Synapses s;
    uint32_t dropped_synapses; /* initial wiring attempts rejected because a block was full */

    /* Scratch buffer for the energy budget, refilled every tick. */
    Candidate *cand;
    uint32_t   n_cand;

    WeightAudit *audit; /* NULL = no weight audit (default) */
} Network;

/* True if the synapse pre -> post is tracked by an active weight audit. */
static inline bool audit_tracks(const Network *net, uint32_t pre, uint32_t post) {
    const WeightAudit *a = net->audit;
    return a && a->on && pre < net->n.n_input && a->pre_mask[pre] && a->post_mask[post];
}

/* Per-tick summary used for logging. Means are over hidden neurons only. */
typedef struct {
    uint32_t input_spikes;
    uint32_t hidden_spikes;
    uint32_t candidates;       /* hidden neurons that crossed threshold (before the budget) */
    float    mean_v;
    float    mean_threshold;
    float    sd_threshold;     /* standard deviation of thresholds */
    float    min_threshold;
    float    max_threshold;
    float    mean_rate;
    uint32_t quiet_neurons;    /* hidden neurons with rate_avg < 10% of target_rate */
    float    mean_w_in;        /* mean weight of input->hidden synapses */
    float    mean_w_rec;       /* mean weight of hidden->hidden synapses */
    uint32_t active_synapses;
    uint32_t active_in;        /* of those: input->hidden */
    uint32_t active_rec;       /* of those: hidden->hidden */
    uint32_t dormant_synapses; /* filled in by main from the dormant pool */
    uint32_t reactivations;    /* cumulative; filled in by main from the pool */
    uint32_t went_dormant;     /* cumulative, stored in the pool */
    uint32_t pruned;           /* cumulative, deleted at dormancy */
    uint32_t evicted;          /* cumulative, pushed out of a full pool */
    uint32_t sprouted;         /* cumulative, exploration */
    uint32_t sprout_survived;  /* cumulative, sprouted synapses that consolidated */
    uint32_t pruned_unused;    /* cumulative, never-consolidated synapses pruned */
    uint32_t unprotected;      /* hidden neurons without any dormant weight */
    uint32_t protected_n;      /* hidden neurons with dormant weight >= protect_w */
} NetStats;

/* Allocates and randomly wires the network. Returns false if out of memory. */
bool network_init(Network *net, const Config *cfg, Rng *rng);
void network_free(Network *net);

/* Appends a synapse to pre's slot block and returns it (w_peak = 0,
 * last_active = 0), or NULL if the block is full. */
Synapse *network_add_synapse(Network *net, uint32_t pre, uint32_t post, float w);
/* Removes the synapse in slot 'slot' of neuron 'pre' (0 <= slot < out_count[pre]). */
void network_remove_synapse(Network *net, uint32_t pre, uint32_t slot);

/* Pointer to the first synapse of neuron pre's block. */
static inline Synapse *network_out(Network *net, uint32_t pre) {
    return &net->s.syn[(size_t)pre * net->s.max_out];
}

/*
 * Advances the network by one tick.
 * input_pattern: n_input bytes, 1 = this input neuron is "on" for the pattern.
 */
void network_step(Network *net, const Config *cfg, const uint8_t *input_pattern, Rng *rng,
                  uint32_t tick);

NetStats network_stats(const Network *net, const Config *cfg);

#endif
