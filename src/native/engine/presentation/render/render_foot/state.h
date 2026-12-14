/* Render foot state and pins shared with the Rust implementation. */
#include "presentation/render/render_foot/c_shared.h"

static int rfoot_pins(void) {
    if (!rfoot_pins_checked) {
        int ok = image != NULL;
        for (unsigned i = 0; ok && i < sizeof(rfoot_pin_table) / sizeof(*rfoot_pin_table); i++) {
            ok = hash_ok(X4P(rfoot_pin_table[i].rva), rfoot_pin_table[i].size, rfoot_pin_table[i].sha);
        }
        rfoot_pins_checked = ok ? 1 : -1;
    }
    return rfoot_pins_checked == 1;
}
static int rfoot_fail(const char *why) {
    if (!strcmp(rfoot_why, "-")) {
        rfoot_why = why;
    }
    rfoot_stage = "failed";
    InterlockedIncrement64(&rfoot_failures);
    return 0;
}
static unsigned rfoot_own(void) {
    return pstk_capture_slot ? pstk_capture_slot : 1u;
}
/* The mode in effect at this tick ('cycle': observe, move, follow in turn). */
static int rfoot_mode_now(void) {
    if (rfoot_mode != RFOOT_CYCLE) {
        return rfoot_mode;
    }
    static const int order[3] = {RFOOT_OBSERVE, RFOOT_MOVE, RFOOT_FOLLOW};
    return order[(stats.issued / RFOOT_CYCLE_TICKS) % 3u];
}
