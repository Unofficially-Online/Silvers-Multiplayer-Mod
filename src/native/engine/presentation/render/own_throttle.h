/* Own throttle: the own set speed, boost and travel drive show on the HUD in the frame of the key.
 * A control reaches the simulation a delay after its capture, so the speed bar lagged the key and the
 * drawn ship. This steps X4's throttle rules, with step sizes it fits as it goes, through the own records
 * not yet applied, and answers the HUD's GetPlayerSpeed with the result; own_predict's drawn ship follows it.
 * Turn on: native_gate_own_throttle (on in every session; needs own_predict = 'present'). Display only.
 * Limits: the own slot only; boost energy, activity colours, sounds and shake follow the simulation.
 * History: docs/native/history/own_throttle.md */

#ifndef X4MP_RUST_OWN_THROTTLE /* the C module; Rust: src/native/rust/engine */
/* Entry points (the Lua surface is presentation/render/own_throttle/own_throttle_lua.h).
 *   othr_arm(rows, motion, why)         gate.own_throttle_arm: UI thread, at arming
 *   othr_hook_install(why)              gate.own_throttle_arm, right after othr_arm
 *   othr_frame(tick, row, cap, why)     gate.own_throttle_frame: once per admitted tick
 *   othr_speed(in, out)                 othr_speed_hook, and gate.own_throttle_speed
 *   othr_speed_hook(L)                  called by X4: GetPlayerSpeed's entry, the HUD's call on the UI thread
 *   othr_motion_path(slot, tick, h, p)  presentation/render/own_predict.h, as opred_throttle_path
 *   othr_restore()                      players/input/pilot_native.h pnat_restore, at the stop
 *   othr_status(out, capacity)          gate.own_throttle_status(): OWN_THROTTLE_STATUS */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_own_throttle        default on; needs native_gate_own_predict = 'present'
 *   native_gate_own_throttle_rows   diagnostic: an OWN_THROTTLE row every N ticks
 * No stop reason: a refusal at arming names why. */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/own_throttle/types.h     the constants and types of every part
 *   presentation/render/own_throttle/state.h     the names in the rows and the state every part shares
 *   presentation/render/own_throttle/sites.h     the hook's state, the counters, the pins
 *   presentation/render/own_throttle/fits.h      small helpers, the fits of the step sizes
 *   presentation/render/own_throttle/setpoint.h  the bank, the records, X4's throttle rules through them
 *   presentation/render/own_throttle/learn.h     learning once per tick: the fits, the slope, the levels
 *   presentation/render/own_throttle/channels.h  boost and travel: the simulation's level, the intents
 *   presentation/render/own_throttle/speed.h     own_predict's command path, the answers of the HUD's call
 *   presentation/render/own_throttle/frame.h     the probe's frame and the OWN_THROTTLE row
 *   presentation/render/own_throttle/c_kept.h    GetPlayerSpeed's entry: the hook, install, uninstall
 *   presentation/render/own_throttle/control.h   arming, the stop, the status row */

#include "presentation/render/own_throttle/types.h"
#include "presentation/render/own_throttle/state.h"
#include "presentation/render/own_throttle/sites.h"
#include "presentation/render/own_throttle/fits.h"
#include "presentation/render/own_throttle/setpoint.h"
#include "presentation/render/own_throttle/learn.h"
#include "presentation/render/own_throttle/channels.h"
#include "presentation/render/own_throttle/speed.h"
#include "presentation/render/own_throttle/frame.h"
#include "presentation/render/own_throttle/c_kept.h"
#include "presentation/render/own_throttle/control.h"
#else
#include "presentation/render/own_throttle/rust.h"
#endif
