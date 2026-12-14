/* Pilot teleport, part: the PILOT_TELEPORT rows of the probe, one per event for a player of the session. */

/* ---- Rows ---- */

/* One row for the probe (PILOT_TELEPORT): rare, so a full ring drops and counts. */
static void ptele_row(unsigned k, unsigned char *room, unsigned char *old, const float *place,
                      unsigned char control, unsigned char posted, unsigned char bare, const char *what) {
    uint64_t to = 0, from = 0;
    float at[3] = {0, 0, 0};
    if (room) {
        (void)read_local(room + 8, &to, 8);
    }
    if (old) {
        from = pfbody_up_id(old, 0x54);
    }
    if (place) {
        (void)read_local(place, at, sizeof(at));
    }
    if (ptele_row_count >= PTELE_ROWS) {
        InterlockedIncrement64(&ptele_rows_dropped);
        return;
    }
    snprintf(ptele_rows[ptele_row_count++], PTELE_ROW,
             "slot=%u tick=%llu room=%llx from=%llx at=%.3f,%.3f,%.3f flags=%u/%u/%u %s", k,
             (unsigned long long)stats.issued, (unsigned long long)to, (unsigned long long)from,
             (double)at[0], (double)at[1], (double)at[2], control, posted, bare, what);
}
/* gate.pilot_teleport_frame: the rows since the last call, ' | ' between them, NULL none. */
static const char *ptele_take_rows(void) {
    static char out[PTELE_ROWS * (PTELE_ROW + 4) + 48];
    size_t n = 0;
    if (!ptele_row_count && !ptele_rows_dropped) {
        return NULL;
    }
    out[0] = 0;
    for (unsigned i = 0; i < ptele_row_count; i++) {
        n += (size_t)snprintf(out + n, sizeof(out) - n, "%s%s", i ? " | " : "", ptele_rows[i]);
    }
    if (ptele_rows_dropped && n < sizeof(out)) {
        n += (size_t)snprintf(out + n, sizeof(out) - n, "%sdropped=%lld", n ? " | " : "",
                              (long long)ptele_rows_dropped);
    }
    ptele_row_count = 0;
    ptele_rows_dropped = 0;
    return out;
}
