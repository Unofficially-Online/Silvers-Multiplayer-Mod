/* Shared display sample state. Keep one instance for C and Rust. */

static int rdisp_walk_on, rdisp_walk_motion, rdisp_walk_last_valid;
static rdisp_xf rdisp_walk_last;
static unsigned char *rdisp_walk_last_key, *rdisp_walk_last_anchor;
static double rdisp_walk_dp[3], rdisp_walk_w[3], rdisp_walk_m_max;
static uint64_t rdisp_walk_frames, rdisp_walk_resets, rdisp_walk_snaps, rdisp_walk_steps;
static int
rfoot_own_landing(void); /* presentation/render/render_foot.h: this client's own player landed at this step */
static int
rfoot_own_air(void); /* render_foot.h: in the air 1, on the ground 0, unknown -1 (after rfoot_own_landing) */
/* The own walk's prediction (players/on_foot/foot_predict.h, native_gate_foot_predict): the step's sample,
 * the frame's shown camera. */
#include "players/on_foot/foot_predict/forward.h"
static unsigned rdisp_far_count, rdisp_far_items;
static int rdisp_items_partial; /* the last sample stopped at RDISP_ITEMS */
