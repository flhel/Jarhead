#include "network.h"

#include <math.h>
#include <stdlib.h>

/* ---- setup / teardown ---------------------------------------------------- */

bool network_init(Network *net, const Config *cfg, Rng *rng) {
    *net = (Network){0}; /* all pointers NULL, so network_free is safe on failure */

    Neurons *n = &net->n;
    n->n_input = cfg->n_input;
    n->n_total = cfg->n_input + cfg->n_hidden;
    size_t N = n->n_total;

    /* calloc zero-fills, so every value starts at 0. */
    n->v           = calloc(N, sizeof *n->v);
    n->threshold   = calloc(N, sizeof *n->threshold);
    n->i_in        = calloc(N, sizeof *n->i_in);
    n->refractory  = calloc(N, sizeof *n->refractory);
    n->rate_avg    = calloc(N, sizeof *n->rate_avg);
    n->trace       = calloc(N, sizeof *n->trace);
    n->spike_total = calloc(N, sizeof *n->spike_total);
    n->spiked      = calloc(N, sizeof *n->spiked);
    n->spike_list  = calloc(N, sizeof *n->spike_list);

    Synapses *s = &net->s;
    s->max_out   = cfg->max_out;
    s->syn       = calloc(N * s->max_out, sizeof *s->syn);
    s->out_count = calloc(N, sizeof *s->out_count);

    net->cand = calloc(cfg->n_hidden, sizeof *net->cand);

    if (!n->v || !n->threshold || !n->i_in || !n->refractory || !n->rate_avg || !n->trace ||
        !n->spike_total || !n->spiked || !n->spike_list || !s->syn || !s->out_count ||
        !net->cand) {
        network_free(net);
        return false;
    }

    for (uint32_t i = 0; i < n->n_total; i++) {
        n->threshold[i] = cfg->v_thresh;
        n->v[i] = cfg->v_reset;
    }

    /* Random initial wiring. A full block just rejects further synapses. */
    for (uint32_t pre = 0; pre < n->n_input; pre++) {
        for (uint32_t post = n->n_input; post < n->n_total; post++) {
            if (rng_chance(rng, cfg->p_input)) {
                float w = rng_uniform(rng, cfg->w_in_min, cfg->w_in_max);
                if (!network_add_synapse(net, pre, post, w)) net->dropped_synapses++;
            }
        }
    }
    for (uint32_t pre = n->n_input; pre < n->n_total; pre++) {
        for (uint32_t post = n->n_input; post < n->n_total; post++) {
            if (pre != post && rng_chance(rng, cfg->p_recurrent)) {
                float w = rng_uniform(rng, cfg->w_rec_min, cfg->w_rec_max);
                if (!network_add_synapse(net, pre, post, w)) net->dropped_synapses++;
            }
        }
    }
    return true;
}

void network_free(Network *net) {
    /* free(NULL) does nothing, so this works on a partially built network. */
    free(net->n.v);
    free(net->n.threshold);
    free(net->n.i_in);
    free(net->n.refractory);
    free(net->n.rate_avg);
    free(net->n.trace);
    free(net->n.spike_total);
    free(net->n.spiked);
    free(net->n.spike_list);
    free(net->s.syn);
    free(net->s.out_count);
    free(net->cand);
    *net = (Network){0};
}

/* ---- synapse editing ------------------------------------------------------ */

Synapse *network_add_synapse(Network *net, uint32_t pre, uint32_t post, float w) {
    uint16_t count = net->s.out_count[pre];
    if (count >= net->s.max_out) return NULL;
    Synapse *s = &network_out(net, pre)[count];
    *s = (Synapse){.post = post, .w = w, .last_active = 0, .w_peak = 0.0f,
                   .last_strong = 0, .sprouted = 0};
    net->s.out_count[pre] = (uint16_t)(count + 1);
    return s;
}

void network_remove_synapse(Network *net, uint32_t pre, uint32_t slot) {
    Synapse *block = network_out(net, pre);
    uint16_t last = (uint16_t)(net->s.out_count[pre] - 1);
    block[slot] = block[last]; /* order inside a block does not matter */
    net->s.out_count[pre] = last;
}

/* ---- simulation ------------------------------------------------------------ */

/*
 * qsort comparator: larger margin first; on a tie the lower neuron id wins.
 * The tie-break makes the order fully defined, so runs stay reproducible
 * (qsort itself does not guarantee any order for equal elements).
 * qsort passes untyped pointers (void *), so we cast them back to Candidate.
 */
static int compare_candidates(const void *a, const void *b) {
    const Candidate *ca = a, *cb = b;
    if (ca->margin > cb->margin) return -1;
    if (ca->margin < cb->margin) return 1;
    return (ca->id > cb->id) - (ca->id < cb->id);
}

/*
 * Energy budget (k-winners-take-all). Reorders net->cand so the winners come
 * first and returns how many there are. k = 0 means no budget: all win.
 * A full sort of at most n_hidden entries is cheap at this network size;
 * a partial selection could replace it if sweeps ever need the speed.
 */
static uint32_t select_winners(Network *net, uint32_t k) {
    if (k == 0 || net->n_cand <= k) return net->n_cand;
    qsort(net->cand, net->n_cand, sizeof *net->cand, compare_candidates);
    return k;
}

/* Records that neuron i fired this tick. */
static inline void emit_spike(Neurons *n, uint32_t i) {
    n->spiked[i] = 1;
    n->spike_list[n->n_spikes++] = i;
}

