#include "learning.h"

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
static void post_triggered(Network *net, const Config *cfg, uint32_t pre, uint32_t tick) {
    const Neurons *n = &net->n;
    float tr = n->trace[pre];
    float dw = cfg->eta_post * (tr - cfg->post_target);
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
        out[j].w = clip(out[j].w + dw, 0.0f, cfg->w_max);
        /* "Use" (for decay) = the same co-activity that triggers reactivation:
         * post fires now and pre fired within ~5 ticks (dormant_pool.h). */
        if (tr >= cfg->react_trace_min) out[j].last_active = tick;
    }
}

void learning_stdp(Network *net, const Config *cfg, uint32_t tick) {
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
            post_triggered(net, cfg, pre, tick);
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
            if (soft) out[j].w += a_plus * tr * (cfg->w_max - out[j].w);
            else      out[j].w = clip(out[j].w + a_plus * tr, 0.0f, cfg->w_max);
        }
    }
}
