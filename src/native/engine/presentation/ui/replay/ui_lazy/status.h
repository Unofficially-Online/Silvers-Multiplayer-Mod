/* UI lazy, part: the probe's UI_LAZY_ROW text and the ui_lazy_status row.
 * Tools parse both by their keys: keep the text as it is. */

/* ---- Status and rows ---- */

/* Row index of the ring as text, or "index= evicted=1"; 0 not yet. */
static int ul_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&ul_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!ul_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)UL_RING && index < (uint64_t)(count - (LONG64)UL_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const ul_row_t *r = &ul_ring[index % UL_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index) {
        return 0;
    }
    static const char *const classes[3] = {"saved", "created", "none"};
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_text(&row, "target", ul_targets[r->target < UL_TARGETS ? r->target : 0].name);
    status_text(&row, "class", classes[r->klass < 3 ? r->klass : 2]);
    status_hex64(&row, "key", r->key);
    status_uint(&row, "lua", r->lua);
    status_uint(&row, "blocked", r->blocked);
    status_hex_u64(&row, "a1", r->a1);
    status_hex_u64(&row, "a2", r->a2);
    status_hex64(&row, "state", r->state);
    status_key(&row, "chain");
    status_append_hex_digits(&row, r->chain[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[1], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[2], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[3], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[4], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->chain[5], 8);
    status_uint(&row, "other", r->other);
    return status_end(&row);
}
/* The ui_lazy_status row; the length, 0 when it does not fit. */
static int ul_status(char *out, size_t cap) {
    static const char *const modes[4] = {"off", "observe", "block", "key"};
    status_row row = status_begin(out, cap);
    status_int(&row, "installed", ul_installed);
    status_text(&row, "mode", modes[ul_mode >= 0 && ul_mode < 4 ? ul_mode : 0]);
    status_u64(&row, "frame", stats.issued);
    status_key(&row, "lua");
    status_append_u64(&row, ul_lua[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_lua[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_lua[2]);
    status_key(&row, "sim");
    status_append_u64(&row, ul_sim[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_sim[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_sim[2]);
    status_key(&row, "other");
    status_append_i64(&row, ul_other[0]);
    status_append_text(&row, "/");
    status_append_i64(&row, ul_other[1]);
    status_append_text(&row, "/");
    status_append_i64(&row, ul_other[2]);
    status_u64(&row, "blocked", ul_blocked);
    status_u64(&row, "unmapped", ul_unmapped);
    status_i64(&row, "rows", ul_rows);
    status_key(&row, "window");
    status_append_u64(&row, ul_window_from);
    status_append_text(&row, "-");
    status_append_u64(&row, ul_window_to);
    status_int(&row, "restored", ul_restored);
    status_text(&row, "stage", ul_stage);
    status_i64(&row, "failures", ul_failures);
    status_key(&row, "keyed");
    status_append_u64(&row, ul_keyed[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_keyed[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_keyed[2]);
    status_u64(&row, "unkeyed", ul_unkeyed);
    status_key(&row, "build");
    status_append_u64(&row, ul_lua[UL_BUILD]);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_sim[UL_BUILD]);
    status_append_text(&row, "/");
    status_append_i64(&row, ul_other[UL_BUILD]);
    status_key(&row, "map");
    status_append_u64(&row, /* build: UI queries / simulation calls / other threads */
                      (unsigned long long)ul_map_blocked);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_map_passed);
    status_key(&row, "display");
    status_append_u64(&row, ul_display_blocked);
    status_append_text(&row, "/");
    status_append_u64(&row, ul_display_passed);
    return status_end(&row);
}
