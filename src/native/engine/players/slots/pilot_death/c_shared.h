/* Pilot death, part: the whole state of the umbrella, in the C build's order of definition (C in both builds:
 * pilot_join_modules, pilot_start, the view points' latch and board, the tests read pdeath_* by name; the
 * Rust parts reach it through their imports), and the walking parts' functions the kept parts call. */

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