void network_step(Network *net, const Config *cfg, const uint8_t *input_pattern, Rng *rng,
                  uint32_t tick) {
    Neurons *n = &net->n;
    (void)tick; /* used by learning/decay in later steps */

    /* 1. Fold last tick's spikes into the traces, then forget them.
     *    Done at the START of the tick so that, while learning runs after this
     *    function, trace[] covers spikes up to the previous tick and spiked[]
     *    marks only this tick's spikes (see learning.h). */
    for (uint32_t i = 0; i < n->n_total; i++) n->trace[i] *= cfg->trace_decay;
    for (uint32_t k = 0; k < n->n_spikes; k++) {
        uint32_t i = n->spike_list[k];
        n->trace[i] += 1.0f;
        n->spiked[i] = 0;
    }
    n->n_spikes = 0;

    /* 2. Input layer: Poisson spikes, high rate if part of the pattern, else noise. */
    for (uint32_t i = 0; i < n->n_input; i++) {
        float p = input_pattern[i] ? cfg->input_rate : cfg->input_noise;
        if (rng_chance(rng, p)) emit_spike(n, i);
    }

    /* 3. Hidden LIF neurons: leak and integrate. Every neuron that crosses its
     *    threshold becomes a candidate; it does not fire yet. */
    net->n_cand = 0;
    for (uint32_t i = n->n_input; i < n->n_total; i++) {
        n->v[i] = n->v[i] * cfg->v_decay + n->i_in[i];
        n->i_in[i] = 0.0f;
        if (n->refractory[i] > 0) {
            n->refractory[i]--;
            n->v[i] = cfg->v_reset; /* input during the refractory period is lost */
            continue;
        }
        if (n->v[i] >= n->threshold[i]) {
            net->cand[net->n_cand++] = (Candidate){.margin = n->v[i] - n->threshold[i], .id = i};
        }
    }

    /* 4. Energy budget: only the k strongest candidates may fire. */
    uint32_t n_winners = select_winners(net, cfg->k_winners);
    for (uint32_t c = 0; c < net->n_cand; c++) {
        uint32_t i = net->cand[c].id;
        if (c < n_winners) {
            n->v[i] = cfg->v_reset;
            n->refractory[i] = (uint16_t)cfg->refractory;
            emit_spike(n, i);
        } else {
            /* Loser: lateral inhibition removes part of its charge.
             * loser_keep = 1 keeps all of it (it will likely win next tick),
             * loser_keep = 0 resets it like a winner, but without a spike. */
            n->v[i] = cfg->v_reset + (n->v[i] - cfg->v_reset) * cfg->loser_keep;
        }
    }

    /* 5. Deliver this tick's spikes along outgoing synapses. They arrive as
     *    current next tick (1-tick synaptic delay). Only spiking neurons are
     *    visited: address-event style. */
    for (uint32_t k = 0; k < n->n_spikes; k++) {
        uint32_t pre = n->spike_list[k];
        const Synapse *out = network_out(net, pre);
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            n->i_in[out[j].post] += out[j].w;
        }
    }

    /* 6. Rate averages and spike counters. */
    for (uint32_t i = 0; i < n->n_total; i++) {
        float s = (float)n->spiked[i];
        n->rate_avg[i] += cfg->rate_alpha * (s - n->rate_avg[i]);
        n->spike_total[i] += n->spiked[i];
    }
}

NetStats network_stats(const Network *net, const Config *cfg) {
    const Neurons *n = &net->n;
    NetStats st = {0};
    st.candidates = net->n_cand;

    for (uint32_t k = 0; k < n->n_spikes; k++) {
        if (n->spike_list[k] < n->n_input) st.input_spikes++;
        else st.hidden_spikes++;
    }

    double sum_v = 0, sum_thr = 0, sum_thr2 = 0, sum_rate = 0; /* double: avoids rounding drift */
    st.min_threshold = n->threshold[n->n_input];
    st.max_threshold = n->threshold[n->n_input];
    for (uint32_t i = n->n_input; i < n->n_total; i++) {
        float thr = n->threshold[i];
        sum_v += n->v[i];
        sum_thr += thr;
        sum_thr2 += (double)thr * thr;
        if (thr < st.min_threshold) st.min_threshold = thr;
        if (thr > st.max_threshold) st.max_threshold = thr;
        sum_rate += n->rate_avg[i];
        if (n->rate_avg[i] < 0.1f * cfg->target_rate) st.quiet_neurons++;
    }
    uint32_t n_hidden = n->n_total - n->n_input;
    double mean_thr = sum_thr / n_hidden;
    double var_thr = sum_thr2 / n_hidden - mean_thr * mean_thr;
    st.mean_v = (float)(sum_v / n_hidden);
    st.mean_threshold = (float)mean_thr;
    st.sd_threshold = (float)(var_thr > 0 ? sqrt(var_thr) : 0.0);
    st.mean_rate = (float)(sum_rate / n_hidden);

    double sum_w_in = 0, sum_w_rec = 0;
    uint32_t cnt_in = 0, cnt_rec = 0;
    for (uint32_t pre = 0; pre < n->n_total; pre++) {
        const Synapse *out = &net->s.syn[(size_t)pre * net->s.max_out];
        uint16_t count = net->s.out_count[pre];
        for (uint16_t j = 0; j < count; j++) {
            if (pre < n->n_input) { sum_w_in += out[j].w; cnt_in++; }
            else                  { sum_w_rec += out[j].w; cnt_rec++; }
        }
    }
    st.active_synapses = cnt_in + cnt_rec;
    st.active_in = cnt_in;
    st.active_rec = cnt_rec;
    st.mean_w_in = cnt_in ? (float)(sum_w_in / cnt_in) : 0.0f;
    st.mean_w_rec = cnt_rec ? (float)(sum_w_rec / cnt_rec) : 0.0f;
    return st;
}
