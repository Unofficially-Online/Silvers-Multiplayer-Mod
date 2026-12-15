/* Physics trace: digests of every physics step and its contacts, so two clients' steps can be compared.
 * When ships part in motion while every random draw and event is equal, the cause is inside the physics step.
 * Each step gets a row of order-independent digests of its keyed bodies before and after X4's call, and of
 * every contact callback; created bodies, and with options saved bodies and compound children, get rows too.
 * Turn on: native_gate_physics_trace = N (diagnostic, off): rows for ticks 1..N; tools/dev/census_physics.py
 * compares two clients' rows. Needs native_gate_world_identities.
 * Limits: read only; a read fault or a changed site stops the session (133); rings keep the newest rows.
 * History: docs/native/history/physics_trace.md */

#ifndef X4MP_RUST_PHYSICS_TRACE /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * All physics jobs and contact callbacks run on the thread that calls Scene::Step, in one order. What can
 * still differ between two PCs is the bodies' IDs, their compound child order, and their state.
 * The Update call goes through a stub to ptrace_update, which digests every keyed body of the step list
 * before and after X4's original; the listener's two slots digest each contact. Nothing is written to X4. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/traces/physics_trace/physics_trace_lua.h.
 *   ptrace_arm(rows)                 gate.physics_trace(N): the probe before the first tick
 *   ptrace_children_arm(n, from)     gate.physics_trace_children: PHYSICS_CHILD rows for ticks from..n
 *   ptrace_saved_arm()               gate.physics_trace_saved: body rows for saved bodies too
 *   ptrace_from_arm(from)            gate.physics_trace_from: body and contact rows from that tick
 *   ptrace_update(...)               called by X4: Scene::Step's Update call, through the stub
 *   ptrace_added, ptrace_persisted   called by X4: the contact listener's slots 2 and 3
 *   ptrace_check()                   every tick: sites and pins unchanged, else stop 133
 *   ptrace_restore()                 at the stop: the call and the slots back
 *   ptrace_row(kind, i, final)       gate.physics_trace_row: one PHYSICS_STEP, _BODY, _CONTACT or _CHILD row
 *   ptrace_status(out, capacity)     gate.physics_trace_status (srow_done) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua; all diagnostic, off).
 *   native_gate_physics_trace                  N: step rows every tick, body and contact rows for ticks 1..N
 *   native_gate_physics_trace_saved            true: body rows for saved bodies too
 *   native_gate_physics_trace_from             A: body and contact rows only from tick A
 *   native_gate_physics_trace_children         M: PHYSICS_CHILD rows for ticks 1..M (at most 3600)
 *   native_gate_physics_trace_children_from    A: child rows from tick A
 *   Stop reason: PTRACE_STOP_REASON (133).
 *   Status: ptrace_status, one row; tools parse its keys. */

/* Parts, in include order (each needs only the ones above it).
 *   physics_trace/types.h      sites, pins, row records, rings and counts
 *   physics_trace/digest_helpers.h   failure and word folding
 *   physics_trace/digests.h    a body's identity, state, shape and mass, and their digests
 *   physics_trace/step.h       before and after X4's Update: the step row and body rows
 *   physics_trace/contacts.h   the two contact callbacks
 *   physics_trace/install.h    the stub, the call and slot swaps, arm, check, restore
 *   physics_trace/rows.h       resolving created keys, the row texts, the status */

#include "diagnostics/traces/physics_trace/types.h"
#include "diagnostics/traces/physics_trace/digest_helpers.h"
#include "diagnostics/traces/physics_trace/digests.h"
#include "diagnostics/traces/physics_trace/step.h"
#include "diagnostics/traces/physics_trace/contacts.h"
#include "diagnostics/traces/physics_trace/install.h"
#include "diagnostics/traces/physics_trace/rows.h"
#else
#include "diagnostics/traces/physics_trace/rust.h"
#endif
