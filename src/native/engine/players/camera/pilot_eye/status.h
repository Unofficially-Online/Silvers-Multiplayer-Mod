/* Pilot eye, part: reset and the status fragment. */

/* ---- Reset and status ---- */

static void peye_reset(void) {
    peye_on = 0;
    peye_seat_mode = 0;
    peye_walk_fpc = NULL;
    peye_live = peye_published = 0;
    peye_main_published = 0;
    peye_main_scopes = 0;
    peye_stage = "off";
    memset(peye_key, 0, sizeof(peye_key));
    peye_ctl = NULL;
    peye_updates = peye_scopes = peye_poses = peye_lost = peye_other = 0;
    peye_other_vtable = 0;
    peye_identity(peye_delta);
    peye_walk_rooms = peye_walk_stale = 0;
    peye_target_seats = 0;
}
static int peye_status(char *out, size_t capacity) {
    status_row row = status_continue(out, capacity);
    status_key(&row, "eye");
    status_append_text(&row, peye_stage);
    status_append_text(&row, "/");
    status_append_i64(&row, peye_scopes);
    status_append_text(&row, "/");
    status_append_i64(&row, peye_poses);
    status_append_text(&row, "/");
    status_append_i64(&row, peye_lost);
    status_append_text(&row, "/");
    status_append_fixed(&row, (double)peye_delta[0], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, (double)peye_delta[1], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, (double)peye_delta[2], 3);
    if (status_fits(&row) && peye_main_scopes) { /* scopes that covered the frame thread's bank too */
        status_i64(&row, "eye_main", peye_main_scopes);
    }
    if (status_fits(&row) &&
        peye_target_seats) { /* seats taken from the seat's target (an L or XL ship's bridge) */
        status_i64(&row, "eye_target", peye_target_seats);
    }
    if (status_fits(&row) && peye_anchor_scopes) { /* scopes with the HUD's anchor scene at rest */
        status_i64(&row, "eye_anchor", peye_anchor_scopes);
    }
    if (status_fits(&row) &&
        (peye_walk_rooms || peye_walk_stale)) { /* walking scopes after a room move; a stale walker */
        status_key(&row, "eye_walk");
        status_append_i64(&row, peye_walk_rooms);
        status_append_text(&row, "/");
        status_append_i64(&row, peye_walk_stale);
    }
    if (status_fits(&row) && peye_other) {
        status_key(&row, "eye_controller");
        status_append_hex_u64(&row, peye_other_vtable);
        status_append_text(&row, ":");
        status_append_i64(&row, peye_other);
    }
    return status_end(&row);
}
