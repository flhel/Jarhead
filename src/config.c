#include "config.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

Config config_defaults(void) {
    Config c = {
#define X(type, name, def, help) .name = def,
        CONFIG_PARAMS(X)
#undef X
    };
    return c;
}

/* ---- one parse/print function per supported type ---------------------- */
/* The X-macros below call parse_<type> / print_<type> via token pasting (##). */

static bool parse_u64(const char *s, cfg_u64 *out) {
    if (*s == '\0' || *s == '-') return false; /* strtoull would accept "-1" */
    char *end;
    errno = 0;
    unsigned long long v = strtoull(s, &end, 10);
    if (*end != '\0' || errno != 0) return false;
    *out = (cfg_u64)v;
    return true;
}

static bool parse_u32(const char *s, cfg_u32 *out) {
    cfg_u64 v;
    if (!parse_u64(s, &v) || v > UINT32_MAX) return false;
    *out = (cfg_u32)v;
    return true;
}

static bool parse_float(const char *s, cfg_float *out) {
    if (*s == '\0') return false;
    char *end;
    errno = 0;
    float v = strtof(s, &end);
    if (*end != '\0' || errno != 0) return false;
    *out = v;
    return true;
}

static bool parse_str(const char *s, cfg_str *out) {
    if (*s == '\0') return false;
    *out = s; /* argv strings live until the program ends, so no copy needed */
    return true;
}

static void print_u32(FILE *f, cfg_u32 v)     { fprintf(f, "%" PRIu32, v); }
static void print_u64(FILE *f, cfg_u64 v)     { fprintf(f, "%" PRIu64, v); }
static void print_float(FILE *f, cfg_float v) { fprintf(f, "%g", (double)v); }
static void print_str(FILE *f, cfg_str v)     { fprintf(f, "%s", v); }

/* ---- public functions ---------------------------------------------------- */

/*
 * Named configurations (--preset=name). A preset is just a list of
 * --name=value arguments, applied before the command line, so any argument
 * given explicitly still overrides it.
 *
 * main512: the main configuration since 2026-12-12. 512 hidden neurons with
 *   the energy budget of the 256-neuron network (k 16), so assemblies keep
 *   their size and ~20 neurons stay free for new patterns (RESULTS.md,
 *   "Capacity"). Per-neuron settings are scaled to match the 256 network:
 *   max_out 320 (input neurons still reach half the hidden layer),
 *   p_recurrent 0.025 (same recurrent fan-in), pool_capacity 8192 and
 *   sprout_rate 0.4 (same per neuron). target_rate stays auto (0.015 here).
 *   Protection is off (protect_w 0, protect_floor 0): with free neurons and a
 *   learnable B it has no measurable effect (RESULTS.md [R9]); it only matters
 *   when capacity is exhausted.
 */
static const char *const PRESET_MAIN512[] = {
    "--n_hidden=512", "--k_winners=16", "--target_rate=0", "--max_out=320",
    "--p_recurrent=0.025", "--pool_capacity=8192", "--sprout_rate=0.4",
    "--protect_w=0", "--protect_floor=0", NULL};

static int parse_list(Config *cfg, int argc, char **argv);

/* Applies --preset=... if it is among the arguments; returns -1 on an unknown name. */
static int apply_preset(Config *cfg, int argc, char **argv) {
    const char *name = NULL;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--preset=", 9) == 0) name = argv[i] + 9;
    }
    if (!name || strcmp(name, "default") == 0) return 0;
    if (strcmp(name, "main512") == 0) {
        int n = 0;
        while (PRESET_MAIN512[n]) n++;
        /* parse_list skips argv[0] like a real command line; the cast is safe
         * because parsing only reads the strings. */
        char *list[16] = {"preset"};
        for (int i = 0; i < n; i++) list[i + 1] = (char *)PRESET_MAIN512[i];
        return parse_list(cfg, n + 1, list);
    }
    fprintf(stderr, "error: unknown preset '%s' (known: default, main512)\n", name);
    return -1;
}

int config_parse_args(Config *cfg, int argc, char **argv) {
    if (apply_preset(cfg, argc, argv) < 0) return -1;
    return parse_list(cfg, argc, argv);
}

static int parse_list(Config *cfg, int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            config_print_help(stdout);
            return 1;
        }
        const char *eq = strchr(arg, '=');
        if (strncmp(arg, "--", 2) != 0 || eq == NULL) {
            fprintf(stderr, "error: expected --name=value, got '%s' (try --help)\n", arg);
            return -1;
        }
        const char *key = arg + 2;
        size_t key_len = (size_t)(eq - key);
        const char *val = eq + 1;
        bool matched = false;

#define X(type, name, def, help)                                                 \
        if (!matched && key_len == strlen(#name) && strncmp(key, #name, key_len) == 0) { \
            matched = true;                                                      \
            if (!parse_##type(val, &cfg->name)) {                                \
                fprintf(stderr, "error: invalid value '%s' for --%s\n", val, #name); \
                return -1;                                                       \
            }                                                                    \
        }
        CONFIG_PARAMS(X)
#undef X

        if (!matched) {
            fprintf(stderr, "error: unknown parameter '%.*s' (try --help)\n", (int)key_len, key);
            return -1;
        }
    }
    return 0;
}

