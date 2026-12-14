/* Pilot aim present: this client's own guns drawn at its latest aim, without the input delay.
 * While slot 10 draws, X4's joint values answer a solve that points each own gun at the newest aim, the HUD's
 * lock icon uses X4's lock rule on it, and the aim dots move onto the drawn gun. Presentation only.
 * Turn on: native_gate_pilot_aim_present = true (session default; needs native_gate_pilot_aim).
 * Limits: no turn-rate limit is shown; odd joint shapes are drawn as simulated.
 * History: docs/native/history/pilot_aim_present.md */

#ifndef X4MP_RUST_PILOT_AIM_PRESENT /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   gate.pilot_aim_present(1|0)               tools/dev/native_gate_probe.lua: arming, after pilot_aim
 *   gate.pilot_aim_present_status()           the probe: the pilot_aim_present_status row
 *   paimp_note_sample(slot, aim, steer)       players/input/pilot_aim.h: each capture of this client's slot
 *   paimp_locked_answer(controller, from, a)  pilot_aim's slot-34 hook: the HUD's aim assist icon (UI thread)
 *   paimp_enter(), paimp_leave(entered)       presentation/render/render_rng.h: around slot 10 (frame thread)
 *   paimp_restore()                           pilot_aim's restore: at the stop
 *   paimp_value_get(self), paimp_dot(...)     called by X4: the IKValue value slot; the dot's place call */

/* Switches.
 *   native_gate_pilot_aim_present   default on; needs native_gate_pilot_aim */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/pilot_aim_present/types.h     X4's code and fields, constants, pins, the records
 *   presentation/render/pilot_aim_present/state.h     the state and the pins check
 *   presentation/render/pilot_aim_present/sample.h    the latest aim, turned by the cursor in every frame
 *   presentation/render/pilot_aim_present/aim.h       X4's aim and lock rules on the sample now
 *   presentation/render/pilot_aim_present/joints.h    the value slot and a gun's joints with their limits
 *   presentation/render/pilot_aim_present/solve.h     the joints that point the muzzle at the aim
 *   presentation/render/pilot_aim_present/frame.h     slot 10 and the dot
 *   presentation/render/pilot_aim_present/install.h   arm, restore, status, Lua */

#include "presentation/render/pilot_aim_present/types.h"
#include "presentation/render/pilot_aim_present/state.h"
#include "presentation/render/pilot_aim_present/sample.h"
#include "presentation/render/pilot_aim_present/aim.h"
#include "presentation/render/pilot_aim_present/joints.h"
#include "presentation/render/pilot_aim_present/solve.h"
#include "presentation/render/pilot_aim_present/frame.h"
#include "presentation/render/pilot_aim_present/install.h"
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/pilot_aim_present/rust_check.h"
#endif
#else
#include "presentation/render/pilot_aim_present/rust.h"
#endif
