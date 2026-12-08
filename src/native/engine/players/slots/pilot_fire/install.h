/* Pilot fire, part: the pins, the restore at the stop, the tick check, and arming. */

/* ---- Pins ---- */

static int pfire_pins(void) {
    if (!pfire_pins_checked) {
        pfire_pins_checked = 1;
        for (unsigned i = 0; i < sizeof(pfire_pins_list) / sizeof(*pfire_pins_list); i++) {
            if (!hash_ok(X4P(pfire_pins_list[i].rva), pfire_pins_list[i].size, pfire_pins_list[i].sha)) {
                pfire_pins_checked = -1;
            }
        }
        for (unsigned i = 0; i < sizeof(pfire_vtable_slots) / sizeof(*pfire_vtable_slots); i++) {
            uintptr_t entry = 0;
            if (!read_local(X4P(PFIRE_MINDLESS_VTABLE) + pfire_vtable_slots[i].slot, &entry, 8) ||
                entry != (uintptr_t)(X4P(pfire_vtable_slots[i].target))) {
                pfire_pins_checked = -1;
            }
        }
        for (unsigned i = 0; i < sizeof(pfire_player_slots) / sizeof(*pfire_player_slots); i++) {
            uintptr_t entry = 0;
            if (!read_local(X4P(pfire_player_slots[i].vtable) + pfire_player_slots[i].slot, &entry, 8) ||
                entry != (uintptr_t)(X4P(pfire_player_slots[i].target))) {
                pfire_pins_checked = -1;
            }
        }
    }
    return pfire_pins_checked == 1;
}

/* ---- The stop and the tick check ---- */

static void pfire_restore(void) {
    if (!pfire_armed || pfire_released) {
        return;
    }
    for (unsigned i = 0; i < pilot_slot_count; i++) {
        for (unsigned g = 0; pfire_slots[i].leased && g < pfire_slots[i].count; g++) {
            pfire_gun *gun = &pfire_slots[i].guns[g];
            unsigned char *controller = NULL;
            if (!gun->flag || gun->foreign || pfire_find(gun->runtime) != gun->object ||
                !read_local(gun->object + PFIRE_CONTROLLER, &controller, 8) ||
                controller != gun->controller || !pfire_is(controller, PFIRE_MINDLESS_VTABLE)) {
                continue; /* only triggers that are still ours */
            }
            if (pfire_write_byte(controller + PFIRE_FLAG, 0)) {
                gun->flag = 0;
                ++pfire_cleared;
            }
        }
    }
    pfire_released = 1;
}
static int pfire_check(void) {
    return !pfire_armed || !InterlockedCompareExchange64(&pfire_failures, 0, 0);
}

/* ---- Arming ---- */

static int patk_arm(void);
static int patk_status(char *, size_t); /* players/slots/pilot_attack.h: slot k's shots are its player's */
static int pfire_arm(int mode) {
    if (pfire_armed) {
        return mode == pfire_mode && stats.active;
    }
    if ((mode != PFIRE_RECORD && mode != PFIRE_SCRIPT) || !pilot_armed || !stats.active || stats.issued ||
        GetCurrentThreadId() != ui_thread || !world_identity_installed || !pfire_pins()) {
        pfire_stage = "refused";
        return 0;
    }
    if (!patk_arm()) {
        pfire_stage = "attacks";
        return 0;
    }
    memset(pfire_slots, 0, sizeof(pfire_slots));
    memset(pfire_missiles, 0, sizeof(pfire_missiles));
    pfire_mode = mode;
    pfire_armed = 1;
    pfire_released = 0;
    pfire_stage = "armed";
    return 1;
}
