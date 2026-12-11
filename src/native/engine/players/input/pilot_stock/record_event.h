/* Pilot stock, part: the capture's list of events (Rust: event_record.rs; pstk_build stays C's). */

/* ---- The capture side ---- */

/* Capture side (MoveWorker): one event in dispatch order; an overflowing tick fails closed. */
static void pstk_async_fail(const char *why);
static int pstk_record_event(unsigned kind, unsigned id, uint32_t value) {
    if (pstk_build.count >= PSTK_EVENTS_MAX) {
        InterlockedIncrement64(&pstk_overflows);
        pstk_async_fail("stock_overflow");
        return 0;
    }
    pstk_event *e = &pstk_build.events[pstk_build.count++];
    e->kind = (unsigned char)kind;
    e->id = (uint16_t)id;
    e->value = value;
    if ((LONG64)pstk_build.count > pstk_max_events) {
        pstk_max_events = (LONG64)pstk_build.count;
    }
    InterlockedIncrement64(&pstk_recorded);
    return 1;
}
