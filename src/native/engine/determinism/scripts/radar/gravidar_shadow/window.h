/* Gravidar shadow, part: the window from the publish to the pathing join, and the hooks that copy or read in
 * it. */

/* A hook's way in: 1 inside an open window (the close waits for it to leave). */
static int gshadow_enter(void) {
    if (!*(volatile LONG *)&gshadow_open) {
        return 0;
    }
    InterlockedIncrement(&gshadow_active);
    if (InterlockedCompareExchange(&gshadow_open, 0, 0)) {
        return 1;
    }
    InterlockedDecrement(&gshadow_active);
    return 0;
}
static void gshadow_leave(void) {
    InterlockedDecrement(&gshadow_active);
}
static void gshadow_fail(void) {
    InterlockedIncrement64(&gshadow_failures);
    InterlockedIncrement64(&gravidar_failures);
}
/* The refresh's lookup (the bucket lock held by the caller). */
static void *gshadow_lookup(void *worker, uint64_t id) {
    gshadow_lookup_fn original = gshadow_original;
    if (!gshadow_enter()) {
        return original(worker, id);
    }
    InterlockedIncrement64(&gshadow_lookups);
    AcquireSRWLockShared(&gshadow_lock);
    const gshadow_entry *pin = gshadow_find(id, NULL);
    void *unit = pin ? pin->pinned : NULL;
    ReleaseSRWLockShared(&gshadow_lock);
    if (!pin) {
        unit = original(worker, id);
    }
    /* A pinned unit was active when it was pinned and its copy was filed first (gshadow_replacing): it is not
     * read again (the node no longer holds it). */
    void *vt = pin ? gshadow_active_vt : NULL;
    if (unit && !pin) {
        memcpy(&vt, unit, 8);
    }
    /* None or passive: the same path in the refresh. */
    if (!unit || vt != gshadow_active_vt) {
        gshadow_leave();
        return unit;
    }
    const gshadow_entry *e = gshadow_snap(id, unit, &gshadow_cors);
    if (!e) {
        gshadow_fail();
        gshadow_leave();
        return pin ? NULL : unit;
    }
    gshadow_standin_t *s = &gshadow_standin;
    if (!s->ready) {
        memset(s->unit, 0, sizeof(s->unit));
        InitializeCriticalSection((CRITICAL_SECTION *)(s->unit + 0x18));
        s->ready = 1;
    }
    const uint64_t *begin = e->ids, *end = e->ids + e->count;
    memcpy(s->unit, &vt, 8);
    memcpy(s->unit + 8, &id, 8);
    memcpy(s->unit + 0x68, &begin, 8);
    memcpy(s->unit + 0x70, &end, 8);
    memcpy(s->unit + 0x78, &end, 8);
    memcpy(s->unit + 0xa8, e->time, 24);
    InterlockedIncrement64(&gshadow_shadowed);
    gshadow_leave();
    return s->unit;
}
/* The maker's create path (the bucket lock held): the node's active unit copied and pinned before it is
 * replaced. */
static void gshadow_replacing(void *old, void *worker, void *object) {
    (void)worker;
    if (!old || !object || !gshadow_enter()) {
        return;
    }
    void *vt = NULL;
    memcpy(&vt, old, 8);
    if (vt == gshadow_active_vt) {
        uint64_t id;
        memcpy(&id, (const unsigned char *)object + X4_OFF_COMPONENT_RUNTIME_ID, 8);
        if (!gshadow_snap(id, old, &gshadow_replaced) || !gshadow_pin(id, old)) {
            gshadow_fail();
        }
    }
    gshadow_leave();
}
/* Slot 7 (gravidar_unit), before the unit is written. After the window's close (the pass goes on past the
 * pathing join) a copy of the unit is only marked written, for the verify. */
static volatile LONG gshadow_marking; /* from a window's close to the next open: the verify's marks */
static void gshadow_mark(uint64_t id, void *unit) {
    AcquireSRWLockShared(&gshadow_lock);
    gshadow_entry *e = gshadow_find(id, unit);
    if (e) {
        InterlockedExchange(&e->written, 1);
    }
    ReleaseSRWLockShared(&gshadow_lock);
}
static void gshadow_cow(void *unit) {
    uint64_t id;
    memcpy(&id, (const unsigned char *)unit + 8, 8);
    if (!gshadow_enter()) {
        if (*(volatile LONG *)&gshadow_marking) {
            gshadow_mark(id, unit);
        }
        return;
    }
    const gshadow_entry *e = gshadow_snap(id, unit, &gshadow_cows);
    if (!e) {
        gshadow_fail();
    } else {
        InterlockedExchange(&((gshadow_entry *)e)->written, 1);
    }
    gshadow_leave();
}
/* At the publish, the Gravidar thread held at Run's first lock: a new, empty table. */
static void gshadow_window_open(void) {
    if (!gshadow_installed) {
        return;
    }
    InterlockedExchange(&gshadow_marking, 0);
    AcquireSRWLockExclusive(&gshadow_lock);
    if (!++gshadow_gen) {
        gshadow_gen = 1;
    }
    gshadow_chunk_now = NULL;
    gshadow_entries = gshadow_ids = 0;
    ReleaseSRWLockExclusive(&gshadow_lock);
    ++gshadow_windows;
    InterlockedExchange(&gshadow_open, 1);
}
/* At the pathing join (gravidar_hold_end): no reader is left; the hooks pass through once those inside have
 * left. */
static void gshadow_window_close(void) {
    if (!*(volatile LONG *)&gshadow_open) {
        return;
    }
    InterlockedExchange(&gshadow_marking, 1); /* before the close: a write after it is marked */
    InterlockedExchange(&gshadow_open, 0);
    for (unsigned spins = 0; InterlockedCompareExchange(&gshadow_active, 0, 0); spins++) {
        if (spins < 4096) {
            YieldProcessor();
        } else {
            SwitchToThread();
        }
    }
}
