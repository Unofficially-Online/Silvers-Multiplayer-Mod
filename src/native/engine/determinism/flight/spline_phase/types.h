/* Spline phase: the facts, layout numbers and bounds the C body, its Rust twin, the passengers of
 * diagnostics/watches/spline_calc_watch.h and the tests share (determinism/flight/spline_phase.h); the hooks'
 * function types; the passengers' functions the phase calls. */

#define SCW_STOP_REASON 199u
#define SCW_ENTRY 0xec0cb0u
#define SCW_RESUME 0xec0cb7u
#define SCW_SIZE 256u
#define SCW_SHA "814c2328b986198ce9699f0dba5ad127a2be2813789eb7cd1e0cbcfc86d5f8bc"
#define SCW_INDEX 0x70u
#define SCW_RUNTIME 0x28u
#define SCW_PAGE_ANCHOR 0xec0000u
#define SCW_STUB 0x00u
#define SCW_TRAMP 0x20u
#define SCW_XFORM_STUB 0x40u /* + 0x20 per site */
#define SCW_STEER_STUB 0x80u /* STEER_PHASE: the steering path job's entry */
#define SCW_STEER_TRAMP 0xa0u
#define SCW_CODE 0xc0u
#define SCW_QUEUE_LOCK 0x3d74910u
#define SCW_QUEUE_COUNT 0x3d74980u
#define SCW_STEER_ENTRY 0xecc6f0u
#define SCW_STEER_RESUME 0xecc6f7u
#define SCW_STEER_SHA "04b4281ce2924529b63dd2a65012ab45dfcbc4c5a9b843994bcb2eb86484c713"
#define SCW_STEER_LOCK 0x3d74998u
#define SCW_STEER_COUNT 0x3d74a08u
#define SCW_PHASE_WAIT_MS 10000u
#define SCW_DRAIN_MS 5000u
#define SCW_ROUTE_DEQUE 0x3d74968u
#define SCW_STEER_DEQUE 0x3d749f0u
#define SCW_LIST_KEYS 24u
#define SCW_XFORM_FN 0x3dde10u
#define SCW_BOUNDS_GETTER 0x7eb460u
#define SCW_XFORM_SITES 2u
#define SCW_FNV_BASIS 0xcbf29ce484222325ULL
#define SCW_DELAY_MAX_MS 200u
#define SCW_ENTRIES 2u

typedef uint64_t (*scw_fn)(void *, void *, void *, void *);
typedef void (*scw_steer_fn)(void *);
typedef uint64_t (*scw_xform_fn)(void *, void *, void *, uint64_t, uint64_t, uint64_t);

/* The passengers' functions, in diagnostics/watches/spline_calc_watch.h. */
static int scw_deque_snap_list(CRITICAL_SECTION *lock, const uint64_t *deque, int steer, uint64_t *count,
                               uint64_t *hash, char *list);
static int scw_deque_snap(CRITICAL_SECTION *lock, const uint64_t *deque, int steer, uint64_t *count,
                          uint64_t *hash);
static int rqw_row(char *out, size_t capacity, uint64_t tick, unsigned point, uint64_t routes, uint64_t steer,
                   long parked, uint64_t rh, uint64_t sh, long long ran_r, long long ran_s, uint64_t xh,
                   uint64_t left_r, uint64_t left_s, long long us_r, long long us_s, long long max_r,
                   long long max_s, long long drain_us, const char *rk, const char *sk);
static void scw_append(const char *row, int n);
static int rqw_job_row(char *out, size_t capacity, uint64_t tick, long point, int steer, uint64_t key,
                       long long us, double distance, double radius);
static long long scw_us_since_frame(void);
static void scw_flush(void);
static int scw_row(char *out, size_t capacity, uint64_t tick_in, int open_in, long long us_in,
                   uint64_t tick_out, int open_out, long long us_out, unsigned long thread, uint32_t index,
                   uint64_t key);
static const void *scw_xform_hook(unsigned i);
