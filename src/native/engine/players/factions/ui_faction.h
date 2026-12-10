/* UI faction: a player's faction settings and rules from its own menus, replayed on every PC in step.
 * A click that changes the faction (rules, defaults, responses, settings) must change every PC's world.
 * Here each claimed UI entry becomes a slot record, run at the same tick everywhere in the slot's
 * faction scope, with rule IDs mapped from tokens. Also the faction view of client k's own menus.
 * Turn on: native_gate_ui_replay lists 'faction' (on by default; needs native_gate_ui_guard). Stop 164.
 * History: docs/native/history/ui_faction.md */

#ifndef X4MP_RUST_UI_FACTION /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The family claims UI guard entries by name. In a local phase a claimed call becomes one record of this
 * client's slot (claim, token, arguments by spec), sent as parts through the replay's queue; the menu gets
 * a predicted answer and X4's function does not run. Every PC reassembles the record and runs it at the
 * same tick in the probe's frame, in the slot's faction scope. A rule create answers the menu a token;
 * every PC maps the token to X4's new ID when the create runs. The Lua half is X4LAN_UI_FACTION in
 * tools/dev/native_gate_ui_replay_core.lua. */

/* Entry points (callers in players/factions/ui_faction/ui_faction_lua.h unless named).
 *   uifac_pins()              gate.ui_faction_pins(): the probe, where the other pins are checked
 *   uifac_arm()               gate.ui_faction(): the probe, after gate.ui_replay and gate.ui_guard, before
 *                             the guard installs and the first tick
 *   uifac_claim_decide(index, frame, ret)
 *                             presentation/ui/replay/ui_guard.h: a claimed entry in a local phase
 *   uifac_event_ok(...), uifac_ready(), uifac_pass(tick)
 *                             presentation/ui/replay/ui_replay.h: event check, first pass, every pass
 *   uifac_part(...), uifac_ready_subject(...), uifac_run(...)
 *                             gate.ui_faction_part / _run: the apply, every PC, in slot order
 *   uifac_view_enter(), uifac_view_leave()
 *                             gate.ui_faction_view(1|0): around a stock menu function, this PC only
 *   uifac_frame_text(...), uifac_refusals_text(...), uifac_status(...)
 *                             gate.ui_faction_frame / _state / _refusals / _status
 * uifac_view_open and uifac_view_saved are read by faction_present.h and
 * presentation/ui/menus/player_settings.h. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ui_replay                  the 'faction' family, on by default
 *   native_gate_ui_guard                   needed: the claims are on its entries
 *   native_gate_player_settings_per_slot   slot k's own player entity settings (player_settings.h)
 *   Stop reason: the UI replay's (UIREP_STOP_REASON), through uirep_async_fail and uirep_fail.
 *   Status: uifac_status, one row; tools parse its keys. Receipt: uifac_frame_text, "UIFAC_1:...". */

/* Parts, in include order (each needs only the ones above it):
 *   players/factions/ui_faction/types.h    the module's types and constants (no variable, no function)
 *   players/factions/ui_faction/claims.h   the claimed entries and X4's struct layouts
 *   players/factions/ui_faction/state.h    pins, the player settings' declarations and the state
 *   players/factions/ui_faction/world.h    the rule managers and the player entity, read only
 *   players/factions/ui_faction/view.h     the faction view
 *   players/factions/ui_faction/tokens.h   tokens: what a create answered, and X4's ID for it
 *   players/factions/ui_faction/capture.h  capture: the guard's hook
 *   players/factions/ui_faction/wire.h     the wire: every client
 *   players/factions/ui_faction/run.h      running a record
 *   players/factions/ui_faction/status.h   receipt, refusals, status
 *   players/factions/ui_faction/arming.h   arming and the replay's passes */

#include "players/factions/ui_faction/types.h"

/* ---- The rule managers and the player entity ---- */

/* The three rule managers (pointers to world singletons): the ID counter first, then a tree of the rules
 * by ID. A rule's first word is its owner faction. */
static const unsigned uifac_manager_rva[UIFAC_KINDS] = {0, 0x6cf1850u, 0x6cf1878u, 0x6cf17d8u};
static const char uifac_kind_letter[UIFAC_KINDS] = {'-', 'b', 'f', 't'};

#include "players/factions/ui_faction/claims.h"
#include "players/factions/ui_faction/state.h"
#include "players/factions/ui_faction/world.h"
#include "players/factions/ui_faction/view.h"
#include "players/factions/ui_faction/tokens.h"
#include "players/factions/ui_faction/capture.h"
#include "players/factions/ui_faction/wire.h"
#include "players/factions/ui_faction/run.h"
#include "players/factions/ui_faction/status.h"
#include "players/factions/ui_faction/arming.h"
#else
#include "players/factions/ui_faction/rust.h"
#endif
