/* Pilot predict: shows a piloted ship a few steps ahead of the simulation, on the predicting PC only.
 * Fits a per-axis response model to the ship's own driven steps and runs it over the records already on the
 * wire, so the display can lead the input delay; also the shared pose math and the step-10 display hand-over.
 * Turn on: native_gate_pilot_predict = 'observe' or 'present' (excluded from sessions; own_predict replaced
 * it).
 * Limits: never writes the simulation; 'present' moves only this PC's view, and a failed restore stops 101.
 * History: docs/native/history/pilot_predict.md */

#ifndef X4MP_RUST_PILOT_PREDICT /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named).
 *   predict_arm(mode, horizon, tau_ms)   pilot_predict_lua gate.pilot_predict: before the first admitted tick
 *   predict_frame(tick)                  pilot_predict_lua gate.pilot_predict_frame: slot 6, after the pilots
 *   predict_row, predict_status, predict_raw   pilot_predict_lua: the probe's rows
 *   predict_present_enter(), predict_present_leave(entered)   presentation/render/render_rng.h: slot 10
 *   predict_check_live()                 every gate tick; a present failure stops with PREDICT_STOP_REASON
 *   predict_rate_switched(from, to)      the dynamic step rate switched
 *   predict_pins, predict_view_deviation, predict_floats, predict_offset_apply   also own_predict */

/* Switches.
 *   native_gate_pilot_predict           'observe' | 'present'; excluded from sessions
 *   native_gate_pilot_predict_horizon   steps ahead (script runs)
 *   native_gate_pilot_predict_tau       smoothing time constant, ms
 *   native_gate_pilot_predict_raw       raw rows for offline fitting */

/* Parts, in include order (each needs only the ones above it; all but types.h from pilot_predict_kept.h):
 *   players/input/pilot_predict/types.h     constants, the pose, model and slot records
 *   players/input/pilot_predict/state.h     state
 *   players/input/pilot_predict/present_state.h   the present mode's pins, slot 10's state (kept C)
 *   players/input/pilot_predict/pose.h      rotations and poses
 *   players/input/pilot_predict/model.h     the per-axis response model
 *   players/input/pilot_predict/display.h   display smoothing
 *   players/input/pilot_predict/records.h   the records on the wire as targets
 *   players/input/pilot_predict/sample.h    X4's pose and the render walk's pose block
 *   players/input/pilot_predict/view_write.h   the displayed pose's write (kept C)
 *   players/input/pilot_predict/frame.h     one prediction step per slot and tick; arm
 *   players/input/pilot_predict/present.h   slot 10: the displayed pose while X4 draws
 *   players/input/pilot_predict/status.h    the rows */

#include "players/input/pilot_predict/types.h"
#else
#include "players/input/pilot_predict/rust.h"
#endif
#include "players/input/pilot_predict_kept.h" /* the parts in C in both builds (Rust ones switched there) */
#ifndef X4MP_RUST_PILOT_PREDICT

#endif
