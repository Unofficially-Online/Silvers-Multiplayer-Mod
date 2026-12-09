/* Pilot foot slots, part kept in C while the module is Rust (rust.h includes it): the pins' checks (X4EXPECT
 * and the build-aware hash of a copy have no Rust form yet: CORE-REQUESTS.md) and the two entry points that
 * take a pslot_slot (their Rust bodies take the slot's player). */

static int rc_read_original(unsigned rva, unsigned char *copy,
                            unsigned size); /* determinism/attention/region_camera.h: its patches as X4's */
#include "players/on_foot/pilot_foot_slots/pins.h"
#include "players/on_foot/pilot_foot_slots/chair_pins.h"
#include "players/on_foot/pilot_foot_slots/pins_check.h"
#include "players/on_foot/pilot_foot_slots/chair_pins_check.h"

/* The seat's connection and record of slot s's control position (pilot_eye asks too). */
static unsigned char *pfslot_seat_lookup(pslot_slot *s, pfslot_pair out) {
    return pfslot_seat_lookup_player(s->player, out);
}
/* The stand-up's base pose from slot s's own seat (tests call it). */
__attribute__((unused)) static void pfslot_seed(pslot_slot *s, unsigned char *fpc) {
    pfslot_seed_player(s->player, pslot_at(s), fpc);
}
