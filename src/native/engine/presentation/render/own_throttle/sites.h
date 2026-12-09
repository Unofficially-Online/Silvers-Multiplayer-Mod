/* Own throttle, part: the hook's state (c_shared.h), the counters of the status row and the pins (the X4
 * facts it reads and the pin table are in types.h). */

#include "presentation/render/own_throttle/c_shared.h"
static double othr_now_override; /* tests */
/* the game time one admitted tick advances, from othr_now in the probe's frame */
static double othr_dt, othr_last_now;
/* Counters of the status row: UI thread. */
static uint64_t othr_calls, othr_adjusted, othr_outside, othr_stale, othr_frames, othr_partial,
        othr_abstains[OTHR_ABSTAINS], othr_confirmed[OTHR_CHANNELS], othr_refused[OTHR_CHANNELS],
        othr_unseen[OTHR_CHANNELS], othr_motion_paths, othr_motion_refused, othr_rows_written;
/* The last call's answer, for the row. */
static othr_answer othr_last;

/* ---- Pins ---- */

static int othr_pins_checked; /* 0 unchecked, 1 verified, -1 refused */
/* 1 when every pinned function is X4's; checked once. */
static int othr_pins(void) {
    if (!othr_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < OTHR_PINS; i++) {
            ok = hash_ok(X4P(othr_pin_table[i].rva), othr_pin_table[i].size, othr_pin_table[i].sha);
        }
        othr_pins_checked = ok ? 1 : -1;
    }
    return othr_pins_checked == 1;
}
