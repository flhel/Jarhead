#ifndef JARHEAD_EXPERIMENT_H
#define JARHEAD_EXPERIMENT_H

#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "network.h"
#include "rng.h"

/*
 * Input patterns, presentation schedule and representation metrics.
 *
 * Patterns: each has K = round(pattern_density * n_input) active inputs.
 * S = round(pattern_overlap * K) of them are shared by ALL patterns, the
 * other K - S are unique to the pattern. pattern_overlap = 0 gives disjoint
 * patterns; pairwise input overlap (Jaccard) is S / (2K - S).
 *
 * Schedule: presentation i lasts present_ticks (pattern on) + gap_ticks
 * (noise only). pattern_order 0 shows A,B,C,D,A,B,...; pattern_order 1
 * shuffles the order within every cycle of n_patterns presentations, so all
 * patterns are shown equally often but no fixed sequence can be learned.
 *
 * Response set: after each presentation, the top_n hidden neurons that fired
 * most during it (top_n = k_winners, or 16 if the budget is off).
 *
 * Metrics per presentation of pattern p:
 *   consistency = Jaccard(response set, last response set of the SAME pattern p)
 *                 -> high means p is always coded by the same neurons
 *   separation  = mean Jaccard(response set, last response set of each OTHER pattern)
 *                 -> LOW means different patterns use different neurons
 *   recognized  = the response set is more similar to p's last set than to
 *                 any other pattern's last set (nearest-set classification)
 * Jaccard(A, B) = |A and B| / |A or B|, between 0 (disjoint) and 1 (equal).
 *
 * The top-n response set is a noisy metric when ~60 neurons code a pattern
 * with nearly equal strength (which 16 of them win is partly luck), so there
 * are two metrics on the FULL spike-count vector as well:
 *   cos_same = cosine(count vector, last count vector of the same pattern)
 *   cos_diff = mean cosine(count vector, last count vector of each other pattern)
 *   recognized_cos = cos_same is larger than every cos with another pattern
 * cosine(a, b) = a.b / (|a| |b|): 1 = same shape, 0 = no common neurons.
 *
 * Assemblies (from spike counts, in consecutive windows of 5 cycles =
 * 5 * n_patterns presentations): each neuron's preferred pattern is the one
 * it fires most for (mean spikes per presentation), and its selectivity index
 *     SI = (r_pref - r_others) / (r_pref + r_others)
 * (r_others = mean over the other patterns) is 0 for a neuron that fires
 * equally for all patterns and 1 for one that fires only for its preferred
 * pattern. Assembly stability = fraction of neurons whose preferred pattern
 * is the same as in the previous window (counted over neurons active in both
 * windows, and separately over neurons that were selective, SI > 0.5).
 */
typedef struct {
    uint32_t index;        /* presentation number, from 0 */
    uint32_t pattern;      /* which pattern was shown */
    uint32_t tick_end;     /* last pattern-on tick */
    uint32_t hidden_spikes;
    uint32_t distinct;     /* hidden neurons that fired at least once */
    double   consistency;  /* < 0 if pattern p had no earlier response set */
    double   separation;   /* < 0 if no other pattern had a response set yet */
    int      recognized;   /* 1 / 0, or -1 if not all patterns had a set yet */
    double   cos_same;     /* < 0 if undefined (see above) */
    double   cos_diff;     /* < 0 if undefined */
    double   cos_other_max; /* highest cosine with another pattern, < 0 if undefined */
    double   cos_ref;      /* pattern A after the withhold window: cosine with A's
                              last response BEFORE the window (the original
                              assembly); < 0 otherwise */
    int      recognized_cos; /* 1 / 0, or -1 if not all patterns seen yet */
    int      probe;        /* 1 = frozen test presentation of A (see config: probe) */
    double   margin;       /* cos_same - cos_other_max (all other patterns), < -1 if undefined */
    double   margin_dist;  /* cos_same - max cosine with the distractors C, D only */
    /* Filled by main.c (not by experiment_observe), < 0 if undefined: */
    double   thr_a;        /* mean threshold of A's original assembly */
    double   prot_a;       /* mean protection weight of A's original assembly (main.c) */
    int      novel;        /* frozen control probe: 0 = no, 1 = F, 2 = A unique-only, 3 = F unique-only */
} PresentationResult;

