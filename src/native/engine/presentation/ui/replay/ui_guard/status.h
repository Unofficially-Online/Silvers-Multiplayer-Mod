/* UI guard, part: the status row and the refusal rows. */

/* ---- Status and refusal rows ---- */

/* "tick:name:group:verdict:args,..." since the last call. The verdict is refused or ui_only (an allowed
 * UI-only call); args is '-' or the events call's screen/control or signal, with no ',' or ':' in them. */
static int uiguard_refusals_text(char *out, size_t capacity) {
    int n = 0;
    out[0] = 0;
    while (uiguard_ring_tail != uiguard_ring_head) {
        const uiguard_refusal *r = &uiguard_ring[uiguard_ring_tail % UIGUARD_RING];
        const uiguard_entry *e = &uiguard_tab[r->index];
        int more = snprintf(out + n, capacity - (size_t)n, "%s%llu:%s:%s:%s:%s", n ? "," : "",
                            (unsigned long long)r->tick, e->name, uiguard_group_names[e->group],
                            r->ui_only ? "ui_only" : "refused", r->args[0] ? r->args : "-");
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            break;
        }
        n += more;
        ++uiguard_ring_tail;
    }
    return n;
}
/* The status: counts, and the refused entries by name, most refused first (as many as fit). */
static int uiguard_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "ui_guard", uiguard_stage);
    status_text(&row, "why", uiguard_why_text);
    status_hex(&row, "groups", uiguard_groups);
    status_uint(&row, "entries", uiguard_count);
    status_uint(&row, "installed", uiguard_installed_count());
    status_i64(&row, "passed", uiguard_passed);
    status_i64(&row, "queries", uiguard_queries);
    status_i64(&row, "allowed", uiguard_allowed);
    status_i64(&row, "refused", uiguard_refused);
    status_i64(&row, "lost", uiguard_ring_lost);
    status_key(&row, "by");
    if (!status_fits(&row)) {
        return 0;
    }
    unsigned char listed[UIGUARD_MAX];
    memset(listed, 0, sizeof(listed));
    int any = 0;
    for (;;) {
        unsigned best = UIGUARD_MAX;
        LONG64 most = 0;
        for (unsigned i = 0; i < uiguard_count; i++) {
            if (!listed[i] && uiguard_refused_by[i] > most) {
                most = uiguard_refused_by[i];
                best = i;
            }
        }
        if (best == UIGUARD_MAX) {
            break;
        }
        listed[best] = 1;
        const status_mark entry = status_mark_here(&row); /* an entry whole or the list ends */
        if (any) {
            status_append_text(&row, ",");
        }
        status_append_text(&row, uiguard_tab[best].name);
        status_append_text(&row, ":");
        status_append_i64(&row, most);
        if (!status_keep_whole(&row, entry, 0)) {
            break;
        }
        any = 1;
    }
    if (!any && status_has_room(&row, 1)) {
        status_append_text(&row, "-");
    }
    return status_length(&row);
}
