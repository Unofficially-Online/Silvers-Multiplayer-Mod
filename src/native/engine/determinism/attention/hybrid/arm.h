/* Hybrid sectors, part: arm, the way back and the status row. */

/* ---- Arm ---- */

/* Before the first admitted frame, on the MoveWorker, with view points 'players' installed. */
static int hyb_arm(double owned, double tick, double poses) {
    if (!isfinite(owned) || !isfinite(tick) || !isfinite(poses) || floor(owned) != owned ||
        floor(tick) != tick || floor(poses) != poses || owned < 1 || owned >= (double)(1u << HYB_SLOTS) ||
        tick < 2 || tick > PILOT_TICK_MAX || poses < 0 || poses > HYB_POSES_MAX) {
        return 0;
    }
    if (hyb_armed) {
        return hyb_owned == (unsigned)owned && hyb_tick == (uint64_t)tick &&
               hyb_poses == (unsigned)poses; /* a loading-UI reload */
    }
    if (!view_installed || view_mode != VIEW_PLAYERS || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (stats.slot < 1 || stats.slot > GATE_CLIENTS_MAX) {
        return 0;
    }
    if (world_hash_after_item && world_hash_after_item != hyb_census_item) {
        return 0;
    }
    if (!hyb_members) {
        hyb_members = VirtualAlloc(NULL, sizeof(*hyb_members) * HYB_MEMBERS, MEM_COMMIT | MEM_RESERVE,
                                   PAGE_READWRITE);
    }
    if (!hyb_next) {
        hyb_next =
                VirtualAlloc(NULL, sizeof(*hyb_next) * HYB_MEMBERS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!hyb_members || !hyb_next) {
        return 0;
    }
    hyb_owned = (unsigned)owned;
    hyb_tick = (uint64_t)tick;
    hyb_poses = (unsigned)poses;
    hyb_local = stats.slot;
    world_hash_after_item = hyb_census_item;
    hyb_armed = 1;
    return 1;
}
static int hyb_back_arm(double tick) {
    if (!hyb_armed || !isfinite(tick) || floor(tick) != tick || tick <= (double)hyb_tick ||
        tick > PILOT_TICK_MAX) {
        return 0;
    }
    if (hyb_back) {
        return hyb_back == (uint64_t)tick;   /* a loading-UI reload */
    }
    if (stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    hyb_back = (uint64_t)tick;
    return 1;
}

/* hyb_status's fields scan_us= to entries_out= */
static void hyb_status_scan_us(status_row *row) {
    status_u64(row, "scan_us", hyb_scan_us);
    status_u64(row, "frame_us", hyb_frame_us);
    status_u64(row, "frame_us_max", hyb_frame_us_max);
    status_u64(row, "rebuilds", hyb_rebuilds);
    status_u64(row, "entered", hyb_entered);
    status_u64(row, "left", hyb_left);
    status_i64(row, "eval_inside", hyb_eval_inside);
    status_i64(row, "eval_outside", hyb_eval_outside);
    status_u64(row, "built", hyb_built);
    status_u64(row, "proposed", hyb_proposed);
    status_u64(row, "squeezed", hyb_squeezed);
    status_u64(row, "entries_out", hyb_entries_out);
}
/* ---- Status row ---- */

static int hyb_status(char *out, size_t cap) {
    char sectors[HYB_SLOTS * 24 + 2] = "-";
    int k = 0;
    for (unsigned i = 0; i < HYB_SLOTS; i++) {
        if (hyb_sector_key[i]) {
            k += snprintf(sectors + k, sizeof(sectors) - (size_t)k, "%s%u:%llx", k ? "," : "", i + 1,
                          (unsigned long long)hyb_sector_key[i]);
        }
    }
    char records[HYB_SLOTS * 24 + 2];
    int r = 0;
    for (unsigned i = 0; i < HYB_SLOTS; i++) {
        r += snprintf(records + r, sizeof(records) - (size_t)r, "%s%llu", i ? "/" : "",
                      (unsigned long long)hyb_records_in[i]);
    }
    const double mean = hyb_err_n ? hyb_err_sum / (double)hyb_err_n : 0.0,
                 bytes = hyb_proposed ? (double)hyb_bytes_sum / (double)hyb_proposed : 0.0;
    unsigned movers = 0;
    for (unsigned i = 0; i < hyb_member_count; i++) {
        movers += hyb_members[i].mover;
    }
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", hyb_armed);
    status_int(&row, "active", hyb_active);
    status_hex(&row, "owners", hyb_owned);
    status_uint(&row, "local", hyb_local);
    status_u64(&row, "tick", hyb_tick);
    status_u64(&row, "started", hyb_started);
    status_text(&row, "sectors", sectors);
    status_int(&row, "owner", hyb_owner());
    status_int(&row, "view_index", hyb_view_index);
    status_uint(&row, "members", hyb_member_count);
    status_uint(&row, "movers", movers);
    status_uint(&row, "own_movers", hyb_movers_own);
    status_uint(&row, "live_movers", hyb_movers_live);
    hyb_status_scan_us(&row);
    status_fixed(&row, "bytes_mean", bytes, 1);
    status_u64(&row, "bytes_max", hyb_bytes_max);
    status_uint(&row, "full_bytes", HYB_HEADER + 2u + HYB_ENTRY * hyb_movers_live);
    status_hex64(&row, "digest", hyb_digest);
    status_u64(&row, "pose_misses", hyb_pose_misses);
    status_text(&row, "records", records);
    status_u64(&row, "entries_in", hyb_entries_in);
    status_u64(&row, "missing", hyb_missing);
    status_u64(&row, "proxies", hyb_proxy_hits);
    status_u64(&row, "unknown", hyb_proxy_unknown);
    status_u64(&row, "parent_mismatch", hyb_proxy_parent);
    status_u64(&row, "unread", hyb_proxy_unread);
    status_fixed(&row, "err_mean_m", mean, 3);
    status_fixed(&row, "err_max_m", hyb_err_max, 3);
    status_u64(&row, "census", hyb_cen_captures);
    status_i64(&row, "failures", hyb_failures);
    status_text(&row, "why", hyb_why);
    return status_end(&row);
}
