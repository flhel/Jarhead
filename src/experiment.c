#include "experiment.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* ---- helpers ------------------------------------------------------------- */

/* Shuffles a[0..n-1] in place (Fisher-Yates). */
static void shuffle(uint32_t *a, uint32_t n, Rng *rng) {
    for (uint32_t i = n; i > 1; i--) {
        uint32_t j = rng_below(rng, i);
        uint32_t tmp = a[i - 1]; a[i - 1] = a[j]; a[j] = tmp;
    }
}

/* Builds n_patterns patterns of K active inputs each: S inputs shared by all
 * patterns plus K - S unique ones per pattern (see experiment.h). The input
 * indices are shuffled first, so which inputs are used is random.
 * config_validate() has already checked that everything fits. */
static bool make_patterns(Experiment *ex, const Config *cfg, Rng *rng) {
    uint32_t n = ex->n_input;
    uint32_t K = (uint32_t)(cfg->pattern_density * (float)n + 0.5f);
    uint32_t S = (uint32_t)(cfg->pattern_overlap * (float)K + 0.5f);
    uint32_t *idx = malloc(n * sizeof *idx);
    if (!idx) return false;
    for (uint32_t i = 0; i < n; i++) idx[i] = i;
    shuffle(idx, n, rng);

    uint32_t next = S; /* idx[0..S-1] are the shared inputs */
    for (uint32_t p = 0; p < ex->n_patterns; p++) {
        uint8_t *row = &ex->patterns[(size_t)p * n];
        for (uint32_t i = 0; i < S; i++) row[idx[i]] = 1;
        for (uint32_t i = 0; i < K - S; i++) row[idx[next++]] = 1;
    }
    /* Control patterns (rows n_patterns + kind, see experiment.h), only if used.
     * F: same shared inputs, next unused unique inputs (they fit:
     * experiment_novel_fits). A and F unique-only: their unique inputs alone. */
    uint8_t *row_f = &ex->patterns[(size_t)(ex->n_patterns + CTRL_F) * n];
    if (ex->ctrl_idx[CTRL_F][0] != UINT32_MAX) {
        for (uint32_t i = 0; i < S; i++) row_f[idx[i]] = 1;
        for (uint32_t i = 0; i < K - S; i++) row_f[idx[next++]] = 1;
    }
    if (ex->ctrl_idx[CTRL_AU][0] != UINT32_MAX) {
        uint8_t *row_au = &ex->patterns[(size_t)(ex->n_patterns + CTRL_AU) * n];
        uint8_t *row_fu = &ex->patterns[(size_t)(ex->n_patterns + CTRL_FU) * n];
        for (uint32_t i = 0; i < n; i++) {
            row_au[i] = ex->patterns[i]; /* row 0 = A */
            row_fu[i] = row_f[i];
        }
        for (uint32_t i = 0; i < S; i++) row_au[idx[i]] = row_fu[idx[i]] = 0; /* drop shared */
    }
    free(idx);
    return true;
}

/* Marks in set[] (0/1) the 'top' entries with the highest counts[]
 * (ties: lower index). Entries with count 0 are never picked. Repeated
 * maximum search: top * n is tiny here. */
static void top_set(const uint32_t *counts, uint32_t n, uint32_t top, uint8_t *set) {
    for (uint32_t i = 0; i < n; i++) set[i] = 0;
    for (uint32_t t = 0; t < top; t++) {
        uint32_t best = UINT32_MAX, best_count = 0;
        for (uint32_t i = 0; i < n; i++) {
            if (!set[i] && counts[i] > best_count) { best = i; best_count = counts[i]; }
        }
        if (best == UINT32_MAX) break;
        set[best] = 1;
    }
}

/* Jaccard similarity |A and B| / |A or B| of two 0/1 sets (1 if both empty). */
static double jaccard(const uint8_t *a, const uint8_t *b, uint32_t n) {
    uint32_t both = 0, either = 0;
    for (uint32_t i = 0; i < n; i++) { both += a[i] && b[i]; either += a[i] || b[i]; }
    return either ? (double)both / either : 1.0;
}

/* Cosine similarity of two count vectors (1 = same shape, 0 = no common neurons). */
static double cosine(const uint32_t *a, const uint32_t *b, uint32_t n) {
    double ab = 0, aa = 0, bb = 0;
    for (uint32_t i = 0; i < n; i++) {
        ab += (double)a[i] * b[i];
        aa += (double)a[i] * a[i];
        bb += (double)b[i] * b[i];
    }
    return (aa > 0 && bb > 0) ? ab / sqrt(aa * bb) : 0.0;
}

/* ---- setup ----------------------------------------------------------------- */

bool experiment_novel_fits(const Config *cfg) {
    if (cfg->protocol == 0 || !cfg->novel_probe) return false;
    uint32_t K = (uint32_t)(cfg->pattern_density * (float)cfg->n_input + 0.5f);
    uint32_t S = (uint32_t)(cfg->pattern_overlap * (float)K + 0.5f);
    return (uint64_t)S + (uint64_t)(cfg->n_patterns + 1) * (K - S) <= cfg->n_input;
}

uint32_t experiment_ctrl_probes(const Config *cfg) {
    if (!cfg->probe || !experiment_novel_fits(cfg)) return 0;
    return cfg->probe_unique ? 6u : 2u;
}

/* Patterns shown in the body of continual phase k (protocol 2). */
static uint32_t cl_body_patterns(const Config *cfg, uint32_t k, uint32_t *out) {
    uint32_t n = 0;
    if (cfg->cl_schedule == 0) {
        out[n++] = 4 + k; out[n++] = 2; out[n++] = 3;   /* new + C, D */
    } else {
        for (uint32_t p = 0; p <= 4 + k; p++) out[n++] = p; /* all learned + new */
    }
    return n;
}

int experiment_parse_return(const char *s, uint32_t cl_new, uint32_t *out) {
    int n = 0;
    for (; s && *s; s++) {
        uint32_t p = (uint32_t)(*s - 'A');
        /* Valid: A (0), B (1) or a new pattern (4 .. 3 + cl_new). Note: if *s is
         * below 'A', the unsigned subtraction wraps to a huge value and fails too. */
        if (!(p <= 1 || (p >= 4 && p < 4 + cl_new)) || n >= CL_MAX_RETURN) return -1;
        for (int j = 0; j < n; j++) if (out[j] == p) return -1;
        out[n++] = p;
    }
    return n;
}

uint32_t experiment_cl_length(const Config *cfg) {
    if (cfg->protocol != 2) return 0;
    uint32_t tmp[64 + 4], total = 0;
    for (uint32_t k = 0; k < cfg->cl_new; k++) {
        /* Z1 + body + probes of A, B and the k older new patterns + Z2 */
        total += 1 + cfg->cl_cycles * cl_body_patterns(cfg, k, tmp) + (2 + k) + 1;
    }
    int n_ret = experiment_parse_return(cfg->cl_return, cfg->cl_new, tmp);
    if (n_ret > 0) total += 1 + cfg->cl_cycles * ((uint32_t)n_ret + 2); /* return: Z1 + body */
    return total;
}

/* Fills the schedule from presentation 'from' on with the continual phases
 * (protocol 2, see ClPhase in experiment.h). */
