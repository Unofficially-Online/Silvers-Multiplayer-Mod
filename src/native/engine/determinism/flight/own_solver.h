/* Own solver (measurement and display, off by default): the own ship flown ahead by X4's solver on a copy.
 * X4 flies a hand-flown ship in one call of its motion solver on a block inside the controller; a copy of
 * that block, its pointers moved along, flies on ahead of the simulation bit for bit. 'observe' measures
 * that copy and the predictor's models against the ship; 'present' lets the own-ship prediction draw it.
 * It wraps one X4 call and writes nothing of the simulation. Per client: a client's own choice.
 * Turn on: native_gate_own_solver = 'observe' | 'present' | 'both', after native_gate_own_predict.
 * Limits: no highways, no autopilot (the predictor's models draw then).
 * History: docs/native/history/own_solver.md */

#ifndef X4MP_RUST_OWN_SOLVER /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The solver call goes through a stub that runs X4's call once with its own arguments. For this client's
 * own ship it keeps, per step, the words X4 put into the block since the last call and the block after the
 * call. In step slot 6 it replays copies from earlier steps and compares them with X4's pose (the kinds
 * real, want, chan, pend, now, shown), and lays the path the prediction draws. Without flight assist the
 * flight is plain and drawn from the turn rates (osolv_free_path).
 * Every private call runs on the MoveWorker. */

/* Entry points (callers in core/gate.c unless named).
 *   osolv_arm(draws, checks)          gate.own_solver: UI thread, after gate.own_predict
 *   osolv_hook(block, ...)            called by X4 through the stub; acts on the MoveWorker for the own ship
 *   osolv_path(tick, steps, ...)      presentation/render/own_predict.h (opred_solver_path): the drawn path
 *   osolv_frame, osolv_delta_text,    gate.own_solver_frame, _delta, _dump, _status: the OWN_SOLVER row,
 *   osolv_dump_text, osolv_status     the replay data, the status row
 *   osolv_overlaps, osolv_unpatch_copy   fp_patch_view: other modules' pins see X4's bytes
 *   osolv_restore()                   at the stop
 *   osolv_now_us, osolv_copy, osolv_clock, osolv_controller, osolv_alloc_page   shared with near_solver.h
 * The gate.* methods are in determinism/flight/own_solver/own_solver_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua; diagnostic, off by default).
 *   native_gate_own_solver         'observe' | 'present' | 'both' (or one per client)
 *   native_gate_own_solver_state   N: the replay data every step and the solver every N ticks
 *   native_gate_own_solver_near    near_solver.h
 * Status: own_solver_status; rows OWN_SOLVER (per step), OWN_SOLVER_PUT and OWN_SOLVER_STATE (replays). */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/flight/own_solver/types.h     X4 facts, the solver block's layout, the records' types
 *   determinism/flight/own_solver/state.h     records and state
 *   determinism/flight/own_solver/block.h     block words, X4's clock and one private step
 *   determinism/flight/own_solver/capture.h   the wrapped call (MoveWorker, slot 3)
 *   determinism/flight/own_solver/replay.h    slot 6: replays and the drawn path
 *   determinism/flight/own_solver/rows.h      rows and status
 *   determinism/flight/own_solver/site.h      the call site and arming */

#include "determinism/flight/own_solver/types.h"
#include "determinism/flight/own_solver/state.h"
#include "determinism/flight/own_solver/block.h"
#include "determinism/flight/own_solver/capture.h"
#include "determinism/flight/own_solver/replay.h"
#include "determinism/flight/own_solver/rows.h"
#include "determinism/flight/own_solver/site.h"
#else
#include "determinism/flight/own_solver/rust.h"
#endif
