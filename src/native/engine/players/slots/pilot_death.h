/* Pilot death: a slot ship's death, a spacesuit and a respawn, instead of the end of the session.
 * X4 gives its one player the eject, the events, the notices and the game over. Here every slot's death,
 * airlock exit and way home run alike on every PC; X4's player-only paths reach the player they belong to.
 * Turn on: native_gate_pilot_death, _pilot_death_suit = true, _pilot_respawn = 300 ticks (session defaults).
 * Limits: no hot join while a slot is out in its suit; the suit cannot die and needs no oxygen.
 * History: docs/native/history/pilot_death.md */

/* How it works.
 * The pass runs first in every admitted step. A slot whose ship is dying is dead on every PC in the same
 * tick: its records are consumed and ignored, its seat ends, MD builds slot 2..N a spacesuit and, after the
 * delay, a new ship. A ship lost while its slot is off the seat is an asset's loss, not a death. X4's code
 * that serves only its own player is answered through stubs on the slots' near page: the game over, the
 * suited entry, the fade, the seat's menu, MD's events and notices, the ship computer, the autopilot bar. */

/* Entry points (callers by module; "probe" = the gate.* methods in pilot_death_lua.h, on the UI thread).
 *   pdeath_arm(delay, suit)         probe gate.pilot_death: before the first tick, after gate.pilot_stock
 *   pdeath_pass(tick, controller)   pilot_native, stock mode: first in every admitted pass
 *   pdeath_restore()                pilot_native at the stop: every site back, in reverse order
 *   pdeath_take_events()            probe gate.pilot_death_frame: the events since the last call
 *   pdeath_ship, pdeath_suit_ship   probe gate.pilot_death_ship / _suit: MD's answers
 *   pdeath_status(out, size)        probe PILOT_DEATH_STATUS; pilot_stock's status row
 *   pdeath_cause_note               determinism/random/death.h: X4's KillEvent of a ship
 *   pdeath_cause_of                 probe gate.pilot_death_cause: the chat's death lines
 *   pdeath_note(event)              pilot_stock: every replayed slot 1 record
 *   pveh_allow                      ui_compslot: an airlock or control action applied for slot 1
 *   pveh_adopt_ok, pveh_adopt       the walking pass (pilot_foot, pilot_native)
 *   pvehk_ask, _home, _range        probe gate.pilot_death_out / _home / _range; ui_compslot's airlock
 *   pvehk_home_key(k, id)           pilot_stock, pilot_teleport, ui_replay: an action key or dock request
 *   pvehk_seat_as, _control, ...    pilot_teleport, pilot_foot_slots, pilot_foot_body, pilot_start
 *   psuit_wares, psuit_ammo         probe gate.pilot_suit_wares; pilot_bomb
 *   pvehk_forward(k, event, now)    faction_notices, pilot_attack, pilot_travel, ui_replay: in slot k's scope
 *   pvehk_deliver_enter, ...        event_order: X4's due delivery (set at the guard's install)
 *   pvehk_forward_arm, ...          pilot_death_lua.h: gate.shared_listeners, _chains, _kinds and
 *                                   gate.autopilot_handover, before the first tick
 *   pvehk_computer_arm()            probe gate.computer_forward: before the first tick
 *   psnd_installed, psnd_check      core/gate.c: every gate tick (stop 221)
 *   pvehk_now_overlaps, ...         core/gate.c fp_patch_view: other modules' pins over PostEvent
 *   pvehk_computer_slot_by_id       mission_owners (also pvehk_kinds_status, pvehk_forward_from)
 *   conv_running, conv_cancel       md_presentation
 * Called by X4 through stubs on the slots' near page, mostly on its UI thread: pdeath_game_over, pvehk_enter,
 * pvehk_fade, pvehk_menu, pvehk_zone, pvehk_due_lookup, pvehk_did_post, pvehk_did_ctor, pvehk_scan,
 * pvehk_scan_post, pvehk_computer_note, pvehk_computer_post, pvehk_hazard_click, pvehk_bar_show,
 * pvehk_bar_hide, pvehk_hold_release, pvehk_hold_stop, pvehk_place_post, pvehk_now_queue; and
 * pvehk_objcond_check through a vtable slot. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_death          default true; needs native_gate_pilot_stock and X4's emergency eject
 *   native_gate_pilot_respawn        default 300: ticks from a death to the new ship; unset, none
 *   native_gate_pilot_death_suit     default true: slot 2..N's own suit; needs _pilot_present, _ship_state
 *   native_gate_shared_listeners     default true: scripts nobody owns hear every player
 *   native_gate_shared_chains        default true: what such an event starts is that player's
 *   native_gate_shared_kinds         default true: X4's immediate posts on a slot's player; event.object
 *   native_gate_computer_forward     default true: a slot's ship computer; the autopilot bar and hold
 *   native_gate_autopilot_handover   default true: an autopilot's stop hands the flight over
 * Stop reasons: PDEATH_STOP_REASON 163 (whys player_killed, guard_lost and the pass's); PSND_STOP_REASON 221
 * (players/slots/pilot_present.h; this module's why computer_site_lost). */

