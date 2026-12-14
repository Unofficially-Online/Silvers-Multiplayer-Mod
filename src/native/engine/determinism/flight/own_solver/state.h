/* Own solver, part: records and state. */

static const char *const osolv_kind_names[OSOLV_KINDS] = {"real", "want", "chan", "pend", "now", "shown"};
/* Set on the UI thread at arm and restore. draws: 'present'; checks: 'observe'; off: the player drew without
 * it (/flight). */
static int osolv_armed, osolv_installed, osolv_failed, osolv_draws, osolv_checks, osolv_off;
static unsigned char *osolv_page;
static const char *osolv_stage = "off";
/* posts: OSOLV_RING states after X4's call, by tick; pre and work: the MoveWorker's scratch states. */
static osolv_state *osolv_posts, *osolv_pre, *osolv_work;
static osolv_delta *osolv_deltas;
static osolv_note osolv_notes[OSOLV_RING];
static osolv_held_step osolv_held[OSOLV_RING]; /* the controls held at a step (the predictor's) */
static osolv_stat osolv_stats[OSOLV_KINDS];
static uint64_t osolv_calls, osolv_own, osolv_again, osolv_one, osolv_one_exact, osolv_one_words,
        osolv_one_skipped, osolv_foreigns, osolv_overflows, osolv_bad;
static uint64_t osolv_frames;
/* Time in us: the hook's share; real and want; chan and pend; all of slot 6. */
static double osolv_us[4], osolv_us_sum[4], osolv_us_max[4];
static uint64_t osolv_us_n;
static double osolv_draw_us, osolv_draw_sum, osolv_draw_max; /* both paths of a drawn step */
/* Paths given to the predictor; a step before's; laid from another object's space; refused: the ship
 * elsewhere; pushed. */
static uint64_t osolv_drawn, osolv_continued, osolv_laid, osolv_apart, osolv_pushes;
static unsigned char *osolv_parent;
/* the steps drawn without assist, the ship's velocity through space at each */
static osolv_free_step osolv_free[OSOLV_RING];
static uint64_t osolv_frees;
static osolv_fn osolv_test_fn; /* tests: in place of 0x1197fe0 */
static osolv_request_fn osolv_test_request;