/* Kinds of control probe (Experiment.ctrl_*). */
enum { CTRL_F, CTRL_AU, CTRL_FU, N_CTRL };

/*
 * Continual learning (protocol 2): after the A/B/A protocol, cl_new phases
 * each introduce one new pattern (pattern index 4 + k: E, F, G, ...). Phase k:
 *   Z1   frozen probe of the never-learned control pattern (row n_patterns +
 *        CTRL_F, called Z from here on; F in RESULTS.md [R6]-[R8])
 *   body cl_cycles cycles of the allowed patterns: the new one + C, D
 *        (cl_schedule 0) or every pattern learned so far + the new one (1)
 *   old  frozen probes of every older pattern except C, D: A, B, E, ...
 *   Z2   second frozen probe of Z
 * At Z1 every hidden neuron is assigned to the learned pattern it is
 * selective for (SI > 0.5 over the latest responses of all learned
 * patterns) or marked free. At Z2 the new pattern's latest response is split
 * by that assignment ("where it lands"). An older pattern counts as still
 * recognizable if its probe margin (vs all other learned patterns) is above
 * Z's margin measured the same way over the phase.
 *
 * Return phase (cl_return, e.g. "AHM"): after the last new pattern, one more
 * phase (index cl_new) brings the listed older patterns back:
 *   Z1   as above (neuron assignment, pool snapshot)
 *   body cl_cycles cycles of the returned patterns + C, D, all interleaved
 * Per returned pattern: ticks to criterion (same bar as everywhere) against
 * its first learning, and cos_ref = cosine of each return presentation with
 * the pattern's last trained response before it was dropped (its old code).
 */
enum { CL_NORMAL = 0, CL_OLD_PROBE, CL_Z1, CL_Z2 };
enum { CL_MAX_RETURN = 8 };

/* Dormant-pool state at one point of protocol 2, filled by main.c
 * (experiment.c knows nothing about the pool). Counters are cumulative. */
typedef struct {
    bool     set;
    uint32_t count;                  /* traces in the pool */
    uint64_t dormant, evicted, deleted, reactivated;
    uint32_t traces[CL_MAX_RETURN];  /* traces from each returned pattern's unique inputs */
    uint32_t oldest_age;             /* ticks since the oldest trace went dormant; 0 = empty */
} ClPool;

typedef struct {
    ClPool   pool;            /* pool state at the start of the phase (Z1) */
    uint32_t first, last;     /* presentation range of the phase (Z1 .. Z2) */
    uint32_t n_free;          /* free neurons at the start of the phase */
    double   z_margin;        /* Z's margin over the phase (vs all learned), < -1.5 undefined */
    double   land[5];         /* share of the new pattern's spikes from free neurons, A's,
                                 B's, C/D's, older new patterns' neurons; -1 = no spikes */
    double   old_margin[64];  /* per older pattern: probe margin; < -1.5 = not probed */
} ClPhase;

/* One closed assembly window (5 cycles). */
typedef struct {
    uint32_t end_presentation; /* index of the last presentation in the window */
    uint32_t active;           /* neurons that fired in the window */
    uint32_t selective;        /* of those, SI > 0.5 */
    double   mean_si;
    double   stability_all;    /* < 0 for the first window */
    double   stability_sel;    /* < 0 for the first window */
} WindowResult;

