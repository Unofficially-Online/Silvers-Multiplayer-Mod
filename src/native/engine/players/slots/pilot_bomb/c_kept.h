/* Pilot bomb, kept C part (C in both builds: pilot_bomb.h includes it at its place, the Rust build's rust.h
 * at its end): the pins, the vtable swap of U::BombLauncher slot 674 through pnat_swap8, the tick check, the
 * restore and arm (RESHAPE CORE-REQUESTS: pilot_bomb). */

static int pbomb_pins(void) {
    for (unsigned i = 0; i < PBOMB_PIN_COUNT; i++) {
        if (!hash_ok(X4P(pbomb_pins_list[i].rva), pbomb_pins_list[i].size, pbomb_pins_list[i].sha)) {
            pin_failed_rva = pbomb_pins_list[i].rva;
            return 0;
        }
    }
    if (pbomb_load(X4P(PBOMB_CONTROLLER_VTABLE) + 8u * PBOMB_SHOOT_SLOT) != X4P(PBOMB_SHOOT)) {
        pin_failed_rva = PBOMB_CONTROLLER_VTABLE;
        return 0;
    }
    return 1;
}
static void pbomb_uninstall(void) {
    if (!pbomb_installed) {
        return;
    }
    if (pnat_swap8(pbomb_entry(), (void *)pbomb_move, (void *)(X4P(PBOMB_MOVE)), 1)) {
        pbomb_installed = 0;
    } else {
        pbomb_why = "restore";
    }
}
/* Every gate tick (core/gate.c, stop 258): our vtable slot, the scopes left. */
static int pbomb_check(void) {
    if (!pbomb_installed) {
        return 1;
    }
    if (pbomb_load((const unsigned char *)pbomb_entry()) != (unsigned char *)(void *)pbomb_move) {
        if (!strcmp(pbomb_check_why, "-")) {
            pbomb_check_why = "slot_lost";
        }
        return 0;
    }
    return strcmp(pbomb_check_why, "-") == 0;
}
/* gate.pilot_bomb(): in a session, on the UI thread, with the stock piloting armed; 1 armed (a rerun after a
 * UI reload too). */
static int pbomb_arm(void) {
    if (pbomb_installed) {
        return 1;
    }
    if (!stats.active || GetCurrentThreadId() != ui_thread) {
        pbomb_why = "late";
        return 0;
    }
    if (!pnat_armed || pnat_mode != PNAT_MODE_STOCK) {
        pbomb_why = "stock";
        return 0;
    }
    if (!pbomb_pins()) {
        pbomb_why = "pins";
        return 0;
    }
    pbomb_original = (pbomb_move_fn)(void *)(X4P(PBOMB_MOVE));
    if (!pnat_swap8(pbomb_entry(), (void *)(X4P(PBOMB_MOVE)), (void *)pbomb_move, 1)) {
        pbomb_why = "slot";
        return 0;
    }
    pbomb_installed = 1;
    pbomb_armed = 1;
    pbomb_why = "armed";
    return 1;
}
