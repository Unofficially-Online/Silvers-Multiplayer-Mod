/* CPU home, part: the numbers and the cache and core records (this module's test builds them; both
 * builds). */

#define CHOME_CACHES 16u
#define CHOME_PIDS 8u
#define CHOME_MIN_CORES 6u
#define CHOME_OWN_MIN_CORES 8u
#define CHOME_POLL_MS 2000u
typedef struct {
    uint64_t mask;
    uint32_t bytes;
} chome_cache;
typedef struct {
    uint64_t mask;
    unsigned speed;
} chome_core; /* a core's logical processors, Windows' efficiency class */
#define CHOME_SLOWER_PCT 115
#define CHOME_SLOWER_LOOKS 5
#define CHOME_HOLD_MS 30000
/* presentation/render/render_midstep: this X4's own work for a step, smoothed. One C variable in both builds
 * (render_midstep in C defines it too; in Rust both modules read it through their imports). */
static volatile LONG64 rmid_busy_mean_us;