typedef struct {
    uint32_t n_patterns, n_input, n_hidden, top_n;
    uint8_t *patterns;   /* n_patterns rows of n_input bytes: patterns[p*n_input + i] */
    uint8_t *silence;    /* all-zero input row for the gaps */
    uint32_t *schedule;  /* pattern shown in presentation i */
    uint32_t n_schedule; /* presentations that fit into n_ticks (started ones) */
    uint32_t n_complete; /* presentations whose pattern-on phase ends within n_ticks */
    uint32_t *count;     /* spikes per hidden neuron in the current presentation */
    uint8_t *cur_set;    /* scratch: response set being evaluated */
    uint8_t *last_set;   /* n_patterns rows of n_hidden: latest response set per pattern */
    uint8_t *has_set;    /* per pattern: 1 once last_set holds a real set */
    uint32_t *last_count; /* n_patterns rows of n_hidden: latest count vector per pattern */
    uint32_t *last_eval_count; /* counts of the most recently evaluated presentation */
    uint32_t *ref_a;     /* A's count vector from its last presentation before the
                            withhold window (reference for cos_ref) */
    bool     has_ref_a;
    uint32_t withhold_from, withhold_to;
    uint8_t *orig_a;     /* per hidden neuron: 1 = selective A neuron (pref A, SI > 0.5)
                            at A's last presentation before the withhold window */
    uint32_t probe_index; /* presentation shown as frozen A probe, or UINT32_MAX */
    /* Control probes (A/B/A): frozen presentations of extra patterns, each shown
     * twice in phase 2 (first and second probe) and judged like A's probe:
     *   margin = cos(second, first) - max cos(second, other patterns' last response)
     *   CTRL_F  (novel_probe): the never-learned pattern F; its margin over the
     *           same time gap as A's is the level of "forgotten" (fadN).
     *   CTRL_AU, CTRL_FU (probe_unique): A and F with their shared inputs
     *           removed (unique inputs only), to compare A and F on a scale where
     *           shared inputs cannot dominate the response.
     * Kind k uses pattern row n_patterns + k and schedule value n_patterns + k.
     * Phase 2 layout: F1, [AU1, FU1,] ... B/C/D ..., [AU2, FU2,] F2, A probe. */
    uint32_t ctrl_idx[N_CTRL][2];   /* presentation of first / second probe; UINT32_MAX = none */
    uint32_t *ctrl_ref;             /* N_CTRL rows of n_hidden: counts at the first probe */
    double   ctrl_margin[N_CTRL][2]; /* at the second probe: [0] vs C, D; [1] vs all; < -1.5 undefined */
    double   ctrl_cos[N_CTRL];      /* cos(second, first); < 0 undefined */
    /* Continual learning (protocol 2, see ClPhase). */
    uint32_t n_new;            /* new patterns (0 unless protocol 2) */
    uint32_t cl_from;          /* first presentation of the continual part */
    uint8_t  *cl_role;         /* per presentation: CL_NORMAL / CL_OLD_PROBE / CL_Z1 / CL_Z2 */
    uint32_t *cl_phase;        /* per presentation: continual phase, or UINT32_MAX */
    int32_t  *cl_pref;         /* per hidden neuron: assigned pattern at the current phase start, -1 = free */
    ClPhase  *cl;              /* per phase; cl[n_new] = return phase (if n_ret > 0) */
    uint32_t n_ret;            /* returned patterns (cl_return); 0 = no return phase */
    uint32_t ret[CL_MAX_RETURN]; /* their pattern indices */
    uint32_t *ret_ref;         /* n_ret rows of n_hidden: last trained response before the return */
    ClPool   pool_end;         /* pool state at the end of the run (main.c) */
    /* A/B/A criterion (evaluated after the run, experiment_print_aba):
     * during every A (and B) presentation the margin of the counts accumulated so far
     * is recorded at checkpoints every crit_check ticks, in two versions:
     * chk[0] = vs distractors C, D only; chk[1] = vs all other patterns.
     * chk[v][presentation * n_checks + k], -2 = undefined. */
    float    crit_frac;
    uint32_t crit_run, crit_check, n_checks, present_ticks;
    float   *chk[2];
    /* Assembly windows of win_len = 5 * n_patterns presentations. */
    uint32_t win_len;
    double  *resp;       /* n_hidden rows of n_patterns: spikes summed over the window */
    uint32_t *resp_n;    /* per pattern: presentations inside the window */
    int32_t *pref;       /* per neuron: preferred pattern in the last closed window, -1 = silent */
    float   *si;         /* per neuron: selectivity index in the last closed window */
    WindowResult *windows;
    uint32_t n_windows;
    PresentationResult *results; /* one per completed presentation */
    uint32_t n_results;
} Experiment;