static void cl_build(Experiment *ex, const Config *cfg, Rng *rng, uint32_t from) {
    uint32_t i = from, body[64 + 4], z = ex->n_patterns + CTRL_F;
    for (uint32_t k = 0; k < ex->n_new && i < ex->n_schedule; k++) {
        ex->cl[k].first = i;
        ex->cl[k].z_margin = -2.0;
        for (int g = 0; g < 5; g++) ex->cl[k].land[g] = -1.0;
        for (uint32_t p = 0; p < 64; p++) ex->cl[k].old_margin[p] = -2.0;
        ex->schedule[i] = z; ex->cl_role[i] = CL_Z1; ex->cl_phase[i++] = k;
        uint32_t n = cl_body_patterns(cfg, k, body);
        for (uint32_t c = 0; c < cfg->cl_cycles; c++) {
            if (cfg->pattern_order == 1) shuffle(body, n, rng);
            for (uint32_t j = 0; j < n && i < ex->n_schedule; j++) {
                ex->schedule[i] = body[j]; ex->cl_phase[i++] = k;
            }
        }
        uint32_t old[64], n_old = 0;
        old[n_old++] = 0; old[n_old++] = 1;                  /* A, B */
        for (uint32_t q = 0; q < k; q++) old[n_old++] = 4 + q; /* older new patterns */
        for (uint32_t j = 0; j < n_old && i < ex->n_schedule; j++) {
            ex->schedule[i] = old[j]; ex->cl_role[i] = CL_OLD_PROBE; ex->cl_phase[i++] = k;
        }
        if (i < ex->n_schedule) {
            ex->cl[k].last = i;
            ex->schedule[i] = z; ex->cl_role[i] = CL_Z2; ex->cl_phase[i++] = k;
        }
    }
    /* Return phase (phase index n_new): Z1, then the returned patterns + C, D. */
    if (ex->n_ret == 0 || i >= ex->n_schedule) return;
    ClPhase *r = &ex->cl[ex->n_new];
    r->first = i;
    r->z_margin = -2.0;
    for (int g = 0; g < 5; g++) r->land[g] = -1.0;
    for (uint32_t p = 0; p < 64; p++) r->old_margin[p] = -2.0;
    ex->schedule[i] = z; ex->cl_role[i] = CL_Z1; ex->cl_phase[i++] = ex->n_new;
    uint32_t n = 0;
    for (uint32_t j = 0; j < ex->n_ret; j++) body[n++] = ex->ret[j];
    body[n++] = 2; body[n++] = 3;
    for (uint32_t c = 0; c < cfg->cl_cycles; c++) {
        if (cfg->pattern_order == 1) shuffle(body, n, rng);
        for (uint32_t j = 0; j < n && i < ex->n_schedule; j++) {
            ex->schedule[i] = body[j]; ex->cl_phase[i++] = ex->n_new;
        }
    }
    r->last = i - 1;
}

bool experiment_init(Experiment *ex, const Config *cfg, Rng *rng) {
    *ex = (Experiment){0};
    ex->n_patterns = cfg->n_patterns;
    ex->n_input = cfg->n_input;
    ex->n_hidden = cfg->n_hidden;
    ex->top_n = cfg->k_winners ? cfg->k_winners : 16u;
    if (ex->top_n > ex->n_hidden) ex->top_n = ex->n_hidden;

    uint32_t period = cfg->present_ticks + cfg->gap_ticks;
    ex->n_schedule = cfg->n_ticks / period + 1;
    ex->n_complete = cfg->n_ticks >= cfg->present_ticks
                         ? (cfg->n_ticks - cfg->present_ticks) / period + 1 : 0;
    ex->win_len = 5 * ex->n_patterns;
    size_t nh = ex->n_hidden, P = ex->n_patterns;

    /* Control probes (experiment.h). main.c lengthened phase 2 by
     * experiment_ctrl_probes() presentations: phase 2 starts with F1 [AU1, FU1]
     * and ends with [AU2, FU2] F2, then A's probe. */
    for (int k = 0; k < N_CTRL; k++) {
        ex->ctrl_idx[k][0] = ex->ctrl_idx[k][1] = UINT32_MAX;
        ex->ctrl_margin[k][0] = ex->ctrl_margin[k][1] = -2.0;
        ex->ctrl_cos[k] = -1.0;
    }
    uint32_t n_ctrl = experiment_ctrl_probes(cfg);
    if (n_ctrl > 0 && cfg->withhold_to >= cfg->withhold_from + n_ctrl + 1) {
        uint32_t w = cfg->withhold_from, t = cfg->withhold_to;
        ex->ctrl_idx[CTRL_F][0] = w;
        ex->ctrl_idx[CTRL_F][1] = t - 2;
        if (n_ctrl == 6) {
            ex->ctrl_idx[CTRL_AU][0] = w + 1;
            ex->ctrl_idx[CTRL_FU][0] = w + 2;
            ex->ctrl_idx[CTRL_AU][1] = t - 4;
            ex->ctrl_idx[CTRL_FU][1] = t - 3;
        }
    }
    ex->patterns   = calloc((P + N_CTRL) * ex->n_input, 1); /* + rows for the control patterns */
    ex->ctrl_ref   = calloc(N_CTRL * nh, sizeof *ex->ctrl_ref);
    ex->n_new = cfg->protocol == 2 ? cfg->cl_new : 0;
    ex->cl_from = cfg->protocol == 2 ? cfg->withhold_to + cfg->p3_presentations : UINT32_MAX;
    if (ex->n_new) {
        ex->cl_role  = calloc(ex->n_schedule, sizeof *ex->cl_role);
        ex->cl_phase = malloc(ex->n_schedule * sizeof *ex->cl_phase);
        ex->cl_pref  = calloc(nh, sizeof *ex->cl_pref);
        int n_ret = experiment_parse_return(cfg->cl_return, cfg->cl_new, ex->ret);
        ex->n_ret = n_ret > 0 ? (uint32_t)n_ret : 0; /* main.c rejected invalid ones */
        ex->cl       = calloc(ex->n_new + 1, sizeof *ex->cl); /* + return phase */
        ex->ret_ref  = calloc((size_t)CL_MAX_RETURN * nh, sizeof *ex->ret_ref);
        if (!ex->cl_role || !ex->cl_phase || !ex->cl_pref || !ex->cl || !ex->ret_ref) {
            experiment_free(ex);
            return false;
        }
        for (uint32_t i = 0; i < ex->n_schedule; i++) ex->cl_phase[i] = UINT32_MAX;
    }
    ex->silence    = calloc(ex->n_input, 1);
    ex->schedule   = calloc(ex->n_schedule, sizeof *ex->schedule);
    ex->count      = calloc(nh, sizeof *ex->count);
    ex->cur_set    = calloc(nh, 1);
    ex->last_set   = calloc(P * nh, 1);
    ex->has_set    = calloc(P, 1);
    ex->last_count = calloc(P * nh, sizeof *ex->last_count);
    ex->ref_a      = calloc(nh, sizeof *ex->ref_a);
    ex->last_eval_count = calloc(nh, sizeof *ex->last_eval_count);
    ex->orig_a     = calloc(nh, 1);
    ex->probe_index = (cfg->withhold_to > 0 && cfg->probe) ? cfg->withhold_to - 1 : UINT32_MAX;
    ex->withhold_from = cfg->withhold_from;
    ex->withhold_to   = cfg->withhold_to;
    ex->crit_frac     = cfg->crit_frac;
    ex->crit_check    = cfg->crit_check_ticks;
    ex->present_ticks = cfg->present_ticks;
    ex->n_checks      = (cfg->present_ticks + cfg->crit_check_ticks - 1) / cfg->crit_check_ticks;
    ex->chk[0] = malloc((size_t)ex->n_schedule * ex->n_checks * sizeof(float));
    ex->chk[1] = malloc((size_t)ex->n_schedule * ex->n_checks * sizeof(float));
    ex->crit_run      = cfg->crit_run;
    ex->resp       = calloc(nh * P, sizeof *ex->resp);
    ex->resp_n     = calloc(P, sizeof *ex->resp_n);
    ex->pref       = calloc(nh, sizeof *ex->pref);
    ex->si         = calloc(nh, sizeof *ex->si);
    ex->windows    = calloc(ex->n_schedule / ex->win_len + 1, sizeof *ex->windows);
    ex->results    = calloc(ex->n_schedule, sizeof *ex->results);
    if (!ex->patterns || !ex->silence || !ex->schedule || !ex->count || !ex->cur_set ||
        !ex->last_set || !ex->has_set || !ex->last_count || !ex->ref_a || !ex->orig_a ||
        !ex->last_eval_count || !ex->chk[0] || !ex->chk[1] ||
        !ex->resp || !ex->resp_n ||
        !ex->pref || !ex->si || !ex->windows || !ex->results || !ex->ctrl_ref ||
        !make_patterns(ex, cfg, rng)) {
        experiment_free(ex);
        return false;
    }
    for (size_t h = 0; h < nh; h++) ex->pref[h] = -1;
    for (size_t i = 0; i < (size_t)ex->n_schedule * ex->n_checks; i++) ex->chk[0][i] = ex->chk[1][i] = -2.0f;

    /* Schedule: cycles through the patterns allowed at that point, each cycle
     * in fixed or shuffled order.
     *   protocol 0: all patterns; inside the withhold window A (0) is
     *               replaced by a random other pattern.
     *   protocol 1 (A/B/A): phase 1 = {A, C, D}, phase 2 = {B, C, D},
     *               phase 3 = {A, B, C, D}; a new cycle starts with each phase.
     * In both, the probe presentation (if any) shows A. */
    uint32_t *cycle = malloc(P * sizeof *cycle);
    if (!cycle) {
        experiment_free(ex);
        return false;
    }
    uint32_t cycle_len = 0, cycle_pos = 0;
    int last_phase = -1;
    for (uint32_t i = 0; i < ex->n_schedule; i++) {
        /* Frozen control probes take extra slots and do not use up the cycle,
         * so B, C and D are shown as often as without them. */
        bool ctrl = false;
        for (int k = 0; k < N_CTRL; k++) {
            if (i == ex->ctrl_idx[k][0] || i == ex->ctrl_idx[k][1]) {
                ex->schedule[i] = (uint32_t)(P + (size_t)k);
                ctrl = true;
            }
        }
        if (ctrl) continue;
        int phase = 0;
        if (i >= ex->cl_from) break; /* protocol 2: continual phases, cl_build below */
        if (cfg->protocol >= 1) phase = i < cfg->withhold_from ? 0 : (i < cfg->withhold_to ? 1 : 2);
        if (cycle_pos == cycle_len || phase != last_phase) {
            cycle_len = 0;
            for (uint32_t p = 0; p < P; p++) {
                bool allowed = true;
                if (cfg->protocol >= 1) {
                    if (p >= 4) allowed = false;              /* new patterns: continual phases only */
                    if (phase == 0 && p == 1) allowed = false; /* no B in phase 1 */
                    if (phase == 1 && p == 0) allowed = false; /* no A in phase 2 */
                }
                if (allowed) cycle[cycle_len++] = p;
            }
            if (cfg->pattern_order == 1) shuffle(cycle, cycle_len, rng);
            cycle_pos = 0;
            last_phase = phase;
        }
        ex->schedule[i] = cycle[cycle_pos++];
        if (cfg->protocol == 0 && cfg->withhold_to > 0 && i >= cfg->withhold_from &&
            i < cfg->withhold_to && ex->schedule[i] == 0) {
            ex->schedule[i] = 1 + rng_below(rng, (uint32_t)P - 1);
        }
        if (i == ex->probe_index) ex->schedule[i] = 0; /* frozen A probe */
    }
    free(cycle);
    if (ex->n_new) cl_build(ex, cfg, rng, ex->cl_from);
    return true;
}

