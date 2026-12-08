/* UI lazy, part: the five lazy updates' table and the state every part shares. */

/* ---- X4 code: the five lazy updates ---- */

static const struct {
    uint32_t rva, stolen, pin_size;
    const char *sha, *name;
} ul_targets[UL_TARGETS] = {
        {0x41a910u, 7u, 0x70u, "5b94da94f107e9c097551381a91e1ff9868ace79480c4cbaf7958292f77f666a", "cargo"},
        {0x4079e0u, 7u, 0x60u, "ed89bcfb65a436f4e90ab33fea2493352ab953f8c6df8ec3d3fa6c07815b45e7", "trade"},
        {0x4d8110u, 5u, 0x40u, "43aa700d29d4015a81690be9b8847b50f6db872c42dd133e7029fc69430027b4", "units"},
        {0x4280e0u, 7u, 0x60u, "28158cae28c0e6a97f4b43565063d3cd89b8825a3ffa6444ea0f9f59bba6fbcd", "build"},
        {0xdcaa00u, 5u, 0x8au, "08d888bafa3fa417939add8ff0ad7c4611cba9f19590235c1bbb61ba648fb58c", "map"},
};

/* ---- State ---- */

/* Counters of the decision: the UI thread, plain; ul_other and ul_failures interlocked. */
static uint64_t ul_map_blocked, ul_map_passed;
static uint64_t ul_window_from, ul_window_to; /* every call of these ticks is a row; 0/0: UI queries only */
/* The install: the UI thread at the arming, the main thread at the stop. */
static int ul_mode, ul_installed, ul_restored;
static unsigned ul_done;
static unsigned char *ul_page; /* per target: trampoline at +0, entry stub at +0x20 */
static ul_row_t *ul_ring;
static volatile LONG64 ul_rows, ul_failures, ul_other[UL_TARGETS];
static uint64_t ul_lua[UL_TARGETS], ul_sim[UL_TARGETS], ul_blocked, ul_unmapped, ul_keyed[UL_TARGETS],
        ul_unkeyed;
static uint64_t ul_replayed;   /* forced updates of replayed calls: run, not blocked */
static uint64_t *(*ul_tls_word_fn)(void); /* tests substitute */
static uintptr_t ul_lua_base, ul_lua_end; /* lua51_64.dll in memory */
static const char *ul_stage = "idle";
static int (*ul_from_lua_fn)(uint32_t *chain); /* tests substitute */
