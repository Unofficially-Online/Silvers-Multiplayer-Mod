/* Path transforms, part: the status row. */

/* ---- Status ---- */

static int ptf_status(char *out, size_t cap) {
    uint64_t time;
    memcpy(&time, &ptf_last_time, 8);
    status_row row = status_begin(out, cap);
    status_text(&row, "mode",
                ptf_mode == PTF_SIM       ? "sim"
                : ptf_mode == PTF_OBSERVE ? "observe"
                : ptf_mode == PTF_ALL     ? "all"
                : ptf_mode == PTF_ALL_OUTSIDE ? "all+outside"
                                          : "off");
    status_int(&row, "installed", ptf_installed);
    status_int(&row, "restored", ptf_restored);
    status_text(&row, "stage", ptf_stage);
    status_i64(&row, "outside", ptf_outside);
    status_i64(&row, "outside_composed", ptf_outside_composed);
    status_i64(&row, "outside_composed_view", ptf_outside_composed_view);
    status_i64(&row, "trivial", ptf_trivial);
    status_i64(&row, "spaces", ptf_spaces);
    status_i64(&row, "diverted", ptf_diverted);
    status_i64(&row, "objects", ptf_objects);
    status_i64(&row, "nav", ptf_nav);
    status_i64(&row, "not_ancestor", ptf_not_ancestor);
    status_i64(&row, "differs", ptf_differs);
    status_i64(&row, "rows", ptf_rows);
    status_i64(&row, "dropped", ptf_dropped);
    status_i64(&row, "failures", ptf_failures);
    status_i64(&row, "dock_agents", ptf_dock_agents);
    status_i64(&row, "siblings", ptf_siblings);
    status_key(&row, "parents");
    status_append_i64(&row, ptf_parent_calls);
    status_append_text(&row, "/");
    status_append_i64(&row, ptf_parent_differs);
    status_hex64(&row, "time", time);
    status_key(&row, "sites");
    if (!status_fits(&row)) {
        return 0;
    }
    for (unsigned i = 0; i < PTF_SITES; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_text(&row, ptf_sites[i].name);
        status_append_text(&row, ":");
        status_append_i64(&row, InterlockedCompareExchange64(&ptf_site_calls[i], 0, 0));
        if (!status_fits(&row)) {
            return 0;
        }
    }
    return status_length(&row);
}