void experiment_free(Experiment *ex) {
    free(ex->patterns);
    free(ex->silence);
    free(ex->schedule);
    free(ex->count);
    free(ex->cur_set);
    free(ex->last_set);
    free(ex->has_set);
    free(ex->last_count);
    free(ex->ref_a);
    free(ex->last_eval_count);
    free(ex->chk[0]);
    free(ex->chk[1]);
    free(ex->orig_a);
    free(ex->resp);
    free(ex->resp_n);
    free(ex->pref);
    free(ex->si);
    free(ex->windows);
    free(ex->results);
    free(ex->ctrl_ref);
    free(ex->cl_role);
    free(ex->cl_phase);
    free(ex->cl_pref);
    free(ex->ret_ref);
    free(ex->cl);
    *ex = (Experiment){0};
}

/* ---- per tick -------------------------------------------------------------- */

const uint8_t *experiment_input(const Experiment *ex, const Config *cfg, uint32_t tick,
                                uint32_t *pattern_out, bool *on) {
    uint32_t period = cfg->present_ticks + cfg->gap_ticks;
    uint32_t p = ex->schedule[tick / period];
    *pattern_out = p;
    *on = (tick % period) < cfg->present_ticks;
    return *on ? &ex->patterns[(size_t)p * ex->n_input] : ex->silence;
}

/* Closes an assembly window: preferred pattern and SI per neuron from the
 * summed counts, stability against the previous window, then reset. */
static void close_window(Experiment *ex, uint32_t end_presentation) {
    uint32_t P = ex->n_patterns, nh = ex->n_hidden;
    WindowResult w = {.end_presentation = end_presentation,
                      .stability_all = -1.0, .stability_sel = -1.0};
    uint32_t both = 0, same = 0, sel_prev = 0, sel_same = 0;
    double si_sum = 0;
    bool first = ex->n_windows == 0;

    /* Only patterns shown in this window count (a pattern not shown would add a
     * response of 0 to "the others" and inflate every neuron's SI). */
    uint32_t P_shown = 0;
    for (uint32_t p = 0; p < P; p++) P_shown += ex->resp_n[p] > 0;
    for (uint32_t h = 0; h < nh; h++) {
        double total = 0, r_best = -1.0;
        int32_t best = -1;
        for (uint32_t p = 0; p < P; p++) {
            if (!ex->resp_n[p]) continue;
            double r = ex->resp[(size_t)h * P + p] / ex->resp_n[p];
            total += r;
            if (r > r_best) { r_best = r; best = (int32_t)p; }
        }
        int32_t new_pref = -1;
        float new_si = 0.0f;
        if (total > 0) {
            new_pref = best;
            if (P_shown > 1) {
                double others = (total - r_best) / (P_shown - 1);
                new_si = (float)((r_best - others) / (r_best + others));
            }
            w.active++;
            w.selective += new_si > 0.5f;
            si_sum += new_si;
        }
        /* Compare with the previous window (values still in pref/si). */
        if (!first && new_pref >= 0 && ex->pref[h] >= 0) {
            both++;
            same += new_pref == ex->pref[h];
            if (ex->si[h] > 0.5f) {
                sel_prev++;
                sel_same += new_pref == ex->pref[h];
            }
        }
        ex->pref[h] = new_pref;
        ex->si[h] = new_si;
        for (uint32_t p = 0; p < P; p++) ex->resp[(size_t)h * P + p] = 0.0;
    }
    for (uint32_t p = 0; p < P; p++) ex->resp_n[p] = 0;
    w.mean_si = w.active ? si_sum / w.active : 0.0;
    if (!first) {
        w.stability_all = both ? (double)same / both : 0.0;
        w.stability_sel = sel_prev ? (double)sel_same / sel_prev : 0.0;
    }
    ex->windows[ex->n_windows++] = w;
}

/* Frozen control probe of kind k (experiment.h): stores the counts at the
 * first probe, computes the margin at the second. Touches none of the
 * per-pattern state (response sets, windows), like the A probe. */
/* Continual learning, start of a phase: assigns every hidden neuron to the
 * learned pattern it is selective for (SI > 0.5 over the latest responses of
 * all learned patterns, same SI as close_window) or marks it free (-1). */
static uint32_t cl_assign(Experiment *ex) {
    uint32_t nh = ex->n_hidden, P = ex->n_patterns, n_learned = 0, n_free = 0;
    for (uint32_t p = 0; p < P; p++) n_learned += ex->has_set[p];
    for (uint32_t h = 0; h < nh; h++) {
        double total = 0, r_best = -1.0;
        int32_t best = -1;
        for (uint32_t p = 0; p < P; p++) {
            if (!ex->has_set[p]) continue;
            double r = ex->last_count[(size_t)p * nh + h];
            total += r;
            if (r > r_best) { r_best = r; best = (int32_t)p; }
        }
        double si = 0.0;
        if (total > 0 && n_learned > 1) {
            double others = (total - r_best) / (n_learned - 1);
            si = (r_best - others) / (r_best + others);
        }
        ex->cl_pref[h] = si > 0.5 ? best : -1;
        n_free += ex->cl_pref[h] < 0;
    }
    return n_free;
}

/* Continual learning, end of phase ph: splits the new pattern's latest
 * response by the assignment made at the start of the phase. */
static void cl_landing(Experiment *ex, uint32_t ph) {
    uint32_t nh = ex->n_hidden, np = 4 + ph;
    const uint32_t *b = &ex->last_count[(size_t)np * nh];
    double total = 0, part[5] = {0};
    for (uint32_t h = 0; h < nh; h++) {
        if (!b[h]) continue;
        total += b[h];
        int32_t a = ex->cl_pref[h];
        int g = a < 0 ? 0 : (a == 0 ? 1 : (a == 1 ? 2 : (a <= 3 ? 3 : 4)));
        part[g] += b[h];
    }
    for (int g = 0; g < 5; g++) ex->cl[ph].land[g] = total > 0 ? part[g] / total : -1.0;
}

