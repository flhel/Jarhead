#include "dormant_pool.h"

#include <stdlib.h>

/* ---- pool storage ---------------------------------------------------------- */

bool pool_init(DormantPool *pool, const Config *cfg, uint32_t n_total, uint32_t n_input) {
    *pool = (DormantPool){0};
    pool->capacity = cfg->pool_capacity;
    pool->n_input = n_input;
    pool->e = calloc(pool->capacity, sizeof *pool->e);
    pool->post_head = malloc(n_total * sizeof *pool->post_head);
    pool->pre_head = malloc(n_total * sizeof *pool->pre_head);
    pool->shadow = calloc(n_total, sizeof *pool->shadow);
    pool->dorm_w = calloc(n_total, sizeof *pool->dorm_w);
    pool->dorm_w_in = calloc(n_total, sizeof *pool->dorm_w_in);
    pool->dorm_wthr = calloc(n_total, sizeof *pool->dorm_wthr);
    pool->forgot_w = calloc(n_total, sizeof *pool->forgot_w);
    pool->cons_thr = malloc(n_total * sizeof *pool->cons_thr);
    pool->in_floor = malloc(n_total * sizeof *pool->in_floor);
    pool->in_cnt = malloc(n_total * sizeof *pool->in_cnt);
    pool->shadow_peak = calloc(n_total, sizeof *pool->shadow_peak);
    pool->react_watch_post = calloc(n_total, sizeof *pool->react_watch_post);
    if (!pool->e || !pool->post_head || !pool->pre_head || !pool->shadow || !pool->dorm_w || !pool->dorm_w_in ||
        !pool->dorm_wthr || !pool->forgot_w || !pool->cons_thr || !pool->in_floor || !pool->in_cnt ||
        !pool->shadow_peak || !pool->react_watch_post) {
        pool_free(pool);
        return false;
    }
    for (uint32_t i = 0; i < n_total; i++) pool->post_head[i] = pool->pre_head[i] = -1;
    for (uint32_t i = 0; i < n_total; i++) pool->cons_thr[i] = cfg->pool_min_peak;
    for (uint32_t i = 0; i < n_total; i++) pool->in_floor[i] = cfg->w_in_floor;
    /* All slots start on the free list: 0 -> 1 -> ... -> capacity-1 -> end. */
    for (uint32_t i = 0; i < pool->capacity; i++) {
        pool->e[i].next_age = (i + 1 < pool->capacity) ? (int32_t)(i + 1) : -1;
    }
    pool->free_head = pool->capacity ? 0 : -1;
    pool->age_head = pool->age_tail = -1;
    return true;
}

void pool_free(DormantPool *pool) {
    free(pool->e);
    free(pool->post_head);
    free(pool->pre_head);
    free(pool->shadow);
    free(pool->dorm_w);
    free(pool->dorm_w_in);
    free(pool->dorm_wthr);
    free(pool->forgot_w);
    free(pool->cons_thr);
    free(pool->in_floor);
    free(pool->in_cnt);
    free(pool->shadow_peak);
    free(pool->react_watch_post);
    *pool = (DormantPool){0};
}

void pool_watch(DormantPool *pool, const uint8_t *input_mask) {
    pool->watch = input_mask;
}

void pool_reset_shadow_peak(DormantPool *pool, uint32_t n_total) {
    for (uint32_t i = 0; i < n_total; i++) pool->shadow_peak[i] = 0.0f;
}

static int kind_of(const DormantPool *pool, uint32_t pre) {
    return pre < pool->n_input ? 0 : 1;
}

/* Unlinks entry i from the age, post and pre lists, and puts the slot on the
 * free list. */
