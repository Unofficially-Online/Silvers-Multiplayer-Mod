/* Crowd watch, part: the CROWD_WATCH row (gate.crowd_watch_status). Tools and tests parse its keys. */

/* The watched agent and its place: the first part of the row. */
static void cwatch_status_agent(status_row *row) {
    status_int(row, "on", cwatch_on);
    status_text(row, "why", cwatch_why);
    status_u64(row, "samples", cwatch_samples);
    status_u64(row, "figure", cwatch_figures);
    status_u64(row, "walking", cwatch_walking);
    status_hex(row, "ctl", cwatch_ctl_rva);
    status_int(row, "attention", cwatch_attention);
    status_int(row, "index", cwatch_index);
    status_uint(row, "body", cwatch_body);
    status_u64(row, "helper", cwatch_helpers);
    status_u64(row, "active", cwatch_active);
    status_u64(row, "target", cwatch_target);
    status_uint(row, "state", cwatch_state);
    status_u64(row, "time", cwatch_time_changes);
    status_u64(row, "agent", cwatch_agent_changes);
    status_key(row, "span");
    status_append_uint(row, cwatch_span_first);
    status_append_text(row, "..");
    status_append_uint(row, cwatch_span_last);
    status_hex_u64(row, "nav", cwatch_nav_id);
    status_u64(row, "torn", cwatch_torn);
    status_uint(row, "st", cwatch_agent_state);
    status_u64(row, "walkst", cwatch_walk_state);
    status_uint(row, "partial", cwatch_partial);
    status_int(row, "npath", cwatch_npath);
    status_key(row, "at");
    status_append_fixed(row, cwatch_at[0], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_at[1], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_at[2], 3);
    status_key(row, "npos");
    status_append_fixed(row, cwatch_npos[0], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_npos[1], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_npos[2], 3);
    status_key(row, "vel");
    status_append_fixed(row, cwatch_vel[0], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_vel[1], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_vel[2], 3);
    status_hex(row, "tref", cwatch_tref);
    status_key(row, "tpos");
    status_append_fixed(row, cwatch_tpos[0], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_tpos[1], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_tpos[2], 3);
    status_key(row, "crowd");
    status_append_uint(row, cwatch_crowd_active);
    status_append_text(row, "/");
    status_append_int(row, cwatch_crowd_size);
}
/* Its steering inputs: the times, the velocities, the corner, the parameters. */
static void cwatch_status_steering(status_row *row) {
    status_fixed(row, "htime", cwatch_htime, 4);
    status_fixed(row, "hdt", cwatch_hdt, 5);
    status_fixed(row, "game", cwatch_game, 4);
    status_fixed(row, "gdt", cwatch_gdt, 5);
    status_fixed(row, "tls", cwatch_tls, 4);
    status_fixed(row, "topo", cwatch_topo, 5);
    status_fixed(row, "dtopo", cwatch_dtopo, 6);
    status_fixed(row, "replan", cwatch_replan, 5);
    status_fixed(row, "dreplan", cwatch_dreplan, 6);
    status_key(row, "dvel");
    status_append_fixed(row, cwatch_dvel[0], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_dvel[1], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_dvel[2], 3);
    status_key(row, "nvel");
    status_append_fixed(row, cwatch_nvel[0], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_nvel[1], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_nvel[2], 3);
    status_int(row, "ncorners", cwatch_ncorners);
    status_key(row, "corner");
    status_append_fixed(row, cwatch_corner[0], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_corner[1], 3);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_corner[2], 3);
    status_hex(row, "cflags", cwatch_cflags);
    status_int(row, "nsegs", cwatch_nsegs);
    status_int(row, "nneis", cwatch_nneis);
    status_fixed(row, "radius", cwatch_params[0], 3);
    status_fixed(row, "accel", cwatch_params[1], 3);
    status_fixed(row, "speed", cwatch_params[2], 3);
    status_hex(row, "uflags", cwatch_uflags);
    status_uint(row, "qf", cwatch_qf);
    status_key(row, "filter");
    status_append_hex(row, cwatch_incl);
    status_append_text(row, "/");
    status_append_hex(row, cwatch_excl);
}
/* The path query: its filter, polygons, end, visits and site. */
static void cwatch_status_path(status_row *row) {
    status_key(row, "path");
    status_append_hex(row, cwatch_path[0]);
    status_append_text(row, ",");
    status_append_hex(row, cwatch_path[1]);
    status_text(row, "poly0", cwatch_poly[0]);
    status_int(row, "in0", cwatch_inpoly);
    status_text(row, "poly1", cwatch_poly[1]);
    status_key(row, "mas");
    status_append_int(row, cwatch_mas_asked);
    status_append_text(row, "/");
    status_append_hex(row, cwatch_mas_status);
    status_key(row, "end");
    status_append_fixed(row, cwatch_mas_end[0], 4);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_mas_end[2], 4);
    status_key(row, "res");
    status_append_fixed(row, cwatch_mas_res[0], 4);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_mas_res[2], 4);
    status_int(row, "nvis", cwatch_mas_n);
    status_key(row, "vis");
    status_append_hex(row, cwatch_mas_vis[0]);
    status_append_text(row, ",");
    status_append_hex(row, cwatch_mas_vis[1]);
    status_append_text(row, ",");
    status_append_hex(row, cwatch_mas_vis[2]);
    status_append_text(row, ",");
    status_append_hex(row, cwatch_mas_vis[3]);
    status_text(row, "verts", cwatch_verts);
    status_key(row, "site");
    status_append_int(row, cwatch_site_in);
    status_append_text(row, "/");
    status_append_int(row, cwatch_site_why);
    status_append_text(row, "/");
    status_append_int(row, cwatch_site_tried);
}
/* The move along the path: the calls, the stuck count, the positions before and after. */
static void cwatch_status_move(status_row *row) {
    status_key(row, "mp");
    status_append_i64(row, cwatch_mp_mine);
    status_append_text(row, "/");
    status_append_i64(row, cwatch_mp_calls);
    status_i64(row, "fail", cwatch_mp_fail);
    status_i64(row, "stuck", cwatch_mp_stuck);
    status_u64(row, "mptick", cwatch_mp_tick);
    status_key(row, "mpin");
    status_append_fixed(row, cwatch_mp_in[0], 4);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_mp_in[1], 4);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_mp_in[2], 4);
    status_key(row, "mpbefore");
    status_append_fixed(row, cwatch_mp_before[0], 4);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_mp_before[1], 4);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_mp_before[2], 4);
    status_key(row, "mpafter");
    status_append_fixed(row, cwatch_mp_after[0], 4);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_mp_after[1], 4);
    status_append_text(row, ",");
    status_append_fixed(row, cwatch_mp_after[2], 4);
    status_hex_u64(row, "mpanswer", cwatch_mp_answer);
}
static int cwatch_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    cwatch_status_agent(&row);
    if (!status_fits(&row)) {
        return 0;
    }
    cwatch_status_steering(&row);
    cwatch_status_path(&row);
    cwatch_status_move(&row);
    return status_end(&row);
}
