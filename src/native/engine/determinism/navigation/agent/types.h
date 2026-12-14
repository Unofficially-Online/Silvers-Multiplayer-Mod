/* Agent update, part: the X4 facts and the record the tests, core/gate.c and the Rust port share (included
 * first by the umbrella and by the Rust shell). */

/* ---- X4 facts ---- */

#define AGENT_REL 0xeaed70u
#define AGENT_ORIGINAL X4_RVA_NAVIGATION_AGENT_UPDATE
typedef void (*agent_fn)(void *, void *, float, double, unsigned char);

/* ---- Samples ---- */

typedef struct {
    void *agent;
    uint64_t tick, calls, cheap, applied_cheap, rng_before, rng_after, time;
    uint64_t tls_time;
    uint32_t dt, tls_view, limits_before[24], limits_after[24];
} agent_sample;

/* ---- Flight parameters once ---- */

typedef void (*params_fn)(void *, void *, unsigned char);