void config_print(const Config *cfg, FILE *f, const char *line_prefix) {
#define X(type, name, def, help)              \
    fprintf(f, "%s%s=", line_prefix, #name);  \
    print_##type(f, cfg->name);               \
    fputc('\n', f);
    CONFIG_PARAMS(X)
#undef X
}

void config_print_help(FILE *f) {
    const Config d = config_defaults();
    fprintf(f, "usage: Jarhead [--name=value ...]\n\nparameters:\n");
#define X(type, name, def, help)                          \
    fprintf(f, "  --%-16s %s (default: ", #name, help);   \
    print_##type(f, d.name);                              \
    fprintf(f, ")\n");
    CONFIG_PARAMS(X)
#undef X
}

/* Helper for config_validate: prints a message and remembers the failure. */
static bool check(bool ok, FILE *err, const char *msg) {
    if (!ok) fprintf(err, "config error: %s\n", msg);
    return ok;
}

static bool is_prob(float p) { return p >= 0.0f && p <= 1.0f; }

bool config_validate(const Config *c, FILE *err) {
    bool ok = true;
    /* "ok &= ..." keeps checking after the first failure so all problems are listed. */
    ok &= check(c->n_input > 0 && c->n_hidden > 0, err, "n_input and n_hidden must be > 0");
    ok &= check((uint64_t)c->n_input + c->n_hidden <= UINT32_MAX / 2, err, "network too large");
    ok &= check(c->max_out > 0 && c->max_out <= UINT16_MAX, err, "max_out must be in 1..65535");
    ok &= check(is_prob(c->p_input) && is_prob(c->p_recurrent), err, "p_input/p_recurrent must be in [0,1]");
    ok &= check(c->w_in_min <= c->w_in_max, err, "w_in_min must be <= w_in_max");
    ok &= check(c->w_rec_min <= c->w_rec_max, err, "w_rec_min must be <= w_rec_max");
    ok &= check(is_prob(c->v_decay), err, "v_decay must be in [0,1]");
    ok &= check(c->v_reset < c->v_thresh, err, "v_reset must be < v_thresh");
    ok &= check(is_prob(c->trace_decay), err, "trace_decay must be in [0,1]");
    ok &= check(is_prob(c->loser_keep), err, "loser_keep must be in [0,1]");
    ok &= check(is_prob(c->a_plus) && is_prob(c->a_minus) && is_prob(c->a_plus_rec) &&
                is_prob(c->a_minus_rec), err, "STDP rates must be in [0,1]");
    ok &= check(c->w_max >= c->w_in_max && c->w_max >= c->w_rec_max, err,
                "w_max must be >= the initial max weights");
    ok &= check(c->rate_alpha > 0.0f && c->rate_alpha <= 1.0f, err, "rate_alpha must be in (0,1]");
    ok &= check(c->input_rule <= 1, err, "input_rule must be 0 or 1");
    ok &= check(c->eta_post >= 0.0f && c->post_target >= 0.0f, err, "eta_post/post_target must be >= 0");
    ok &= check(c->homeo_ratio > 0, err, "homeo_ratio must be > 0");
    ok &= check(c->thr_min > c->v_reset && c->thr_min <= c->thr_max, err,
                "need v_reset < thr_min <= thr_max");
    ok &= check(c->eta_thr >= 0.0f && c->eta_scale >= 0.0f && c->eta_scale <= 1.0f, err,
                "eta_thr must be >= 0, eta_scale in [0,1]");
    ok &= check(c->scale_target >= 0.0f, err, "scale_target must be >= 0");
    ok &= check(c->scale_mode <= 1, err, "scale_mode must be 0 or 1");
    ok &= check(is_prob(c->pattern_density), err, "pattern_density must be in [0,1]");
    ok &= check(is_prob(c->input_rate) && is_prob(c->input_noise), err, "input_rate/input_noise must be in [0,1]");
    ok &= check(c->present_ticks > 0, err, "present_ticks must be > 0");
    ok &= check(c->n_patterns >= 1 && c->n_patterns <= 64, err, "n_patterns must be in 1..64");
    ok &= check(c->pattern_order <= 1, err, "pattern_order must be 0 or 1");
    ok &= check(c->forget_mode <= 2, err, "forget_mode must be 0, 1 or 2");
    ok &= check(c->decay_interval > 0, err, "decay_interval must be > 0");
    ok &= check(is_prob(c->decay_rate) && is_prob(c->consolidation_rate), err,
                "decay_rate/consolidation_rate must be in [0,1]");
    ok &= check(c->dormant_thresh >= 0.0f && c->dormant_thresh < c->w_max, err,
                "dormant_thresh must be in [0, w_max)");
    ok &= check(c->pool_min_peak >= 0.0f && c->react_trace_min >= 0.0f && c->react_scale >= 0.0f,
                err, "pool_min_peak, react_trace_min, react_scale must be >= 0");
    ok &= check(c->cons_rel >= 0.0f && c->cons_rel <= 1.0f && c->cons_min > c->dormant_thresh, err,
                "cons_rel must be in [0, 1], cons_min > dormant_thresh");
    ok &= check(c->pool_min_peak > c->dormant_thresh, err,
                "pool_min_peak must be > dormant_thresh (else synapses churn at the boundary)");
    ok &= check(c->withhold_from <= c->withhold_to, err, "withhold_from must be <= withhold_to");
    ok &= check(c->react_trigger <= 1, err, "react_trigger must be 0 or 1");
    ok &= check(c->shadow_ref <= 1 && c->protect_w >= 0.0f, err, "shadow_ref must be 0/1, protect_w >= 0");
    ok &= check(c->protect_src <= 2 && c->protect_ramp > 0, err,
                "protect_src must be 0, 1 or 2, protect_ramp > 0");
    ok &= check(c->ltd_gate >= 0.0f && c->w_in_floor >= 0.0f && c->w_in_floor < c->w_max, err,
                "ltd_gate must be >= 0, w_in_floor in [0, w_max)");
    ok &= check(c->w_in_floor_rel >= 0.0f, err, "w_in_floor_rel must be >= 0");
    ok &= check(c->decay_rate_in >= 0.0f && c->decay_rate_in < 1.0f, err, "decay_rate_in must be in [0, 1)");
    ok &= check(c->protect_ltp <= 1, err, "protect_ltp must be 0 or 1");
    ok &= check(c->protect_in_only <= 1, err, "protect_in_only must be 0 or 1");
    ok &= check(c->idf_ref >= 0.0f && c->idf_alpha > 0.0f && c->idf_alpha <= 1.0f, err,
                "idf_ref must be >= 0, idf_alpha in (0, 1]");
    ok &= check(c->idf_mode <= 1, err, "idf_mode must be 0 or 1");
    ok &= check(c->target_rate >= 0.0f && c->target_frac > 0.0f && c->target_frac < 1.0f, err,
                "target_rate must be >= 0 (0 = auto), target_frac in (0, 1)");
    ok &= check(c->protect_floor >= 0.0f && c->protect_floor <= 1.0f, err,
                "protect_floor must be in [0, 1]");
    ok &= check(c->explore <= 1 && c->sprout_rate >= 0.0f, err, "explore must be 0/1, sprout_rate >= 0");
    ok &= check(c->protocol <= 2, err, "protocol must be 0, 1 or 2");
    ok &= check(c->novel_probe <= 1 && c->probe_unique <= 1, err, "novel_probe and probe_unique must be 0 or 1");
    ok &= check(c->protocol == 0 || (c->n_patterns == (c->protocol == 2 ? 4 + c->cl_new : 4) &&
                                      c->p1_presentations > 0 &&
                                      c->p2_presentations > 0 && c->p3_presentations > 0), err,
                "protocol 1 needs n_patterns = 4, protocol 2 n_patterns = 4 + cl_new "
                "(set by main.c), and non-empty phases");
    ok &= check(c->protocol != 2 || (c->cl_new >= 1 && c->cl_new <= 60 && c->cl_cycles >= 1 &&
                                      c->cl_schedule <= 1), err,
                "protocol 2 needs cl_new in 1..60, cl_cycles >= 1, cl_schedule 0 or 1");
    ok &= check(c->crit_run >= 1, err, "crit_run must be >= 1");
    ok &= check(c->crit_frac > 0.0f && c->crit_frac <= 1.0f, err, "crit_frac must be in (0,1]");
    ok &= check(c->crit_check_ticks >= 1 && c->crit_check_ticks <= c->present_ticks, err,
                "crit_check_ticks must be in 1..present_ticks");
    ok &= check(c->sprout_w >= 0.0f && c->sprout_w <= c->w_max, err, "sprout_w must be in [0, w_max]");
    ok &= check(c->shadow_frac > 0.0f, err, "shadow_frac must be > 0");
    ok &= check(c->withhold_to == 0 || c->withhold_to > c->withhold_from, err,
                "withhold window must be non-empty");
    ok &= check(c->withhold_to == 0 || c->n_patterns >= 2, err,
                "withholding pattern A needs n_patterns >= 2");
    ok &= check(is_prob(c->pattern_overlap), err, "pattern_overlap must be in [0,1]");
    {
        /* Each pattern has K active inputs: S shared by all + (K - S) unique ones.
         * All of them must fit into the input layer without reuse. */
        uint32_t K = (uint32_t)(c->pattern_density * (float)c->n_input + 0.5f);
        uint32_t S = (uint32_t)(c->pattern_overlap * (float)K + 0.5f);
        ok &= check((uint64_t)S + (uint64_t)c->n_patterns * (K - S) <= c->n_input, err,
                    "patterns do not fit: need shared + n_patterns * unique <= n_input "
                    "(raise pattern_overlap or lower pattern_density / n_patterns)");
    }
    return ok;
}
