/* Motion watch, part: the status line (gate.motion_watch_status). Tools parse its keys. */

static int motion_watch_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_uint(&row, "watched", motion_watch_count);
    status_i64(&row, "rows", motion_watch_rows);
    status_u64(&row, "misses", motion_watch_misses);
    status_int(&row, "orders", motion_order_installed);
    status_i64(&row, "order_rows", motion_order_rows);
    status_hex(&row, "targets", motion_target_swapped);
    status_i64(&row, "target_rows", motion_target_rows);
    status_hex(&row, "events", motion_event_swapped);
    status_i64(&row, "event_rows", motion_event_rows);
    status_i64(&row, "refresh_rows", motion_refresh_rows);
    if (motion_zone_count && status_fits(&row)) {
        status_uint(&row, "zones", motion_zone_count);
        status_uint(&row, "unresolved", motion_zone_unresolved);
        status_uint(&row, "members", motion_zone_members());
        status_u64(&row, "joins", motion_zone_joins);
        status_u64(&row, "leaves", motion_zone_leaves);
        status_u64(&row, "gone", motion_zone_gone);
        status_u64(&row, "full", motion_zone_full);
        status_u64(&row, "capture", motion_zone_capture);
    }
    if (motion_door_armed && status_fits(&row)) {
        status_uint(&row, "doors", motion_door_swapped);
        status_i64(&row, "door_rows", motion_door_rows);
        status_u64(&row, "door_checks", motion_door_checks);
        status_u64(&row, "door_full", motion_door_full);
    }
    if (motion_spline_armed && status_fits(&row)) {
        status_i64(&row, "spline_rows", motion_spline_rows);
        status_i64(&row, "spline_misses", motion_spline_misses);
    }
    return status_end(&row);
}
