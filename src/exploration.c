#include "exploration.h"

/* True if pre already has an active synapse onto post (scans pre's block). */
static bool connected(Network *net, uint32_t pre, uint32_t post) {
    const Synapse *out = network_out(net, pre);
    for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
        if (out[j].post == post) return true;
    }
    return false;
}

void explore_step(DormantPool *pool, Network *net, const Config *cfg, Rng *rng, uint32_t tick) {
    if (!cfg->explore || cfg->sprout_rate <= 0.0f) return;
    uint32_t n_try = (uint32_t)cfg->sprout_rate;
    if (rng_chance(rng, cfg->sprout_rate - (float)n_try)) n_try++;

    uint32_t n_hidden = net->n.n_total - net->n.n_input;
    for (uint32_t t = 0; t < n_try; t++) {
        uint32_t pre = rng_below(rng, net->n.n_total);
        uint32_t post = net->n.n_input + rng_below(rng, n_hidden);
        if (pre == post || connected(net, pre, post) || pool_has(pool, pre, post)) {
            pool->sprout_failed++;
            continue;
        }
        Synapse *s = network_add_synapse(net, pre, post, cfg->sprout_w);
        if (!s) { /* pre's slot block is full */
            pool->sprout_failed++;
            continue;
        }
        s->sprouted = 1;
        s->last_active = tick;
        s->last_strong = tick; /* start of the probation period */
        pool->sprouted++;
    }
}
