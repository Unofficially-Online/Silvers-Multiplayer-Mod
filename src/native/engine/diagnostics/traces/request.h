/* Request entry: X4's velocity request entry, owned by the pilot inputs in every session, and its pins.
 * The request observer that also hooked it (a diagnostic of the protocol 2 player probe) was removed on 8 Dec.
 * Turn on: native_gate_pilot_inputs (on in every session).
 * History: docs/native/history/request.md */

/* Entry points.
 *   request_site(caller, group, axis) players/input/pilot_inputs/pass.h: which of the six requests
 *   request_pins()                    players/input/pilot_inputs.h: the install's pins
 *   request_emit_thunks(...)          x4/tests/test_thunk_page.h: an independent emitter of the two thunks
 * The entry's dispatch and swap are players/input/request_entry.h (included first). */

/* Switches.
 *   boot option bit 52 (REQUEST_OPTION): was the observer's; the pilot inputs still step aside when it is set. */

#define REQUEST_OPTION (1ULL << 52)
#include "players/input/request_entry.h"
#include "diagnostics/traces/request/entry.h"
