/* Foot predict: this client's own walk answers its keys and the mouse at once, despite the input delay.
 * On foot every input reached the own camera the input delay plus a tick late. Here the own camera is
 * drawn along a path the pending inputs take it, from X4's walking rules and what the steps teach,
 * eased back to the simulation as the inputs land; never across a room change or a placement.
 * Turn on: native_gate_foot_predict = 'present' (default) | 'observe' (measures, draws nothing).
 * Limits: display only; the crouch's eye height, a jump's rise and the interaction pick come at the delay.
 * History: docs/native/history/foot_predict.md */

#ifndef X4MP_RUST_FOOT_PREDICT /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Each step it reads this client's camera in its room (the view bank's entry 2), the own slot's applied and
 * pending stock records, and the input delay. It folds the records into X4's walking bank as X4's handlers
 * do, and replays them through a model (X4's own walk speeds and response, the mouse gain, turn rates, the
 * floor's slope, walls) to a path N .. N+h. Every frame draws the path at the lead plus stage 2's offset,
 * with a correction that keeps the camera continuous at each step and decays. While the model is ready the
 * mouse moves since the step are added. It writes nothing X4 or the simulation reads: only the bank entries
 * stage 2 writes and puts back. */

/* Entry points (callers in presentation/render/render_display.h unless named).
 *   fpred_arm, fpred_mode_of, fpred_rows_arm, fpred_status, fpred_row_text
 *                              foot_predict/foot_predict_lua.h: the probe, before the start, then its rows
 *   fpred_sample(...)          rdisp_sample_camera: the step frame's slot 10 entry, render thread, each step
 *   fpred_frame(s_cam, s_time) rdisp_enter: every drawn frame, before stage 2 decides
 *   fpred_leads(), fpred_pose(out)   stage 2 draws from them
 *   fpred_restore()            core/gate.c, at the stop */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_foot_predict        'present' (default) | 'observe' | false
 *   native_gate_foot_predict_rows   diagnostic, off: one FOOT_PREDICT_ROW per step
 *   Stop reason: none; the session never depends on it.
 *   Status: fpred_status, the FOOT_PREDICT row (and the rows); tools parse its keys. */

/* Parts, in include order (each needs only the ones above it):
 *   players/on_foot/foot_predict/types.h    the module's types and constants (no variable, no function)
 *   players/on_foot/foot_predict/math.h     vectors and poses
 *   players/on_foot/foot_predict/bank.h     the walking bank, as X4's handlers write it
 *   players/on_foot/foot_predict/model.h    the model, its checks and readiness
 *   players/on_foot/foot_predict/guard.h    the guard and the walls
 *   players/on_foot/foot_predict/mouse.h    the mouse since the step
 *   players/on_foot/foot_predict/display.h  the display
 *   players/on_foot/foot_predict/arming.h   arming, status, rows */

#include "players/on_foot/foot_predict/types.h"

/* ---- Constants and types ---- */

static const char *const fpred_reset_names[FPRED_RESETS] = {"room", "gap", "step", "walk"};

/* ---- State ---- */

/* Switches: the UI thread at arming. Everything else: the render thread. */
static int fpred_mode, fpred_armed, fpred_rows_on;
static const char *fpred_stage = "off";
static fpred_slot fpred_slots[PILOT_SLOTS + 1];
static uint64_t fpred_samples, fpred_steps, fpred_predictions, fpred_short, fpred_resets[FPRED_RESETS],
        fpred_frames, fpred_drawn, fpred_snaps, fpred_norecord, fpred_lag_switches, fpred_bank_starts,
        fpred_checked, fpred_corr_n, fpred_last_tick, fpred_eased, fpred_guards[3];
static uint64_t fpred_walls_met;
static double fpred_corr_m_sum, fpred_corr_m_max, fpred_corr_rad_sum, fpred_corr_rad_max, fpred_err_m_sum,
        fpred_err_m_max, fpred_err_rad_sum, fpred_err_rad_max;
static struct {
    int frame_valid, last_valid;
    rdisp_xf frame_pose;
    double last_pos[3];
    int scale_on, live;
    rdisp_xf shown;
    double cp_m, cr_rad;
    uint64_t step;
    fpred_fit fit[2];
} fpred_eye;
#define fpred_frame_valid fpred_eye.frame_valid
#define fpred_last_valid fpred_eye.last_valid
#define fpred_frame_pose fpred_eye.frame_pose
#define fpred_last_pos fpred_eye.last_pos
#define fpred_raw_scale_on fpred_eye.scale_on
#define fpred_raw_fit fpred_eye.fit
#define fpred_step_n fpred_eye.step
#define fpred_step_cp_m fpred_eye.cp_m
#define fpred_step_cr_rad fpred_eye.cr_rad
#define fpred_last_shown fpred_eye.shown
#define fpred_live_now fpred_eye.live
/* the key-to-motion latency */
static int fpred_lat_open, fpred_lat_disp_done, fpred_lat_sim_done;
static uint64_t fpred_lat_tick, fpred_lat_n[2], fpred_lat_timeouts;
static int64_t fpred_lat_t0;
static double fpred_lat_ref[2][3], fpred_lat_ms[2], fpred_lat_ticks[2];
static fpred_row fpred_ring[FPRED_ROWS];
static uint64_t fpred_row_seq;

#include "players/on_foot/foot_predict/math.h"
#include "players/on_foot/foot_predict/bank.h"
#include "players/on_foot/foot_predict/model.h"
#include "players/on_foot/foot_predict/guard.h"
#include "players/on_foot/foot_predict/mouse.h"
#include "players/on_foot/foot_predict/spread.h"
#include "players/on_foot/foot_predict/display.h"
#include "players/on_foot/foot_predict/arming.h"
#else
#include "players/on_foot/foot_predict/rust.h"
#endif
