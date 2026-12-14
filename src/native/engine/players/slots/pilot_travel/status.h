/* Pilot travel, part: the PILOT_TRAVEL row. */

static int ptrv_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            "installed=%d calls=%lld/%lld/%lld/%lld slot=%lld/%lld/%lld scoped=%lld/%lld/%lld inside=%lld busy=%lld "
            "refused=%lld stops=%lld told=%lld activity=%lld deferred=%lld resumed=%lld cruise=%lld/%lld why=%s check=%s last=",
            ptrv_installed, (long long)ptrv_calls[0], (long long)ptrv_calls[1], (long long)ptrv_calls[2],
            (long long)ptrv_calls[3], (long long)ptrv_slot_calls[0], (long long)ptrv_slot_calls[1],
            (long long)ptrv_slot_calls[2], (long long)ptrv_scoped[0], (long long)ptrv_scoped[1],
            (long long)ptrv_scoped[2], (long long)ptrv_inside, (long long)ptrv_busy, (long long)ptrv_refused,
            (long long)ptrv_stops, (long long)ptrv_told, (long long)uirep_activity_told,
            (long long)uirep_travel_deferred, (long long)ptrv_resumed, (long long)ptrv_cruise_slots,
            (long long)ptrv_cruise_calls, ptrv_why, ptrv_check_why);
    const LONG64 count = ptrv_row_count, first = count > (LONG64)PTRV_ROWS ? count - (LONG64)PTRV_ROWS : 0;
    for (LONG64 j = first; n > 0 && (size_t)n < capacity && j < count;
         j++) { /* tick:site:slot:activity before>after:mode */
        const ptrv_row *r = &ptrv_rows[(uint64_t)j % PTRV_ROWS];
        n += snprintf(out + n, capacity - (size_t)n, "%s%llu:%u:%u:%u>%u:%c", j > first ? "," : "",
                      (unsigned long long)r->tick, r->site, r->slot, r->before, r->after,
                      r->mode ? r->mode : '?');
    }
    if (!count && n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, "-");
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
