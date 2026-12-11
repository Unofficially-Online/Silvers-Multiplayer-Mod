/* Render midstep: one more picture drawn in the middle of each step, so a busy scene still shows two a step.
 * When a step takes the whole tick there is no room for render-only frames between the steps.
 * The MoveWorker builds one more picture right after the step's pathing join, when nothing else runs.
 * The main thread, parked in X4's frame wait, flips the lists and draws and presents it at its due time.
 * Turn on: native_gate_render_midstep = true (on in every session; needs native_gate_render_fps).
 * Limits: skipped while the session is behind, with Reflex or frame generation, or a running pass; stop 241.
 * History: docs/native/history/render_midstep.md */

#ifndef X4MP_RUST_RENDER_MIDSTEP /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named; the Lua surface is
 * presentation/render/render_midstep/render_midstep_lua.h).
 *   rmid_configure(on, started)   gate.render_midstep: before the start
 *   rmid_tick_check()             every gate tick: installs once render-only frames are ready, then
 *                                 checks the site; a failure stops the gate with RMID_STOP_REASON
 *   rmid_after_join()             the end of path_release (MoveWorker), every admitted step
 *   rmid_wait(handle, ms)         called by X4's main loop: its frame wait, re-pointed (main thread)
 *   rmid_step_begin(at)           before the step's FrameTick (main thread)
 *   rmid_draw_due(force)          the gate's waits (core/gate.c, mass_traffic.h, render_frames.h)
 *   rmid_present_mark(kind)       after every present (gate.c, render_display.h, render_frames.h)
 *   rmid_restore()                at the stop
 *   rmid_status, rmid_present_status
 *                                 RENDER_MIDSTEP and RENDER_PRESENT rows
 * rmid_open, rmid_unit_gap, rmid_window_mean_us, rmid_last_mid_us and rmid_armed are read by other modules.
 */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_render_midstep   default on; needs native_gate_render_fps. Its pacing follows
 *                                native_gate_render_pacing (render_frames.h). */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/render_midstep/types.h              the X4 facts, the tuning, the types
 *   presentation/render/render_midstep/state.h              X4's functions, the state, configuration
 *   presentation/render/render_midstep/site.h               X4's wait site: install, check, restore
 *   presentation/render/render_midstep/presents.h           presents and the adaptive rule (main thread)
 *   presentation/render/render_midstep/conditions.h         the conditions X4 draws under
 *   presentation/render/render_midstep/due.h                the MoveWorker's due time, the skip note
 *   presentation/render/render_midstep/c_kept_worker.h      the MoveWorker side, after the pathing join
 *   presentation/render/render_midstep/c_kept_main.h        the main thread side: flip, draw, X4's frame wait
 *   presentation/render/render_midstep/status.h             the RENDER_MIDSTEP row */

#include "presentation/render/render_midstep/types.h"
#include "presentation/render/render_midstep/state.h"
#include "presentation/render/render_midstep/site.h"
#include "presentation/render/render_midstep/presents.h"
#include "presentation/render/render_midstep/conditions.h"
#include "presentation/render/render_midstep/due.h"
#include "presentation/render/render_midstep/c_kept_worker.h"
#include "presentation/render/render_midstep/c_kept_main.h"
#include "presentation/render/render_midstep/status.h"
#else
#include "presentation/render/render_midstep/rust.h"
#endif
