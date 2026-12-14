/* Player settings: in factions mode each player keeps its own paint, clothing, logo, wares and waits.
 * X4 keeps these settings on its one player object, so every player shared player 1's. Here a side table
 * holds each slot's values; X4's three readers answer per owner faction, and menus show the slot's own.
 * Coop and slot 1: nothing changes. Part of the UI replay's faction family (ui_faction.h).
 * Turn on: native_gate_player_settings_per_slot (on in every session; needs the faction family).
 * Limits: the global loadout quantity and quality stay X4's own and are never exchanged.
 * History: docs/native/history/player_settings.md */

#ifndef X4MP_RUST_PLAYER_SETTINGS /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Slot k's values live in pss_slots, filled once from X4's player when the slot's faction is first known.
 * Three X4 readers (paint theme, clothing theme, ware illegal) are hooked at their entries and answer
 * slot k's values for slot k's faction. For the length of a scope (an apply, client k's view, client k's
 * presentation) X4's player's fields hold slot k's values, so X4's own setters and getters work on them.
 * Every byte is back at the scope's end. Four getters by faction ID read "player" as this client's slot
 * faction in its menus. */

/* Entry points (callers by path; the Lua surface is
 * presentation/ui/menus/player_settings/player_settings_lua.h).
 *   pss_pins(), pss_arm()               gate.player_settings_pins() and gate.player_settings(), at arming
 *   pss_pass(tick)                      players/factions/ui_faction.h, the faction family's pass every tick
 *   pss_restore()                       presentation/ui/replay/ui_replay.h, at the replay's restore
 *   pss_apply_enter(), pss_apply_leave()  ui_faction.h, around a replayed entity setter of slot k
 *   pss_view_enter(), pss_view_leave()  ui_faction.h, around client k's player information view
 *   pss_present_hook(enter)             players/slots/pilot_present.h through pres_settings_hook, each scope
 *   pss_frame_text(), pss_entity_own()  ui_faction.h, the ;P and ;w parts of its UIFAC_1 receipt
 *   pss_slot_ready(), pss_armed, pss_why  read by ui_faction.h
 *   pss_state_text(), pss_status(), pss_themes_of(), pss_own_id
 *                                       the Lua surface
 *   pss_paint_for, pss_clothing_for, pss_illegal_to  called by X4 through entry stubs, any thread
 *   pss_faction_arg                     called by X4 through the four getters' entry stubs, UI thread */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_player_settings_per_slot   default on; needs the faction family of native_gate_ui_replay
 * A failed pass stops the replay as the faction family does: UIREP_STOP_REASON, why player_settings_*. */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/ui/menus/player_settings/types.h    X4's addresses and offsets, sizes, indices, types
 *   presentation/ui/menus/player_settings/sites.h    a slot's fields, the getters, entries, pins; the state
 *   presentation/ui/menus/player_settings/world.h    the world, read only: the player, slots, fields, strings
 *   presentation/ui/menus/player_settings/readers.h  X4's three readers and the getters' argument, in C
 *   presentation/ui/menus/player_settings/stubs.h    the entry stubs on a near page; install and check
 *   presentation/ui/menus/player_settings/scopes.h   the swap of the canonical player's fields, the scopes
 *   presentation/ui/menus/player_settings/tables.h   the slots' factions and tables; receipt, state, status
 *   presentation/ui/menus/player_settings/arming.h   pins, arming, the pass, the stop */

#include "presentation/ui/menus/player_settings/types.h"
#include "presentation/ui/menus/player_settings/sites.h"
#include "presentation/ui/menus/player_settings/world.h"
#include "presentation/ui/menus/player_settings/readers.h"
#include "presentation/ui/menus/player_settings/stubs.h"
#include "presentation/ui/menus/player_settings/scopes.h"
#include "presentation/ui/menus/player_settings/tables.h"
#include "presentation/ui/menus/player_settings/arming.h"
#else
#include "presentation/ui/menus/player_settings/rust.h"
#endif
