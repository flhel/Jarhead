#ifndef JARHEAD_CSV_LOG_H
#define JARHEAD_CSV_LOG_H

#include <stdbool.h>
#include <stdio.h>

#include "config.h"
#include "experiment.h"
#include "network.h"

/*
 * Per-run CSV output:
 *   <out_dir>/<run_name>_ticks.csv          one row per tick (always)
 *   <out_dir>/<run_name>_presentations.csv  one row per presentation (always):
 *                                           pattern, consistency, separation ...
 *   <out_dir>/<run_name>_raster.csv         one row per spike (only if log_raster=1)
 * All files start with "# name=value" comment lines holding the full config,
 * so every result file documents how it was produced.
 */
typedef struct {
    FILE *ticks;
    FILE *presentations;
    FILE *raster; /* NULL if raster logging is off */
} CsvLog;

bool csv_open(CsvLog *log, const Config *cfg);
void csv_write_tick(CsvLog *log, uint32_t tick, bool input_on, uint32_t pattern,
                    const NetStats *st);
void csv_write_presentation(CsvLog *log, const PresentationResult *r);
void csv_write_raster(CsvLog *log, uint32_t tick, const Network *net);
void csv_close(CsvLog *log);

#endif