static PresentationResult *evaluate_ctrl(Experiment *ex, int k, uint32_t tick) {
    uint32_t nh = ex->n_hidden;
    uint32_t *ref = &ex->ctrl_ref[(size_t)k * nh];
    PresentationResult r = {.index = ex->n_results, .pattern = ex->n_patterns + (uint32_t)k,
                            .tick_end = tick, .consistency = -1.0, .separation = -1.0,
                            .recognized = -1, .cos_same = -1.0, .cos_diff = -1.0,
                            .cos_other_max = -1.0, .cos_ref = -1.0, .recognized_cos = -1,
                            .margin = -2.0, .margin_dist = -2.0, .novel = k + 1};
    for (uint32_t i = 0; i < nh; i++) {
        r.hidden_spikes += ex->count[i];
        r.distinct += ex->count[i] > 0;
    }
    /* Continual-learning Z probes (protocol 2) reuse kind CTRL_F, but must not
     * overwrite the A/B/A result in ctrl_margin / ctrl_cos. */
    uint8_t role = ex->cl_role ? ex->cl_role[r.index] : CL_NORMAL;
    if (r.index == ex->ctrl_idx[k][0] || role == CL_Z1) {
        for (uint32_t i = 0; i < nh; i++) ref[i] = ex->count[i];
        if (role == CL_Z1) ex->cl[ex->cl_phase[r.index]].n_free = cl_assign(ex);
        /* Return phase starts: keep each returned pattern's last trained
         * response (from before it was dropped) as reference for cos_ref. */
        if (role == CL_Z1 && ex->cl_phase[r.index] == ex->n_new) {
            for (uint32_t j = 0; j < ex->n_ret; j++)
                for (uint32_t i = 0; i < nh; i++)
                    ex->ret_ref[(size_t)j * nh + i] = ex->last_count[(size_t)ex->ret[j] * nh + i];
        }
    } else {
        double same = cosine(ex->count, ref, nh), best_d = -1.0, best_a = -1.0;
        for (uint32_t q = 0; q < ex->n_patterns; q++) {
            if (!ex->has_set[q]) continue;
            double c = cosine(ex->count, &ex->last_count[(size_t)q * nh], nh);
            if (c > best_a) best_a = c;
            if ((q == 2 || q == 3) && c > best_d) best_d = c; /* distractors C, D */
        }
        r.cos_same = same;
        if (best_d >= 0) r.margin_dist = same - best_d;
        if (best_a >= 0) r.margin = same - best_a;
        if (role == CL_Z2) {
            uint32_t ph = ex->cl_phase[r.index];
            ex->cl[ph].z_margin = r.margin;
            cl_landing(ex, ph);
        } else {
            ex->ctrl_cos[k] = same;
            ex->ctrl_margin[k][0] = r.margin_dist;
            ex->ctrl_margin[k][1] = r.margin;
        }
    }
    for (uint32_t i = 0; i < nh; i++) ex->count[i] = 0;
    if (ex->n_results >= ex->n_schedule) return NULL;
    ex->results[ex->n_results] = r;
    return &ex->results[ex->n_results++];
}

/* Evaluates the presentation that just ended (pattern p) against the stored
 * response sets / count vectors, then stores its own as p's latest. */
static PresentationResult *evaluate(Experiment *ex, uint32_t p, uint32_t tick) {
    if (p >= ex->n_patterns) return evaluate_ctrl(ex, (int)(p - ex->n_patterns), tick);
    uint32_t nh = ex->n_hidden, P = ex->n_patterns;
    PresentationResult r = {.index = ex->n_results, .pattern = p, .tick_end = tick,
                            .consistency = -1.0, .separation = -1.0, .recognized = -1,
                            .cos_same = -1.0, .cos_diff = -1.0, .cos_other_max = -1.0,
                            .cos_ref = -1.0,
                            .probe = ex->n_results == ex->probe_index ||
                                     (ex->cl_role && ex->cl_role[ex->n_results] == CL_OLD_PROBE),
                            .recognized_cos = -1, .margin = -2.0, .margin_dist = -2.0};
    for (uint32_t i = 0; i < nh; i++) {
        r.hidden_spikes += ex->count[i];
        r.distinct += ex->count[i] > 0;
    }
    top_set(ex->count, nh, ex->top_n, ex->cur_set);

    /* Compare with every pattern's latest response set and count vector. */
    double sep_sum = 0, best_other = -1.0, cos_sum = 0, best_cos_other = -1.0, best_cos_dist = -1.0;
    uint32_t n_other = 0, n_known = 0;
    for (uint32_t q = 0; q < P; q++) {
        if (!ex->has_set[q]) continue;
        n_known++;
        double j = jaccard(ex->cur_set, &ex->last_set[(size_t)q * nh], nh);
        double c = cosine(ex->count, &ex->last_count[(size_t)q * nh], nh);
        if (q == p) {
            r.consistency = j;
            r.cos_same = c;
        } else {
            sep_sum += j;
            cos_sum += c;
            n_other++;
            if (j > best_other) best_other = j;
            if (c > best_cos_other) best_cos_other = c;
            /* Distractors (A/B/A): patterns C (2) and D (3), present in all phases. */
            if ((q == 2 || q == 3) && c > best_cos_dist) best_cos_dist = c;
        }
    }
    if (n_other > 0) {
        r.separation = sep_sum / n_other;
        r.cos_diff = cos_sum / n_other;
        r.cos_other_max = best_cos_other;
    }
    if (n_other > 0 && P > 1) {
        r.recognized = r.consistency > best_other; /* ties count as not recognized */
        r.recognized_cos = r.cos_same > best_cos_other;
    }
    r.margin = (r.cos_same >= 0 && n_other > 0) ? r.cos_same - best_cos_other : -2.0;
    r.margin_dist = (r.cos_same >= 0 && best_cos_dist >= 0) ? r.cos_same - best_cos_dist : -2.0;
    /* Continual learning: an older pattern's frozen probe at the end of a phase. */
    if (ex->cl_role && ex->cl_role[r.index] == CL_OLD_PROBE) ex->cl[ex->cl_phase[r.index]].old_margin[p] = r.margin;


    /* Withhold reference: A's last response before the window is the original
     * assembly; after the window every A presentation is compared with it. */
    if (p == 0 && ex->withhold_to > 0) {
        if (r.index < ex->withhold_from) {
            for (uint32_t i = 0; i < nh; i++) {
                ex->ref_a[i] = ex->count[i];
                ex->orig_a[i] = ex->pref[i] == 0 && ex->si[i] > 0.5f;
            }
            ex->has_ref_a = true;
        } else if (ex->has_ref_a) { /* the probe, and every A presentation after the window */
            r.cos_ref = cosine(ex->count, ex->ref_a, nh);
        }
    }
    /* Return phase (protocol 2): compare with the pattern's old code instead. */
    if (ex->n_ret && ex->cl_phase[r.index] == ex->n_new) {
        for (uint32_t j = 0; j < ex->n_ret; j++)
            if (ex->ret[j] == p) r.cos_ref = cosine(ex->count, &ex->ret_ref[(size_t)j * nh], nh);
    }

    /* Keep a copy of this presentation's counts for callers (diagnostics). */
    for (uint32_t i = 0; i < nh; i++) ex->last_eval_count[i] = ex->count[i];

    /* The frozen probe is a test: it must not change what the experiment
     * remembers about A (its last response, the assembly windows). */
    if (r.probe) {
        for (uint32_t i = 0; i < nh; i++) ex->count[i] = 0;
        if (ex->n_results >= ex->n_schedule) return NULL;
        ex->results[ex->n_results] = r;
        return &ex->results[ex->n_results++];
    }

    /* Assembly window: add the counts; close the window every win_len presentations. */
    for (uint32_t i = 0; i < nh; i++) ex->resp[(size_t)i * P + p] += ex->count[i];
    ex->resp_n[p]++;
    if ((r.index + 1) % ex->win_len == 0) close_window(ex, r.index);

    /* Store as p's latest response set / count vector and reset the counts. */
    for (uint32_t i = 0; i < nh; i++) {
        ex->last_set[(size_t)p * nh + i] = ex->cur_set[i];
        ex->last_count[(size_t)p * nh + i] = ex->count[i];
        ex->count[i] = 0;
    }
    ex->has_set[p] = 1;

    if (ex->n_results >= ex->n_schedule) return NULL; /* cannot happen; defensive */
    ex->results[ex->n_results] = r;
    return &ex->results[ex->n_results++];
}

/* Records pattern p's margins (p = A or B) for the counts accumulated so far
 * in presentation pres (checkpoint k): cosine with p's last full response
 * minus the highest cosine with another pattern's last response, vs C, D
 * only and vs all others. */
