#include "learning.h"

#include <stdlib.h>

static inline float clip(float w, float lo, float hi) {
    return w < lo ? lo : (w > hi ? hi : w);
}

/*
 * Post-triggered rule (input_rule 1) for the outgoing synapses of ONE input
 * neuron 'pre': every target that fired now changes its weight by
 *     eta_post * (trace[pre] - post_target)
 * Inputs that were active just before the post spike (trace above target)
 * grow; inputs that were silent (trace near 0) shrink. Nothing happens on
 * pre spikes, so an input that keeps firing while its target is refractory
 * is not punished.
 */
/* LTP factor for a target neuron (protect_ltp): 1 / (1 + protection weight /
 * protect_w), the same factor that slows its threshold lowering. A neuron
 * that is forgetting a pattern then learns new inputs more slowly, so free
 * neurons win the competition for a new pattern. 1 when off. */
static inline float ltp_factor(const Config *cfg, const float *prot_w, uint32_t post) {
    if (!prot_w || !cfg->protect_ltp || cfg->protect_w <= 0.0f) return 1.0f;
    return 1.0f / (1.0f + prot_w[post] / cfg->protect_w);
}

/* IDF factor for an input neuron: min(1, idf_ref / frequency); 1 when off. */
static inline float idf_factor(const Config *cfg, const float *idf_freq, uint32_t pre) {
    if (!idf_freq || cfg->idf_ref <= 0.0f || idf_freq[pre] <= cfg->idf_ref) return 1.0f;
    return cfg->idf_ref / idf_freq[pre];
}

static void post_triggered(Network *net, const Config *cfg, uint32_t pre, uint32_t tick,
                           const float *prot_w, const float *idf_freq) {
    const Neurons *n = &net->n;
    float tr = n->trace[pre];
    /* IDF (idf_ref > 0): mode 0 multiplies LTP by the factor (below); mode 1
     * multiplies the input's trace inside the rule, so an input shared by all
     * patterns (factor ~idf_ref) falls below post_target and is weakened,
     * while unique inputs still grow. */
    const float idf = idf_factor(cfg, idf_freq, pre);
    const float idf_ltp = cfg->idf_mode == 0 ? idf : 1.0f;
    float dw = cfg->eta_post * ((cfg->idf_mode == 1 ? tr * idf : tr) - cfg->post_target);
    /* Activity-gated depression (ltd_gate > 0): an input is only weakened in
     * proportion to how active it has been recently (rate_avg, ~500 ticks)
     * above the noise level. An input that never carried a pattern keeps its
     * weight, so a pattern seen for the first time can still drive neurons. */
    if (dw < 0.0f && cfg->ltd_gate > 0.0f) {
        float g = (n->rate_avg[pre] - cfg->input_noise) / cfg->ltd_gate;
        dw *= g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
    }
    Synapse *out = network_out(net, pre);
    for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
        if (!n->spiked[out[j].post]) continue;
        float d = dw > 0.0f ? dw * idf_ltp * ltp_factor(cfg, prot_w, out[j].post) : dw;
        float w_old = out[j].w;
        out[j].w = clip(out[j].w + d, 0.0f, cfg->w_max);
        if (audit_tracks(net, pre, out[j].post)) { /* diagnostics (network.h) */
            float change = out[j].w - w_old;
            if (change > 0.0f) net->audit->ltp += change; else net->audit->ltd -= change;
        }
        /* "Use" (for decay) = the same co-activity that triggers reactivation:
         * post fires now and pre fired within ~5 ticks (dormant_pool.h). */
        if (tr >= cfg->react_trace_min) out[j].last_active = tick;
    }
}

