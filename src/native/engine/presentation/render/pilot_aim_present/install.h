/* Pilot aim present, part: arm, restore, the status row and the Lua calls. */

static void paimp_uninstall(void) {
    if (paimp_dot_installed) {
        (void)paimp_dot_site(0);
    }
    if (paimp_installed && pnat_swap8(X4B(pnat_base, PAIMP_VALUE_VTABLE) + PAIMP_VALUE_SLOT,
                                      (void *)paimp_value_get, (void *)(X4P(PAIMP_VALUE_THUNK)), 1)) {
        paimp_installed = 0;
    }
}
static int paimp_arm(int on) {
    if (!on) {
        paimp_uninstall();
        paimp_armed = 0;
        paimp_active = 0;
        paimp_why = "off";
        return 1;
    }
    if (paimp_armed) {
        return 1;
    }
    if (GetCurrentThreadId() != ui_thread) {
        paimp_why = "thread";
        return 0;
    }
    if (!paim_armed) {
        paimp_why = "pilot_aim";
        return 0;
    }
    if (!paimp_pins()) {
        paimp_why = "pins";
        return 0;
    }
    paimp_value_original = (paimp_value_fn)(void *)(X4P(PAIMP_VALUE_THUNK));
    paimp_fn.muzzle = (float *(*)(void *, float *))(void *)(X4P(PAIMP_MUZZLE));
    paimp_fn.lead = (float *(*)(void *, float *, void *, void *))(void *)(X4P(PAIMP_LEAD));
    if (!pnat_swap8(X4B(pnat_base, PAIMP_VALUE_VTABLE) + PAIMP_VALUE_SLOT, (void *)(X4P(PAIMP_VALUE_THUNK)),
                    (void *)paimp_value_get, 1)) {
        paimp_why = "value_slot";
        return 0;
    }
    paimp_installed = 1;
    paimp_sample.valid = 0;
    paimp_armed = 1;
    paimp_why = "armed";
    paimp_fn.place = (void (*)(void *, float *, void *))(void *)(X4P(PAIMP_DOT_PLACE));
    paimp_fn.gtr = (void (*)(void *, float *, double, void *, unsigned char))(void *)(X4P(PAIMP_GTR));
    /* without it (no near page, or X4's call changed) the dots stay at the simulated ship */
    if (!hash_ok(X4P(PAIMP_GTR), 0x40u, GSW_GTR_SHA) || !paimp_dot_site(1)) {
        paimp_why = "armed_no_dots";
    }
    return 1;
}
static void paimp_restore(void) {
    paimp_uninstall();
    paimp_armed = 0;
    paimp_active = 0;
    paimp_gun_count = 0;
    paimp_sample.valid = 0;
}
static int paimp_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", paimp_armed);
    status_text(&row, "why", paimp_why);
    status_int(&row, "installed", paimp_installed);
    status_uint(&row, "own", paimp_own());
    status_u64(&row, "frames", paimp_frames);
    status_u64(&row, "samples", paimp_samples);
    status_u64(&row, "guns", paimp_guns_seen);
    status_u64(&row, "shown", paimp_shown);
    status_u64(&row, "locks", paimp_locks);
    status_u64(&row, "points", paimp_points);
    status_u64(&row, "rest", paimp_rest);
    status_u64(&row, "stale", paimp_stale);
    status_u64(&row, "shape", paimp_shape);
    status_u64(&row, "unsolved", paimp_unsolved);
    status_u64(&row, "clamped", paimp_clamped);
    status_u64(&row, "values", paimp_values);
    status_key(&row, "icons");
    status_append_u64(&row, paimp_icon_locks);
    status_append_text(&row, "/");
    status_append_u64(&row, paimp_icons);
    status_fixed(&row, "error", paimp_last_error, 6);
    status_text(&row, "dofs", paimp_dofs_seen);
    if (status_fits(&row)) {
        status_u64(&row, "moved", paimp_refreshed);
        status_key(&row, "dot");
        status_append_int(&row, paimp_dot_installed);
        status_append_text(&row, "/");
        status_append_u64(&row, paimp_dots);
        status_append_text(&row, "/");
        status_append_general(&row, paimp_dots ? paimp_dot_sum / (double)paimp_dots : 0.0, 3);
        status_append_text(&row, "/");
        status_append_general(&row, paimp_dot_max, 3);
        status_append_text(&row, "/");
        status_append_u64(&row, paimp_dots_refused);
    }
    /* last=<tick>:<lock>:<shown>/<simulated>,... (radians) */
    if (status_fits(&row)) {
        status_key(&row, "last");
        status_append_u64(&row, paimp_last.tick);
        status_append_text(&row, ":");
        status_append_int(&row, paimp_last.locked);
    }
    for (unsigned k = 0; status_fits(&row) && k < paimp_last.count; k++) {
        status_append_char(&row, k ? ',' : ':');
        status_append_fixed(&row, paimp_last.shown[k], 4);
        status_append_text(&row, "/");
        status_append_fixed(&row, paimp_last.sim[k], 4);
    }
    return status_length(&row);
}
/* gate.pilot_aim_present(1|0): this client's own guns presented at its latest aim, or not. */
static int lua_pilot_aim_present(lua_State *L) {
    const int ok = accept_ui() && paimp_arm(p_lua_tonumber(L, 1) == 1.0);
    p_lua_pushnumber(L, ok);
    p_lua_pushlstring(L, paimp_why, strlen(paimp_why));
    return 2;
}
static int lua_pilot_aim_present_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("pilot_aim_present_status", out, sizeof(out), paimp_status(out, sizeof(out)));
    if (n > (int)sizeof(out) - 1) {
        n = (int)sizeof(out) - 1;
    }
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
