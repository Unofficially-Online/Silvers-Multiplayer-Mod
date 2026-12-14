/* Script RNG, part: keys, streams, generator steps and the self-time clock. */

static uint64_t script_rng_key(unsigned source, uint64_t tick, uint64_t owner, uint64_t stream,
                               uint64_t ordinal, uint64_t detail) {
    return lockstep_seed(SCRIPT_RNG_DOMAIN + source, tick, owner, stream, ordinal, detail);
}
static uint64_t script_rng_stream(uint64_t script, unsigned source, unsigned kind, uint64_t program) {
    return lockstep_mix(script ^ lockstep_mix(((uint64_t)source << 56) ^ ((uint64_t)kind << 48) ^ program));
}
#include "determinism/random/rng_steps.h"
static uint64_t script_rng_tsc(void) {
    return __builtin_ia32_rdtsc();
}
static void script_rng_clock_start(void) {
    QueryPerformanceCounter(&script_rng_qpc0);
    script_rng_tsc0 = script_rng_tsc();
}
/* TSC ticks to microseconds, calibrated against QPC since the clock start. */
static uint64_t script_rng_us(uint64_t ticks) {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    uint64_t tsc = script_rng_tsc();
    if (!script_rng_tsc0 || tsc <= script_rng_tsc0 || now.QuadPart <= script_rng_qpc0.QuadPart ||
        frequency.QuadPart <= 0) {
        return 0;
    }
    double us = (double)ticks *
                ((double)(now.QuadPart - script_rng_qpc0.QuadPart) * 1e6 / (double)frequency.QuadPart) /
                (double)(tsc - script_rng_tsc0);
    return us >= 1.8e19 ? UINT64_MAX : (uint64_t)us;
}
