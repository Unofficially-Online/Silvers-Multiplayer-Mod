/* Pilot native: the gate's hooks in X4's input path (dispatchers, SPACE callback, cursor, authority).
 * Stock piloting (pilot_stock.h) runs on them: in at start-2, checked every pass, out at stop+1.
 * Its pass schedule runs every slot module, and its restore puts back the X4 code those modules patched.
 * Turn on: native_gate_pilot_stock = true (session default); stop reasons 113 ('native' mode), 155 (stock).
 * Limits: needs parked controls and 16-byte compare-and-swap; 'native' mode is off in sessions.
 * History: docs/native/history/pilot_native.md */

#ifndef X4MP_RUST_PILOT_NATIVE /* the C module; Rust: src/native/rust/engine */
/* How it works: six pieces, inert until live, removed at stop+1 or on any stop.
 *   1 authority   an entry patch of X4's pathing predicate answers 1 for the routed PlayerController
 *   2 routing     PlayerController vtable slots 6, 7 and 10 jump to its own Agent branch for that controller
 *   3 SPACE       the input context callback is swapped for one that does the input side only
 *   4 actions     entry patches of the three InputMapping dispatchers: ids refused, windowed or restated
 *   5 cursor      X4's cursor and mouse steering run inside a flight-control window
 *   6 requests    the PlayerController's own velocity requests are recorded and replaced by zero
 * Stock mode installs 3 to 5, and 1 when slots 2..N fly. Only the MoveWorker installs and restores. */

/* Entry points (callers in pilot_inputs.h unless named).
 *   pnat_arm_stock(capture, slots)        pilot_stock_lua gate.pilot_stock: UI thread, before the first tick
 *   pnat_stock_pins(slots)                pilot_stock_lua gate.pilot_stock_pins: early, before other patches
 *   pnat_arm(requests)                    pilot_native_lua gate.pilot_native: 'native' mode, the same
 *   pnat_pass(tick, controller, ...)      pilot_before_release_using: every pass, frame thread; 0 stops
 *   pnat_restore()                        pilot_restore_using, pilot_foot_body, pilot_teleport: at the stop
 *   pnat_install_on(controller, ship)     own pass at start-2; pilot_join: a joiner's resume
 *   pnat_check(controller, ...)           own pass; pilot_foot: every live pass
 *   pnat_request_owner, pnat_request      pilot_request: pathing workers, every Steering request (hot path)
 *   pnat_request_record(tick, limits, r)  the capture, UI thread
 *   pnat_ui_hold, pnat_fire_buttons       the capture; pnat_fire_input: pilot_stock, pilot_stock_lua
 *   pnat_authority(controller)            X4: the entry patch of its pathing authority predicate, any thread
 *   pnat_dispatch_action, _state, _range  X4: the entry patches of its InputMapping dispatchers, input update
 *   pnat_space(context, active)           X4: the SPACE context callback, at its context refresh
 *   pnat_cursor(controller)               X4: the entry patch of its cursor steering, every frame
 *   pnat_vf6, pnat_vf7, pnat_vf10         X4: PlayerController vtable slots 6, 7 and 10, 'native' mode
 *   pnat_status(out, capacity)            pilot_status: its part of the PILOT_INPUTS row
 *   pnat_refusals_text(out, capacity)     pilot_native_lua gate.pilot_native_refusals
 * Helpers for about 25 modules: pnat_is_live, pnat_player, pnat_async_fail, pnat_time_tls, pnat_swap8,
 * pnat_first and pnat_next, pnat_vector_find, pstk_arm_refuse. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_stock             true (default): stock mode; needs suppress_local and source 'wire'
 *   native_gate_pilot_stock_slots       'all' (default): slots 2..N too, answered by the authority patch
 *   native_gate_pilot_capture_source    'stock' on every client (default) | 'native': this module's own mode
 *   native_gate_pilot_native_requests   'native' mode: false keeps X4's own requests (default true)
 *   native_gate_ui_reload_hold          default on: players/ui_reload_hold.h, included here
 * Stop reasons: PNAT_STOP_REASON 113 in 'native' mode, PSTK_STOP_REASON 155 in stock mode (pilot_stock.h). */

/* Parts, in include order (each needs only the ones above it):
 *   pilot_native/shared.h           stop reason, X4 globals and functions, refused ids, types, state
 *   pilot_native/routers.h          our code in X4's way: vtable routers, cursor trampoline, entry patches
 *   pilot_native/refusals.h         refused inputs: id bitmap, log ring and text, fire inputs, async failures
 *   pilot_native/predicates.h       the player, the flight-control window test, X4's authority predicate
 *   pilot_native/native_handlers.h  'native' mode: cursor and handlers in a window or restated
 *   pilot_native/input_map.h        X4's InputMapping multimap: equal range and successor
 *   pilot_stock.h                   stock piloting (own module)
 *   pilot_native/c_kept_forward.h   the modules the pass and the restore call, declared ahead
 *   pilot_native/dispatch.h         the dispatchers, the SPACE callback
 *   pilot_native/requests.h         the PlayerController's requests; this thread's game time
 *   pilot_native/c_kept_pins.h      the first failing pin; whether stock's pins held; why the arming refused
 *   pilot_native/pins.h             pinned X4 functions of both modes; X4's functions from the image
 *   pilot_native/arm.h              arming in 'native' and in stock mode
 *   pilot_native/c_kept_sites.h     the 16-byte compare-and-swap of an entry patch, the patch's bytes
 *   pilot_native/sites.h            pointer compare-and-swap, the stock aim slot, the callback vector
 *   players/ui_reload_hold.h        UI reloads held while live (own module)
 *   pilot_native/install.h          install, uninstall, intact
 *   pilot_native/pass.h             one pass: the schedule of every slot module; the restore chain
 *   pilot_native/status.h           its part of the PILOT_INPUTS row */

#include "players/input/pilot_native/types.h"
#include "players/input/pilot_native/shared.h"
#include "players/input/pilot_native/c_kept.h" /* routers, the patches' table: kept C in both builds */
#include "players/input/pilot_native/refusals.h"
#include "players/input/pilot_native/predicates.h"
#include "players/input/pilot_native/native_handlers.h"
#include "players/input/pilot_native/input_map.h"
#else
#include "players/input/pilot_native/rust.h"
#endif
#include "players/input/pilot_stock.h"
#include "players/input/pilot_native/c_kept_forward.h"
#ifndef X4MP_RUST_PILOT_NATIVE /* an own part between other modules: C only */
#include "players/input/pilot_native/dispatch.h"
#include "players/input/pilot_native/requests.h"
#endif
#include "players/input/pilot_native/c_kept_pins.h"
#ifndef X4MP_RUST_PILOT_NATIVE /* an own part between other modules: C only */
#include "players/input/pilot_native/pins.h"
#include "players/input/pilot_native/arm.h"
#endif
#include "players/input/pilot_native/c_kept_sites.h"
#ifndef X4MP_RUST_PILOT_NATIVE /* an own part between other modules: C only */
#include "players/input/pilot_native/sites.h"
#endif
#include "players/ui_reload_hold.h"
#ifndef X4MP_RUST_PILOT_NATIVE
#include "players/input/pilot_native/install.h"
#include "players/input/pilot_native/pass.h"
#include "players/input/pilot_native/status.h"
#endif
