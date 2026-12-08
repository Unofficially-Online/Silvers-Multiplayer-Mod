/* Faction present, part: arming, restore and the status row. */

/* ---- Arm, restore, status ---- */

/* The session's end: the discoveries off, the three entries back to X4's. */
static void fpres_restore(void) {
    if (view_after_connect == fpres_discover) {
        view_after_connect = NULL;
    }
    if (fpres_cast_installed && pview_cas(FPRES_CAST, fpres_cast_patched, fpres_cast_head, 5)) {
        fpres_cast_installed = 0;
    }
    if (fpres_info_installed && pview_cas(FPRES_INFO, fpres_info_patched, fpres_info_head, 5)) {
        fpres_info_installed = 0;
    }
    if (fpres_known_installed && pview_cas(FPRES_KNOWN, fpres_known_patched, fpres_known_head, 5)) {
        fpres_known_installed = 0;
    }
}
/* gate.faction_present(1): the pins, the three entries, the discoveries. 1 = armed; else fpres_why. */
static int fpres_arm(void) {
    if (fpres_armed) {
        return 1;
    }
    if (!fpres_pins()) {
        fpres_why = "pins";
        return 0;
    }
    fpres_swaps = fpres_refused = fpres_changed = fpres_broken = fpres_known_shared = fpres_info_own =
            fpres_sim_scopes = fpres_cast_player = 0;
    fpres_why = "-";
    fpres_slot_last = 0;
    if (!fpres_known_install() || !fpres_info_install() || !fpres_cast_install()) {
        fpres_restore();
        return 0;
    }
    fpres_armed = 1;
    fpres_discovered = 0;
    view_after_connect = fpres_discover;
    return 1;
}
static int fpres_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", fpres_armed);
    status_int(&row, "open", fpres_open);
    status_uint(&row, "slot", fpres_slot_last);
    status_i64(&row, "swaps", fpres_swaps);
    status_i64(&row, "refused", fpres_refused);
    status_i64(&row, "changed", fpres_changed);
    status_i64(&row, "broken", fpres_broken);
    status_i64(&row, "known", fpres_known_shared);
    status_i64(&row, "info", fpres_info_own);
    status_i64(&row, "sim", fpres_sim_scopes);
    status_i64(&row, "cast", fpres_cast_player);
    status_i64(&row, "discovered", fpres_discovered);
    status_text(&row, "why", fpres_why);
    return status_end(&row);
}
