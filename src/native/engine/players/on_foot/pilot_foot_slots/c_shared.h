/* Pilot foot slots, part: its state that modules included before it read and write (pilot_native,
 * pilot_slots, pilot_death declare it). C in both builds; the Rust module reaches it through imports. */

static int pfslot_armed; /* armed: UI thread at arming; every neighbour reads it */
static const char *pfslot_why = "-"; /* the first failure's reason, "-" none */