static void pool_remove(DormantPool *pool, int32_t i) {
    PoolEntry *e = &pool->e[i];
    /* age list */
    if (e->prev_age >= 0) pool->e[e->prev_age].next_age = e->next_age;
    else pool->age_head = e->next_age;
    if (e->next_age >= 0) pool->e[e->next_age].prev_age = e->prev_age;
    else pool->age_tail = e->prev_age;
    /* post list */
    if (e->prev_post >= 0) pool->e[e->prev_post].next_post = e->next_post;
    else pool->post_head[e->post] = e->next_post;
    if (e->next_post >= 0) pool->e[e->next_post].prev_post = e->prev_post;
    /* pre list */
    if (e->prev_pre >= 0) pool->e[e->prev_pre].next_pre = e->next_pre;
    else pool->pre_head[e->pre] = e->next_pre;
    if (e->next_pre >= 0) pool->e[e->next_pre].prev_pre = e->prev_pre;
    /* free list */
    e->next_age = pool->free_head;
    pool->free_head = i;
    pool->count--;
    /* Per-neuron dormant totals; reset exactly to 0 when no trace is left
     * (avoids float drift from repeated add/subtract). */
    if (pool->post_head[e->post] < 0) {
        pool->dorm_w[e->post] = 0.0f;
        pool->dorm_w_in[e->post] = 0.0f;
        pool->dorm_wthr[e->post] = 0.0f;
    } else {
        pool->dorm_w[e->post] -= e->w;
        if (e->pre < pool->n_input) pool->dorm_w_in[e->post] -= e->w;
        pool->dorm_wthr[e->post] -= e->w * e->thr;
    }
}

/* Stores a dormant trace; evicts the oldest entry if the pool is full. */
static void pool_store(DormantPool *pool, uint32_t pre, uint32_t post, float w, uint32_t tick,
                       float thr) {
    if (pool->capacity == 0) { pool->pruned[kind_of(pool, pre)]++; return; }
    if (pool->free_head < 0) {
        pool->evicted[kind_of(pool, pool->e[pool->age_head].pre)]++;
        pool_remove(pool, pool->age_head);
    }
    int32_t i = pool->free_head;
    PoolEntry *e = &pool->e[i];
    pool->free_head = e->next_age;
    *e = (PoolEntry){.pre = pre, .post = post, .w = w, .thr = thr, .tick_in = tick,
                     .prev_age = pool->age_tail, .next_age = -1,
                     .prev_post = -1, .next_post = pool->post_head[post],
                     .prev_pre = -1, .next_pre = pool->pre_head[pre]};
    /* append to the age list (newest at the tail) */
    if (pool->age_tail >= 0) pool->e[pool->age_tail].next_age = i;
    else pool->age_head = i;
    pool->age_tail = i;
    /* push to the front of the post and pre lists */
    if (e->next_post >= 0) pool->e[e->next_post].prev_post = i;
    pool->post_head[post] = i;
    if (e->next_pre >= 0) pool->e[e->next_pre].prev_pre = i;
    pool->pre_head[pre] = i;
    pool->count++;
    pool->went_dormant[kind_of(pool, pre)]++;
    pool->dorm_w[post] += w;
    if (pre < pool->n_input) pool->dorm_w_in[post] += w;
    pool->dorm_wthr[post] += w * thr;
}

uint32_t pool_count_from_pattern(const DormantPool *pool, const uint8_t *pattern) {
    uint32_t n = 0;
    for (int32_t i = pool->age_head; i >= 0; i = pool->e[i].next_age) {
        uint32_t pre = pool->e[i].pre;
        if (pre < pool->n_input && pattern[pre]) n++;
    }
    return n;
}

/* ---- maintenance ------------------------------------------------------------ */

/* Relative consolidation (cons_rel > 0, see dormant_pool.h): per neuron, the
 * w_peak a synapse needs to count as consolidated is cons_rel times the
 * largest w_peak onto that neuron (active synapses and dormant traces), but at
 * least cons_min. Uses the state at the start of the pass. */
static void update_cons_thr(DormantPool *pool, const Network *net, const Config *cfg) {
    float *peak = pool->cons_thr; /* first holds the max, then the threshold */
    for (uint32_t i = 0; i < net->n.n_total; i++) peak[i] = 0.0f;
    for (uint32_t pre = 0; pre < net->n.n_total; pre++) {
        const Synapse *out = &net->s.syn[(size_t)pre * net->s.max_out];
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            if (out[j].w_peak > peak[out[j].post]) peak[out[j].post] = out[j].w_peak;
        }
    }
    for (int32_t i = pool->age_head; i >= 0; i = pool->e[i].next_age) {
        if (pool->e[i].w > peak[pool->e[i].post]) peak[pool->e[i].post] = pool->e[i].w;
    }
    for (uint32_t i = 0; i < net->n.n_total; i++) {
        float thr = cfg->cons_rel * peak[i];
        peak[i] = thr > cfg->cons_min ? thr : cfg->cons_min;
    }
}

