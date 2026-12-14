/* The gate and C tests access the saved words, flags, counters and two per-thread heads by name. */
static unsigned __int128 ai_original_word, ai_patched_word;
static int ai_installed, ai_restored, ai_seeded;
static int ai_full_layout_verified;
static uint64_t ai_calls, ai_failures;
static _Thread_local ai_origin_frame *ai_origin_current;
static _Thread_local ai_origin_dispatch *ai_origin_dispatch_current;
