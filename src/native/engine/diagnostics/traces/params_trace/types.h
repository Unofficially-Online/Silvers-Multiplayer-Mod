/* ---- Records ---- */

#define PARAMS_ENTRY 0xea1e80u
#define PARAMS_TRACE_MAX 32u /* calls kept per ship and step */
typedef struct {
    uint64_t source, time, rng_before, rng_after;
    int destination;
    unsigned base, view;
    uint32_t values[24];
    unsigned char flags[4];
} params_record;
typedef struct {
    uint64_t tick;
    unsigned count;
    params_record records[PARAMS_TRACE_MAX];
} params_trace;