/* Relative input floor (w_in_floor_rel > 0): per neuron, the floor is
 * min(w_in_floor, w_in_floor_rel * mean weight of its input synapses), so on a
 * neuron whose learned input weights are small (IDF) the floor sits clearly
 * below them, while neurons with normal or no learning keep w_in_floor. */
static void update_in_floor(DormantPool *pool, const Network *net, const Config *cfg) {
    float *sum = pool->in_floor; /* first the weight sum, then the floor */
    float *cnt = pool->in_cnt;   /* number of input synapses per neuron */
    for (uint32_t i = 0; i < net->n.n_total; i++) sum[i] = cnt[i] = 0.0f;
    for (uint32_t pre = 0; pre < net->n.n_input; pre++) {
        const Synapse *out = &net->s.syn[(size_t)pre * net->s.max_out];
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            sum[out[j].post] += out[j].w;
            cnt[out[j].post] += 1.0f;
        }
    }
    for (uint32_t i = 0; i < net->n.n_total; i++) {
        float rel = cnt[i] > 0.0f ? cfg->w_in_floor_rel * sum[i] / cnt[i] : cfg->w_in_floor;
        sum[i] = rel < cfg->w_in_floor ? rel : cfg->w_in_floor;
    }
}

void memory_maintenance(DormantPool *pool, Network *net, const Config *cfg, uint32_t tick) {
    if ((tick + 1) % cfg->decay_interval != 0) return;
    if (cfg->cons_rel > 0.0f) update_cons_thr(pool, net, cfg);
    if (cfg->w_in_floor_rel > 0.0f) update_in_floor(pool, net, cfg);
    const float keep = 1.0f - cfg->decay_rate;
    /* decay_rate_in > 0: separate decay rate for input synapses */
    const float keep_in = cfg->decay_rate_in > 0.0f ? 1.0f - cfg->decay_rate_in : keep;
    float *forgot = pool->forgot_w;
    for (uint32_t i = 0; i < net->n.n_total; i++) forgot[i] = 0.0f;
    for (uint32_t pre = 0; pre < net->n.n_total; pre++) {
        Synapse *out = network_out(net, pre);
        uint16_t j = 0;
        /* No j++ in the loop header: removing slot j moves the block's last
         * synapse into slot j, which must then be visited too. */
        while (j < net->s.out_count[pre]) {
            Synapse *s = &out[j];
            if (s->w > s->w_peak) s->w_peak += cfg->consolidation_rate * (s->w - s->w_peak);
            /* audit: weight changes of tracked synapses by cause (network.h) */
            const bool tracked = audit_tracks(net, pre, s->post);
            if (cfg->decay && tick - s->last_active > cfg->decay_delay) {
                float k = pre < net->n.n_input ? keep_in : keep;
                if (tracked) net->audit->decay += s->w * (1.0f - k);
                s->w *= k;
            }
            /* Input weight floor: a never-consolidated input synapse is held at
             * w_in_floor whatever lowered it (depression, decay, scaling), so
             * a pattern never seen before keeps some drive. Consolidated
             * synapses may still fall below it and go dormant (forgetting). */
            if (pre < net->n.n_input && s->w < pool->in_floor[s->post] && !pool_consolidated(pool, s)) {
                if (tracked) net->audit->floor += pool->in_floor[s->post] - s->w;
                s->w = pool->in_floor[s->post];
            }
            /* A sprouted synapse "survives" once it consolidates. */
            if (s->sprouted == 1 && pool_consolidated(pool, s)) {
                s->sprouted = 2;
                pool->sprout_survived++;
            }
            /* Exploration: a synapse that never consolidated and has stayed
             * weak (< dormant_thresh) for its whole probation period is pruned
             * for good. This is the only way never-consolidated synapses are
             * ever deleted. ("Stayed weak", not "unused": weak synapses keep
             * seeing occasional co-activity, which the learning rule answers
             * with depression, so an "unused" test almost never fired.) */
            if (s->w >= cfg->dormant_thresh) s->last_strong = tick;
            if (cfg->explore && s->w < cfg->dormant_thresh && !pool_consolidated(pool, s) &&
                tick - s->last_strong > cfg->probation_ticks) {
                pool->pruned_unused[kind_of(pool, pre)]++;
                if (s->sprouted == 1) pool->sprout_pruned++;
                if (tracked) net->audit->removed += s->w;
                network_remove_synapse(net, pre, j);
                continue;
            }

            /* Only consolidated synapses (w_peak >= pool_min_peak) take the
             * dormancy path. Never-consolidated ones stay active at their low
             * weight: they are what lets other patterns recruit this neuron. */
            if (cfg->forget_mode != 0 && s->w < cfg->dormant_thresh &&
                pool_consolidated(pool, s)) {
                if (cfg->forget_mode == 2)
                    pool_store(pool, pre, s->post, s->w_peak, tick, net->n.threshold[s->post]);
                else pool->pruned[kind_of(pool, pre)]++;
                if (tracked) net->audit->removed += s->w;
                network_remove_synapse(net, pre, j);
                continue;
            }
            /* Forgotten consolidated weight of a synapse that stays active
             * (see dormant_pool.h). Only consolidated synapses count. */
            if (pool_consolidated(pool, s) && (!cfg->protect_in_only || pre < net->n.n_input)) {
                uint32_t unused = tick - s->last_active;
                if (cfg->protect_src == 2) {
                    /* disuse: w_peak * clamp((unused - grace) / ramp, 0, 1) */
                    if (unused > cfg->protect_grace) {
                        float f = (float)(unused - cfg->protect_grace) / (float)cfg->protect_ramp;
                        forgot[s->post] += s->w_peak * (f < 1.0f ? f : 1.0f);
                    }
                } else if (s->w < s->w_peak && unused > cfg->decay_delay) {
                    /* decay: the part of w_peak lost since decay started */
                    forgot[s->post] += s->w_peak - s->w;
                }
            }
            j++;
        }
    }
    /* Dormant traces count with their full consolidated weight (input traces
     * only with protect_in_only). */
    const float *dorm = cfg->protect_in_only ? pool->dorm_w_in : pool->dorm_w;
    for (uint32_t i = 0; i < net->n.n_total; i++) forgot[i] += dorm[i];
}

