/* Motion watch, part: the status line (gate.motion_watch_status). Tools parse its keys. */

static int motion_watch_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            "watched=%u rows=%lld misses=%llu orders=%d order_rows=%lld targets=%x target_rows=%lld events=%x event_rows=%lld refresh_rows=%lld",
            motion_watch_count, (long long)motion_watch_rows, (unsigned long long)motion_watch_misses,
            motion_order_installed, (long long)motion_order_rows, motion_target_swapped,
            (long long)motion_target_rows, motion_event_swapped, (long long)motion_event_rows,
            (long long)motion_refresh_rows);
    if (n > 0 && motion_zone_count && (size_t)n < capacity) {
        n += snprintf(
                out + n, capacity - (size_t)n,
                " zones=%u unresolved=%u members=%u joins=%llu leaves=%llu gone=%llu full=%llu capture=%llu",
                motion_zone_count, motion_zone_unresolved, motion_zone_members(),
                (unsigned long long)motion_zone_joins, (unsigned long long)motion_zone_leaves,
                (unsigned long long)motion_zone_gone, (unsigned long long)motion_zone_full,
                (unsigned long long)motion_zone_capture);
    }
    if (n > 0 && motion_door_armed && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n,
                      " doors=%u door_rows=%lld door_checks=%llu door_full=%llu", motion_door_swapped,
                      (long long)motion_door_rows, (unsigned long long)motion_door_checks,
                      (unsigned long long)motion_door_full);
    }
    if (n > 0 && motion_spline_armed && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " spline_rows=%lld spline_misses=%lld",
                      (long long)motion_spline_rows, (long long)motion_spline_misses);
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
