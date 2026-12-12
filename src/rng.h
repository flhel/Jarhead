#ifndef JARHEAD_RNG_H
#define JARHEAD_RNG_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Small seeded random number generator (PCG32, see pcg-random.org).
 * We use our own instead of rand() so results are identical on every
 * compiler/OS and the quality is good enough for simulations.
 *
 * "stream" selects an independent sequence for the same seed. We use separate
 * streams for wiring and for input noise, so changing e.g. p_recurrent does
 * not also change the input spike sequence.
 */
typedef struct {
    uint64_t state;
    uint64_t inc; /* must be odd; derived from the stream id */
} Rng;

void     rng_seed(Rng *r, uint64_t seed, uint64_t stream);
uint32_t rng_u32(Rng *r);                 /* uniform 32-bit integer */
float    rng_float(Rng *r);               /* uniform in [0, 1) */
float    rng_uniform(Rng *r, float lo, float hi); /* uniform in [lo, hi) */
uint32_t rng_below(Rng *r, uint32_t n);   /* uniform in [0, n), n > 0, no modulo bias */
bool     rng_chance(Rng *r, float p);     /* true with probability p */

#endif
