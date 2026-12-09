/* Faction present: in factions mode a player's own faction is "the player faction" in its own menus and HUD.
 * X4's UI asks for the faction named "player" and for g_PlayerFaction: player 1's on every PC.
 * Here client k's presentation scope swaps the two factions' names and places in X4's faction tree.
 * Also: shared map knowledge, own property's info, people, builds and discoveries for a player's faction.
 * Turn on: native_gate_faction_present and native_gate_faction_discover (both on by default).
 * Limits: native_gate_faction_discover is off in mixed Windows/Linux games (no Linux twin).
 * History: docs/native/history/faction_present.md */

#ifndef X4MP_RUST_FACTION_PRESENT /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Entering client k's presentation scope, the player faction's node and slot k's faction's node change
 * places and keys in X4's faction tree, and the factions their hash and id; leaving, the same exchange puts
 * every byte back. Three X4 functions get entries through the slots' near page: "known to" (a slot's own
 * faction knows what the player faction knows), "info unlocked" (a player's own property is) and the
 * character lookup (a player's faction draws the player faction's people). A ship of a player's own faction
 * makes its zone, sector and cluster known to that faction when it moves. */

/* Entry points (Lua methods in players/factions/faction_present/faction_present_lua.h; other callers named).
 *   fpres_arm()                       gate.faction_present(1): the probe, at arming; asserts
 *   fpres_discover_on = 1             gate.faction_discover(1): after faction_present armed
 *   fpres_restore()                   players/input/pilot_native.h: the restore at the session's end
 *   fpres_enter(slot), fpres_leave()  players/slots/pilot_present.h: last in pres_enter, first in pres_leave
 *   fpres_sim_enter(c), fpres_sim_leave()
 *                                     presentation/ui/replay/ui_lazy.h: around the simulation's build update
 *   fpres_pool_faction(faction)       players/factions/company_accounts.h: is it a player's own faction
 *   fpres_discover(object)            view points' view_after_connect, after a view point's ship re-parents
 *   fpres_status(out, capacity)       gate.faction_present_status(): the FACTION_PRESENT row
 *   fpres_known_to, fpres_info, fpres_cast
 *                                     called by X4: the three function entries, through the near page
 * fpres_open and fpres_canonical are read by gate.faction_present_open(), research_owner.h, ui_faction.h and
 * presentation/ui/menus/player_settings.h. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_faction_present     on by default; needs native_gate_pilot_stock_slots and
 *                                   native_gate_pilot_present
 *   native_gate_faction_discover    on by default; needs native_gate_faction_present; off in mixed games
 *   Stop reason: none of its own; the probe asserts on a refused arming, which stops the session.
 *   Status: fpres_status, one row: swaps, refused, changed and broken count the exchange; known, info, sim,
 *   cast and discovered count the answers of each part; why says the last refusal. */

/* Parts, in include order (each needs only the ones above it):
 *   players/factions/faction_present/answers.h   the entries' answers: knowledge, info, builds, people
 *   players/factions/faction_present/exchange.h  the faction tree exchange at a scope's entry and exit
 *   players/factions/faction_present/install.h   pins and the three entries' installs
 *   players/factions/faction_present/discover.h  discoveries of a player's own ships
 *   players/factions/faction_present/arming.h    arming, restore and the status row */

#include "players/factions/faction_present/types.h"
#include "players/factions/faction_present/c_shared.h" /* the pins' table, the heads (tests read them) */

/* ---- X4's "known to" entry ---- */

static unsigned char fpres_known_patched[5];
static int fpres_known_installed;
static volatile LONG64 fpres_known_shared;
static fpres_known_fn fpres_known_test; /* tests: X4's function */

/* ---- X4's "info unlocked" entry ---- */

static unsigned char fpres_info_patched[5];
static int fpres_info_installed;
static volatile LONG64 fpres_info_own;
static fpres_info_fn fpres_info_test; /* tests: X4's function */
static void *(*fpres_owner_test)(void *component); /* tests: a component's owner */

/* ---- X4's character lookup entry ---- */

static unsigned char fpres_cast_patched[5];
static int fpres_cast_installed;
static volatile LONG64 fpres_cast_player;
static fpres_cast_fn fpres_cast_test; /* tests: X4's function */

/* ---- State (frame thread; the counters are interlocked) ---- */

/* The exchange: armed, and while a scope holds it, the slot's own faction, the tree's anchor, the cell of
 * g_PlayerFaction. fpres_open and fpres_canonical are declared in players/slots/pilot_present.h. */
static int fpres_armed;
static unsigned char *fpres_own, *fpres_anchor_open;
static void *volatile *fpres_cell_open;
static const char *fpres_why = "-";
static volatile LONG64 fpres_swaps, fpres_refused, fpres_changed, fpres_broken, fpres_sim_scopes;
static unsigned fpres_slot_last;
/* Test hooks: the tree's anchor, g_PlayerFaction's cell, a slot's faction. */
static unsigned char *(*fpres_anchor_test)(void);
static void *(*fpres_slot_faction_test)(unsigned slot);

#include "players/factions/faction_present/answers.h"
#include "players/factions/faction_present/exchange.h"
#include "players/factions/faction_present/install.h"
#include "players/factions/faction_present/discover.h"
#include "players/factions/faction_present/arming.h"
#else
#include "players/factions/faction_present/rust.h"
#endif
