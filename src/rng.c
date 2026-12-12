#include "rng.h"

uint32_t rng_u32(Rng *r) {
    uint64_t old = r->state;
    r->state = old * 6364136223846793005ULL + r->inc;          /* LCG step */
    uint32_t xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u); /* output permutation */
    uint32_t rot = (uint32_t)(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

void rng_seed(Rng *r, uint64_t seed, uint64_t stream) {
    r->state = 0;
    r->inc = (stream << 1u) | 1u;
    rng_u32(r);
    r->state += seed;
    rng_u32(r);
}

float rng_float(Rng *r) {
    /* Top 24 bits -> exactly representable float in [0,1). */
    return (float)(rng_u32(r) >> 8) * (1.0f / 16777216.0f);
}

float rng_uniform(Rng *r, float lo, float hi) {
    return lo + (hi - lo) * rng_float(r);
}

uint32_t rng_below(Rng *r, uint32_t n) {
    /* Reject the few values that would make "x % n" slightly uneven. */
    uint32_t threshold = (0u - n) % n;
    for (;;) {
        uint32_t x = rng_u32(r);
        if (x >= threshold) return x % n;
    }
}

bool rng_chance(Rng *r, float p) {
    return rng_float(r) < p;
}
