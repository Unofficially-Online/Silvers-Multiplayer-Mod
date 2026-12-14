/* Travel snapshot, part. The gate, join, path_parallel and tests access these variables by name.
 * Both builds use the same C storage, including the identity counters passed to path determinism. */

/* The patch: set on the UI thread at arm and restore; tsnap_active interlocked. */
static uint64_t tsnap_read_original, tsnap_read_patched;
static unsigned __int128 tsnap_lea_original[2], tsnap_lea_patched[2];
static int tsnap_read_installed, tsnap_lea_installed[2], tsnap_installed, tsnap_restored;
static volatile LONG tsnap_active;
/* Jobs started and done (interlocked, pathing threads); the receipt and timings (MoveWorker). */
static volatile LONG64 tsnap_started, tsnap_done, tsnap_failures;
static uint64_t tsnap_tick = UINT64_MAX, tsnap_frames;
static uint64_t tsnap_walk_created;
static int tsnap_idle, tsnap_released;
static const char *tsnap_stage = "idle";

/* MoveWorker's previous walk and the generation inputs for path_det_id_epoch. */
static unsigned tsnap_seq_count, tsnap_gen = 1;
static const void *tsnap_id_table;
static LONG64 tsnap_id_count = -1;
static uint64_t tsnap_id_created;
static uint64_t tsnap_lookups, tsnap_id_hits;
