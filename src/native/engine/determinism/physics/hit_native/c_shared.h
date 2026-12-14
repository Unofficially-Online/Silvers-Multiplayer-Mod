/* Hit native, part: one copy of the state shared by hooks, UI, pilot modules and C tests. */

static hitn_owner_view hitn_owner;
static hitn_projectile hitn_table[HITN_TABLE];
static hitn_ordinal hitn_ordinals[HITN_ORDINALS];
static uint64_t hitn_ordinal_tick = UINT64_MAX;
/* This client's claims not yet proposed, oldest first: the multiplexer offers
 * each section a byte budget, so claims that do not fit wait for later ticks
 * (until their observe tick leaves the window). */
static hitn_candidate hitn_queue[HITN_QUEUE];
static unsigned hitn_queue_count;
static uint64_t hitn_queue_expired;
static unsigned char *hitn_page;   /* the stub's page: its code, then the bullet's slot and the handler */
static unsigned char hitn_block_patched[16];
static int hitn_armed, hitn_installed, hitn_restored, hitn_policy, hitn_pins_checked;
static volatile LONG hitn_live;
static uint64_t hitn_casts, hitn_foreign, hitn_keyed, hitn_unkeyed, hitn_full, hitn_suppressed_in,
        hitn_native_out, hitn_eval_in, hitn_eval_out, hitn_claims_in, hitn_claims_out,
        hitn_candidates_dropped, hitn_proposals, hitn_admitted, hitn_admit_refused, hitn_resolved,
        hitn_applied, hitn_frames, hitn_receipt, hitn_last_tick;
static volatile LONG64 hitn_failures;
static const char *hitn_stage = "off";
/* Set while the claims' resolution runs: the simulation's work, though called on the UI thread in a local
 * phase. The UI replay's local phase is closed meanwhile, so the damage's calls run stock on every client. */
static volatile LONG hitn_apply_depth;
static uint64_t hitn_apply_stock;   /* UI replay hooks reached inside (uirep_local_phase) */
/* Test seams (NULL/0 = the engine): registry lookup, TLS game time, RNG word. */
static hitn_find_fn hitn_find_override;
static double hitn_now_override;
static volatile uint64_t *hitn_word_override;
