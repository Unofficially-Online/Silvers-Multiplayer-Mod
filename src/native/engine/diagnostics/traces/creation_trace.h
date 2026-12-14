/* Creation trace: one scripted ship construction, followed call by call through X4's ship creation code.
 * Built for the construction test: the builder ship an MD command reserves at tick 5 of the fixture world.
 * Each hooked call gets a record: arguments, caller, and the ship, controller and Agent before and after.
 * Turn on: native_gate_creation_trace_schema = 2 (diagnostic, off). It refuses while native_gate_spawn_rng
 * (on) owns the Generate entry. Off, its entry checks return at once on every Generate call and origin scope.
 * Limits: the one fixture ship (macro, owner, handle and tick are fixed); 128 records, 8 deep.
 * History: docs/native/history/creation_trace.md */

/* How it works.
 * It reads only: X4's objects, random state and queues are untouched. A reservation is joined to the
 * arguments X4 lends and to later returns; none of this enrolls an actor or proves that no worker thread
 * touched the ship. Phase 1 builds the ship and its Static controller, phase 2 its navigation and Agent. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/traces/creation_trace/creation_trace_lua.h.
 *   creation_configure(manifest, n)   lua_creation_trace_config, before the first tick: the nine hooks
 *   creation_restore()                at the stop: X4's words back
 *   creation_enter, _leave, _abort    determinism/random/creation_trace_forward.h: every hooked call
 *   creation_md_note(...)             determinism/creation/registry_md.h: the fixture's MD reservation edges
 *   creation_range_enter, _leave, _abort   determinism/creation/registry_origin.h: every origin scope
 *   creation_bind_arguments(...)      lua_ship_bind: the builder's deferred bind
 *   creation_status(out, n)           lua_creation_trace_status, gate.creation_trace_status()
 *   creation_row(index, part, out, n) lua_creation_trace_row, gate.creation_trace_row(index, part)
 * Shared with determinism/random/creation_rng.h, creation_attach.h, determinism/creation/registry_creation.h:
 * creation_lock, creation_selected, creation_records. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_creation_trace_schema   diagnostic, off: 2 arms it (tools/dev/native_creation_trace.lua)
 *   native_gate_spawn_rng               'key' (default): owns the Generate entry, so the trace refuses
 *   boot options 47, 48, 49             the NPC execution, pilot and deadline stacks: the trace refuses
 *   Status: creation_status, one row; tools/dev/native_creation_evidence*.py read it and the rows. */

/* Parts, in include order (each needs only the ones above it).
 *   creation_trace_contract.h   the hooked calls, pins and observed callers
 *   creation_trace/records.h    errors, snapshots, records, the selected construction, the lock
 *   creation_trace/identity.h   reads and identity checks of the ship, its controllers and its Agent
 *   creation_trace/scopes.h     enter, leave and abort of one record
 *   creation_trace/fixture.h    the MD reservation, the deferred bind, origin scopes
 *   determinism/random/creation_trace_forward.h   the wrappers X4 calls (its own module now)
 *   creation_trace/install.h    pins, hook swaps, configure, restore
 *   creation_trace/rows.h       the status row and the 18 parts of a record */

#include "diagnostics/traces/creation_trace_contract.h"
#include "diagnostics/traces/creation_trace/records.h"
#include "diagnostics/traces/creation_trace/identity.h"
#include "diagnostics/traces/creation_trace/scopes.h"
#include "diagnostics/traces/creation_trace/fixture.h"
#include "determinism/random/creation_trace_forward.h"
#include "diagnostics/traces/creation_trace/install.h"
#include "diagnostics/traces/creation_trace/rows.h"
