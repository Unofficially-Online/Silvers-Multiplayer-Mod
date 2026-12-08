/* Pilot aim, part: arming (X4's code checked, the vtable entries in), the entries out, the stop. */

/* ---- X4's code ---- */

/* Every pin once per session, with pilot_fire's pins and stock piloting's transform: 1 when all hold. */
static int paim_pins(void) {
    if (!paim_pins_checked) {
        paim_pins_checked = 1;
        for (unsigned i = 0; i < sizeof(paim_pins_list) / sizeof(*paim_pins_list); i++) {
            if (!hash_ok(X4P(paim_pins_list[i].rva), paim_pins_list[i].size, paim_pins_list[i].sha)) {
                paim_pins_checked = -1;
            }
        }
        if (!pfire_pins() || !pstk_fn.transform) {
            paim_pins_checked = -1;
        }
    }
    return paim_pins_checked > 0;
}

/* ---- The vtable entries ---- */

/* Entry i's place in its vtable. */
static void **paim_entry(unsigned i) {
    return (void **)(X4B(pnat_base, paim_entries[i].vtable) + paim_entries[i].slot);
}
/* X4's functions back in every entry we hold. */
static void paim_uninstall(void) {
    for (unsigned i = 0; i < PAIM_ENTRIES; i++) {
        if (paim_entry_installed[i] &&
            pnat_swap8(paim_entry(i), paim_entries[i].ours, (void *)(X4P(paim_entries[i].target)), 1)) {
            paim_entry_installed[i] = 0;
        }
    }
}

/* ---- Arming and the stop ---- */

/* gate.pilot_aim(1[, assist]) on the UI thread, after pilot_fire 'record': 1 armed, else 0 and paim_why. */
static int paim_arm(int assist) {
    if (paim_armed) {
        return (assist != 0) == paim_assist_on;
    }
    if (GetCurrentThreadId() != ui_thread) {
        paim_why = "thread";
        return 0;
    }
    if (!pfire_armed || pfire_mode != PFIRE_RECORD) {
        paim_why = "fire_record";
        return 0;
    }
    if (!paim_pins()) {
        paim_why = "pins";
        return 0;
    }
    paim_manual_original = (paim_manual_fn)(void *)(X4P(PAIM_NOT_MANUAL));
    paim_lock_original = (paim_manual_fn)(void *)(X4P(PAIM_NOT_MANUAL));
    paim_target_original = (paim_target_fn)(void *)(X4P(PAIM_NO_TARGET));
    paim_via_original = (paim_target_fn)(void *)(X4P(PAIM_TARGET_VIA));
    paim_player_original = (paim_manual_fn)(void *)(X4P(PAIM_NOT_MANUAL));
    paim_reach_original = (paim_float_fn)(void *)(X4P(PAIM_ONE));
    paim_distance_original = (paim_float_fn)(void *)(X4P(PAIM_ONE));
    paim_dot_original = (paim_manual_fn)(void *)(X4P(PAIM_DOT_ASKED));
    paim_original = (pstk_aim_fn)(void *)(X4P(PAIM_MINDLESS_AIM));
    paim_fn.point = (const float *(*)(void *, void *))(void *)(X4P(PAIM_AIM_POINT));
    paim_fn.class_of = (unsigned char *(*)(void *))(void *)(X4P(PAIM_CLASS_OF));
    paim_fn.macro_of = (unsigned char *(*)(void *))(void *)(X4P(PAIM_MACRO_OF));
    paim_fn.distance = (paim_distance_fn)(void *)(X4P(PAIM_DISTANCE));
    memset(paim_locks, 0, sizeof(paim_locks));
    paim_track_last.tick = 0;
    for (unsigned i = 0; i < PAIM_ENTRIES; i++) {
        if (!pnat_swap8(paim_entry(i), (void *)(X4P(paim_entries[i].target)), paim_entries[i].ours, 1)) {
            paim_uninstall();
            paim_why = paim_entries[i].why;
            return 0;
        }
        paim_entry_installed[i] = 1;
    }
    paim_assist_on = assist != 0;
    paim_armed = 1;
    paim_why = "armed";
    return 1;
}
/* At the stop, with the other pilot hooks (pilot_native): the entries back, the handshakes cleared. */
static void paim_restore(void) {
    paimp_restore();
    paim_uninstall();
    paim_target_for = NULL;
    paim_target = NULL;
    paim_turn_for = NULL;
    paim_turn_target = NULL;
    paim_dot_for = NULL;
    paim_armed = 0;
    paim_assist_on = 0;
    paim_script_on = paim_script_fire = 0;
}
