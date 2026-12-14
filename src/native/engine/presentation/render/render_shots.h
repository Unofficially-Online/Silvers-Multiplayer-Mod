/* Render shots: bullets drawn moving between the steps, and own shots leaving the drawn guns.
 * X4 moves a bullet only in its simulation step, and bullets belong to no zone's children that stage 3 moves,
 * so they stood still in the render-only frames and jumped at the next step. Each step the bullets that moved
 * are sampled; each draw swaps in a private pose block advanced to the display time, and swaps it back after.
 * Turn on: native_gate_render_shots = true ('lead', on in every session); render_shots_bend (on) bends shots
 * at the own ship to meet it where it is drawn. Needs render_motion and the bullet Move wrapper. Stop 231.
 * History: docs/native/history/render_shots.md */

#ifndef X4MP_RUST_RENDER_SHOTS /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named; the Lua surface is
 * presentation/render/lua/render_display_lua.h).
 *   rshot_arm(mode, started), rshot_mode_of()   gate.render_shots: before the start
 *   rshot_bend_set(on, started)                 gate.render_shots_bend
 *   rshot_check()                               every gate tick: the first checks the pins; a failure: 231
 *   rshot_note(bullet)                          determinism/physics/bullet.h: the Move wrapper (slot 3)
 *   rshot_sample()                              render_rng.h: slot 10's entry, after rdisp_sample
 *   rshot_enter(), rshot_leave(entered)         render_rng.h: around X4's slot 10
 *   rshot_restore()                             at the stop
 *   rshot_status(out, capacity)                 RENDER_SHOTS and RENDER_SHOTS_STOP
 *   rshot_live(id), rshot_notes                 other render modules: the object of a live runtime ID */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_render_shots        true ('lead', default) | 'motion' | 'probe'; needs
 *                                   native_gate_render_motion and native_gate_bullet_rng
 *   native_gate_render_shots_bend   shots at the own ship meet it where it is drawn (the probe: on) */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/render_shots/types.h    the X4 facts and tuning, the modes, a sampled shot
 *   presentation/render/render_shots/state.h    the state, the pins, the Move wrapper's notes, X4's Find
 *   presentation/render/render_shots/sample.h   the step's table, shots and ships drawn ahead, the sample
 *   presentation/render/render_shots/draw.h     bending shots to the drawn ship, slot 10's swaps
 *   presentation/render/render_shots/control.h  arming, the gate's checks, the stop, the status row */

#include "presentation/render/render_shots/types.h"
#include "presentation/render/render_shots/state.h"
#include "presentation/render/render_shots/sample.h"
#include "presentation/render/render_shots/draw.h"
#include "presentation/render/render_shots/control.h"
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/render_shots/rust_check.h"
#endif
#else
#include "presentation/render/render_shots/rust.h"
#endif