static void checkpoint(Experiment *ex, uint32_t p, uint32_t pres, uint32_t k) {
    uint32_t nh = ex->n_hidden;
    if (!ex->has_set[p] || k >= ex->n_checks) return;
    double same = cosine(ex->count, &ex->last_count[(size_t)p * nh], nh);
    double best_d = -1.0, best_a = -1.0;
    for (uint32_t q = 0; q < ex->n_patterns; q++) {
        if (q == p || !ex->has_set[q]) continue;
        double c = cosine(ex->count, &ex->last_count[(size_t)q * nh], nh);
        if (c > best_a) best_a = c;
        if ((q == 2 || q == 3) && c > best_d) best_d = c; /* distractors C, D */
    }
    size_t at = (size_t)pres * ex->n_checks + k;
    if (best_d >= 0) ex->chk[0][at] = (float)(same - best_d);
    if (best_a >= 0) ex->chk[1][at] = (float)(same - best_a);
}

const PresentationResult *experiment_observe(Experiment *ex, const Config *cfg,
                                             const Network *net, uint32_t tick) {
    uint32_t period = cfg->present_ticks + cfg->gap_ticks;
    uint32_t phase = tick % period;
    if (phase >= cfg->present_ticks) return NULL; /* gap: not counted */
    for (uint32_t k = 0; k < net->n.n_spikes; k++) {
        uint32_t id = net->n.spike_list[k];
        if (id >= net->n.n_input) ex->count[id - net->n.n_input]++;
    }
    uint32_t pres = tick / period;
    /* Checkpoints for A (ticks to criterion), B (B-learning measure) and the
     * new patterns of protocol 2 (not for the control patterns). */
    if ((ex->schedule[pres] <= 1 || (ex->schedule[pres] >= 4 && ex->schedule[pres] < ex->n_patterns)) &&
        ((phase + 1) % ex->crit_check == 0 || phase == cfg->present_ticks - 1)) {
        checkpoint(ex, ex->schedule[pres], pres, phase / ex->crit_check);
    }
    if (phase != cfg->present_ticks - 1) return NULL;
    return evaluate(ex, ex->schedule[tick / period], tick);
}

/* ---- summary --------------------------------------------------------------- */

typedef struct {
    double cons, sep, recog, cos_same, cos_diff, recog_cos;
} WindowMeans;

/* Averages of the per-presentation metrics over results[from .. to-1]
 * (skipping undefined values, which are stored as negative numbers). */
static WindowMeans window_means(const Experiment *ex, uint32_t from, uint32_t to) {
    double s[6] = {0};
    uint32_t n[6] = {0};
    for (uint32_t i = from; i < to; i++) {
        const PresentationResult *r = &ex->results[i];
        double v[6] = {r->consistency, r->separation, r->recognized, r->cos_same,
                       r->cos_diff, r->recognized_cos};
        for (int k = 0; k < 6; k++) {
            if (v[k] >= 0) { s[k] += v[k]; n[k]++; }
        }
    }
    double m[6];
    for (int k = 0; k < 6; k++) m[k] = n[k] ? s[k] / n[k] : -1.0;
    return (WindowMeans){m[0], m[1], m[2], m[3], m[4], m[5]};
}

/* Mean recurrent weight between assemblies (by preferred pattern in the last
 * closed window): row = pre assembly, column = post assembly. With fixed
 * order A,B,C,D a learned sequence would show up as strong "successor"
 * entries (A->B, B->C, C->D, D->A). */
static void print_recurrent_assemblies(const Experiment *ex, Network *net) {
    uint32_t P = ex->n_patterns, n_in = ex->n_input;
    if (P < 2 || ex->n_windows == 0) return;
    double *sum = calloc((size_t)P * P, sizeof *sum);
    uint32_t *cnt = calloc((size_t)P * P, sizeof *cnt);
    if (!sum || !cnt) { free(sum); free(cnt); return; }
    for (uint32_t pre = n_in; pre < net->n.n_total; pre++) {
        int32_t a = ex->pref[pre - n_in];
        if (a < 0) continue;
        const Synapse *out = network_out(net, pre);
        for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
            int32_t b = ex->pref[out[j].post - n_in];
            if (b < 0) continue;
            sum[(size_t)a * P + b] += out[j].w;
            cnt[(size_t)a * P + b]++;
        }
    }
    double diag = 0, succ = 0, other = 0;
    uint32_t nd = 0, ns = 0, no = 0;
    for (uint32_t a = 0; a < P; a++) {
        for (uint32_t b = 0; b < P; b++) {
            size_t at = (size_t)a * P + b;
            if (!cnt[at]) continue;
            double m = sum[at] / cnt[at];
            if (a == b) { diag += m; nd++; }
            else if (b == (a + 1) % P) { succ += m; ns++; }
            else { other += m; no++; }
        }
    }
    printf("    recurrent weight between assemblies: within %.4f, to successor (A->B..) %.4f, "
           "to others %.4f\n", nd ? diag / nd : 0.0, ns ? succ / ns : 0.0, no ? other / no : 0.0);
    free(sum);
    free(cnt);
}

/* Weight-based tuning: neuron h is tuned to pattern p if its mean weight from
 * p's inputs is >= w_max/2 and at least twice the mean weight from inputs
 * outside p. */
static void print_tuning(const Experiment *ex, Network *net, const Config *cfg) {
    uint32_t nh = ex->n_hidden, n_in = ex->n_input, P = ex->n_patterns;
    double *w_in = calloc((size_t)nh * n_in, sizeof *w_in); /* weight matrix hidden x input */
    uint8_t *has = calloc((size_t)nh * n_in, 1);           /* 1 where a synapse exists */
    uint32_t *tuned_to = calloc(nh, sizeof *tuned_to);       /* patterns each neuron is tuned to */
    uint32_t *per_pattern = calloc(P, sizeof *per_pattern);
    if (!w_in || !has || !tuned_to || !per_pattern) {
        fprintf(stderr, "warning: out of memory, tuning report skipped\n");
    } else {
        for (uint32_t pre = 0; pre < n_in; pre++) {
            const Synapse *out = network_out(net, pre);
            for (uint16_t j = 0; j < net->s.out_count[pre]; j++) {
                size_t at = (size_t)(out[j].post - n_in) * n_in + pre;
                w_in[at] = out[j].w;
                has[at] = 1;
            }
        }
        for (uint32_t h = 0; h < nh; h++) {
            for (uint32_t p = 0; p < P; p++) {
                const uint8_t *pat = &ex->patterns[(size_t)p * n_in];
                double sp = 0, so = 0;
                uint32_t np = 0, no = 0;
                for (uint32_t i = 0; i < n_in; i++) {
                    size_t at = (size_t)h * n_in + i;
                    if (!has[at]) continue;
                    if (pat[i]) { sp += w_in[at]; np++; } else { so += w_in[at]; no++; }
                }
                double mp = np ? sp / np : 0.0, mo = no ? so / no : 0.0;
                if (mp >= 0.5 * cfg->w_max && mp >= 2.0 * mo) { tuned_to[h]++; per_pattern[p]++; }
            }
        }
        uint32_t none = 0, one = 0, several = 0;
        for (uint32_t h = 0; h < nh; h++) {
            if (tuned_to[h] == 0) none++;
            else if (tuned_to[h] == 1) one++;
            else several++;
        }
        printf("    weight-tuned neurons per pattern:");
        for (uint32_t p = 0; p < P; p++) printf(" %c=%" PRIu32, 'A' + (int)(p % 26), per_pattern[p]);
        printf("  (tuned to none: %" PRIu32 ", one: %" PRIu32 ", several: %" PRIu32 ")\n",
               none, one, several);
    }
    free(w_in); free(has); free(tuned_to); free(per_pattern);
}

