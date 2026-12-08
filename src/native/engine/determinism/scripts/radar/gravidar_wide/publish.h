/* Gravidar wide, part: 'sort', the gated publish and the settle after the pass. */

/* native_gate_gravidar_scanned (gravidar_players.h; NULL: not armed): marks, of the worker's count sector
 * entries, at least those the kicked pass scans. 1: the others keep their address order this step; 0: every
 * entry is sorted. */
static int (*gwide_scan_marks)(unsigned char *w, unsigned count, unsigned char *marks);
/* MoveWorker, inside the gated publish with the ready lock held (the kicked pass waits at its barrier). */
static int gwide_sort_apply(unsigned char *w) {
    uintptr_t records[2];
    int ok = 0;
    uint64_t started = gwide_qpc();
    EnterCriticalSection((CRITICAL_SECTION *)(w + GWIDE_LIST_LOCK));
    gwide_sorted_count = gwide_perm_used = 0;
    gwide_permuted = 1; /* partial work is settled too */
    gwide_unnamed_now = 0;
    if (gwide_vector(w + GWIDE_SECTORS, GWIDE_RECORD, GWIDE_RECORDS_MAX, records)) {
        static unsigned char marks[GWIDE_SORT_SECTORS];
        const int plans = gwide_plan_usable();
        unsigned index = 0;
        const unsigned count = (unsigned)((records[1] - records[0]) / GWIDE_RECORD);
        const int some = gwide_scan_marks && count <= GWIDE_SORT_SECTORS && gwide_scan_marks(w, count, marks);
        ok = 1;
        for (uintptr_t r = records[0]; r < records[1] && ok; r += GWIDE_RECORD, index++) {
            if (!some || marks[index]) {
                ok = gwide_sort_record(r, index, plans);
            }
        }
    } else {
        gwide_stage = "sort_read";
    }
    if (ok) {
        ++gwide_sorts;
    }
    LeaveCriticalSection((CRITICAL_SECTION *)(w + GWIDE_LIST_LOCK));
    gwide_step_qpc = gwide_qpc() - started;
    gwide_sort_qpc += gwide_step_qpc;
    return ok;
}
static void gwide_publish(void *worker, unsigned char reset) {
    gwide_publish_fn inner = gwide_inner ? gwide_inner : (gwide_publish_fn)(void *)(X4P(GWIDE_PUBLISH));
    if (gwide_mode != GWIDE_MODE_SORT || !InterlockedCompareExchange(&gwide_active, 0, 0) || gwide_permuted ||
        reset) {
        if (gwide_permuted) {
            gwide_fail("sort_unsettled");
        }
        inner(worker, reset);
        return;
    }
    CRITICAL_SECTION *ready = (CRITICAL_SECTION *)((unsigned char *)worker + GWIDE_READY_LOCK);
    int ok = 0;
    EnterCriticalSection(ready);
    __try {
        inner(worker, reset);
        ok = gwide_sort_apply((unsigned char *)worker);
    } __finally {
        LeaveCriticalSection(ready);
        if (!ok) {
            gwide_fail(AbnormalTermination() ? "sort_exception" : gwide_stage);
        }
    }
}
/* Idle worker only: every permuted vector back into address order. 1 settled (or nothing to do), 0 busy, -1
 * changed. */
static int gwide_settle_worker(unsigned char *w) {
    if (!gwide_permuted) {
        return 1;
    }
    int result = 0;
    uint64_t started = gwide_qpc();
    EnterCriticalSection((CRITICAL_SECTION *)(w + GWIDE_READY_LOCK));
    if (*(volatile unsigned char *)(w + GWIDE_READY) == 1) {
        result = 1;
        EnterCriticalSection((CRITICAL_SECTION *)(w + GWIDE_LIST_LOCK));
        for (unsigned k = gwide_sorted_count; k--;) {
            const gwide_sorted_t *t = &gwide_sorted[k];
            uintptr_t g[2];
            const uint32_t *perm = gwide_perm + t->first;
            unsigned n = t->count;
            unsigned char *groups = (unsigned char *)t->begin;
            if (!gwide_vector((const void *)(t->record + 8), GWIDE_GROUP, GWIDE_GROUPS_MAX, g) ||
                g[0] != t->begin || g[1] != t->end) {
                result = -1;
                continue;
            }
            for (unsigned i = 0; i < n; i++) {
                memcpy(gwide_scratch + (size_t)perm[i] * GWIDE_GROUP, groups + (size_t)i * GWIDE_GROUP,
                       GWIDE_GROUP);
            }
            memcpy(groups, gwide_scratch, (size_t)n * GWIDE_GROUP);
            if (!gwide_remap(groups, n, perm) || gwide_zones_hash(groups, n) != t->zones) {
                result = -1;
            }
        }
        gwide_sorted_count = gwide_perm_used = 0;
        gwide_permuted = 0;
        ++gwide_settles;
        LeaveCriticalSection((CRITICAL_SECTION *)(w + GWIDE_LIST_LOCK));
    }
    LeaveCriticalSection((CRITICAL_SECTION *)(w + GWIDE_READY_LOCK));
    /* A busy worker's tries (the stop's wait) are not the step's cost. */
    if (result) {
        uint64_t spent = gwide_qpc() - started;
        gwide_sort_qpc += spent;
        gwide_step_qpc += spent;
        if (gwide_step_qpc > gwide_step_qpc_max) {
            gwide_step_qpc_max = gwide_step_qpc;
        }
    }
    if (result < 0) {
        gwide_stage = "sort_changed";
    }
    return result;
}
/* MoveWorker, after the gated Gravidar frame joined its pass (before the AI schedule's settle). */
static int gwide_settle(void) {
    if (!gwide_permuted) {
        return 1;
    }
    unsigned char *w = NULL;
    read_local(X4P(GWIDE_WORKER), &w, 8);
    int state = w ? gwide_settle_worker(w) : -1;
    if (state == 1) {
        return 1;
    }
    if (!state) {
        gwide_stage = "sort_busy";
    }
    gwide_fail(gwide_stage);
    return 0;
}
