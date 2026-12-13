/*
 * Jarhead – representation test: LIF simulation + energy budget + learning
 * + homeostasis, with n_patterns random patterns presented in turn
 * (A, B, C, D, A, ...). Each presentation is present_ticks of pattern input
 * followed by gap_ticks of noise only. experiment.c measures whether each
 * pattern gets its own stable set of responding neurons.
 */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "config.h"
#include "csv_log.h"
#include "dormant_pool.h"
#include "exploration.h"
#include "experiment.h"
#include "homeostasis.h"
#include "learning.h"
#include "network.h"
#include "rng.h"

/* RNG streams: independent random sequences derived from the same seed. */
enum { STREAM_WIRING = 1, STREAM_INPUT = 2, STREAM_EXPLORE = 3 };

/*
 * Prints how the weights of one synapse group are distributed:
 * mean, and the fraction near 0, in the middle, and near w_max ("saturated").
 * recurrent = true: hidden->hidden synapses, false: input->hidden.
 */
static void print_weight_distribution(Network *net, const Config *cfg, bool recurrent,
                                      const char *label) {
    const float eps = 0.01f * cfg->w_max; /* "near" = within 1% of the bound */
    uint32_t low = 0, mid = 0, high = 0;
    double sum = 0;
    uint32_t first = recurrent ? net->n.n_input : 0;
    uint32_t last = recurrent ? net->n.n_total : net->n.n_input;
    for (uint32_t pre = first; pre < last; pre++) {
        const Synapse *out = network_out(net, pre);
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            float w = out[j].w;
            sum += w;
            if (w <= eps) low++;
            else if (w >= cfg->w_max - eps) high++;
            else mid++;
        }
    }
    uint32_t total = low + mid + high;
    if (total == 0) { printf("  %s weights: none\n", label); return; }
    printf("  %s weights: mean %.3f | near 0: %.1f%%  middle: %.1f%%  near w_max: %.1f%%\n",
           label, sum / total, 100.0 * low / total, 100.0 * mid / total, 100.0 * high / total);
}

/*
 * Pattern A's memory in the input synapses: active synapses from A's inputs
 * that are strong (w >= w_max/2) or weak but alive, and dormant traces from
 * A's inputs. 'presentations' says when this was taken.
 */
/* Synapses from the inputs of one pattern (mask of n_input bytes): how many
 * exist, their mean weight, how many are strong (>= w_max / 2), and onto how
 * many distinct hidden neurons they reach with weight >= w_max / 2. */
static void print_input_weights(const Network *net, const Config *cfg, const uint8_t *mask,
                                const char *label) {
    uint32_t n = 0, strong = 0, targets = 0;
    double sum = 0;
    uint8_t *hit = calloc(net->n.n_total, 1);
    if (!hit) return;
    for (uint32_t pre = 0; pre < net->n.n_input; pre++) {
        if (!mask[pre]) continue;
        const Synapse *out = &net->s.syn[(size_t)pre * net->s.max_out];
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            n++;
            sum += out[j].w;
            if (out[j].w >= 0.5f * cfg->w_max) {
                strong++;
                if (!hit[out[j].post]) { hit[out[j].post] = 1; targets++; }
            }
        }
    }
    printf("    %s input synapses: %" PRIu32 ", mean weight %.3f, strong %" PRIu32
           " (onto %" PRIu32 " hidden neurons)\n", label, n, n ? sum / n : 0.0, strong, targets);
    free(hit);
}