void experiment_print_summary(const Experiment *ex, Network *net, const Config *cfg) {
    uint32_t P = ex->n_patterns, nh = ex->n_hidden, n = ex->n_results;

    /* Input overlap between patterns, for reference. */
    double in_sum = 0;
    uint32_t pairs = 0;
    for (uint32_t a = 0; a < P; a++) {
        for (uint32_t b = a + 1; b < P; b++) {
            in_sum += jaccard(&ex->patterns[(size_t)a * ex->n_input],
                              &ex->patterns[(size_t)b * ex->n_input], ex->n_input);
            pairs++;
        }
    }
    /* Expected Jaccard of two random top_n subsets of nh neurons:
     * overlap ~ top_n^2/nh, union = 2*top_n - overlap. */
    double ov = (double)ex->top_n * ex->top_n / nh;
    double chance = ov / (2.0 * ex->top_n - ov);

    printf("  representation (%" PRIu32 " patterns, %s order, %" PRIu32 " presentations, response set = top %" PRIu32 "):\n",
           P, cfg->pattern_order ? "random" : "fixed", n, ex->top_n);
    if (pairs) printf("    input overlap between patterns (Jaccard): %.2f\n", in_sum / pairs);

    uint32_t w = ex->win_len; /* 5 cycles through all patterns */
    if (n >= 2 * w) {
        WindowMeans a = window_means(ex, 0, w), b = window_means(ex, n - w, n);
        printf("                                             first 5 cycles   last 5 cycles\n");
        printf("    top-%-2" PRIu32 " consistency (same, want high):    %5.2f            %5.2f   (chance %.2f)\n",
               ex->top_n, a.cons, b.cons, chance);
        if (P > 1) {
            printf("    top-%-2" PRIu32 " separation (other, want low):     %5.2f            %5.2f\n",
                   ex->top_n, a.sep, b.sep);
            printf("    cosine, same pattern (want high):          %5.2f            %5.2f\n",
                   a.cos_same, b.cos_same);
            printf("    cosine, other patterns (want low):         %5.2f            %5.2f\n",
                   a.cos_diff, b.cos_diff);
            printf("    recognized by top-%-2" PRIu32 " / by cosine:         %4.2f/%4.2f        %4.2f/%4.2f   (chance %.2f)\n",
                   ex->top_n, a.recog, a.recog_cos, b.recog, b.recog_cos, 1.0 / P);
        }
        double d = 0;
        for (uint32_t i = n - w; i < n; i++) d += ex->results[i].distinct;
        printf("    distinct neurons firing per presentation (last 5 cycles): %.0f of %" PRIu32 "\n",
               d / w, nh);
    } else {
        printf("    (run too short for first/last 5-cycle comparison)\n");
    }

    if (P > 1 && ex->n_windows > 0) {
        printf("    assemblies per 5-cycle window (active / SI>0.5 / mean SI / stability all / stability SI>0.5):\n");
        for (uint32_t i = 0; i < ex->n_windows; i++) {
            const WindowResult *wr = &ex->windows[i];
            printf("      #%-2" PRIu32 " %3" PRIu32 " / %3" PRIu32 " / %.2f / ", i + 1, wr->active,
                   wr->selective, wr->mean_si);
            if (wr->stability_all < 0) printf("  -  /   -\n");
            else printf("%.2f / %.2f\n", wr->stability_all, wr->stability_sel);
        }
        uint32_t pref_count[64] = {0}; /* n_patterns <= 64 (checked in config) */
        for (uint32_t h = 0; h < nh; h++) if (ex->pref[h] >= 0) pref_count[ex->pref[h]]++;
        printf("    preferred pattern in last window:");
        for (uint32_t p = 0; p < P; p++) printf(" %c=%" PRIu32, 'A' + (int)(p % 26), pref_count[p]);
        printf("\n");
    }
    print_recurrent_assemblies(ex, net);
    print_tuning(ex, net, cfg);
}

bool experiment_is_probe(const Experiment *ex, const Config *cfg, uint32_t tick) {
    if (ex->probe_index == UINT32_MAX) return false;
    uint32_t period = cfg->present_ticks + cfg->gap_ticks;
    uint32_t pres = tick / period;
    if (pres == ex->probe_index) return true;
    for (int k = 0; k < N_CTRL; k++)
        if (pres == ex->ctrl_idx[k][0] || pres == ex->ctrl_idx[k][1]) return true;
    return ex->cl_role && pres < ex->n_schedule && ex->cl_role[pres] != CL_NORMAL;
}

/* Result of the criterion for one margin version (see experiment.h). */
typedef struct {
    double own;          /* A's own margin at the end of phase 1 (mean of last 3) */
    double target;       /* crit_frac * own */
    int    n1, n3;       /* A presentations to criterion, phase 1 / 3 (-1 = never) */
    int    t1, t3;       /* A ticks to criterion, phase 1 / 3 (-1 = never) */
    double probe;        /* probe margin */
    double auc;          /* mean end-of-presentation margin, first 10 return presentations */
} CritResult;

static double end_margin(const PresentationResult *r, int v) {
    return v == 0 ? r->margin_dist : r->margin;
}

/*
 * Criterion over the A presentations list[0..n-1] (result indices, in order):
 * the first presentation that starts crit_run consecutive presentations whose
 * END margin is >= target. Ticks to criterion = A ticks in the presentations
 * before it + the first checkpoint inside it whose margin is >= target.
 */
static void find_criterion(const Experiment *ex, const uint32_t *list, uint32_t n, int v,
                           double target, int *n_out, int *t_out) {
    *n_out = *t_out = -1;
    uint32_t run = 0;
    for (uint32_t k = 0; k < n; k++) {
        run = end_margin(&ex->results[list[k]], v) >= target ? run + 1 : 0;
        if (run < ex->crit_run) continue;
        uint32_t start = k + 1 - ex->crit_run;
        uint32_t offset = ex->present_ticks;
        const float *c = &ex->chk[v][(size_t)list[start] * ex->n_checks];
        for (uint32_t j = 0; j < ex->n_checks; j++) {
            if (c[j] >= target) {
                uint32_t off = (j + 1) * ex->crit_check;
                offset = off < ex->present_ticks ? off : ex->present_ticks;
                break;
            }
        }
        *n_out = (int)start + 1;
        *t_out = (int)(start * ex->present_ticks + offset);
        return;
    }
}

/* Mean end-of-presentation margin (version v) over list[from..n-1];
 * undefined margins are skipped; 0 if none is defined. */
static double mean_end_margin(const Experiment *ex, const uint32_t *list, uint32_t n,
                              uint32_t from, int v) {
    double s = 0;
    uint32_t c = 0;
    for (uint32_t k = from; k < n; k++) {
        double m = end_margin(&ex->results[list[k]], v);
        if (m > -1.5) { s += m; c++; }
    }
    return c ? s / c : 0.0;
}

static CritResult criterion(const Experiment *ex, int v, const uint32_t *p1, uint32_t n1,
                            const uint32_t *p3, uint32_t n3, const PresentationResult *probe) {
    CritResult cr = {.n1 = -1, .n3 = -1, .t1 = -1, .t3 = -1, .probe = -9.0};
    double s = 0;
    uint32_t c = 0;
    for (uint32_t k = n1 > 3 ? n1 - 3 : 0; k < n1; k++) {
        double m = end_margin(&ex->results[p1[k]], v);
        if (m > -1.5) { s += m; c++; }
    }
    cr.own = c ? s / c : 0.0;
    cr.target = ex->crit_frac * cr.own;
    find_criterion(ex, p1, n1, v, cr.target, &cr.n1, &cr.t1);
    find_criterion(ex, p3, n3, v, cr.target, &cr.n3, &cr.t3);
    if (probe) cr.probe = end_margin(probe, v);
    s = 0;
    c = 0;
    for (uint32_t k = 0; k < n3 && k < 10; k++) {
        double m = end_margin(&ex->results[p3[k]], v);
        if (m > -1.5) { s += m; c++; }
    }
    cr.auc = c ? s / c : 0.0;
    return cr;
}