/* Creates the patterns and the presentation schedule. */
bool experiment_init(Experiment *ex, const Config *cfg, Rng *rng);
void experiment_free(Experiment *ex);

/* True during the frozen probe presentation (all plasticity must be off). */
bool experiment_is_probe(const Experiment *ex, const Config *cfg, uint32_t tick);

/* Input row for this tick (a pattern or silence); sets *pattern_out and *on. */
const uint8_t *experiment_input(const Experiment *ex, const Config *cfg, uint32_t tick,
                                uint32_t *pattern_out, bool *on);

/* Call every tick after network_step. Counts spikes while a pattern is on and
 * evaluates the presentation on its last pattern-on tick. Returns the new
 * result, or NULL if no presentation ended this tick. */
const PresentationResult *experiment_observe(Experiment *ex, const Config *cfg,
                                             const Network *net, uint32_t tick);

/* Prints the representation summary (consistency, separation, cosine,
 * assemblies, recurrent weights between assemblies, tuning). */
void experiment_print_summary(const Experiment *ex, Network *net, const Config *cfg);

/* Per-run diagnostics collected by main.c for the A/B/A RESULT line. */
typedef struct {
    /* Where B lands (b_landing): share of B's spikes from A's original
     * assembly / free neurons / forgetting neurons; -1 if B evoked none. */
    double b_from_a, b_from_free, b_from_prot;
    double n_free;          /* free neurons at the end of phase 1 */
    /* A's original neurons during phase 2, per B presentation: */
    double a_spikes_b;      /* their spikes */
    double a_frac_b;        /* fraction of them that fired at least once */
    /* Weight audit of A's input synapses onto A's original neurons over
     * phase 2 (network.h WeightAudit): total weight at the start / at the
     * probe, and the changes by cause. */
    double aud_w0, aud_w1, aud_ltp, aud_ltd, aud_decay, aud_scale, aud_floor, aud_removed,
           aud_react;
} AbaDiag;

/* A/B/A result (protocol 1): criterion, probe, code preservation; also one
 * machine-readable "RESULT," line for aggregating seeds. */
/* True if the novel pattern F is used: protocol 1, novel_probe on, and F's
 * unique inputs fit next to the other patterns' (needs pattern_overlap > 0
 * with the default sizes). */
bool experiment_novel_fits(const Config *cfg);
/* Number of frozen control probes added to phase 2: 0 (no F), 2 (F only) or
 * 6 (F + unique-only A and F, probe_unique). main.c lengthens phase 2 by it. */
uint32_t experiment_ctrl_probes(const Config *cfg);

/* Presentations added by the continual-learning phases (protocol 2), else 0. */
uint32_t experiment_cl_length(const Config *cfg);

/* Parses cl_return (e.g. "AHM") into pattern indices; returns how many, or -1
 * if a letter is not A, B or a new pattern (C, D are shown anyway), appears
 * twice, or there are more than CL_MAX_RETURN. */
int experiment_parse_return(const char *s, uint32_t cl_new, uint32_t *out);

/* Continual-learning result (protocol 2): one "CL," line per phase. */
void experiment_print_continual(const Experiment *ex, const Config *cfg);

void experiment_print_aba(const Experiment *ex, const Config *cfg, uint64_t react_withhold,
                          uint32_t unprot_probe, uint32_t prot_probe, const AbaDiag *diag);

#endif
