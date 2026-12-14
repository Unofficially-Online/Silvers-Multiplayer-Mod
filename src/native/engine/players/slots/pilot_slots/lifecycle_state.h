/* Pilot slots, part: the stop's state (C in both builds: the tests read it by name). The seats' end, the
 * caller table, the checks, the pass and the replay, arming and the stop: status.h (C twin, C build only;
 * Rust: lifecycle.rs). */

/* The most frames a stop found off the frame thread waits for the frame thread to release the seats. */
#define PSLOT_STOP_WAIT 120u
static unsigned pslot_stop_waits;