static void print_pattern_memory(Network *net, const DormantPool *pool, const Config *cfg,
                                 const uint8_t *patterns, uint32_t presentations) {
    /* patterns: n_patterns rows; row 0 = A. An A input is "unique" if no
     * other pattern uses it, "shared" otherwise (pattern_overlap > 0). */
    uint32_t n_in = net->n.n_input;
    uint32_t strong[2] = {0}, total[2] = {0}, consolidated = 0;
    uint8_t *unique = calloc(n_in, 1);
    if (!unique) return;
    for (uint32_t i = 0; i < n_in; i++) {
        if (!patterns[i]) continue;
        unique[i] = 1;
        for (uint32_t p = 1; p < cfg->n_patterns; p++) if (patterns[(size_t)p * n_in + i]) unique[i] = 0;
    }
    for (uint32_t pre = 0; pre < n_in; pre++) {
        if (!patterns[pre]) continue;
        int u = unique[pre] ? 0 : 1; /* 0 = unique, 1 = shared */
        const Synapse *out = network_out(net, pre);
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            total[u]++;
            if (out[j].w >= 0.5f * cfg->w_max) strong[u]++;
            if (pool_consolidated(pool, &out[j])) consolidated++;
        }
    }
    printf("  [after %" PRIu32 " presentations] A input synapses: unique inputs strong %" PRIu32
           "/%" PRIu32 " dormant %" PRIu32 " | shared inputs strong %" PRIu32 "/%" PRIu32
           " | consolidated %" PRIu32 "\n",
           presentations, strong[0], total[0], pool_count_from_pattern(pool, unique),
           strong[1], total[1], consolidated);
    free(unique);
}

/* Cumulative exploration counters (sprouting and pruning, exploration.h). */
static void print_explore_counts(const DormantPool *pool, const char *label) {
    printf("%s: sprouted %" PRIu64 ", survived %" PRIu64 ", sprouted pruned %" PRIu64
           ", all pruned unused (input %" PRIu64 ", recurrent %" PRIu64 "), failed tries %" PRIu64 "\n",
           label, pool->sprouted, pool->sprout_survived, pool->sprout_pruned,
           pool->pruned_unused[0], pool->pruned_unused[1], pool->sprout_failed);
}

/* The per-neuron weight that drives the reserved-neuron protection in
 * homeostasis: dormant weight (protect_src 0) or forgotten consolidated
 * weight (protect_src 1 or 2, see dormant_pool.h). */
static const float *protection_weight(const DormantPool *pool, const Config *cfg) {
    if (cfg->protect_src >= 1) return pool->forgot_w;
    return cfg->protect_in_only ? pool->dorm_w_in : pool->dorm_w;
}

/* Capacity of the reserved-neuron protection: hidden neurons with no
 * protection weight at all (fully recruitable) and with protection weight
 * >= protect_w (threshold lowering slowed at least 2x). */
static void count_protection(const DormantPool *pool, const Network *net, const Config *cfg,
                             uint32_t *unprotected, uint32_t *protected_n) {
    const float *pw = protection_weight(pool, cfg);
    *unprotected = *protected_n = 0;
    for (uint32_t i = net->n.n_input; i < net->n.n_total; i++) {
        if (pw[i] <= 0.0f) (*unprotected)++;
        else if (cfg->protect_w > 0.0f && pw[i] >= cfg->protect_w) (*protected_n)++;
    }
}

/* Marks the "free" hidden neurons at the end of phase 1: those not selective
 * for any pattern (no preferred pattern with SI > 0.5 in the last closed
 * assembly window; with input noise almost every neuron fires a little for
 * every pattern, so "no spike at all" would find none). */
static uint32_t mark_free_neurons(const Experiment *ex, uint8_t *free_mask) {
    uint32_t n_free = 0;
    for (uint32_t h = 0; h < ex->n_hidden; h++) {
        free_mask[h] = !(ex->pref[h] >= 0 && ex->si[h] > 0.5f);
        n_free += free_mask[h];
    }
    printf("    free hidden neurons (not selective for A, C or D): %" PRIu32 "\n", n_free);
    return n_free;
}

/* Splits B's latest response (its last phase-2 presentation) into the share
 * of its spikes coming from A's original assembly, from the free neurons of
 * mark_free_neurons, and from neurons that are forgetting (protection weight
 * >= 10% of protect_w). The shares stay -1 if B evoked no spikes. */
