/* Render radar: the HUD radar turns with the drawn own ship in every frame, not with the simulated one.
 * X4 refills the radar camera from the simulated ship once a step, so the radar lagged and stuttered behind a
 * ship drawn ahead by own-ship prediction. In each draw that shows a ship displaced, the radar camera's view
 * bank is turned by the drawn ship's change if X4's camera model fits it; it is put back after the draw.
 * Turn on: native_gate_render_radar = true (on in every session; needs the render RNG split). Display only.
 * Limits: 'observe' measures only; a turn over half a radian per call is never written. Stop 230.
 * History: docs/native/history/render_radar.md */

#ifndef X4MP_RUST_RENDER_RADAR /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The radar is a camera of the universe's list whose controller keeps a fixed offset O in a frame F of its
 * focus ship: the whole rotation when the holomap hangs in the ship, else the heading alone. The camera's
 * entry must hold that model for the pose the refill used; then every entry of its bank is turned by F_S^T
 * F_D, from the simulated pose S to the drawn pose D, about the centre the entry was made with. A miss writes
 * nothing. */

/* Entry points (callers in core/gate.c unless named; the Lua surface is
 * presentation/render/lua/render_display_lua.h).
 *   rradar_arm(mode, started)      gate.render_radar: before the start
 *   rradar_mode_of(text, length)   the Lua surface
 *   rradar_check()                 every gate tick: the first checks pins and activates; a failure: 230
 *   rradar_enter(), rradar_leave() render_rng.h: inside the slot 10 wrapper, after rdisp_others_enter
 *   rradar_restore()               at the stop
 *   rradar_status(out, capacity)   RENDER_RADAR rows and RENDER_RADAR_STOP
 *   rradar_vt(object)              render_ahead.h, render_shots.h, render_smooth.h: an object's vtable RVA */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_render_radar   true ('rotate', default) | 'observe': checks and status, no write |
 *                              'rotate_sim': the earlier model, the simulated pose only, for an A/B */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/render_radar/types.h    the X4 facts, the modes and models, a written camera
 *   presentation/render/render_radar/state.h    the state, the pins and vtable slots, an object's vtable
 *   presentation/render/render_radar/math.h     frames and angles
 *   presentation/render/render_radar/draw.h     slot 10: the radar camera turned with the drawn ship
 *   presentation/render/render_radar/bars.h     measure or correct hull and shield bars
 *   presentation/render/render_radar/control.h  arming, the gate's checks, the stop, the status row */

#include "presentation/render/render_radar/types.h"
#include "presentation/render/render_radar/state.h"
#include "presentation/render/render_radar/math.h"
#include "presentation/render/render_radar/draw.h"
#include "presentation/render/render_radar/bars.h"
#include "presentation/render/render_radar/control.h"
#else
#include "presentation/render/render_radar/rust.h"
#endif
#include "x4/ui/radar_bars.h"
#ifndef X4MP_RUST_RENDER_RADAR

#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/render_radar/rust_check.h"
#endif
#endif
