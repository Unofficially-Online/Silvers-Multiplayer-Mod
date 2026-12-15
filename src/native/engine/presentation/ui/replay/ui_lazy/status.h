/* UI lazy, part: the probe's UI_LAZY_ROW text and the ui_lazy_status row.
 * Tools parse both by their keys: keep the text as it is. */

/* ---- Status and rows ---- */

#include "presentation/ui/replay/ui_lazy/c_kept_row.h"
static void ul_display_status(status_row *row) {
    status_key(row, "map");
    status_append_u64(row, ul_map_blocked);
    status_append_text(row, "/");
    status_append_u64(row, ul_map_passed);
    status_key(row, "display");
    status_append_u64(row, ul_display_blocked);
    status_append_text(row, "/");
    status_append_u64(row, ul_display_passed);
    status_key(row, "displayt");
    for (unsigned i = UL_CARGO; i <= UL_BUILD; i++) {
        if (i != UL_CARGO) {
            status_append_text(row, "/");
        }
        status_append_u64(row, ul_display_target[i]);
    }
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
    ul_display_status(&row);
    return status_end(&row);
}