void learning_stdp(Network *net, const Config *cfg, uint32_t tick, const float *prot_w,
                   const float *idf_freq) {
    if (!cfg->learn) return;
    Neurons *n = &net->n;
    if (n->n_spikes == 0) return; /* nothing fired: no pairing possible */
    const bool soft = cfg->stdp_soft != 0;
    const bool input_post_rule = cfg->input_rule == 1;

    /* LTD (pair STDP): every neuron that fired now acts as "pre". Its
     * outgoing synapses whose target fired recently (trace[post] > 0) get
     * weaker. Skipped for input neurons under the post-triggered rule. */
    for (uint32_t k = 0; k < n->n_spikes; k++) {
        uint32_t pre = n->spike_list[k];
        bool is_input = pre < n->n_input;
        if (is_input && input_post_rule) continue;
        /* Input and recurrent synapses have separate rates (see config.h). */
        float a_minus = is_input ? cfg->a_minus : cfg->a_minus_rec;
        if (a_minus <= 0.0f) continue;
        Synapse *out = network_out(net, pre);
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            float tp = n->trace[out[j].post];
            if (tp <= 0.0f) continue;
            if (soft) out[j].w -= a_minus * tp * out[j].w;
            else      out[j].w = clip(out[j].w - a_minus * tp, 0.0f, cfg->w_max);
        }
    }

    /* LTP: we only store OUTGOING synapses, so we cannot directly list the
     * inputs of a neuron that fired now. Instead we visit every neuron that
     * fired recently (non-negligible trace) and check its outgoing synapses
     * for targets that fired now. */
    for (uint32_t pre = 0; pre < n->n_total; pre++) {
        bool is_input = pre < n->n_input;
        if (is_input && input_post_rule) {
            /* All input synapses onto a firing neuron change, including
             * those from silent inputs (they shrink), so no trace cutoff. */
            post_triggered(net, cfg, pre, tick, prot_w, idf_freq);
            continue;
        }
        float tr = n->trace[pre];
        if (tr < cfg->stdp_trace_min) continue;
        float a_plus = is_input ? cfg->a_plus : cfg->a_plus_rec;
        Synapse *out = network_out(net, pre);
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            if (!n->spiked[out[j].post]) continue;
            /* Co-activity counts as "use" (even with fixed weights) when pre fired
             * within ~5 ticks: the same criterion as reactivation (dormant_pool.h). */
            if (tr >= cfg->react_trace_min) out[j].last_active = tick;
            if (a_plus <= 0.0f) continue;
            /* protect_ltp: input synapses onto forgetting neurons grow more slowly. */
            float ap = is_input ? a_plus * idf_factor(cfg, idf_freq, pre) *
                                      ltp_factor(cfg, prot_w, out[j].post)
                                : a_plus;
            if (soft) out[j].w += ap * tr * (cfg->w_max - out[j].w);
            else      out[j].w = clip(out[j].w + ap * tr, 0.0f, cfg->w_max);
        }
    }
}

/* ---- IDF input statistics ------------------------------------------------- */

bool idf_init(InputIdf *idf, uint32_t n_input) {
    *idf = (InputIdf){0};
    idf->freq = calloc(n_input, sizeof *idf->freq);
    idf->count = calloc(n_input, sizeof *idf->count);
    if (!idf->freq || !idf->count) {
        idf_free(idf);
        return false;
    }
    return true;
}

void idf_free(InputIdf *idf) {
    free(idf->freq);
    free(idf->count);
    *idf = (InputIdf){0};
}

void idf_observe(InputIdf *idf, const Network *net, const Config *cfg, bool input_on) {
    uint32_t n_in = net->n.n_input;
    if (input_on) {
        for (uint32_t i = 0; i < n_in; i++) idf->count[i] += net->n.spiked[i];
    } else if (idf->was_on) {
        /* A presentation just ended: an input counts as active if it fired at
         * least 1/4 of the spikes a pattern input is expected to fire. */
        float min_spikes = 0.25f * (float)cfg->present_ticks * cfg->input_rate;
        for (uint32_t i = 0; i < n_in; i++) {
            float active = (float)idf->count[i] >= min_spikes ? 1.0f : 0.0f;
            idf->freq[i] += cfg->idf_alpha * (active - idf->freq[i]);
            idf->count[i] = 0;
        }
    }
    idf->was_on = input_on;
}
