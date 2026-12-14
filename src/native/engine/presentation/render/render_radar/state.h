/* Render radar state and pins shared with the Rust implementation. */
#include "presentation/render/render_radar/c_shared.h"

/* Vtable slots (relocated pointers: compared with image + the target). */
static const struct {
    unsigned slot, target;
} rradar_slot_table[] = {{RRADAR_CONTROLLER_VT + 49u * 8u, 0xda1f50u},
                         {RRADAR_BEHAVIOR_VT + 13u * 8u, 0xdf9f10u},
                         {RRADAR_BEHAVIOR_VT + 24u * 8u, 0xdfa040u},
                         {RRADAR_HOLOMAP_VT + 674u * 8u, 0xe18f30u}};
static int rradar_pins(void) {
    if (!rradar_pins_checked) {
        int ok = image != NULL;
        for (unsigned i = 0; ok && i < sizeof(rradar_pin_table) / sizeof(*rradar_pin_table); i++) {
            ok = hash_ok(X4P(rradar_pin_table[i].rva), rradar_pin_table[i].size, rradar_pin_table[i].sha);
        }
        for (unsigned i = 0; ok && i < sizeof(rradar_slot_table) / sizeof(*rradar_slot_table); i++) {
            unsigned char *at = NULL;
            ok = sample_read(X4P(rradar_slot_table[i].slot), &at, 8) &&
                 at == X4P(rradar_slot_table[i].target);
        }
        rradar_pins_checked = ok ? 1 : -1;
    }
    return rradar_pins_checked == 1;
}
static int rradar_fail(const char *why) {
    if (!strcmp(rradar_why, "-")) {
        rradar_why = why;
    }
    rradar_stage = "failed";
    InterlockedIncrement64(&rradar_failures);
    return 0;
}
/* An object's vtable as an image offset (0 when it is not in the image). */
static uint32_t rradar_vt(const unsigned char *object) {
    uintptr_t vt = 0;
    if (!object || !image || !sample_read(object, &vt, 8) || vt < (uintptr_t)image ||
        X4R(vt) >= RRADAR_IMAGE_SIZE) {
        return 0;
    }
    return (uint32_t)(X4R(vt));
}
