#include "presentation/render/render_display/c_shared.h"

static int rdisp_pins(void) {
    if (!rdisp_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < sizeof(rdisp_pin_table) / sizeof(*rdisp_pin_table); i++) {
            ok = hash_ok(X4P(rdisp_pin_table[i].rva), rdisp_pin_table[i].size, rdisp_pin_table[i].sha);
        }
        rdisp_pins_checked = ok ? 1 : -1;
    }
    return rdisp_pins_checked == 1;
}
static int rdisp_fail(const char *why) {
    if (!strcmp(rdisp_why, "-")) {
        rdisp_why = why;
    }
    rdisp_stage = "failed";
    InterlockedIncrement64(&rdisp_failures);
    return 0;
}
