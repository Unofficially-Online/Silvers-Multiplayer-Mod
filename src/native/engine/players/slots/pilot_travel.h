/* Pilot travel: a player 2..N's travel drive tells its player as X4's own does, the same on every client.
 * X4's travel start, stop and disrupt tell only X4's player, which is slot 1's, so slot k's activity never
 * showed travel and a highway's disrupt left its drive running. Eleven calls of those routines run X4's
 * routine inside slot k's scope when the ship is slot k's, four posts on the player are forwarded to slot k,
 * and under a menu slot k's ship cruises at its own throttle.
 * Turn on: native_gate_pilot_travel = true (session default; needs pilot slots and the UI replay; stop 238).
 * Limits: Windows gate only. History: docs/native/history/pilot_travel.md */

#ifndef X4MP_RUST_PILOT_TRAVEL /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named; the gate.* calls are in pilot_travel_lua.h).
 *   ptrv_arm()                 gate.pilot_travel: before the snapshot load and the first frame (UI thread)
 *   ptrv_check()               every gate tick; 0 stops with PTRV_STOP_REASON (site_lost, cruise_lost)
 *   ptrv_uninstall()           at the stop: the fifteen sites and the two vtable entries back
 *   ptrv_status(out, size)     gate.pilot_travel_status: the PILOT_TRAVEL row
 *   ptrv_rule_0..10            called by X4: the start, stop and disrupt call sites, through trampolines
 *   ptrv_rule_11..14           called by X4: the four posts inside those routines
 *   ptrv_cruise_speed, _roll   called by X4: PlayerAutoPilotBehaviour slots 17 and 5 (the pathing pass) */

/* Switches.
 *   native_gate_pilot_travel   default on; needs the pilot slots and the UI replay */

/* Parts, in include order (each needs only the ones above it):
 *   players/slots/pilot_travel/types.h     the routines, the call sites, the pins, the cruise's numbers
 *   players/slots/pilot_travel/rule.h      state; the rule for slot k's ship; the posts (+ c_shared.h,
 *                                          c_kept_rules.h)
 *   players/slots/pilot_travel/cruise.h    the cruise under a menu
 *   players/slots/pilot_travel/c_kept.h    cruise swaps, site bytes, trampolines, page; arm, check, uninstall
 *   players/slots/pilot_travel/status.h    the status row */

#include "players/slots/pilot_travel/types.h"
#include "players/slots/pilot_travel/rule.h"
#include "players/slots/pilot_travel/cruise.h"
#include "players/slots/pilot_travel/c_kept.h"
#include "players/slots/pilot_travel/status.h"
#else
#include "players/slots/pilot_travel/rust.h"
#endif
