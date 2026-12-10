/* Nav search, part: X4's search, its loop and their counter sites, the constants, the records; it defines no
 * variable and no function. Included first by nav_search.h. */

#define NAVS_SEARCH 0x108cc00u
#define NAVS_SEARCH_SIZE 3396u
#define NAVS_SEARCH_SHA "409a61833dec6d292d2ca6cb1f1209fea563b21c4ed3a9a9b5a5c39e51c8c188"
#define NAVS_RESUME X4_RVA_NAV_GRAPH_SEARCH_RESUME
#define NAVS_LOOP 0x108f2a0u
#define NAVS_LOOP_SIZE 2231u
#define NAVS_LOOP_SHA "09f45187e94b066c694889e577a1bb7208193915bd0bc6dda816498b685e262d"
#define NAVS_START_SITE 0x108f44bu /* ff 15 disp32: call [QueryPerformanceCounter] at the loop's start */
#define NAVS_STEP_SITE 0x108f4abu /* ff 15 disp32: the same at every step */
#define NAVS_QPC_SLOT X4_RVA_IMPORT_QUERY_PERFORMANCE_COUNTER
#define NAVS_TICK_SECONDS X4_RVA_TIMER_SECONDS_PER_COUNTER_TICK /* X4's double: seconds per counter tick */
/* [rbp+0x1c8]: the limit, rbp the loop's frame */
#define NAVS_LIMIT_AT X4_OFF_NAV_GRAPH_SEARCH_LOOP_FRAME_LIMIT

#define NAVS_STOP_REASON 252u /* 250 anim load, 251 present rng */
#define NAVS_UNLIMITED (-0.9999)
/* The budget: about ten times the largest search that found a path, far below a stock time-out. */
#define NAVS_RATE 100000ull
#define NAVS_RATE_MAX 1000000000ull
#define NAVS_PAST 0x4000000000000000ll
#define NAVS_PAGE_ANCHOR 0x108f000u
#define NAVS_SLOT_START 0x00u
#define NAVS_SLOT_STEP 0x08u
#define NAVS_STUB_START 0x10u
#define NAVS_STUB_STEP 0x30u
#define NAVS_ENTRY_STUB 0x50u
#define NAVS_TRAMP 0x70u
#define NAVS_CODE 0x90u
#define NAVS_CAP ((size_t)8 << 20)
enum {
    NAVS_OFF = 0,
    NAVS_OBSERVE = 1,
    NAVS_STEPS = 2
};
#define NAVS_CALLERS 10u
typedef float (*navs_fn)(void *, void *, void *, void *, float, void *, unsigned char, double);
/* The watch's body in the Rust build (its kept C entry navs_hook hands it X4's return address, `back`); the C
 * build has it inside navs_hook and defines no such function. */
float navs_watch(void *a, void *b, void *c, void *d, float radius, void *f, unsigned char g, double limit,
                 void *back);
/* One thread's search in progress: steps of the loop's current run, its budget and limit, how it
 * stopped ('b' the budget, 't' X4's clock in 'observe', 0 by itself); the wrapper's sum over the
 * loop runs of one 0x108cc00 call. */
typedef struct {
    uint64_t steps, budget, total, stop_steps;
    double limit;
    uint32_t runs;
    unsigned char stop, open;
} navs_thread_t;
