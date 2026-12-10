/* Cover slots: every player's cover (disguise) and ship stance, as X4 does it for its own player.
 * The two keys ride the stock record and run X4's two handler cases for the slot's player on every client at
 * the same tick (the notice only on that slot's own client). The docked menu's four readers answer for slot k
 * on client k (entry jumps on four exports); the cover manager's MD hears every player's ship.
 * Turn on: native_gate_cover_slots = true (session default; needs pilot slots, presentation and the UI
 * replay's flight family; stop 246 when an entry is lost).
 * History: docs/native/history/cover_slots.md */

#ifndef X4MP_RUST_COVER_SLOTS /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named; the gate.* calls are in cover_slots_lua.h).
 *   pcov_arm()                     gate.cover_slots: before the snapshot load and the first frame (UI thread)
 *   pcov_check()                   every gate tick; 0 stops with PCOV_STOP_REASON (entry_lost)
 *   pcov_uninstall()               at the stop: the four entries back
 *   pcov_key_replayed(kind, id), pcov_key_walk(...)   players/input/pilot_stock: each replayed key of a slot
 *   pcov_ui_ability, _coverable, _can, _cover
 *                                  called by X4 on the UI thread: the four exports, through the entry jumps
 *   pcov_status(out, size)         gate.cover_slots_status: the COVER_SLOTS row
 *   pcov_look(k, out, size)        gate.cover_slots_look(k): slot k's cover, also with the module off */

/* Switches.
 *   native_gate_cover_slots   default on; needs the pilot slots, presentation and the UI replay's flight
 *                             family */

/* Parts, in include order (each needs only the ones above it):
 *   players/slots/cover_slots/types.h     X4's code, the readers' entries, the pins, X4's function table
 *   players/slots/cover_slots/state.h     the state (c_shared.h: what the kept C part shares)
 *   players/slots/cover_slots/keys.h      the two keys for the slot's player
 *   players/slots/cover_slots/readers.h   the docked menu's readers for slot k on client k
 *   players/slots/cover_slots/c_kept.h    pins, page, entry jumps; arm, check, uninstall (kept C)
 *   players/slots/cover_slots/status.h    the look row and the status row */

#include "players/slots/cover_slots/types.h"
#include "players/slots/cover_slots/state.h"
#include "players/slots/cover_slots/keys.h"
#include "players/slots/cover_slots/readers.h"
#include "players/slots/cover_slots/c_kept.h"
#include "players/slots/cover_slots/status.h"
#else
#include "players/slots/cover_slots/rust.h"
#endif