static void b_landing(const Experiment *ex, const Network *net, const Config *cfg,
                      const float *prot_w, const uint8_t *free_mask, AbaDiag *d) {
    uint32_t nh = ex->n_hidden;
    const uint32_t *b = &ex->last_count[nh]; /* row 1 = B */
    double total = 0, from_a = 0, from_free = 0, from_prot = 0;
    for (uint32_t h = 0; h < nh; h++) {
        if (!b[h]) continue;
        total += b[h];
        if (ex->orig_a[h]) from_a += b[h];
        if (free_mask[h]) from_free += b[h];
        if (cfg->protect_w > 0.0f && prot_w[net->n.n_input + h] >= 0.1f * cfg->protect_w)
            from_prot += b[h];
    }
    if (total > 0) {
        d->b_from_a = from_a / total;
        d->b_from_free = from_free / total;
        d->b_from_prot = from_prot / total;
    }
    printf("    B's last response: %.0f spikes; from A's assembly %.0f%%, from free neurons %.0f%%,"
           " from forgetting neurons %.0f%%\n", total, 100 * d->b_from_a, 100 * d->b_from_free,
           100 * d->b_from_prot);
}

/* Total current weight of the synapses tracked by the weight audit. */
static double tracked_weight(const Network *net) {
    double sum = 0;
    for (uint32_t pre = 0; pre < net->n.n_input; pre++) {
        const Synapse *out = &net->s.syn[(size_t)pre * net->s.max_out];
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++)
            if (audit_tracks(net, pre, out[j].post)) sum += out[j].w;
    }
    return sum;
}

/* Mean of a per-neuron value over the hidden neurons marked in set[]
 * (indexed by hidden id); -1 if the set is empty. */
static double mean_over_set(const float *value, const uint8_t *set, uint32_t n_input,
                            uint32_t n_hidden) {
    double sum = 0;
    uint32_t n = 0;
    for (uint32_t h = 0; h < n_hidden; h++) {
        if (!set[h]) continue;
        sum += value[n_input + h];
        n++;
    }
    return n ? sum / n : -1.0;
}

/* Mean threshold of the hidden neurons marked in set[] (indexed by hidden id). */
static double mean_threshold_of(const Network *net, const uint8_t *set, uint32_t n_hidden) {
    double sum = 0;
    uint32_t n = 0;
    for (uint32_t h = 0; h < n_hidden; h++) {
        if (!set[h]) continue;
        sum += net->n.threshold[net->n.n_input + h];
        n++;
    }
    return n ? sum / n : 0.0;
}

/*
 * How A's original assembly (selective A neurons before the window) took
 * part in the presentation that just ended: fraction of them that fired and
 * their share of all hidden spikes. Also, over all neurons that had at least
 * one A trace reactivated so far: how many there are and what fraction fired.
 * Uses ex->last_eval_count = counts of the A presentation just evaluated.
 */
typedef struct {
    uint32_t n_orig, orig_fired, n_react, react_fired;
    double   orig_share;
} AssemblyUse;

static AssemblyUse assembly_use(const Experiment *ex, const DormantPool *pool,
                                const Network *net) {
    AssemblyUse u = {0};
    const uint32_t *count = ex->last_eval_count; /* the A presentation just evaluated */
    uint64_t all = 0, orig = 0;
    for (uint32_t h = 0; h < ex->n_hidden; h++) {
        all += count[h];
        if (ex->orig_a[h]) {
            u.n_orig++;
            u.orig_fired += count[h] > 0;
            orig += count[h];
        }
        if (pool->react_watch_post[net->n.n_input + h] > 0) {
            u.n_react++;
            u.react_fired += count[h] > 0;
        }
    }
    u.orig_share = all ? (double)orig / all : 0.0;
    return u;
}

