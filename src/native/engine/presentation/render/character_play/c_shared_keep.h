/* ---- Keep-alive ---- */

/* native_gate_character_keep: every key this module loaded is asked for again every CPLAY_KEEP_TICKS while it
 * is resident, so X4's expiry does not unload it. The main thread does it between steps, the MoveWorker
 * joined. At most CPLAY_KEEP keys, the oldest replaced. Keys are this process's asset handles and never leave
 * it. */
static int cplay_keep_on;
static uint64_t cplay_keep_keys[CPLAY_KEEP];
static unsigned cplay_keep_count, cplay_keep_next;
static uint64_t cplay_keep_touches, cplay_keep_dropped, cplay_keep_last = UINT64_MAX;
static cplay_get_fn cplay_keep_get; /* X4's GetAssetIntern (a test's own) */
