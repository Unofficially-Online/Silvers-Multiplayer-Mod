/* Own predict: the own ship is drawn where the simulation will have it, so it answers the controls at once.
 * A control reaches the simulation a delay after its capture; drawn as simulated, the ship lagged the keys.
 * Each step it predicts the slot ships from the newest simulated pose and the pending records, with models of
 * X4's controls and flight fitted as it goes; in each draw a slot ship's pose block holds the prediction.
 * Turn on: native_gate_own_predict = 'present' (on in every session; other players' ships too). Display only.
 * Limits: no lead at highway speeds, after a reset or while the model is lost. Stop 184 if a swap fails.
 * History: docs/native/history/own_predict.md */

#ifndef X4MP_RUST_OWN_PREDICT /* the C module; Rust: src/native/rust/engine */
/* Entry points (the Lua surface is presentation/render/own_predict/own_predict_lua.h).
 *   opred_arm(...)                   presentation/render/render_display.h opred_arm_joined (gate.own_predict)
 *   opred_feel(stop, turns, ...)     gate.own_predict_feel, before the arming
 *   opred_frame(tick, why)           gate.own_predict_frame: once per admitted tick, slot 6
 *   opred_row, opred_status          the OWN_PREDICT row and OWN_PREDICT_STATUS
 *   opred_present_enter(), _leave()  players/input/pilot_predict.h: slot 10, inside the render RNG split
 *   opred_present_enter_as(1)        presentation/ui/own_predict_hud.h: the UI's projections in slot 6
 *   opred_check_live()               core/gate.c, every gate tick: else stop OPRED_STOP_REASON
 *   opred_rate_switched(from, to)    core/gate.c, main thread, at a step-rate switch
 *   opred_delay_adopted()            core/net/adaptive.h: an adaptive plan replaced the delay
 *   opred_display_pose, opred_owns, opred_hud_offset, opred_bank_read, opred_record_pending, ...
 *                                    read or called by render_display, render_ahead, own_throttle,
 *                                    own_solver, own_predict_hud, pilot_aim and foot_predict
 *   opred_display_offset, opred_throttle_path, opred_solver_path
 *                                    hooks render_frames, own_throttle and own_solver set */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_own_predict          'present' (default) | 'observe': rows only | 'swap': a separation test
 *   native_gate_own_predict_others   on: the other stock slots' ships too
 *   native_gate_own_predict_tau      the correction's time constant (150 ms)
 *   native_gate_own_predict_horizon  the lead's cap in ticks (10)
 *   native_gate_own_predict_stop, _turns, _zones, _smooth
 *                                    the four feel rules, each on; false draws as before them
 *   native_gate_own_predict_rows     diagnostic: an OWN_PREDICT row every N ticks (0 none)
 * Stop reason OPRED_STOP_REASON: a pose block swap failed in slot 10. */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/own_predict/types.h    the constants and types every part shares
 *   presentation/render/own_predict/c_shared.h the state every part shares (C-owned for now)
 *   presentation/render/own_predict/command.h  the held controls, least squares, the command model
 *   presentation/render/own_predict/axis.h     the response model of each axis
 *   presentation/render/own_predict/rate.h     the rate model, feel rules, runs, scores, the mouse sums
 *   presentation/render/own_predict/smooth.h   display smoothing, engine reads, the lead's cap, paths
 *   presentation/render/own_predict/slot.h     a slot's reset, zone carry, folds and checks
 *   presentation/render/own_predict/step.h     the per-tick step of one slot (slot 6)
 *   presentation/render/own_predict/present.h  the display pose, the HUD's offset, present mode (slot 10)
 *   presentation/render/own_predict/control.h  arming, the delay, the per-tick frame
 *   presentation/render/own_predict/rows.h     OWN_PREDICT, OWN_PREDICT_STATUS, the step-rate switch */

#include "presentation/render/own_predict/types.h"
#include "presentation/render/own_predict/c_shared.h"
#include "presentation/render/own_predict/command.h"
#include "presentation/render/own_predict/axis.h"
#include "presentation/render/own_predict/rate.h"
#include "presentation/render/own_predict/smooth.h"
#include "presentation/render/own_predict/slot.h"
#include "presentation/render/own_predict/step.h"
#include "presentation/render/own_predict/present.h"
#include "presentation/render/own_predict/control.h"
#include "presentation/render/own_predict/rows.h"
#else
#include "presentation/render/own_predict/rust.h"
#endif
