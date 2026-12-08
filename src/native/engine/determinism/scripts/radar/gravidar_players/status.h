/* Gravidar players, part: the status row. */

static int gplay_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", gplay_installed);
    status_u64(&row, "passes", gplay_passes);
    status_u64(&row, "extra", gplay_extra);
    status_uint(&row, "last", gplay_last);
    status_u64(&row, "shared", gplay_shared);
    status_u64(&row, "nowhere", gplay_nowhere);
    status_hex64(&row, "list", gplay_list);
    status_key(&row, "wait_on");
    status_append_u64(&row, gplay_wait_us[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, gplay_wait_n[1]);
    status_key(&row, "wait_off");
    status_append_u64(&row, gplay_wait_us[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, gplay_wait_n[0]);
    status_int(&row, "restored", gplay_restored);
    status_text(&row, "stage", gplay_stage);
    status_u64(&row, "failures", gplay_failures);
    return status_end(&row);
}
