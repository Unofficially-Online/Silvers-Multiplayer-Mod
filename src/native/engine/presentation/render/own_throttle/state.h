/* Own throttle, part: the names in the rows and the state every part shares. */

/* ---- Names in the rows ---- */

static const char *const othr_fit_names[OTHR_FITS] = {"up", "down", "wheel", "axis"};
static const unsigned othr_fit_dims[OTHR_FITS] = {4, 4, 3, 2};
static const char *const othr_channel_names[OTHR_CHANNELS] = {"boost", "travel"};
static const char *const othr_abstain_names[OTHR_ABSTAINS] = {"read",  "flight",  "autopilot",
                                                              "match", "highway", "assist"};

/* ---- State ---- */

/* Arming: UI thread. */
static int othr_armed, othr_motion;
static unsigned othr_slot, othr_rows;
static const char *othr_why = "-";
/* The model: the UI thread, in the probe's frame. */
static othr_fit othr_fits[OTHR_FITS];
static opred_held othr_held;
static uint64_t othr_held_tick;
static othr_bank othr_prev;
static uint64_t othr_prev_tick;
static int othr_prev_valid;
static othr_obs othr_obs_ring[OTHR_RING];
/* the simulation's boost and travel by tick, forward-filled */
static othr_level othr_levels[OTHR_CHANNELS][OTHR_RING];
static uint64_t othr_refused_at[OTHR_CHANNELS];
static unsigned char othr_refused_state[OTHR_CHANNELS];
static unsigned othr_grace = 6, othr_lag_max;
static double othr_slope[4];
static unsigned char othr_slope_known[4]; /* fraction per m/s: reverse, 0..1, 1..2, 2..3 */
/* The response to an own throttle change: opened at a tick whose pending input moves the predicted setpoint,
 * it lasts while the simulated ship goes to the target's speed. The speed number leads only inside it. */
static struct {
    uint64_t last;
    double target;
    int active;
} othr_resp;
static uint64_t othr_resp_opened, othr_resp_led;
static double othr_smooth_err, othr_motion_err;
static uint64_t othr_smooth_samples, othr_motion_samples;
/* Whether vfunc33 runs between the handlers and X4's key step, or after both: counted from the key ramps. */
static uint64_t othr_order[2];
static uint64_t othr_seen_tick; /* the HUD tick the frame last learnt the slope and the confirmations from */
static int othr_order_b(void) {
    return othr_order[1] > othr_order[0];
}
