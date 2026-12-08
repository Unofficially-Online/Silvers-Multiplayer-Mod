/* Render display, part: the modes, the checks and the hooks; the state of the call being
 * drawn, of stage 3 and of stage 2; the counters; the pins. */

/* ---- The modes, the checks and the hooks ---- */

static void rahead_step(void); /* presentation/render/render_ahead.h: after the step's sample */
static unsigned rahead_count;
static int rahead_shown(unsigned place, double s, rdisp_xf *out);
static const double rdisp_pos_edges[RDISP_BUCKETS - 1] = {0.001, 0.01, 0.03, 0.1, 0.3, 1.0, 3.0};
static int rdisp_camera_mode, rdisp_motion_mode, rdisp_armed, rdisp_pending, rdisp_rows_on,
        rdisp_pins_checked, rdisp_restored = 1;
static volatile LONG rdisp_active;
static volatile LONG64 rdisp_failures;
static const char *rdisp_stage = "off", *rdisp_why = "-";
/* Tests only: replaces IsOfClass. */
static int (*rdisp_is_a_override)(void *object, int cls);
/* The hook interface (render_display.h's entry points). */
static int (*rdisp_owns)(const void *object);
static int (*rdisp_claimed)(
        uint64_t id); /* 1: another display layer draws the component of that ID itself (stage 3 leaves it) */
static uint64_t rdisp_claimed_n;

/* ---- State: the call being drawn (MoveWorker, slot 10) ---- */

static int rdisp_window, rdisp_render_frame;
static volatile int rdisp_open;
static volatile DWORD rdisp_open_thread;
static double rdisp_s_time, rdisp_s_world, rdisp_s_camera;
static unsigned rdisp_bank;

/* ---- State: stage 3 ---- */

static rdisp_item rdisp_items[2][RDISP_ITEMS];
static uint32_t rdisp_hash[2][RDISP_HASH];
static unsigned rdisp_item_count[2], rdisp_gen;
static int rdisp_items_valid;
static unsigned char *rdisp_zone;
static __declspec(align(64)) unsigned char rdisp_blocks[RDISP_ITEMS + RDISP_OVERRIDES][RDISP_BLOCK_BYTES];
static rdisp_swap rdisp_swaps[RDISP_ITEMS + RDISP_OVERRIDES];
static unsigned rdisp_swap_count;
static rdisp_override_entry rdisp_overrides[RDISP_OVERRIDES];
static unsigned rdisp_override_count;

/* ---- State: stage 2 ---- */

static struct {
    int valid;
    unsigned char *camera, *table, *entries, *anchor;
    uint64_t count;
    unsigned char bytes[RDISP_CHAIN_MAX * RDISP_ENTRY]; /* the entries at the step */
    unsigned char *chain_block[RDISP_CHAIN_MAX], *chain_parent[RDISP_CHAIN_MAX];
    float chain_pose[RDISP_CHAIN_MAX][16];
    int chain_ok[RDISP_CHAIN_MAX];
    rdisp_xf anchor_pose; /* C: the camera in the anchor's frame */
} rdisp_cam;
static rdisp_xf rdisp_cam_last;
static unsigned char *rdisp_cam_last_anchor;
static int rdisp_cam_last_valid;
static double rdisp_cam_dp[3], rdisp_cam_w[3];
static int rdisp_cam_motion, rdisp_cam_last_motion;
static unsigned char rdisp_cam_saved[RDISP_CHAIN_MAX][64], rdisp_cam_written[RDISP_CHAIN_MAX][64],
        rdisp_eye_saved[RDISP_EYE_BYTES];
static unsigned rdisp_cam_open_count;
static int rdisp_eye_open;

/* ---- State: accounting ---- */

static uint64_t rdisp_samples, rdisp_sample_fail, rdisp_sample_us, rdisp_sample_us_sum, rdisp_sample_us_max,
        rdisp_frames, rdisp_step_frames, rdisp_render_frames;
static uint64_t rdisp_apply_us, rdisp_apply_us_sum, rdisp_apply_us_max, rdisp_items_max, rdisp_capped,
        rdisp_zone_missing, rdisp_moved_last;
static uint64_t rdisp_swapped, rdisp_restores, rdisp_owned, rdisp_overridden, rdisp_override_refused,
        rdisp_stale, rdisp_snaps, rdisp_reparented;
static uint64_t rdisp_cam_written_n, rdisp_cam_restored, rdisp_cam_identity, rdisp_cam_stale, rdisp_cam_snaps,
        rdisp_cam_resets, rdisp_cam_cached;
static uint64_t rdisp_chain, rdisp_chain_parent, rdisp_eye_restored, rdisp_foreign, rdisp_nested,
        rdisp_last_tick;
static double rdisp_s_last, rdisp_s_max, rdisp_disp_m, rdisp_disp_rad, rdisp_cam_rad_max, rdisp_cam_m_max;
static rdisp_stat rdisp_err_m, rdisp_err_rad, rdisp_cam_err_m, rdisp_cam_err_rad;
static rdisp_row rdisp_rows[RDISP_ROWS];
static uint64_t rdisp_row_seq;
static const struct {
    unsigned rva, size;
    const char *sha;
} rdisp_pin_table[] = {
        {0x979ef0u, 0x264u,
         "81de8348fb8fc02d3c34c7a8a35b225a0c29b0a1b2ac668597f57da80ecd88ca"}, /* the view-bank reader */
        {0x9799f0u, 0x2e6u,
         "5f15d5c3f7ab81f3f044910eade398bf4aec1a6acd019490797f985bcb1fd46f"}, /* the view-bank refill */
        {0x9835a0u, 0x453u,
         "c8435e8772e0ad16ef9267fd6e3f0b42566153798dc90f13580cdcaecf98b483"}, /* the render's eye */
        {0x3de630u, 0x7e5u,
         "c76f237791494750478ffd518026d62295ce3177c1d958b85782b8cd9b08220f"}, /* the render walk's pose blocks */
        {0x3d46b0u, 0x3ccu,
         "84f77bb26750e1f20ccb53d4bc8863a9aa18119da21e6d1648e4659fdedc7784"}}; /* PropagateCacheFlags */
static int rdisp_pins(void) {
    if (!rdisp_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < sizeof(rdisp_pin_table) / sizeof(*rdisp_pin_table); i++) {
            ok = hash_ok(X4P(rdisp_pin_table[i].rva), rdisp_pin_table[i].size, rdisp_pin_table[i].sha);
        }
        rdisp_pins_checked = ok ? 1 : -1;
    }
    return rdisp_pins_checked == 1;
}
static int rdisp_fail(const char *why) {
    if (!strcmp(rdisp_why, "-")) {
        rdisp_why = why;
    }
    rdisp_stage = "failed";
    InterlockedIncrement64(&rdisp_failures);
    return 0;
}