/* ---- reactivation ------------------------------------------------------------ */

/* Recreates the synapse of entry i; returns true if it worked (then the entry
 * is gone from the pool). */
static bool reactivate_entry(DormantPool *pool, Network *net, const Config *cfg, int32_t i,
                             uint32_t tick) {
    /* Copy the entry and take it out of the pool first: storing a displaced
     * synapse below may evict the oldest entry, which could be this one. */
    PoolEntry e = pool->e[i];
    float w = cfg->react_scale * e.w;
    if (w < cfg->dormant_thresh) w = cfg->dormant_thresh;
    if (w > cfg->w_max) w = cfg->w_max;

    Synapse *s = NULL;
    Synapse displaced = {0};
    bool has_displaced = false;
    if (net->s.out_count[e.pre] < net->s.max_out) {
        pool_remove(pool, i);
        s = network_add_synapse(net, e.pre, e.post, w);
    } else {
        /* pre's slot block is full: replace its weakest active synapse, but
         * only if that one is weaker than the weight being restored. */
        Synapse *out = network_out(net, e.pre);
        uint16_t weakest = 0;
        for (uint16_t j = 1; j < net->s.out_count[e.pre]; j++) {
            if (out[j].w < out[weakest].w) weakest = j;
        }
        if (out[weakest].w >= w) {
            pool->react_failed++; /* trace stays in the pool and may retry */
            return false;
        }
        pool_remove(pool, i);
        displaced = out[weakest];
        has_displaced = true;
        s = &out[weakest];
        *s = (Synapse){.post = e.post, .w = w};
    }
    s->w_peak = e.w;       /* keeps its consolidated weight */
    if (audit_tracks(net, e.pre, e.post)) net->audit->react += s->w;
    s->last_active = tick; /* fresh grace period before decay */
    s->last_strong = tick; /* and before pruning */
    s->sprouted = 0;

    pool->reactivated[kind_of(pool, e.pre)]++;
    if (pool->watch && e.pre < pool->n_input && pool->watch[e.pre]) {
        pool->react_watch++;
        pool->react_watch_post[e.post]++;
    }
    /* The displaced synapse goes dormant if it had consolidated, else it is gone. */
    if (has_displaced) {
        if (pool_consolidated(pool, &displaced)) {
            pool_store(pool, e.pre, displaced.post, displaced.w_peak, tick,
                       net->n.threshold[displaced.post]);
            pool->displaced_pooled++;
        } else {
            pool->displaced_deleted++;
        }
    }
    return true;
}

