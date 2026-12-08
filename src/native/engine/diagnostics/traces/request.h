/* Request observer: each velocity request a registered ship's Steering step makes, with its Agent's state.
 * Built to map how X4 turns piloting into ship motion, before lockstep piloting took over the same requests.
 * Each of the step's six requests becomes a record (targets before and after), each Agent update a scope.
 * Turn on: native_gate_player_request_observer (diagnostic, off). It never installs beside the pilot inputs.
 * The request entry's hook and dispatch also carry native_gate_pilot_inputs, which is on in every session.
 * Limits: 16384 requests, 2048 scopes, actors 1..12; X4's original runs once with its own arguments.
 * History: docs/native/history/request.md */

/* How it works.
 * It reads only: no authority, control value, queue, X4 flag, timer or transform is changed.
 * The entry's first five bytes go to a trampoline, and a jump to the dispatch replaces them. The dispatch
 * hands each request to the pilot inputs when they own the entry, else to the observer. */

/* Entry points (callers in core/gate.c unless named).
 *   request_install()                 diagnostics/traces/request_api.h gate.player_request_enable, at tick 1
 *   request_restore()                 at the stop: X4's entry back, the admission closed
 *   request_agent_begin, _end         determinism/navigation/agent.h: every Agent update (request_scope.h)
 *   request_emit_thunks(...)          x4/tests/test_thunk_page.h: an independent emitter of the two thunks
 * The entry's dispatch and swap are players/input/request_entry.h (included first).
 * Shared with players/input/pilot_inputs.h: request_site, request_pins. The pilot inputs step aside
 * when REQUEST_OPTION is set or the observer is installed. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_player_request_observer   diagnostic, off: boot option bit 52; needs the solver observer
 *   native_gate_pilot_inputs              on: owns the same entry, so the observer refuses
 *   native_gate_path_lean                 on: an uninstalled observer admits nothing without its lock
 *   Status: gate.player_request_event(0), the summary row (diagnostics/traces/request_api.h). */

/* Parts, in include order (each needs only the ones above it).
 *   diagnostics/traces/request_scope.h   the Agent scope type, declared before the Agent hooks (own include)
 *   players/input/request_entry.h        the entry's facts, its owner, the dispatch and the swap
 *   request/records.h                    request and scope records, the admission lock and counts
 *   request/snapshot.h                   admission, identity checks, the Agent's banks and path queues
 *   request/scopes.h                     request_agent_begin and request_agent_end
 *   request/observe.h                    the six call sites, one request's context, request_observe
 *   request/entry.h                      the tests' thunk emitter, install, restore, pins
 *   diagnostics/traces/request_api.h     the Lua rows (included from players/player.h) */

#include "players/input/request_entry.h"
#include "diagnostics/traces/request/records.h"
#include "diagnostics/traces/request/snapshot.h"
#include "diagnostics/traces/request/scopes.h"
#include "diagnostics/traces/request/observe.h"
#include "diagnostics/traces/request/entry.h"
