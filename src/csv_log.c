#include "csv_log.h"

#include <inttypes.h>

#ifdef _WIN32
#include <direct.h>
#define MAKE_DIR(path) _mkdir(path)
#else
#include <sys/stat.h>
#define MAKE_DIR(path) mkdir((path), 0755)
#endif

static FILE *open_with_header(const Config *cfg, const char *suffix, const char *columns) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s_%s.csv", cfg->out_dir, cfg->run_name, suffix);
    FILE *f = fopen(path, "w");
    if (!f) {
        fprintf(stderr, "error: cannot open '%s' for writing\n", path);
        return NULL;
    }
    config_print(cfg, f, "# ");
    fprintf(f, "%s\n", columns);
    return f;
}

bool csv_open(CsvLog *log, const Config *cfg) {
    *log = (CsvLog){0};
    MAKE_DIR(cfg->out_dir); /* fails harmlessly if it already exists */

    if (cfg->log_ticks) log->ticks = open_with_header(cfg, "ticks",
        "tick,input_on,pattern,input_spikes,candidates,hidden_spikes,mean_rate,quiet_neurons,"
        "mean_v,mean_threshold,sd_threshold,min_threshold,max_threshold,"
        "mean_w_in,mean_w_rec,active_synapses,active_in,active_rec,dormant_synapses,"
        "went_dormant,pruned,evicted,reactivations,sprouted,sprout_survived,pruned_unused,"
        "unprotected,protected");
    log->presentations = open_with_header(cfg, "presentations",
        "presentation,pattern,tick_end,hidden_spikes,distinct_neurons,"
        "consistency,separation,recognized,cos_same,cos_diff,recognized_cos,cos_ref,margin,"
        "margin_dist,probe,thr_a,prot_a,novel");
    if ((cfg->log_ticks && !log->ticks) || !log->presentations) {
        csv_close(log);
        return false;
    }

    if (cfg->log_raster) {
        log->raster = open_with_header(cfg, "raster", "tick,neuron");
        if (!log->raster) {
            csv_close(log);
            return false;
        }
    }
    return true;
}

void csv_write_tick(CsvLog *log, uint32_t tick, bool input_on, uint32_t pattern,
                    const NetStats *st) {
    if (!log->ticks) return;
    fprintf(log->ticks,
            "%" PRIu32 ",%d,%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%.5f,%" PRIu32 ",%.5f,"
            "%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ","
            "%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ","
            "%" PRIu32 ",%" PRIu32 "\n",
            tick, input_on ? 1 : 0, pattern, st->input_spikes, st->candidates, st->hidden_spikes,
            (double)st->mean_rate, st->quiet_neurons, (double)st->mean_v,
            (double)st->mean_threshold, (double)st->sd_threshold,
            (double)st->min_threshold, (double)st->max_threshold,
            (double)st->mean_w_in, (double)st->mean_w_rec,
            st->active_synapses, st->active_in, st->active_rec, st->dormant_synapses,
            st->went_dormant, st->pruned, st->evicted, st->reactivations,
            st->sprouted, st->sprout_survived, st->pruned_unused, st->unprotected, st->protected_n);
}

/* Undefined metrics (stored as negative values) are written as empty fields. */
void csv_write_presentation(CsvLog *log, const PresentationResult *r) {
    fprintf(log->presentations, "%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",",
            r->index, r->pattern, r->tick_end, r->hidden_spikes, r->distinct);
    if (r->consistency >= 0) fprintf(log->presentations, "%.4f", r->consistency);
    fputc(',', log->presentations);
    if (r->separation >= 0) fprintf(log->presentations, "%.4f", r->separation);
    fputc(',', log->presentations);
    if (r->recognized >= 0) fprintf(log->presentations, "%d", r->recognized);
    fputc(',', log->presentations);
    if (r->cos_same >= 0) fprintf(log->presentations, "%.4f", r->cos_same);
    fputc(',', log->presentations);
    if (r->cos_diff >= 0) fprintf(log->presentations, "%.4f", r->cos_diff);
    fputc(',', log->presentations);
    if (r->recognized_cos >= 0) fprintf(log->presentations, "%d", r->recognized_cos);
    fputc(',', log->presentations);
    if (r->cos_ref >= 0) fprintf(log->presentations, "%.4f", r->cos_ref);
    fputc(',', log->presentations);
    if (r->margin > -1.5) fprintf(log->presentations, "%.4f", r->margin);
    fputc(',', log->presentations);
    if (r->margin_dist > -1.5) fprintf(log->presentations, "%.4f", r->margin_dist);
    fprintf(log->presentations, ",%d,", r->probe);
    if (r->thr_a >= 0) fprintf(log->presentations, "%.4f", r->thr_a);
    fputc(',', log->presentations);
    if (r->prot_a >= 0) fprintf(log->presentations, "%.4f", r->prot_a);
    fprintf(log->presentations, ",%d", r->novel);
    fputc('\n', log->presentations);
}

void csv_write_raster(CsvLog *log, uint32_t tick, const Network *net) {
    if (!log->raster) return;
    for (uint32_t k = 0; k < net->n.n_spikes; k++) {
        fprintf(log->raster, "%" PRIu32 ",%" PRIu32 "\n", tick, net->n.spike_list[k]);
    }
}

void csv_close(CsvLog *log) {
    if (log->ticks) fclose(log->ticks);
    if (log->presentations) fclose(log->presentations);
    if (log->raster) fclose(log->raster);
    *log = (CsvLog){0};
}