void experiment_print_aba(const Experiment *ex, const Config *cfg, uint64_t react_withhold,
                          uint32_t unprot_probe, uint32_t prot_probe, const AbaDiag *diag) {
    /* Collect A's presentations per phase. */
    uint32_t *p1 = calloc(ex->n_results, sizeof *p1), *p3 = calloc(ex->n_results, sizeof *p3);
    if (!p1 || !p3) { free(p1); free(p3); return; }
    uint32_t n1 = 0, n3 = 0;
    const PresentationResult *probe = NULL;
    double cos_ref1 = -1.0, auc_ref = 0.0;
    uint32_t n_ref = 0;
    for (uint32_t i = 0; i < ex->n_results; i++) {
        const PresentationResult *r = &ex->results[i];
        if (r->pattern != 0) continue;
        if (r->probe) { if (r->index == ex->probe_index) probe = r; continue; } /* not continual probes */
        if (r->index < ex->withhold_from) p1[n1++] = i;
        else if (r->index >= ex->withhold_to && r->index < ex->cl_from) { /* phase 3 only */
            p3[n3++] = i;
            if (n_ref < 10) {
                if (n_ref == 0) cos_ref1 = r->cos_ref;
                auc_ref += r->cos_ref;
                n_ref++;
            }
        }
    }
    if (n_ref) auc_ref /= n_ref;
    CritResult cr[2] = {criterion(ex, 0, p1, n1, p3, n3, probe), criterion(ex, 1, p1, n1, p3, n3, probe)};

    /* B-learning measure: does protecting A's neurons cost B anything?
     * B's presentations in phase 2 are judged by the SAME bar as A in
     * phase 1: margin vs distractors C, D, target = crit_frac * A's own
     * end-of-phase-1 margin. Learning area = mean end margin over the
     * first 10 presentations (A in phase 1, B in phase 2). */
    uint32_t *p2 = calloc(ex->n_results, sizeof *p2);
    if (!p2) { free(p1); free(p3); return; }
    uint32_t n2 = 0;
    for (uint32_t i = 0; i < ex->n_results; i++) {
        const PresentationResult *r = &ex->results[i];
        if (r->pattern == 1 && !r->probe && r->index >= ex->withhold_from && r->index < ex->withhold_to)
            p2[n2++] = i;
    }
    int n2_crit, t2_crit;
    find_criterion(ex, p2, n2, 0, cr[0].target, &n2_crit, &t2_crit);
    double lrn1 = mean_end_margin(ex, p1, n1 < 10 ? n1 : 10, 0, 0);
    double lrn2 = mean_end_margin(ex, p2, n2 < 10 ? n2 : 10, 0, 0);
    double own2_d = mean_end_margin(ex, p2, n2, n2 > 3 ? n2 - 3 : 0, 0);
    double own2_a = mean_end_margin(ex, p2, n2, n2 > 3 ? n2 - 3 : 0, 1);

    printf("  A/B/A result: criterion = %" PRIu32 " consecutive A presentations ending with margin >= %.2f x A's\n"
           "  own end-of-phase-1 margin; ticks to criterion counted in A-on ticks (checkpoint every %" PRIu32 ")\n",
           ex->crit_run, (double)ex->crit_frac, ex->crit_check);
    printf("                                   vs distractors C,D    vs all patterns (incl. B)\n");
    printf("    own phase-1 margin / target:     %5.2f / %5.2f          %5.2f / %5.2f\n",
           cr[0].own, cr[0].target, cr[1].own, cr[1].target);
    printf("    phase 1: presentations / ticks:  %4d / %-6d          %4d / %-6d\n",
           cr[0].n1, cr[0].t1, cr[1].n1, cr[1].t1);
    printf("    probe margin (faded if < target): %+5.2f %-12s     %+5.2f %s\n",
           cr[0].probe, cr[0].probe < cr[0].target ? "(faded)" : "(NOT faded)",
           cr[1].probe, cr[1].probe < cr[1].target ? "(faded)" : "(NOT faded)");
    if (ex->ctrl_margin[CTRL_F][0] > -1.5) {
        /* Primary fade test: A's probe margin at or below the margin of the
         * never-learned pattern F over the same time gap (experiment.h). */
        printf("    novel pattern F margin (faded if A <= F): %+5.2f %-12s     %+5.2f %s\n",
               ex->ctrl_margin[CTRL_F][0], cr[0].probe <= ex->ctrl_margin[CTRL_F][0] ? "(faded)" : "(NOT faded)",
               ex->ctrl_margin[CTRL_F][1], cr[1].probe <= ex->ctrl_margin[CTRL_F][1] ? "(faded)" : "(NOT faded)");
    }
    printf("    phase 3: presentations / ticks:  %4d / %-6d          %4d / %-6d   (-1 = not reached)\n",
           cr[0].n3, cr[0].t3, cr[1].n3, cr[1].t3);
    for (int v = 0; v < 2; v++) {
        if (cr[v].t1 > 0 && cr[v].t3 > 0) {
            printf("    savings (ticks) %-16s %d / %d = %.2f\n", v == 0 ? "vs C,D:" : "vs all:",
                   cr[v].t1, cr[v].t3, (double)cr[v].t1 / cr[v].t3);
        }
    }
    printf("    margin area (mean, first 10 return presentations): %.2f          %.2f\n",
           cr[0].auc, cr[1].auc);
    printf("    code preservation: cos_ref first return %.2f, mean over first %" PRIu32 " = %.2f\n",
           cos_ref1, n_ref, auc_ref);
    printf("  B learning (phase 2) vs A (phase 1), margin vs C,D, same target %.2f:\n", cr[0].target);
    printf("    ticks to criterion: A %d, B %d (-1 = not reached); learning area (first 10): A %.2f, B %.2f\n",
           cr[0].t1, t2_crit, lrn1, lrn2);
    printf("    end-of-phase margin: A %.2f, B %.2f (B vs all incl. A's old code: %.2f)\n", cr[0].own, own2_d,
           own2_a);

    printf("RESULT,seed=%" PRIu64 ",forget_mode=%" PRIu32 ",decay=%" PRIu32 ",explore=%" PRIu32
           ",overlap=%.2f,homeostasis=%" PRIu32 ",homeo_ratio=%" PRIu32,
           cfg->seed, cfg->forget_mode, cfg->decay, cfg->explore, (double)cfg->pattern_overlap,
           cfg->homeostasis, cfg->homeo_ratio);
    const char *suffix[2] = {"d", "a"};
    for (int v = 0; v < 2; v++) {
        printf(",own_%s=%.3f,n1_%s=%d,t1_%s=%d,n3_%s=%d,t3_%s=%d,probe_%s=%.3f,target_%s=%.3f,auc_%s=%.3f",
               suffix[v], cr[v].own, suffix[v], cr[v].n1, suffix[v], cr[v].t1, suffix[v], cr[v].n3,
               suffix[v], cr[v].t3, suffix[v], cr[v].probe, suffix[v], cr[v].target, suffix[v], cr[v].auc);
    }
    printf(",novel_d=%.3f,novel_a=%.3f", ex->ctrl_margin[CTRL_F][0], ex->ctrl_margin[CTRL_F][1]);
    /* cos-based fade test: A's probe vs its original response (cos_ref) against
     * F's end vs its start (ctrl_cos); -1 = undefined */
    printf(",cosp_a=%.3f,cos_f=%.3f", probe ? probe->cos_ref : -1.0, ex->ctrl_cos[CTRL_F]);
    /* unique-inputs-only probes (probe_unique): margins vs C, D; < -1.5 = off */
    printf(",uniq_a=%.3f,uniq_f=%.3f", ex->ctrl_margin[CTRL_AU][0], ex->ctrl_margin[CTRL_FU][0]);
    printf(",n2_d=%d,t2_d=%d,lrn1_d=%.3f,lrn2_d=%.3f,own2_d=%.3f,own2_a=%.3f", n2_crit, t2_crit, lrn1,
           lrn2, own2_d, own2_a);
    printf(",n_free=%.0f,b_from_a=%.3f,b_from_free=%.3f,b_from_prot=%.3f", diag->n_free, diag->b_from_a,
           diag->b_from_free, diag->b_from_prot);
    printf(",a_spikes_b=%.1f,a_frac_b=%.3f,aud_w0=%.2f,aud_w1=%.2f,aud_ltp=%.2f,aud_ltd=%.2f,aud_decay=%.2f"
           ",aud_scale=%.2f,aud_floor=%.2f,aud_removed=%.2f,aud_react=%.2f", diag->a_spikes_b, diag->a_frac_b,
           diag->aud_w0, diag->aud_w1, diag->aud_ltp, diag->aud_ltd, diag->aud_decay, diag->aud_scale,
           diag->aud_floor, diag->aud_removed, diag->aud_react);
    printf(",cos_ref1=%.3f,auc_ref=%.3f,react_withhold=%" PRIu64 ",unprot_probe=%" PRIu32
           ",prot_probe=%" PRIu32 ",protect_w=%.2f,shadow_ref=%" PRIu32 ",protect_src=%" PRIu32 "\n", cos_ref1, auc_ref,
           react_withhold, unprot_probe, prot_probe, (double)cfg->protect_w, cfg->shadow_ref, cfg->protect_src);
    free(p1);
    free(p2);
    free(p3);
}

/* ---- continual learning (protocol 2) ----------------------------------------- */

/* Pool per phase (protocol 2): state at the phase end, and what happened
 * during it (difference to the state at its start). Phase n_new = return. */
