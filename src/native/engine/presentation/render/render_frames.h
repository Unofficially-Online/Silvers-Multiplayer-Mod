/* Render frames: X4 draws extra frames between the fixed simulation steps, up to the display's rate.
 * The simulation runs 30 steps a second; drawn only at the steps, the picture would be just as choppy.
 * A render-only frame is one more X4 frame tick with no time advance in which only the render step runs.
 * The gate plans each one from the next step's permit and pace deadline, so a step is never late for it.
 * Turn on: native_gate_render_fps = 240 (on in every session); pacing: native_gate_render_pacing ('even').
 * Limits: needs serial pathing, radar serial, the render RNG split and synced passes; stop reason 182.
 * History: docs/native/history/render_frames.md */

#ifndef X4MP_RUST_RENDER_FRAMES /* the C module; Rust: src/native/rust/engine */
#include "presentation/render/render_frames/types.h"
#include "presentation/render/render_frames/c_shared.h"
/* How it works.
 * In a render-only frame every VBI slot but the render one is masked, the synced passes are held, FrameTick's
 * dt is 0 for that tick only, and the MoveWorker's pathing kick does nothing. The planner draws one when it
 * fits before the next step's due time, and keeps drawing (late) while that step's permit is missing. */

/* Entry points (callers in core/gate.c unless named; the Lua surface is
 * presentation/render/render_frames/render_frames_lua.h).
 *   rf_configure(fps, started)        gate.render_frames: before the start
 *   rf_pacing_arm(mode, ...)          gate.render_pacing (in presentation/render/lua/render_display_lua.h):
 *                                     before the start
 *   rf_boundary(original, frame, ...) at each step boundary (main thread): seal, send, plan and draw frames
 *   rf_after_frame()                  after a render-only FrameTick returned: checks
 *   rf_close_gap()                    before a step
 *   rf_step_counted()                 once per admitted step
 *   rf_path_release(...)              the path_release hook (MoveWorker) while a render-only frame is open
 *   rf_worker_end()                   determinism/physics/mass_traffic.h mt_wait: the MoveWorker waits
 *   rf_slot10_done(ticks)             render_rng.h: after slot 10
 *   rf_restore()                      at the stop (any thread)
 *   rf_status, rf_split               RENDER_FRAMES rows and gate.render_split
 * rf_fps, rf_frame_open and rf_ready_flag are read by other render and UI modules. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_render_fps       240 (default): the frame cap
 *   native_gate_render_pacing    'even' (the probe's value) | 'classic' | 'frames' | 'front'
 *   native_gate_render_background_fps, native_gate_render_display_test   tuning and tests */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/render_frames/types.h   the constants, the planner's input, the pacing modes
 *   presentation/render/render_frames/c_shared.h  kept C for the Rust module (nothing in the C-only build)
 *   presentation/render/render_frames/plan.h    the planner and the cap (pure), state, pins, clocks, display
 *   presentation/render/render_frames/config.h  configuration, the frame's timing, readiness
 *   presentation/render/render_frames/gap.h     the slot table's mask, the pass holds, the dt word, restore
 *   presentation/render/render_frames/frame.h   the MoveWorker side, one render-only frame and its checks
 *   presentation/render/render_frames/admit.h   the permits, the planner's loop, the step boundary
 *   presentation/render/render_frames/status.h  the RENDER_FRAMES row and the frame split */

#include "presentation/render/render_frames/plan.h"
#include "presentation/render/render_frames/config.h"
#include "presentation/render/render_frames/gap.h"
#include "presentation/render/render_frames/thread_time.h"
#include "presentation/render/render_frames/frame.h"
#include "presentation/render/render_frames/admit.h"
#include "presentation/render/render_frames/status.h"
#else
#include "presentation/render/render_frames/rust.h"
#endif
