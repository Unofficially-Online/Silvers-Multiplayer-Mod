/* Timed sweep, kept C part (both builds): one observed row into the ring, under its lock. */
static void tsw_row(unsigned by, double next, double now, double after, unsigned swept) {
    if (!InterlockedCompareExchange(&tsw_lock_ready, 0, 0)) {
        return;
    }
    EnterCriticalSection(&tsw_lock);
    const LONG64 i = tsw_rows;
    tsw_row_t *r = &tsw_ring[(uint64_t)i % TSW_ROWS];
    r->tick = stats.issued;
    r->next = next;
    r->now = now;
    r->after = after;
    r->by = by;
    r->swept = swept;
    InterlockedExchange64(&tsw_rows, i + 1);
    LeaveCriticalSection(&tsw_lock);
}