static void print_cl_pool(const Experiment *ex, const Config *cfg) {
    uint32_t n_ph = ex->n_new + (ex->n_ret ? 1 : 0);
    printf("  pool per phase: traces at the end, went dormant / evicted / deleted / reactivated during it,\n"
           "  traces from the returned patterns' unique inputs, age of the oldest trace (ticks)\n");
    for (uint32_t k = 0; k < n_ph; k++) {
        const ClPool *a = &ex->cl[k].pool;
        const ClPool *b = k + 1 < n_ph ? &ex->cl[k + 1].pool : &ex->pool_end;
        if (!a->set || !b->set) continue;
        char name = k < ex->n_new ? (char)('A' + 4 + k) : 'R';
        printf("    %c: pool %5u  dormant %5" PRIu64 "  evicted %5" PRIu64 "  deleted %5" PRIu64
               "  react %4" PRIu64 "  oldest %6u", name, b->count, b->dormant - a->dormant,
               b->evicted - a->evicted, b->deleted - a->deleted, b->reactivated - a->reactivated,
               b->oldest_age);
        for (uint32_t j = 0; j < ex->n_ret; j++) printf("  %c %4u", (char)('A' + ex->ret[j]), b->traces[j]);
        printf("\n");
        printf("CLP,seed=%" PRIu64 ",phase=%u,name=%c,pool=%u,dormant=%" PRIu64 ",evicted=%" PRIu64
               ",deleted=%" PRIu64 ",react=%" PRIu64 ",oldest=%u", cfg->seed, k, name, b->count,
               b->dormant - a->dormant, b->evicted - a->evicted, b->deleted - a->deleted,
               b->reactivated - a->reactivated, b->oldest_age);
        for (uint32_t j = 0; j < ex->n_ret; j++) printf(",tr_%c=%u", (char)('A' + ex->ret[j]), b->traces[j]);
        printf("\n");
    }
}

/* Collects into list the result indices of pattern p's non-probe
 * presentations with index in [from, to]; returns how many. */
static uint32_t collect(const Experiment *ex, uint32_t p, uint32_t from, uint32_t to, uint32_t *list) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < ex->n_results; i++) {
        const PresentationResult *r = &ex->results[i];
        if (r->pattern == p && !r->probe && r->index >= from && r->index <= to) list[n++] = i;
    }
    return n;
}

/* Return phase (cl_return): per returned pattern, ticks to criterion when it
 * was first learned and when it returns, its probe margin just before the
 * return (vs Z's), and cos_ref (similarity to its old code). */
static void print_cl_return(const Experiment *ex, const Config *cfg, double target, uint32_t *list) {
    if (!ex->n_ret) return;
    const ClPhase *ret = &ex->cl[ex->n_new], *prev = &ex->cl[ex->n_new - 1];
    printf("  return phase (%s + C, D): ticks to criterion first learning -> return, probe margin\n"
           "  before the return (Z), margin of the first return presentation, cos_ref first / mean of 10\n",
           cfg->cl_return);
    for (uint32_t j = 0; j < ex->n_ret; j++) {
        uint32_t p = ex->ret[j], n;
        /* First learning: A in A/B/A phase 1, B in phase 2, a new pattern in its own phase. */
        if (p == 0) n = collect(ex, 0, 0, ex->withhold_from - 1, list);
        else if (p == 1) n = collect(ex, 1, ex->withhold_from, ex->withhold_to - 1, list);
        else n = collect(ex, p, ex->cl[p - 4].first, ex->cl[p - 4].last, list);
        int n_first, t_first, n_ret, t_ret;
        find_criterion(ex, list, n, 0, target, &n_first, &t_first);
        n = collect(ex, p, ret->first, ret->last, list);
        find_criterion(ex, list, n, 0, target, &n_ret, &t_ret);
        double m1 = n ? end_margin(&ex->results[list[0]], 0) : -2.0;
        double cos1 = n ? ex->results[list[0]].cos_ref : -1.0, cos10 = 0.0;
        uint32_t c = 0;
        for (uint32_t k = 0; k < n && k < 10; k++) { cos10 += ex->results[list[k]].cos_ref; c++; }
        cos10 = c ? cos10 / c : -1.0;
        double end = mean_end_margin(ex, list, n, n > 3 ? n - 3 : 0, 0);
        char name = (char)('A' + p);
        printf("    %c: t %5d -> %5d  probe %+5.2f (Z %+5.2f)  first %+5.2f  cos_ref %.2f / %.2f  end %+5.2f\n",
               name, t_first, t_ret, prev->old_margin[p], prev->z_margin, m1, cos1, cos10, end);
        printf("RET,seed=%" PRIu64 ",pat=%c,t_first=%d,t_ret=%d,probe=%.3f,z=%.3f,m1=%.3f,cos1=%.3f"
               ",cos10=%.3f,end=%.3f,n_free=%u\n", cfg->seed, name, t_first, t_ret, prev->old_margin[p],
               prev->z_margin, m1, cos1, cos10, end, ret->n_free);
    }
}

void experiment_print_continual(const Experiment *ex, const Config *cfg) {
    if (!ex->n_new) return;
    /* Same bar as for A in phase 1 and B in phase 2: margin vs C, D >=
     * crit_frac * A's own end-of-phase-1 margin (mean of A's last 3). */
    uint32_t *list = calloc(ex->n_results, sizeof *list);
    if (!list) return;
    uint32_t n = 0;
    for (uint32_t i = 0; i < ex->n_results && ex->results[i].index < ex->withhold_from; i++)
        if (ex->results[i].pattern == 0) list[n++] = i;
    double target = ex->crit_frac * mean_end_margin(ex, list, n, n > 3 ? n - 3 : 0, 0);

    printf("  continual learning (%s): per new pattern, free neurons at its start, ticks to "
           "criterion\n  (target %.2f), end margin vs C,D, where it lands (free / A / B / C,D / "
           "older new),\n  and how many older patterns are still recognizable (probe margin > Z's)\n",
           cfg->cl_schedule ? "all learned + new" : "new + C, D", target);
    for (uint32_t k = 0; k < ex->n_new; k++) {
        const ClPhase *c = &ex->cl[k];
        uint32_t np = 4 + k;
        n = 0;
        for (uint32_t i = 0; i < ex->n_results; i++) {
            const PresentationResult *r = &ex->results[i];
            if (r->index >= c->first && r->index <= c->last && r->pattern == np && !r->probe)
                list[n++] = i;
        }
        int n_crit, t_crit;
        find_criterion(ex, list, n, 0, target, &n_crit, &t_crit);
        double own = mean_end_margin(ex, list, n, n > 3 ? n - 3 : 0, 0);
        uint32_t old_n = 0, old_ok = 0;
        double old_sum = 0;
        for (uint32_t p = 0; p < ex->n_patterns; p++) {
            if (c->old_margin[p] < -1.5) continue;
            old_n++;
            old_sum += c->old_margin[p];
            old_ok += c->z_margin > -1.5 && c->old_margin[p] > c->z_margin;
        }
        char name = (char)('A' + np);
        printf("    %c: free %3u  t %5d  end %+5.2f  lands %3.0f/%3.0f/%3.0f/%3.0f/%3.0f%%  "
               "Z %+5.2f  older recognizable %u/%u (mean %+5.2f)\n",
               name, c->n_free, t_crit, own, 100 * c->land[0], 100 * c->land[1], 100 * c->land[2],
               100 * c->land[3], 100 * c->land[4], c->z_margin, old_ok, old_n,
               old_n ? old_sum / old_n : 0.0);
        printf("CL,seed=%" PRIu64 ",phase=%u,new=%c,n_free=%u,t_new=%d,own_new=%.3f,z=%.3f"
               ",land_free=%.3f,land_a=%.3f,land_b=%.3f,land_cd=%.3f,land_new=%.3f"
               ",old_n=%u,old_ok=%u,old_mean=%.3f",
               cfg->seed, k, name, c->n_free, t_crit, own, c->z_margin, c->land[0], c->land[1],
               c->land[2], c->land[3], c->land[4], old_n, old_ok, old_n ? old_sum / old_n : 0.0);
        for (uint32_t p = 0; p < ex->n_patterns; p++)
            if (c->old_margin[p] > -1.5) printf(",m_%c=%.3f", (char)('A' + p), c->old_margin[p]);
        printf("\n");
    }
    print_cl_pool(ex, cfg);
    print_cl_return(ex, cfg, target, list);
    free(list);
}
