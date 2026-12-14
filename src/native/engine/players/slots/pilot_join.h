/* Pilot join: a joiner resumes the pilot slots of a running session from the session's state at the save.
 * X4 saves and loads one player only, so players 2..N, their seats, the slot tables and their controllers'
 * values travel in the join package (pilot_players, pilot_state); the joiner rebuilds them at T+1.
 * Turn on: native_gate_join_in_window = true on the joiner; the play launcher sets it in every game with open
 * join slots. The session's side (bodies parked at T, the package lines) runs at every join save.
 * Limits: one park pending at a time; a rebuild that cannot match refuses and says why.
 * History: docs/native/history/pilot_join.md */

#ifndef X4MP_RUST_PILOT_JOIN /* the C module; Rust: src/native/rust/engine */
/* Entry points (Lua calls in players/slots/pilot_join/pilot_join_lua.h).
 *   pjoin_park_arm(T)            gate.pilot_join_park_at(T): every client that applies SAVE_AT, T ahead
 *   pjoin_state(out, size)       gate.pilot_players_state: the pilot_players line of the package (a saver)
 *   pjoin_tables_state(out, size, t)   gate.pilot_join_state: the pilot_state line (a saver in frame T)
 *   pjoin_status_text(out, size)       the join's status fields
 *   pjoin_resume(tick, controller)     players/input/pilot_inputs pass: a joiner's first pass at T+1 */

/* Switches.
 *   native_gate_join_in_window   on the joiner; set by the play launcher where join slots are open
 *   native_gate_join_slotk_quats, native_gate_join_slotk_words   experiments: more controller words for slot
 * k */

/* Parts, in include order (each needs only the ones above it):
 *   players/slots/pilot_join/types.h     the types and tables tests and neighbours use
 *   players/slots/pilot_join/session.h   the session's side
 *   players/slots/pilot_join/players.h   R1, R2: players and seats rebuilt
 *   players/slots/pilot_join/words.h     seat flags; the players' and controllers' own words
 *   players/slots/pilot_join/tables.h    R3, R4: scalars, rings, stores, pilot_state
 *   players/slots/pilot_join/resume.h    the resume at T+1 */

#include "players/slots/pilot_join/types.h"
#include "players/slots/pilot_join/session.h"
#include "players/slots/pilot_join/players.h"
#include "players/slots/pilot_join/words.h"
#include "players/slots/pilot_join/tables.h"
#include "players/slots/pilot_join/resume.h"
#else
#include "players/slots/pilot_join/rust.h"
#endif
