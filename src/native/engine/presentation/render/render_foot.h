/* Render foot: the other players' figures on foot drawn moving, and jumping, between the steps.
 * The default carry mode keeps each rider at the moving platform's height. Stop 234.
 * native_gate_foot_figure_pivot is on by default after native_gate_render_foot.
 * Interpolate the figure at its player's actual position and rotate about its own centre.
 * With pivot off, follow and carry use the NPC's heading and an offset behind the player.
 * All pose changes are restored after drawing.
 * Diagnostic: native_gate_render_foot_rows (off): a row per drawn frame. Display only.
 * History: docs/native/history/render_foot.md */

#ifndef X4MP_RUST_RENDER_FOOT /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named; the Lua surface is
 * presentation/render/lua/render_display_lua.h).
 *   rfoot_arm, rfoot_rows_arm, rfoot_figure, rfoot_status, rfoot_row_text
 *                                   gate.render_foot, _rows, _figure, _status, _row: the probe arms them,
 *                                   names figures, drains rows
 *   rfoot_pivot_arm(on, started)  gate.foot_figure_pivot after the render mode, before simulation
 *   rfoot_sample()                  render_rng.h: a step frame's slot 10 entry, after rshot_sample
 *   rfoot_enter(), rfoot_leave()    render_rng.h: around slot 10's original (leave also on unwind)
 *   rfoot_frame()                   render_rng.h: after the original, the swaps still in place (rows)
 *   rfoot_check()                   every gate tick: the first checks the pins; a failure: stop 234
 *   rfoot_restore()                 at the stop
 *   rfoot_own_landing(), rfoot_own_air()
 *                                   render_display.h: the own walking camera and foot_predict's sample
 *   rfoot_claims(id)                installed as rdisp_claimed: stage 3 asks if a figure is this layer's */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_render_foot        'follow' (default) | true ('move') | 'observe'; needs render_motion and
 *                                  render_camera ('observe': the render RNG split)
 *   native_gate_render_foot_rows   diagnostic, off: RENDER_FOOT_ROW per drawn frame */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/render_foot/types.h    the constants, the modes, the sampled figure, the row types
 *   presentation/render/render_foot/state.h    the state, the pins, the own slot, the mode in effect
 *   presentation/render/render_foot/engine.h   guarded reads: figures, animations, players' places, rooms
 *   presentation/render/render_foot/sample.h   the step's sample (slot 10's entry in a step frame)
 *   presentation/render/render_foot/frame.h    slot 10: the swaps before the original, the trace row after
 *   presentation/render/render_foot/control.h  arming, the gate's checks, restore, status, the rows' text */

#include "presentation/render/render_foot/types.h"
#include "presentation/render/render_foot/state.h"
#include "presentation/render/render_foot/engine.h"
#include "presentation/render/render_foot/sample.h"
#include "presentation/render/render_foot/frame.h"
#include "presentation/render/render_foot/control.h"
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/render_foot/rust_check.h"
#endif
#else
#include "presentation/render/render_foot/rust.h"
#endif