/* Diagnostics of the frozen probe at the end of the withhold window. */
static void print_probe(const Experiment *ex, const DormantPool *pool, const Network *net,
                        const Config *cfg, const PresentationResult *r, double thr_at_start,
                        uint64_t react_a_withhold) {
    AssemblyUse u = assembly_use(ex, pool, net);
    double peak_sum = 0;
    uint32_t above = 0, with_traces = 0;
    for (uint32_t h = 0; h < ex->n_hidden; h++) {
        if (!ex->orig_a[h]) continue;
        uint32_t id = net->n.n_input + h;
        peak_sum += pool->shadow_peak[id];
        above += pool->shadow_peak[id] >= cfg->shadow_frac;
        with_traces += pool->post_head[id] >= 0;
    }
    printf("    probe: cos_ref %.2f (A's original assembly = 1), recognized %d\n",
           r->cos_ref, r->recognized_cos);
    printf("    original A neurons: %" PRIu32 "; fired in probe: %" PRIu32 "; share of spikes %.2f\n",
           u.n_orig, u.orig_fired, u.orig_share);
    printf("    their threshold: %.3f at withhold start -> %.3f now\n", thr_at_start,
           mean_threshold_of(net, ex->orig_a, ex->n_hidden));
    printf("    shadow drive / threshold (peak during probe): mean %.2f; >= shadow_frac (%.2f): "
           "%" PRIu32 " of %" PRIu32 " (%" PRIu32 " have dormant traces)\n",
           u.n_orig ? peak_sum / u.n_orig : 0.0, (double)cfg->shadow_frac, above, u.n_orig,
           with_traces);
    printf("    A-trace reactivations during withhold: %" PRIu64 "\n", react_a_withhold);
}

/* One line per A presentation after the window. */
static void print_return_line(const Experiment *ex, const DormantPool *pool, const Network *net,
                              const PresentationResult *r, uint64_t react_a_return) {
    AssemblyUse u = assembly_use(ex, pool, net);
    printf("    #%-4" PRIu32 " cos_ref %.2f  orig fired %3" PRIu32 "/%-3" PRIu32
           " (share %.2f)  A reactivations since return %4" PRIu64
           "  neurons w/ A reactivations %3" PRIu32 ", fired %3" PRIu32 "\n",
           r->index, r->cos_ref, u.orig_fired, u.n_orig, u.orig_share, react_a_return,
           u.n_react, u.react_fired);
}

/* Pool state for the continual-learning log (experiment.h ClPool). unique
 * holds one input mask per returned pattern (its inputs no other pattern
 * has), so their traces can be counted without the shared inputs. */
static ClPool pool_snapshot(const DormantPool *pool, const Experiment *ex, const uint8_t *unique,
                            uint32_t tick) {
    ClPool s = {.set = true, .count = pool->count};
    s.dormant = pool->went_dormant[0] + pool->went_dormant[1];
    s.evicted = pool->evicted[0] + pool->evicted[1];
    s.deleted = pool->pruned[0] + pool->pruned[1];
    s.reactivated = pool->reactivated[0] + pool->reactivated[1];
    for (uint32_t j = 0; j < ex->n_ret; j++)
        s.traces[j] = pool_count_from_pattern(pool, &unique[(size_t)j * ex->n_input]);
    if (pool->age_head >= 0) s.oldest_age = tick - pool->e[pool->age_head].tick_in; /* age_head = oldest */
    return s;
}