/* A pre neuron counts as "active" if it spiked this tick or within ~5 ticks. */
static bool pre_active(const Neurons *n, const Config *cfg, uint32_t pre) {
    return n->spiked[pre] || n->trace[pre] >= cfg->react_trace_min;
}

/* Trigger 0: a post spike reactivates traces onto it with an active pre. */
static void trigger_post_spike(DormantPool *pool, Network *net, const Config *cfg, uint32_t tick) {
    const Neurons *n = &net->n;
    for (uint32_t k = 0; k < n->n_spikes; k++) {
        uint32_t post = n->spike_list[k];
        if (post < n->n_input) continue;
        int32_t i = pool->post_head[post];
        while (i >= 0) {
            int32_t next = pool->e[i].next_post; /* read before the entry may be removed */
            if (n->trace[pool->e[i].pre] >= cfg->react_trace_min) {
                reactivate_entry(pool, net, cfg, i, tick);
            }
            i = next;
        }
    }
}

/* Trigger 1: shadow drive (see dormant_pool.h). */
static void trigger_shadow(DormantPool *pool, Network *net, const Config *cfg, uint32_t tick,
                           bool dry) {
    const Neurons *n = &net->n;
    /* Leak, then add the dormant weights of this tick's spiking pre neurons. */
    for (uint32_t i = n->n_input; i < n->n_total; i++) pool->shadow[i] *= cfg->v_decay;
    for (uint32_t k = 0; k < n->n_spikes; k++) {
        for (int32_t i = pool->pre_head[n->spike_list[k]]; i >= 0; i = pool->e[i].next_pre) {
            pool->shadow[pool->e[i].post] += pool->e[i].w;
        }
    }
    /* Check every hidden neuron against its threshold. */
    for (uint32_t post = n->n_input; post < n->n_total; post++) {
        float s = pool->shadow[post];
        if (s <= 0.0f) continue;
        /* Reference threshold: by default the (weight-averaged) threshold the
         * neuron had when its traces went dormant, so homeostatic lowering of
         * the current threshold cannot make noise reactivate them. */
        float ref = n->threshold[post];
        if (cfg->shadow_ref == 1 && pool->dorm_w[post] > 0.0f) ref = pool->dorm_wthr[post] / pool->dorm_w[post];
        float ratio = s / ref;
        if (ratio > pool->shadow_peak[post]) pool->shadow_peak[post] = ratio;
        if (dry || ratio < cfg->shadow_frac) continue;
        int32_t i = pool->post_head[post];
        while (i >= 0) {
            int32_t next = pool->e[i].next_post;
            if (pre_active(n, cfg, pool->e[i].pre)) reactivate_entry(pool, net, cfg, i, tick);
            i = next;
        }
        pool->shadow[post] = 0.0f;
    }
}

void memory_reactivate(DormantPool *pool, Network *net, const Config *cfg, uint32_t tick,
                       bool dry) {
    if (cfg->forget_mode != 2 || pool->count == 0) return;
    if (cfg->react_trigger == 0) { if (!dry) trigger_post_spike(pool, net, cfg, tick); }
    else trigger_shadow(pool, net, cfg, tick, dry);
}

bool pool_has(const DormantPool *pool, uint32_t pre, uint32_t post) {
    for (int32_t i = pool->pre_head[pre]; i >= 0; i = pool->e[i].next_pre) {
        if (pool->e[i].post == post) return true;
    }
    return false;
}
