/* Virtual players: the state X4 keeps for its one player, and X4's own factory for more players.
 * The region table names every byte of input, controller and player state that one player owns, by class; the
 * pilot slots swap the SIM class per slot. vps_make builds one more U::Player with every side effect put
 * back.
 * Turn on: the live parts serve the pilot slots (session default). native_gate_virtual_players = 'observe' or
 * 'construct' is a measurement (excluded from sessions; 'construct' stops with 160 on a failure).
 * History: docs/native/history/virtual_players.md */

#ifndef X4MP_RUST_VIRTUAL_PLAYERS /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   vpl_regions, vpl_gather, vpl_exchange, vps_make   players/slots/pilot_slots.h: the slots' stores and
 * players
 *   vpl_pins()                 players/input/pilot_native: the stock arming checks the bank functions too
 *   vpl_arm(), vps_arm(tick)   virtual_players_lua gate.virtual_players('observe' | 'construct', tick)
 *   vpl_pass, vps_pass         core/gate.c: each admitted frame's pass while measuring (MoveWorker)
 *   vps_status, vpl_status and the rows   virtual_players_lua */

/* Switches.
 *   native_gate_virtual_players   'observe' | 'construct'; excluded from sessions; stop reason
 * VPS_STOP_REASON */

/* Parts, in include order (each needs only the ones above it):
 *   players/slots/virtual_players/types.h       X4's numbers, classes, records, the factory's type
 *   players/slots/virtual_players/c_kept_tables.h   regions, guard pages, neighbours, handlers, pins (kept C)
 *   players/slots/virtual_players/tables.h      the handler kind, the state
 *   players/slots/virtual_players/regions.h     gather, exchange and hash the block
 *   players/slots/virtual_players/scopes.h      slot k's scope (tests only)
 *   players/slots/virtual_players/observe.h     'observe': census, arming, passes
 *   players/slots/virtual_players/c_kept_construct.h   'construct' and the factory (kept C)
 *   players/slots/virtual_players/status.h      the rows */

#include "players/slots/virtual_players/types.h"
#include "players/slots/virtual_players/c_kept_tables.h"
#include "players/slots/virtual_players/tables.h"
#include "players/slots/virtual_players/regions.h"
#include "players/slots/virtual_players/scopes.h"
#include "players/slots/virtual_players/observe.h"
#include "players/slots/virtual_players/c_kept_construct.h"
#include "players/slots/virtual_players/status.h"
#else
#include "players/slots/virtual_players/rust.h"
#endif
