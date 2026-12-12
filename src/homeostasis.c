#include "homeostasis.h"

#include <stdlib.h>

/* Index of the last presynaptic neuron (exclusive) whose synapses take part
 * in synaptic scaling: only the input layer, or every neuron. */
static uint32_t scaled_pre_end(const Network *net, const Config *cfg) {
    return cfg->scale_recurrent ? net->n.n_total : net->n.n_input;
}

/* Sums the incoming weights covered by scaling, per target neuron, into sum[]
 * (size n_total). Synapses are stored by PRE neuron, so we walk the blocks of
 * the covered pre neurons once and add each weight to its target's total. */
static void sum_incoming(const Network *net, const Config *cfg, float *sum) {
    for (uint32_t i = 0; i < net->n.n_total; i++) sum[i] = 0.0f;
    uint32_t end = scaled_pre_end(net, cfg);
    for (uint32_t pre = 0; pre < end; pre++) {
        const Synapse *out = &net->s.syn[(size_t)pre * net->s.max_out];
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) sum[out[j].post] += out[j].w;
    }
}

bool homeostasis_init(Homeostasis *h, const Network *net, const Config *cfg) {
    *h = (Homeostasis){0};
    size_t N = net->n.n_total;
    h->target_in = calloc(N, sizeof *h->target_in);
    h->in_sum = calloc(N, sizeof *h->in_sum);
    h->thr_ref = calloc(N, sizeof *h->thr_ref);
    if (!h->target_in || !h->in_sum || !h->thr_ref) {
        homeostasis_free(h);
        return false;
    }
    for (size_t i = 0; i < N; i++) h->thr_ref[i] = net->n.threshold[i];
    sum_incoming(net, cfg, h->target_in);
    if (cfg->scale_target > 0.0f) {
        for (size_t i = 0; i < N; i++) h->target_in[i] = cfg->scale_target;
    }
    return true;
}

void homeostasis_free(Homeostasis *h) {
    free(h->target_in);
    free(h->in_sum);
    free(h->thr_ref);
    *h = (Homeostasis){0};
}

void homeostasis_step(Homeostasis *h, Network *net, const Config *cfg, uint32_t tick,
                      const float *dormant_w) {
    if (!cfg->homeostasis) return;
    if ((tick + 1) % cfg->homeo_ratio != 0) return; /* only every homeo_ratio ticks */
    Neurons *n = &net->n;
    h->updates++;

    /* 1. Adaptive thresholds (hidden neurons only). */
    for (uint32_t i = n->n_input; i < n->n_total; i++) {
        float d = cfg->eta_thr * (n->rate_avg[i] - cfg->target_rate);
        /* Reserved neurons: a neuron holding dormant traces lowers its
         * threshold more slowly, the more dormant weight it holds. The
         * protection fades by itself as traces are reactivated or evicted. */
        if (d < 0.0f && dormant_w && cfg->protect_w > 0.0f) d /= 1.0f + dormant_w[i] / cfg->protect_w;
        float thr = n->threshold[i] + d;
        /* Floor: a neuron that is forgetting something may not lower its
         * threshold below protect_floor times its threshold from before
         * (never pushes a threshold up that is already below the floor). */
        /* "Forgetting" = protection weight of at least 10% of protect_w, so
         * small leftovers on neurons in use do not freeze thr_ref. */
        bool forgetting = dormant_w && cfg->protect_w > 0.0f && dormant_w[i] >= 0.1f * cfg->protect_w;
        if (d < 0.0f && forgetting && cfg->protect_floor > 0.0f) {
            float floor = cfg->protect_floor * h->thr_ref[i];
            if (thr < floor) thr = n->threshold[i] > floor ? floor : n->threshold[i];
        }
        if (thr < cfg->thr_min) thr = cfg->thr_min;
        if (thr > cfg->thr_max) thr = cfg->thr_max;
        n->threshold[i] = thr;
        if (!forgetting) h->thr_ref[i] = thr;
    }

    /* 2. Synaptic scaling. First compute one factor per target neuron, then
     *    apply it to every covered synapse pointing at that neuron. in_sum is
     *    reused to hold the factor, to avoid a second buffer. */
    if (cfg->eta_scale <= 0.0f) return;
    sum_incoming(net, cfg, h->in_sum);
    for (uint32_t i = n->n_input; i < n->n_total; i++) {
        float total = h->in_sum[i];
        float f = total > 0.0f ? 1.0f + cfg->eta_scale * (h->target_in[i] / total - 1.0f)
                               : 1.0f; /* no covered input weight: nothing to scale */
        /* Ceiling mode: never scale up. Otherwise scaling would undo decay
         * (it multiplies a neuron's decaying weights back to the target). */
        if (cfg->scale_mode == 1 && f > 1.0f) f = 1.0f;
        h->in_sum[i] = f;
    }
    uint32_t end = scaled_pre_end(net, cfg);
    for (uint32_t pre = 0; pre < end; pre++) {
        Synapse *out = network_out(net, pre);
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            float w = out[j].w * h->in_sum[out[j].post];
            w = w > cfg->w_max ? cfg->w_max : w;
            if (audit_tracks(net, pre, out[j].post) && w < out[j].w)
                net->audit->scale += out[j].w - w; /* diagnostics (network.h) */
            out[j].w = w;
        }
    }
}
