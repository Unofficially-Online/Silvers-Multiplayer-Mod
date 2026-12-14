/* ---- State ---- */

/* The switch: UI thread at arming; active is Interlocked. */
static int gwide_mode, gwide_armed, gwide_installed, gwide_restored;
static volatile LONG gwide_active;
static int32_t gwide_original_rel, gwide_patched_rel;
/* Gravidar thread only (inside one sector scan); the status reads counters. */
static void *gwide_lists[GWIDE_PENDING];
static unsigned gwide_indices[GWIDE_PENDING], gwide_pending, gwide_last;
static const unsigned char *gwide_record;
static uint64_t gwide_calls, gwide_kept, gwide_entries, gwide_flushes, gwide_direct, gwide_max, gwide_late;
static volatile LONG64 gwide_failures;
static const char *gwide_stage = "idle";
static gwide_apply_fn gwide_apply_override; /* tests only */