int main(int argc, char **argv) {
    Config cfg = config_defaults();
    int parsed = config_parse_args(&cfg, argc, argv);
    if (parsed > 0) return 0;
    /* Continual learning: A, B, C, D plus cl_new new patterns. Set before
     * validation, which checks that all patterns fit into the input layer. */
    if (parsed == 0 && cfg.protocol == 2) cfg.n_patterns = 4 + cfg.cl_new;
    if (parsed < 0 || !config_validate(&cfg, stderr)) return 1;
    {
        uint32_t tmp[CL_MAX_RETURN];
        if (cfg.protocol == 2 && experiment_parse_return(cfg.cl_return, cfg.cl_new, tmp) < 0) {
            fprintf(stderr, "config error: cl_return must list at most %d distinct patterns out of "
                            "A, B, E .. (the new ones), e.g. AHM\n", CL_MAX_RETURN);
            return 1;
        }
    }
    if (cfg.protocol >= 1) {
        /* A/B/A: the phases define the withhold window (= phase 2, ending with
         * the frozen probe) and the run length. Set here, before the CSV
         * headers are written, so they document the effective values. */
        cfg.withhold_from = cfg.p1_presentations;
        cfg.withhold_to = cfg.p1_presentations + cfg.p2_presentations;
        /* Extra frozen control probes in phase 2 (F, optionally unique-only A/F;
         * experiment.h), so B, C and D are shown as often as without them. */
        cfg.withhold_to += experiment_ctrl_probes(&cfg);
        cfg.n_ticks = (cfg.withhold_to + cfg.p3_presentations + experiment_cl_length(&cfg)) *
                      (cfg.present_ticks + cfg.gap_ticks);
    }
    /* Auto target rate (target_rate = 0): a fixed fraction of the highest rate
     * the energy budget allows, so it scales with k and n_hidden. Resolved
     * here, before the CSV headers are written, so they show the value used. */
    if (cfg.target_rate <= 0.0f) {
        if (cfg.k_winners == 0) {
            fprintf(stderr, "error: target_rate 0 (auto) needs an energy budget (k_winners > 0)\n");
            return 1;
        }
        double limit = (double)cfg.k_winners / cfg.n_hidden * cfg.present_ticks /
                       (cfg.present_ticks + cfg.gap_ticks);
        cfg.target_rate = (float)(cfg.target_frac * limit);
    }

    Rng rng_wiring, rng_input;
    rng_seed(&rng_wiring, cfg.seed, STREAM_WIRING);
    rng_seed(&rng_input, cfg.seed, STREAM_INPUT);
    Rng rng_explore; /* own stream: switching exploration on/off leaves input and wiring unchanged */
    rng_seed(&rng_explore, cfg.seed, STREAM_EXPLORE);

    Network net;
    if (!network_init(&net, &cfg, &rng_wiring)) {
        fprintf(stderr, "error: out of memory building network\n");
        return 1;
    }
    /* Highest average rate the energy budget allows: k spikes per tick, only
     * while a pattern is on. A target above it keeps every neuron "hungry". */
    if (cfg.k_winners > 0 && cfg.homeostasis) {
        double max_rate = (double)cfg.k_winners / cfg.n_hidden * cfg.present_ticks /
                          (cfg.present_ticks + cfg.gap_ticks);
        if (cfg.target_rate >= max_rate) {
            fprintf(stderr, "warning: target_rate %.4f >= budget limit %.4f; thresholds will "
                            "keep sinking\n", (double)cfg.target_rate, max_rate);
        }
    }

    Experiment ex;
    Homeostasis homeo;
    DormantPool pool;
    InputIdf idf;
    if (!experiment_init(&ex, &cfg, &rng_wiring) || !homeostasis_init(&homeo, &net, &cfg) ||
        !pool_init(&pool, &cfg, net.n.n_total, net.n.n_input) || !idf_init(&idf, net.n.n_input)) {
        fprintf(stderr, "error: out of memory\n");
        return 1;
    }
    CsvLog log;
    if (!csv_open(&log, &cfg)) return 1;

    /* Counters for the end-of-run summary. */
    uint64_t hidden_spikes_on = 0, hidden_spikes_off = 0;
    uint32_t ticks_on = 0, ticks_off = 0;

    /* Withhold diagnostics: count reactivations of A's traces per phase. */
    pool_watch(&pool, ex.patterns); /* row 0 of patterns = pattern A */
    uint64_t react_a_at_start = 0, react_a_at_probe = 0;
    uint32_t unprot_at_probe = 0, prot_at_probe = 0;
    double thr_orig_at_start = 0;
    /* Where does B land? free_at_start marks hidden neurons that fired for
     * none of A, C, D in their last phase-1 presentation. At the probe, B's
     * last phase-2 response is split into the share of its spikes from A's
     * original assembly, from those free neurons and from neurons that are
     * forgetting (protection weight >= 10% of protect_w); the groups overlap. */
    uint8_t *free_at_start = calloc(cfg.n_hidden, 1);
    if (!free_at_start) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    /* Diagnostics for the RESULT line (experiment.h AbaDiag). */
    AbaDiag diag = {.b_from_a = -1.0, .b_from_free = -1.0, .b_from_prot = -1.0};
    uint32_t n_b_phase2 = 0; /* B presentations in phase 2 (for the per-presentation means) */
    /* Weight audit (network.h): A's input synapses onto A's original
     * neurons, switched on for phase 2 (A/B/A only). */
    uint8_t *audit_post = calloc(net.n.n_total, 1);
    if (!audit_post) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    WeightAudit audit = {.pre_mask = ex.patterns, .post_mask = audit_post}; /* row 0 = A */
    if (cfg.protocol >= 1) net.audit = &audit;
    const uint32_t period = cfg.present_ticks + cfg.gap_ticks;

    /* Continual learning: unique-input mask per returned pattern (pool_snapshot). */
    uint8_t *ret_unique = calloc((size_t)CL_MAX_RETURN * cfg.n_input, 1);
    if (!ret_unique) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }
    for (uint32_t j = 0; j < ex.n_ret; j++) {
        for (uint32_t i = 0; i < cfg.n_input; i++) {
            bool only = ex.patterns[(size_t)ex.ret[j] * cfg.n_input + i];
            for (uint32_t q = 0; q < cfg.n_patterns && only; q++)
                if (q != ex.ret[j] && ex.patterns[(size_t)q * cfg.n_input + i]) only = false;
            ret_unique[(size_t)j * cfg.n_input + i] = only;
        }
    }

    for (uint32_t tick = 0; tick < cfg.n_ticks; tick++) {
        uint32_t pattern;
        bool input_on;
        const uint8_t *input = experiment_input(&ex, &cfg, tick, &pattern, &input_on);
        bool probe = experiment_is_probe(&ex, &cfg, tick);
        if (probe && tick % period == 0) pool_reset_shadow_peak(&pool, net.n.n_total);

        network_step(&net, &cfg, input, &rng_input, tick);
        idf_observe(&idf, &net, &cfg, input_on); /* input frequencies for IDF weighting */
        if (!probe) {
            learning_stdp(&net, &cfg, tick, protection_weight(&pool, &cfg),
                          cfg.idf_ref > 0.0f ? idf.freq : NULL);
            memory_reactivate(&pool, &net, &cfg, tick, false);
            homeostasis_step(&homeo, &net, &cfg, tick, protection_weight(&pool, &cfg));
            memory_maintenance(&pool, &net, &cfg, tick);
            explore_step(&pool, &net, &cfg, &rng_explore, tick);
        } else {
            /* Frozen test: no plasticity at all; the shadow drive is only
             * measured (dry run), nothing is reactivated. */
            memory_reactivate(&pool, &net, &cfg, tick, true);
        }

        const PresentationResult *r = experiment_observe(&ex, &cfg, &net, tick);
        if (r) {
            /* Diagnostics for the A/B collision: mean threshold and mean
             * protection weight of A's original assembly (fixed once the
             * withhold window starts). Added to a copy, since r is const. */
            PresentationResult row = *r;
            row.thr_a = row.prot_a = -1.0;
            if (ex.has_ref_a) {
                row.thr_a = mean_over_set(net.n.threshold, ex.orig_a, net.n.n_input, cfg.n_hidden);
                row.prot_a = mean_over_set(protection_weight(&pool, &cfg), ex.orig_a, net.n.n_input,
                                           cfg.n_hidden);
            }
            csv_write_presentation(&log, &row);
            /* Continual learning: pool state at the start of every phase (Z1). */
            if (ex.cl_role && ex.cl_role[r->index] == CL_Z1)
                ex.cl[ex.cl_phase[r->index]].pool = pool_snapshot(&pool, &ex, ret_unique, tick);
            if (cfg.withhold_to > 0) {
                if (r->index + 1 == cfg.withhold_from) {
                    printf("  --- withhold starts\n");
                    print_explore_counts(&pool, "    exploration so far");
                    print_pattern_memory(&net, &pool, &cfg, ex.patterns, r->index + 1);
                    print_input_weights(&net, &cfg, ex.patterns, "A");
                    print_input_weights(&net, &cfg, ex.patterns + cfg.n_input, "B");
                    react_a_at_start = pool.react_watch;
                    thr_orig_at_start = mean_threshold_of(&net, ex.orig_a, cfg.n_hidden);
                    diag.n_free = mark_free_neurons(&ex, free_at_start);
                    for (uint32_t h = 0; h < cfg.n_hidden; h++) audit_post[cfg.n_input + h] = ex.orig_a[h];
                    audit.on = true;
                    diag.aud_w0 = tracked_weight(&net);
                }
                if (r->index == ex.probe_index) { /* the A/B/A probe (not continual probes) */
                    printf("  --- end of withhold, frozen probe of A\n");
                    print_explore_counts(&pool, "    exploration so far");
                    print_pattern_memory(&net, &pool, &cfg, ex.patterns, r->index + 1);
                    print_input_weights(&net, &cfg, ex.patterns, "A");
                    print_input_weights(&net, &cfg, ex.patterns + cfg.n_input, "B");
                    react_a_at_probe = pool.react_watch;
                    count_protection(&pool, &net, &cfg, &unprot_at_probe, &prot_at_probe);
                    b_landing(&ex, &net, &cfg, protection_weight(&pool, &cfg), free_at_start, &diag);
                    diag.aud_w1 = tracked_weight(&net);
                    audit.on = false;
                    diag.aud_ltp = audit.ltp;
                    diag.aud_ltd = audit.ltd;
                    diag.aud_decay = audit.decay;
                    diag.aud_scale = audit.scale;
                    diag.aud_floor = audit.floor;
                    diag.aud_removed = audit.removed;
                    diag.aud_react = audit.react;
                    if (n_b_phase2) {
                        diag.a_spikes_b /= n_b_phase2;
                        diag.a_frac_b /= n_b_phase2;
                    }
                    printf("    A's original neurons in phase 2, per B presentation: %.1f spikes,"
                           " %.0f%% of them fired\n", diag.a_spikes_b, 100 * diag.a_frac_b);
                    printf("    A-input weight onto them: %.2f -> %.2f; LTP +%.2f, LTD -%.2f,"
                           " decay -%.2f, scaling -%.2f, floor +%.2f, left when removed %.2f,"
                           " reactivated +%.2f\n", diag.aud_w0, diag.aud_w1, audit.ltp, audit.ltd,
                           audit.decay, audit.scale, audit.floor, audit.removed, audit.react);
                    printf("    capacity: %" PRIu32 " hidden neurons unprotected (no %s weight), %" PRIu32
                           " strongly protected (that weight >= protect_w)\n", unprot_at_probe,
                           cfg.protect_src >= 1 ? "forgotten" : "dormant", prot_at_probe);
                    print_probe(&ex, &pool, &net, &cfg, r, thr_orig_at_start,
                                react_a_at_probe - react_a_at_start);
                    printf("  --- return phase (A presentations)\n");
                }
                /* A's original neurons firing for B in phase 2 */
                if (r->pattern == 1 && r->index >= cfg.withhold_from && r->index < cfg.withhold_to) {
                    uint32_t n_a = 0, fired = 0, spikes = 0;
                    for (uint32_t h = 0; h < cfg.n_hidden; h++) {
                        if (!ex.orig_a[h]) continue;
                        n_a++;
                        spikes += ex.last_eval_count[h];
                        fired += ex.last_eval_count[h] > 0;
                    }
                    diag.a_spikes_b += spikes;
                    if (n_a) diag.a_frac_b += (double)fired / n_a;
                    n_b_phase2++;
                }
                if (r->pattern == 0 && r->index >= cfg.withhold_to && r->index < ex.cl_from) {
                    print_return_line(&ex, &pool, &net, r, pool.react_watch - react_a_at_probe);
                }
            }
        }

        NetStats st = network_stats(&net, &cfg);
        st.dormant_synapses = pool.count;
        st.went_dormant = (uint32_t)(pool.went_dormant[0] + pool.went_dormant[1]);
        st.pruned = (uint32_t)(pool.pruned[0] + pool.pruned[1]);
        st.evicted = (uint32_t)(pool.evicted[0] + pool.evicted[1]);
        st.reactivations = (uint32_t)(pool.reactivated[0] + pool.reactivated[1]);
        st.sprouted = (uint32_t)pool.sprouted;
        st.sprout_survived = (uint32_t)pool.sprout_survived;
        st.pruned_unused = (uint32_t)(pool.pruned_unused[0] + pool.pruned_unused[1]);
        count_protection(&pool, &net, &cfg, &st.unprotected, &st.protected_n);
        csv_write_tick(&log, tick, input_on, pattern, &st);
        csv_write_raster(&log, tick, &net);
        if (input_on) { hidden_spikes_on += st.hidden_spikes; ticks_on++; }
        else          { hidden_spikes_off += st.hidden_spikes; ticks_off++; }
    }
    csv_close(&log);
    ex.pool_end = pool_snapshot(&pool, &ex, ret_unique, cfg.n_ticks);
    free(ret_unique);

    /* ---- summary ---- */
    NetStats st = network_stats(&net, &cfg);
    printf("Jarhead  seed=%" PRIu64 "  ticks=%" PRIu32 "\n", cfg.seed, cfg.n_ticks);
    printf("  neurons: %" PRIu32 " input + %" PRIu32 " hidden, synapses: %" PRIu32 " active\n",
           cfg.n_input, cfg.n_hidden, st.active_synapses);
    printf("  hidden rate, pattern on: %.4f, in gaps: %.4f spikes/neuron/tick\n",
           ticks_on ? (double)hidden_spikes_on / ((double)ticks_on * cfg.n_hidden) : 0.0,
           ticks_off ? (double)hidden_spikes_off / ((double)ticks_off * cfg.n_hidden) : 0.0);
    printf("  thresholds at end: mean %.3f, sd %.3f, min %.3f, max %.3f (%" PRIu32 " homeostasis updates)\n",
           (double)st.mean_threshold, (double)st.sd_threshold, (double)st.min_threshold,
           (double)st.max_threshold, homeo.updates);
    print_weight_distribution(&net, &cfg, false, "input->hidden");
    print_weight_distribution(&net, &cfg, true, "hidden->hidden");
    static const char *mode_name[] = {"keep", "delete", "pool"};
    printf("  memory (forget_mode=%s, decay=%" PRIu32 "): active %" PRIu32 " (input %" PRIu32
           ", recurrent %" PRIu32 "), dormant %" PRIu32 "/%" PRIu32 "\n",
           mode_name[cfg.forget_mode], cfg.decay, st.active_synapses, st.active_in, st.active_rec,
           pool.count, cfg.pool_capacity);
    printf("    input:     went dormant %" PRIu64 ", deleted %" PRIu64 ", evicted %" PRIu64
           ", reactivated %" PRIu64 "\n", pool.went_dormant[0], pool.pruned[0], pool.evicted[0],
           pool.reactivated[0]);
    printf("    recurrent: went dormant %" PRIu64 ", deleted %" PRIu64 ", evicted %" PRIu64
           ", reactivated %" PRIu64 "\n", pool.went_dormant[1], pool.pruned[1], pool.evicted[1],
           pool.reactivated[1]);
    printf("    full slot blocks at reactivation: weakest replaced %" PRIu64 " (-> pool %" PRIu64
           ", deleted %" PRIu64 "), blocked %" PRIu64 "\n", pool.displaced_pooled + pool.displaced_deleted,
           pool.displaced_pooled, pool.displaced_deleted, pool.react_failed);
    print_explore_counts(&pool, "  exploration (whole run)");
    if (cfg.withhold_to > 0) print_pattern_memory(&net, &pool, &cfg, ex.patterns, ex.n_results);
    experiment_print_summary(&ex, &net, &cfg);
    if (cfg.protocol >= 1) {
        experiment_print_aba(&ex, &cfg, react_a_at_probe - react_a_at_start, unprot_at_probe,
                             prot_at_probe, &diag);
        if (cfg.protocol == 2) experiment_print_continual(&ex, &cfg);
    }
    printf("  output: %s/%s_ticks.csv, _presentations.csv%s\n", cfg.out_dir, cfg.run_name,
           cfg.log_raster ? ", _raster.csv" : "");

    free(free_at_start);
    free(audit_post);
    experiment_free(&ex);
    pool_free(&pool);
    idf_free(&idf);
    homeostasis_free(&homeo);
    network_free(&net);
    return 0;
}