/* Parts, in include order (each needs only the ones above it), in players/slots/pilot_death/:
 *   pins.h              X4's code it relies on (pins); the failure and the event text
 *   cause.h             how a slot's ship died, for the chat's death lines
 *   suit_entry.h        X4's entry of a suited player into a ship; X4's entry check
 *   fade.h              the screen fade of a suit exit and a ship entry
 *   menu.h              the menu X4 opens when it seats a player; a running conversation
 *   zone.h              a flying slot's reference frame while X4's player has no flight control
 *   md_events.h         MD's events about a slot's player: their pins, the deferred post
 *   shared_listeners.h  scripts nobody owns hear every player; the chains
 *   deliver.h           X4's due events of a slot's player inside its scope; due events nobody hears
 *   seat_events.h       the events of a slot's seat change, posted on its player
 *   notices.h           what a slot's ship did: X4's six notices for its own player
 *   scan.h              a slot's player's scan and unlock, inside its scope, and its posts
 *   autopilot_bar.h     the autopilot's bar and hold, this client's player's only; the hand-over
 *   computer.h          a slot's ship computer's signals; the player sound tick check
 *   place.h             a slot's player's sector, zone and cluster changes
 *   kinds.h             what X4 posts at once on a slot's player; event.object
 *   guard.h             the game over guard; the install and restore of every site
 *   dying.h             a slot's death or loss, its suit after a death, its new ship
 *   vehicle1.h          slot 1's vehicle changes that are no death
 *   suit_kit.h          what X4's eject gives a suit: weapon groups, wares, bombs
 *   suit_launch.h       the suit's start as X4's eject gives it; the suit watch
 *   airlock.h           slots 2..N through the airlock into a suit, and X4's way back
 *   pass.h              the pass of every admitted step, the arming, the probe's calls
 *   status.h            the PILOT_DEATH_STATUS row's fields */

/* ---- Shared by the parts ---- */

#define PDEATH_STOP_REASON 163u
#define PDEATH_LIFECYCLE 0xd3u /* Component+0xd3: 1 dying, 2 dead (KillRecursive) */
#define PDEATH_SEAT_LAG 15u /* past the identity's FOLD_LAG (10): the MD answer is back by then */
#define PDEATH_GAME_OVER 0x5c3660u
#define PDEATH_GAME_OVER_CALL 0x70498au /* in U::Player::vfunc9 */
#define PDEATH_STUB 0x80u /* on the slots' near page, after the presentation's */
#define PDEATH_PLAYER_KILLED_SLOT 9u
#define PDEATH_SUIT_LAG 5u /* the MD answer came in MD's own frame in the respawn runs */
#define PDEATH_KILL_SLOT (0x1548u / 8u) /* component vtable: Kill */
#define PDEATH_KILL_REMOVED 13u /* what vfunc76 kills the player's old suit with */
enum {
    PDEATH_ALIVE,
    PDEATH_DEAD,
    PDEATH_CREATING
};
/* One slot's death state: written by the pass, and by the probe's calls for suit, ship and range (both on
 * X4's UI thread). */
typedef struct {
    unsigned state, deaths, respawns;
    uint64_t dead_tick, create_tick, seat_tick, ship, suit_tick, suit;
    int in_suit;
    int lost;
    unsigned losses; /* the ship went while the slot was off its seat (an asset's loss, not a death) */
    unsigned out; /* through the airlock: 1 leaving (the suit asked for), 2 in its suit */
    uint64_t home; /* ...the ship it left */
    unsigned ask, ranged; /* ask: unused since X4's dock handlers run; ranged: range holds a distance */
    double range; /* in its suit: the probe's distance to the home ship */
    uint64_t dock_tick; /* in its suit: its last dock key or dock request, given to X4's handler */
    unsigned arrive;
    unsigned char *arrive_room; /* in its suit: X4 asked to put its player into a ship (this room, or none) */
} pdeath_slot;
/* From players/on_foot/: pilot_foot_body.h, pilot_foot_slots.h. */
static int pfbody_release_slot(unsigned k); /* slot k's body off its room */
static void pfslot_lose(unsigned k); /* slot k's walk ends without its ship */
static int pfslot_ship_docked(unsigned char *ship); /* docked, or stored in a container */
static int pfslot_armed;
static pdeath_slot pdeath_slots[PILOT_SLOTS];
static unsigned pdeath_delay; /* the respawn's delay in ticks; 0 none */
static int pdeath_suit; /* native_gate_pilot_death_suit */
static int pdeath_pins_checked, pdeath_guard_installed; /* pins: 1 held, -1 failed */
static unsigned char pdeath_guard_patched[5];
static const char *pdeath_stage = "off";
static const char *pdeath_why = "-";
static char pdeath_events[1024]; /* the events since the last gate.pilot_death_frame */
static size_t pdeath_event_length;
static volatile LONG64 pdeath_game_overs;
/* How seats ended: the ship whole, or the kill already through. */
static unsigned pdeath_released, pdeath_retired;

#include "players/slots/pilot_death/pins.h"
#include "players/slots/pilot_death/cause.h"
#include "players/slots/pilot_death/suit_entry.h"
#include "players/slots/pilot_death/fade.h"
#include "players/slots/pilot_death/menu.h"
#include "players/slots/pilot_death/zone.h"
#include "players/slots/pilot_death/md_events.h"
#include "players/slots/pilot_death/shared_listeners.h"
#include "players/slots/pilot_death/deliver.h"
#include "players/slots/pilot_death/seat_events.h"
#include "players/slots/pilot_death/notices.h"
#include "players/slots/pilot_death/scan.h"
#include "players/slots/pilot_death/autopilot_bar.h"
#include "players/slots/pilot_death/computer.h"
#include "players/slots/pilot_death/place.h"
#include "players/slots/pilot_death/kinds.h"
#include "players/slots/pilot_death/guard.h"
#include "players/slots/pilot_death/dying.h"
#include "players/slots/pilot_death/vehicle1.h"
#include "players/slots/pilot_death/suit_kit.h"
#include "players/slots/pilot_death/suit_launch.h"
#include "players/slots/pilot_death/airlock.h"
#include "players/slots/pilot_death/pass.h"
#include "players/slots/pilot_death/status.h"
