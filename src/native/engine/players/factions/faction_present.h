/* Faction present: in factions mode a player's own faction is "the player faction" in its own menus and HUD.
 * X4's UI asks for the faction named "player" and for g_PlayerFaction: player 1's on every PC.
 * Here client k's presentation scope swaps the two factions' names and places in X4's faction tree.
 * Also: shared map knowledge, own property's info, people, builds and discoveries for a player's faction.
 * Turn on: native_gate_faction_present and native_gate_faction_discover (both on by default).
 * Limits: native_gate_faction_discover is off in mixed Windows/Linux games (no Linux twin).
 * History: docs/native/history/faction_present.md */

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

/* ---- The faction tree ---- */

/* X4's faction table, its tree nodes and the faction objects inside them. */
#define FPRES_TABLE 0x6cf15f8u
#define FPRES_ANCHOR 0x10u
#define FPRES_BEGIN 0x20u /* anchor: the leftmost node */
#define FPRES_N_PARENT 0x0u
#define FPRES_N_LEFT 0x8u
#define FPRES_N_RIGHT 0x10u
#define FPRES_N_KEY 0x20u
#define FPRES_N_FACTION 0x30u
#define FPRES_F_HASH 0x8u
#define FPRES_F_ID 0x10u
#define FPRES_F_ID_SIZE 0x20u
#define FPRES_DEPTH 64u
typedef struct {
    uint32_t rva;
    uint8_t size;
    uint8_t bytes[9];
} fpres_pin;
/* The inlined lookup of GetNumAllFactionShips (table, anchor, root, key, left, right, the faction in the node) and the
 * id read of 0xafe073 (a short string's size test at +0x28, its text at +0x10). */
static const fpres_pin fpres_pin_table[] = {
        {0x198977u, 3, {0x48, 0x8b, 0x15}},
        {0x19897eu, 4, {0x48, 0x83, 0xc2, 0x10}},
        {0x198985u, 4, {0x48, 0x8b, 0x42, 0x08}},
        {0x198990u, 4, {0x4c, 0x39, 0x48, 0x20}},
        {0x198999u, 4, {0x48, 0x8b, 0x40, 0x08}},
        {0x19899fu, 4, {0x48, 0x8b, 0x40, 0x10}},
        {0x1989b9u, 4, {0x4c, 0x8d, 0x41, 0x30}},
        {0xafe073u, 9, {0x48, 0x83, 0x7a, 0x28, 0x10, 0x48, 0x8d, 0x42, 0x10}}};
#define FPRES_PINS (sizeof(fpres_pin_table) / sizeof(*fpres_pin_table))

/* ---- X4's "known to" entry ---- */

#define FPRES_KNOWN 0x4b73b0u /* (the set of an object or a space, a faction): known to it */
#define FPRES_KNOWN_SIZE 0x64u
#define FPRES_KNOWN_SHA "3ccec8825ab4042f6a2fe0df55d796be29d56682ae50973987440a0cab16eb55"
#define FPRES_KNOWN_YES 0x4b7411u /* its "mov al,1; ret", where the first test jumps */
/* on the slots' near page: free between the animation listeners' (to 0x553) and 0x900 */
#define FPRES_KNOWN_STUB 0x580u
#define FPRES_KNOWN_TRAMPOLINE 0x5e0u /* its first two instructions, the short jump as a near one; then on */
static const unsigned char fpres_known_head[6] = {0x80, 0x79, 0x72,
                                                  0x00, 0x75, 0x5b}; /* the test for all, its jump to yes */
static unsigned char fpres_known_patched[5];
static int fpres_known_installed;
static volatile LONG64 fpres_known_shared;
typedef unsigned char (*fpres_known_fn)(void *set, void *faction);
static fpres_known_fn fpres_known_test; /* tests: X4's function */

/* ---- X4's "info unlocked" entry ---- */

#define FPRES_INFO 0x643ef0u /* (the info manager, the kind, a component): unlocked for the player */
#define FPRES_INFO_SIZE 0xb5u
#define FPRES_INFO_SHA "65f0973c25788c0a6e9bbfb629e2e6847128993e318597862b06666528b54844"
#define FPRES_INFO_STUB 0x5a0u /* on the slots' near page, after the "known to" stub */
#define FPRES_INFO_TRAMPOLINE 0x5c0u /* the function's first two instructions, then on at +6 */
static const unsigned char fpres_info_head[6] = {0x40, 0x53, 0x48,
                                                 0x83, 0xec, 0x20}; /* push rbx; sub rsp,0x20 */
static unsigned char fpres_info_patched[5];
static int fpres_info_installed;
static volatile LONG64 fpres_info_own;
typedef unsigned char (*fpres_info_fn)(void *manager, int kind, unsigned char *component);
static fpres_info_fn fpres_info_test; /* tests: X4's function */
static void *(*fpres_owner_test)(void *component); /* tests: a component's owner */

/* ---- X4's character lookup entry ---- */

#define FPRES_CAST 0x98c5c0u /* the character definition for (tags, factions, ...) or NULL */
#define FPRES_CAST_SIZE 0x141u
#define FPRES_CAST_SHA "b54d1e77690836d58b93d9f3f3212037cee82180638521a981b855b3b8f2be2b"
#define FPRES_CAST_STUB 0x600u /* on the slots' near page, after the "known to" trampoline (to 0x5f8) */
#define FPRES_CAST_TRAMPOLINE 0x620u /* its first instruction, then on at +5 */
static const unsigned char fpres_cast_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x08}; /* mov [rsp+8],rbx */
static unsigned char fpres_cast_patched[5];
static int fpres_cast_installed;
static volatile LONG64 fpres_cast_player;
typedef void *(*fpres_cast_fn)(void *definitions, void *tags, void *a3, unsigned char *factions,
                               unsigned char flag, void *a6);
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
static void *volatile *(*fpres_cell_test)(void);
static void *(*fpres_slot_faction_test)(unsigned slot);

#include "players/factions/faction_present/answers.h"
#include "players/factions/faction_present/exchange.h"
#include "players/factions/faction_present/install.h"
#include "players/factions/faction_present/discover.h"
#include "players/factions/faction_present/arming.h"
