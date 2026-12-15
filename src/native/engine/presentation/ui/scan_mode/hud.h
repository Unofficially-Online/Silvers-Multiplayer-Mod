/* The local player's scan changes the HUD once per target transition. A new target
 * superseding another one produces only the start event. */
/* This client's own slot k >= 2 at its frame, after the scan's step: an edge of its player's
 * scan target. */
static void scm_hud_edges(unsigned k, unsigned char *player, unsigned char *ship, double now) {
    const int finished = player && scm_hud.finished_player == player;
    scm_hud.finished_player = NULL;
    if (!scm_hud.on || k < 2 || k > PILOT_SLOTS || k != pstk_capture_slot) {
        return;
    }
    unsigned char *target = scm_hud_read_target(player);
    if (target == scm_hud.target) {
        return;
    }
    if (scm_hud.target && !target) {
        scm_hud_deliver(finished ? SCM_HUD_FINISHED : SCM_HUD_ABORTED, ship, NULL, now);
    }
    if (target) {
        scm_hud_deliver(SCM_HUD_STARTED, ship, target, now);
    }
    scm_hud.target = target;
}

static void scm_hud_arm(void) {
    scm_hud_reset();
    if (!scm_hud.wanted) {
        scm_hud.why = "off";
    } else if (!scm_scan_on) {
        scm_hud.why = "needs_scan";
    } else if (scm_hud_install()) {
        scm_hud.on = 1;
        scm_levels.asks = scm_levels.raised = 0;
        if (!scm_level_install()) {
            scm_hud.why = "levels"; /* Progress and events can still run. */
        }
    }
}

static void scm_hud_status(status_row *row) {
    status_int(row, "hud", scm_hud.on);
    status_append_text(row, "/");
    status_append_int(row, scm_hud.installed);
    status_append_text(row, "/");
    status_append_i64(row, scm_hud.kept);
    for (unsigned i = 0; i < SCM_HUD_KINDS; i++) {
        status_append_text(row, i ? ":" : "/");
        status_append_i64(row, scm_hud.delivered[i]);
    }
    status_append_text(row, "/");
    status_append_i64(row, scm_hud.presented);
    status_append_text(row, "/");
    status_append_i64(row, scm_hud.faults);
    status_text(row, "hud_why", scm_hud.why);
    status_int(row, "levels", scm_levels.installed);
    status_append_text(row, "/");
    status_append_i64(row, scm_levels.asks);
    status_append_text(row, "/");
    status_append_i64(row, scm_levels.raised);
}
