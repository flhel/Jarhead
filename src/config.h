#ifndef JARHEAD_CONFIG_H
#define JARHEAD_CONFIG_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/*
 * All tunable parameters live in this ONE list (an "X-macro").
 *
 * Each line is   X(type, name, default, help)
 *
 * The list itself generates no code. Elsewhere we temporarily #define X to
 * something and then write CONFIG_PARAMS(X), which pastes the list in, with X
 * expanded once per line. This happens several times:
 *   - in the Config struct below: X becomes a field declaration,
 *   - in config_defaults():       X becomes ".name = default,",
 *   - in the argument parser:     X becomes "if arg is --name, parse it",
 *   - in config_print():          X becomes "print name=value".
 * So adding a parameter means adding exactly one line here; parsing, --help
 * and the CSV header pick it up automatically.
 *
 * Supported types: u32, u64, float, str (see the cfg_* typedefs below).
 */
#define CONFIG_PARAMS(X)                                                                  \
    /* --- run control --- */                                                             \
    X(str,   preset,          "default", "named configuration applied before the other "  \
                                         "args: default, main512 (config.c)")           \
    X(u64,   seed,            1,         "RNG seed (same seed + params = same run)")     \
    X(u32,   n_ticks,         60000,     "number of simulation ticks")                   \
    X(str,   run_name,        "run",     "prefix for output files")                      \
    X(str,   out_dir,         "results", "directory for CSV output (must be creatable)") \
    X(u32,   log_raster,      0,         "1 = also write <run_name>_raster.csv")         \
    X(u32,   log_ticks,       1,         "1 = write <run_name>_ticks.csv (0 for sweeps)") \
    /* --- network size and initial wiring --- */                                        \
    X(u32,   n_input,         64,        "number of input neurons")                      \
    X(u32,   n_hidden,        256,       "number of LIF (hidden) neurons")               \
    X(u32,   max_out,         160,       "max outgoing synapses per neuron (slot block)")\
    X(float, p_input,         0.50f,     "probability of each input->hidden synapse")    \
    X(float, p_recurrent,     0.05f,     "probability of each hidden->hidden synapse")   \
    X(float, w_in_min,        0.05f,     "min initial input->hidden weight")             \
    X(float, w_in_max,        0.15f,     "max initial input->hidden weight")             \
    X(float, w_rec_min,       0.05f,     "min initial hidden->hidden weight")            \
    X(float, w_rec_max,       0.20f,     "max initial hidden->hidden weight")            \
    /* --- LIF neuron model --- */                                                       \
    X(float, v_decay,         0.90f,     "fraction of membrane potential kept per tick") \
    X(float, v_thresh,        1.00f,     "initial firing threshold")                     \
    X(float, v_reset,         0.00f,     "membrane potential right after a spike")       \
    X(u32,   refractory,      2,         "ticks a neuron stays silent after a spike")    \
    X(float, trace_decay,     0.80f,     "per-tick decay of the fast spike trace (STDP)")\
    X(float, rate_alpha,      0.002f,    "smoothing of firing-rate average (~1/a ticks)")\
    /* --- energy budget (k-winners-take-all) --- */                                     \
    X(u32,   k_winners,       16,        "max hidden spikes per tick (0 = no budget)")   \
    X(float, loser_keep,      0.5f,      "fraction of potential a losing candidate keeps")\
    /* --- Hebbian learning (STDP) --- */                                                \
    X(u32,   learn,           1,         "1 = STDP on, 0 = weights frozen")              \
    X(u32,   input_rule,      1,         "input->hidden rule: 0 = pair STDP, "            \
                                         "1 = post-triggered (Diehl & Cook)")            \
    X(float, a_plus,          0.010f,    "LTP rate, input->hidden (input_rule 0)")       \
    X(float, a_minus,         0.012f,    "LTD rate, input->hidden (input_rule 0)")       \
    X(float, eta_post,        0.001f,    "learning rate, input_rule 1")                  \
    X(float, post_target,     0.4f,      "input_rule 1: pre traces above this grow, "     \
                                         "below shrink")                                 \
    X(float, ltd_gate,        0.0f,      "input_rule 1: depression scaled by "            \
                                         "clamp((rate_avg[pre] - input_noise) / ltd_gate,"\
                                         " 0, 1), so never-active inputs are not "        \
                                         "weakened (0 = off)")                           \
    X(float, idf_ref,         0.0f,      "IDF weighting: input LTP * min(1, idf_ref / "   \
                                         "input frequency), learning.h (0 = off)")      \
    X(u32,   idf_mode,        0,         "IDF: 0 = scale LTP, 1 = scale the input's trace "\
                                         "in the rule (shared inputs get weakened)")      \
    X(float, idf_alpha,       0.05f,     "IDF: rate of the running input frequency "     \
                                         "(per presentation)")                          \
    X(float, w_in_floor,      0.03f,     "never-consolidated input synapses are kept at " \
                                         "or above this weight (0 = off)")               \
    X(float, w_in_floor_rel,  0.0f,      "relative input floor: per neuron min(w_in_floor,"\
                                         " this * mean input weight) (0 = off)")        \
    X(float, a_plus_rec,      0.010f,    "LTP rate, hidden->hidden synapses (0 = fixed)")\
    X(float, a_minus_rec,     0.024f,    "LTD rate, hidden->hidden synapses")            \
    X(u32,   stdp_soft,       0,         "0 = additive STDP + clip, 1 = soft bounds")    \
    X(float, w_max,           0.3f,      "upper weight bound (keep well below v_thresh)")\
    X(float, stdp_trace_min,  0.01f,     "pre traces below this are skipped (speed)")    \
    /* --- homeostasis (slow) --- */                                                     \
    X(u32,   homeostasis,     1,         "1 = homeostasis on, 0 = off")                  \
    X(u32,   homeo_ratio,     200,       "homeostasis runs once per this many ticks "     \
                                         "(STDP runs every tick)")                       \
    X(float, target_rate,     0.0f,      "target firing rate (0 = auto: target_frac * "   \
                                         "budget limit k/n_hidden * present/(present+gap))")\
    X(float, target_frac,     0.72f,     "auto target_rate as a fraction of the budget "  \
                                         "limit (0.72 = 0.03 at k 16, n_hidden 256)")    \
    X(float, eta_thr,         0.05f,     "threshold step: thr += eta*(rate - target)")   \
    X(float, thr_min,         0.2f,      "lowest allowed threshold")                     \
    X(float, thr_max,         5.0f,      "highest allowed threshold")                    \
    X(float, eta_scale,       0.1f,      "synaptic scaling: fraction of gap to target "   \
                                         "closed per update (1 = full normalization)")   \
    X(float, scale_target,    0.0f,      "target total incoming weight per neuron "       \
                                         "(0 = each neuron keeps its initial total)")    \
    X(float, protect_w,       0.5f,      "threshold LOWERING is divided by 1 + dormant "   \
                                         "weight / protect_w (reserved neurons; 0 = off)")\
    X(u32,   protect_src,     2,         "weight used by protect_w: 0 = dormant weight, " \
                                         "1 = forgotten consolidated weight (decaying + " \
                                         "dormant; dormant_pool.h), 2 = disuse: "        \
                                         "w_peak ramped by ticks since last use")        \
    X(u32,   protect_ltp,     0,         "1 = input LTP onto a forgetting neuron is "     \
                                         "divided by the same factor (learning.h)")      \
    X(u32,   protect_in_only, 1,         "1 = only input synapses (and input traces) "   \
                                         "count toward the protection weight")           \
    X(float, protect_floor,   0.9f,      "neurons with protection weight may not lower "  \
                                         "their threshold below this * their threshold " \
                                         "from before (0 = off)")                        \
    X(u32,   protect_grace,   1000,      "protect_src 2: ticks without use before the "   \
                                         "protection starts to ramp up")                 \
    X(u32,   protect_ramp,    2000,      "protect_src 2: ticks from 0 to full w_peak "    \
                                         "(grace + ramp = 3000 = decay_delay)")          \
    X(u32,   scale_mode,      1,         "0 = scale up and down, 1 = ceiling: only "       \
                                         "scale down (lets unused weights decay)")       \
    X(u32,   scale_recurrent, 0,         "1 = scaling also covers hidden->hidden "        \
                                         "synapses, 0 = input->hidden only")             \
    /* --- leaky memory: decay, dormant pool, reactivation (dormant_pool.h) --- */      \
    X(u32,   forget_mode,     2,         "below dormant_thresh: 0 = keep, 1 = delete, "   \
                                         "2 = dormant pool")                             \
    X(u32,   decay,           1,         "1 = unused synapses decay, 0 = no decay")      \
    X(u32,   decay_interval,  10,        "ticks between maintenance passes")             \
    X(u32,   decay_delay,     3000,      "ticks without use before decay starts")        \
    X(float, decay_rate,      0.002f,    "fraction of weight lost per pass once unused") \
    X(float, decay_rate_in,   0.0f,      "decay rate for input synapses only (0 = same "  \
                                         "as decay_rate)")                               \
    X(float, dormant_thresh,  0.03f,     "weight below which a synapse goes dormant")    \
    X(float, consolidation_rate, 0.002f, "per pass: w_peak += rate * (w - w_peak) "       \
                                         "while w > w_peak")                             \
    X(u32,   pool_capacity,   4096,      "max dormant traces; when full the oldest is "   \
                                         "freed")                                        \
    X(float, pool_min_peak,   0.2f,      "only synapses with w_peak >= this can go "      \
                                         "dormant/deleted (keep >= max initial weight)")\
    X(float, cons_rel,        0.0f,      "relative consolidation: w_peak >= cons_rel * " \
                                         "the neuron's largest w_peak (0 = fixed "       \
                                         "pool_min_peak)")                              \
    X(float, cons_min,        0.15f,     "relative consolidation: lowest bar (keep >= "  \
                                         "max initial weight, else churn)")             \
    X(float, react_trace_min, 0.3f,      "reactivate when post fires and trace[pre] >= " \
                                         "this (pre fired within ~5 ticks); also = use")\
    X(float, react_scale,     1.0f,      "reactivated weight = react_scale * w_peak")    \
    X(u32,   react_trigger,   1,         "0 = post spike, 1 = shadow drive of dormant "  \
                                         "traces (dormant_pool.h)")                    \
    X(float, shadow_frac,     3.0f,      "shadow drive >= shadow_frac * threshold "      \
                                         "reactivates (noise must stay far below it)")\
    X(u32,   shadow_ref,      1,         "shadow check against 0 = current threshold, "   \
                                         "1 = threshold stored when the trace went dormant")\
    /* --- random exploration: sprouting and pruning (exploration.h) --- */            \
    X(u32,   explore,         1,         "1 = sprout new weak synapses and prune unused " \
                                         "never-consolidated ones, 0 = off")            \
    X(float, sprout_rate,     0.2f,      "new synapses tried per tick (expected value)")  \
    X(float, sprout_w,        0.05f,     "initial weight of a sprouted synapse")          \
    X(u32,   probation_ticks, 20000,     "weak (< dormant_thresh), never-consolidated "   \
                                         "synapses that stayed weak this long are pruned")\
    /* --- input --- */                                                                   \
    X(u32,   n_patterns,      4,         "number of input patterns")                     \
    X(u32,   pattern_order,   1,         "0 = fixed cycle A,B,C,D,A,..., "                \
                                         "1 = random order (shuffled each cycle)")       \
    X(float, pattern_density, 0.25f,     "fraction of input neurons active in a pattern")\
    X(float, pattern_overlap, 0.0f,      "fraction of each pattern's active inputs "      \
                                         "shared by ALL patterns (0 = disjoint)")        \
    X(float, input_rate,      0.20f,     "spike prob/tick of an active input neuron")    \
    X(float, input_noise,     0.01f,     "spike prob/tick of an inactive input neuron")  \
    X(u32,   present_ticks,   200,       "ticks a pattern is presented")                 \
    X(u32,   gap_ticks,       100,       "ticks of noise-only input between patterns")   \
    X(u32,   withhold_from,   0,         "pattern A is not shown in presentations "       \
                                         "[withhold_from, withhold_to) (step 5 check)")  \
    X(u32,   withhold_to,     0,         "end of the withhold window (0 = no window)") \
    X(u32,   probe,           1,         "1 = last presentation of the withhold window " \
                                         "shows A with all plasticity frozen (a test)") \
    /* --- step 6: A/B/A savings protocol (experiment.h) --- */                          \
    X(u32,   protocol,        0,         "0 = patterns interleaved (+ optional withhold), "\
                                         "1 = A/B/A with distractors C, D, 2 = A/B/A then "\
                                         "continual learning (cl_*)")                    \
    X(u32,   p1_presentations, 80,       "A/B/A phase 1: A, C, D")                         \
    X(u32,   p2_presentations, 80,       "A/B/A phase 2: B, C, D (A absent; ends with probe)")\
    X(u32,   p3_presentations, 100,      "A/B/A phase 3: A, B, C, D")                      \
    X(u32,   novel_probe,     1,         "A/B/A: 2 frozen probes of a never-learned "     \
                                         "pattern F (start/end of phase 2) as the level "\
                                         "of 'forgotten'; needs room for F's inputs")    \
    X(u32,   probe_unique,    0,         "A/B/A: also probe A and F with their shared "   \
                                         "inputs removed (4 more frozen probes)")        \
    X(float, crit_frac,       0.8f,      "criterion: margin >= crit_frac * A's own margin "\
                                         "at the end of phase 1 (self-calibrating) ...")\
    X(u32,   crit_check_ticks, 10,       "margin checked every this many ticks within "  \
                                         "an A presentation (ticks-to-criterion)")       \
    X(u32,   crit_run,        3,         "... on this many consecutive A presentations")   \
    /* --- continual learning (protocol 2, experiment.h) --- */                          \
    X(u32,   cl_new,          11,        "protocol 2: new patterns E, F, ... introduced "  \
                                         "one per phase after A/B/A")                    \
    X(u32,   cl_cycles,       20,        "protocol 2: cycles per phase (each shows every "  \
                                         "allowed pattern once)")                        \
    X(u32,   cl_schedule,     0,         "protocol 2: 0 = new pattern + C, D (older ones "  \
                                         "only as frozen probes), 1 = all learned + new")\
    X(str,   cl_return,       "",        "protocol 2: older patterns brought back after "  \
                                         "the last new one, as letters, e.g. AHM (with "  \
                                         "C, D); empty = no return phase")

/* C types behind the type names used in the list above. */
typedef uint32_t    cfg_u32;
typedef uint64_t    cfg_u64;
typedef float       cfg_float;
typedef const char *cfg_str; /* points into argv or a string literal; never freed */

typedef struct {
#define X(type, name, def, help) cfg_##type name;
    CONFIG_PARAMS(X)
#undef X
} Config;

/* A Config filled with the documented defaults. */
Config config_defaults(void);

/*
 * Parses arguments of the form --name=value into cfg.
 * Returns 0 on success, 1 if --help was printed (caller should exit normally),
 * -1 on error (message already printed to stderr).
 */
int config_parse_args(Config *cfg, int argc, char **argv);

/* Sanity checks (ranges, min <= max ...). Prints problems to err. */
bool config_validate(const Config *cfg, FILE *err);

/* Writes one "<prefix>name=value" line per parameter. */
void config_print(const Config *cfg, FILE *f, const char *line_prefix);

void config_print_help(FILE *f);

#endif
