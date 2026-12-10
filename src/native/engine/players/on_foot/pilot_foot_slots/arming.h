/* Pilot foot slots, part: pins and arming. */

/* ---- Pins and arming ---- */

#include "players/on_foot/pilot_foot_slots/pins_check.h" /* C only; Rust: pins_verify.rs */
static void pfslot_use_image(void) {
    pfslot_fn.may_stand = (unsigned char (*)(void *))(X4P(PFSLOT_MAY_STAND));
    pfslot_fn.make_fpc = (void (*)(void *))(X4P(PFSLOT_FPC_MAKE));
    pfslot_fn.update = (void (*)(void *))(X4P(PFSLOT_FPC_UPDATE));
    pfslot_fn.pose = (void (*)(void *, float *, double, unsigned char))(X4P(PFSLOT_FPC_POSE));
    pfslot_fn.place = (void (*)(void *, void *, unsigned char))(X4P(PFSLOT_PLACE));
    pfslot_fn.conn_type = (int (*)(int))(X4P(PFSLOT_CONN_TYPE));
    pfslot_fn.ship_conn = (unsigned char (*)(void *, void *, int))(X4P(PFSLOT_SHIP_CONN));
    pfslot_fn.dock_conn = (unsigned char (*)(void *, void *, int))(X4P(PFSLOT_DOCK_CONN));
    pfslot_fn.place_tagged = (void (*)(void *, void *, void *, unsigned char))(X4P(PFSLOT_PLACE_TAGGED));
    pfslot_fn.ship_record = (void *(*)(void *, int))(X4P(PFSLOT_SHIP_RECORD));
    pfslot_fn.dock_record = (void *(*)(void *, int))(X4P(PFSLOT_DOCK_RECORD));
    pfslot_fn.tag_has = (unsigned char (*)(void *, const int *))(X4P(PFSLOT_TAG_HAS));
    pfslot_fn.seat_pose = (unsigned char (*)(void *, float *, void *, const int *))(X4P(PFSLOT_SEAT_POSE));
}
/* After gate.pilot_foot (and the stock slots), before the first tick; identical rerun 1. */
static int pfslot_arm_using(void) {
    if (pfslot_armed) {
        return 1;
    }
    if (!pfoot_armed) {
        return pstk_arm_refuse("foot_slots_without_foot");
    }
    if (!pslot_armed || !(pslot_mask & ~1u)) {
        return pstk_arm_refuse("foot_slots_without_slots");
    }
    if (!pfslot_fn.may_stand || !pfslot_fn.make_fpc || !pfslot_fn.update || !pfslot_fn.pose ||
        !pfslot_fn.place || !pfslot_fn.conn_type || !pfslot_fn.ship_conn || !pfslot_fn.dock_conn ||
        !pfslot_fn.place_tagged || !pfslot_fn.ship_record || !pfslot_fn.dock_record || !pfslot_fn.tag_has) {
        return pstk_arm_refuse("foot_slots_functions");
    }
    memset(pfslots, 0, sizeof(pfslots));
    pfslot_dying_skips = 0;
    pfslot_seeded = pfslot_unseeded = pfslot_settled = 0;
    pfslot_walk_keys = pfslot_seat_clicks = 0;
    pfslot_failed = 0;
    pfslot_hook_installed = 0;
    pfslot_update_tick = 0;
    pfslot_stage = "armed";
    pfslot_why = "-";
    pfslot_armed = 1;
    return 1;
}
static int pfslot_arm(void) {
    if (!pfslot_armed) {
        if (stats.issued) {
            return pstk_arm_refuse("foot_slots_after_first_tick");
        }
        if (GetCurrentThreadId() != ui_thread) {
            return pstk_arm_refuse("thread");
        }
        if (!pfslot_pins()) {
            snprintf(pstk_arm_why, sizeof(pstk_arm_why), "pins_foot_slots:%x", pin_failed_rva);
            return 0;
        }
        pfslot_use_image();
    }
    return pfslot_arm_using();
}
