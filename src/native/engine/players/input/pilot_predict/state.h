/* Pilot predict, part: the state (the types: pilot_predict/types.h; the present mode's pins and slot 10's
 * state: pilot_predict/present_state.h). */

static const double predict_pos_edges[PREDICT_BUCKETS - 1] = {0.01, 0.03, 0.1, 0.3, 1.0, 3.0, 10.0};
static const double predict_ang_edges[PREDICT_BUCKETS - 1] = {1e-4, 3e-4, 1e-3, 3e-3, 1e-2, 3e-2, 1e-1};
static predict_slot predict_slots[PILOT_SLOTS];
static int predict_mode, predict_armed;
static unsigned predict_horizon, predict_tau_ms;
static uint64_t predict_frames, predict_last_tick, predict_raw_rows;
static volatile LONG64 predict_failures;
static const char *predict_stage = "off";
/* Read-only camera diagnostics in slot 6 (stage 2 and view questions). */
static uint64_t predict_camera_samples, predict_camera_cached, predict_camera_on_ship,
        predict_camera_unreadable;
