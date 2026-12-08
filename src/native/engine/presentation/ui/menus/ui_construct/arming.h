/* UI construct, part: the construction ID counter, put back at the edges of this client's UI
 * work; the pins, the binding of X4's functions and the reset at arming. */

/* ---- The construction ID counter ---- */

/* X4's counter and its lock. */
static volatile uint64_t *uicons_cid_counter(void) {
    return (volatile uint64_t *)(X4B(pnat_base, UICONS_CID_COUNTER));
}
static CRITICAL_SECTION *uicons_cid_lock(void) {
    return (CRITICAL_SECTION *)(void *)(X4B(pnat_base, UICONS_CID_LOCK));
}
/* The counter is kept: armed, not stopped, on the UI thread. */
static int uicons_cid_live(void) {
    return uicons_cid_on && uibuild_armed && !uirep_stopped && GetCurrentThreadId() == ui_thread;
}
/* Its value now is the canonical one. */
static void uicons_cid_snapshot(void) {
    EnterCriticalSection(uicons_cid_lock());
    uicons_cid_canon = *uicons_cid_counter();
    LeaveCriticalSection(uicons_cid_lock());
    uicons_cid_window = 1;
}
/* The draws since the snapshot go back. */
static void uicons_cid_rewind(void) {
    if (!uicons_cid_window) {
        return;
    }
    EnterCriticalSection(uicons_cid_lock());
    uint64_t now = *uicons_cid_counter();
    if (now > uicons_cid_canon) {
        InterlockedExchangeAdd64(&uicons_cid_rewound, (LONG64)(now - uicons_cid_canon));
        InterlockedIncrement64(&uicons_cid_rewinds);
        *uicons_cid_counter() = uicons_cid_canon;
    }
    LeaveCriticalSection(uicons_cid_lock());
}
/* uirep_ui_move: this client's UI move starts, the simulation ran before so the counter is canonical; or it
 * ends, and its draws go back. */
static void uicons_cid_ui(int enter) {
    if (!uicons_cid_live()) {
        uicons_cid_window = 0;
        return;
    }
    if (enter) {
        uicons_cid_snapshot();
    } else {
        uicons_cid_rewind();
        uicons_cid_window = 0;
    }
}
/* gate.runtime_ids_probe: the probe's frame (applies, every client alike) starts, so local draws before it go
 * back; or it ends. */
static void uicons_cid_probe(int on) {
    if (!uicons_cid_live() || !uicons_cid_window) {
        return;
    }
    if (on) {
        uicons_cid_rewind();
    } else {
        uicons_cid_snapshot();
    }
}

/* ---- Arming ---- */

/* 1 when the pins hold and the station's vtable slots are the pinned functions. */
static int uicons_pins(void) {
    for (unsigned i = 0; i < UICONS_PINS; i++) {
        if (!hash_ok(X4P(uicons_pin_table[i].rva), uicons_pin_table[i].size, uicons_pin_table[i].sha)) {
            pin_failed_rva = uicons_pin_table[i].rva;
            return 0;
        }
    }
    unsigned char *slot = NULL;
    memcpy(&slot, X4P(UICONS_STATION_VTABLE) + 8u * UICONS_PLANNED_SLOT, 8);
    if (slot != X4P(UICONS_PLANNED_FN)) {
        pin_failed_rva = UICONS_STATION_VTABLE;
        return 0;
    }
    memcpy(&slot, X4P(UICONS_STATION_VTABLE) + 8u * UICONS_OWNER_SLOT, 8);
    if (slot != X4P(UICONS_OWNER_FN)) {
        pin_failed_rva = UICONS_STATION_VTABLE;
        return 0;
    }
    return 1;
}
/* X4's functions this module calls. */
static void uicons_bind_image(void) {
    uicons_fn = (uicons_fns){
            .holomap = (void *(*)(uint64_t))(void *)(X4P(UICONS_HOLOMAP_OF)),
            .macro = (void *(*)(void *, const void *, uint64_t))(void *)(X4P(UICONS_MACRO_LOOKUP)),
            .counts = (void (*)(uicons_counts1 *, uint64_t, size_t, uint64_t, uint64_t))(
                    void *)(X4P(UICONS_LOADOUT_COUNTS)),
            .loadout = (void (*)(uicons_loadout1 *, uint64_t, size_t, uint64_t, uint64_t))(
                    void *)(X4P(UICONS_LOADOUT)),
            .upgrade_empty = (unsigned char (*)(const void *))(void *)(X4P(UICONS_UPGRADE_EMPTY)),
            .upgrade_init = (void *(*)(void *))(void *)(X4P(UICONS_UPGRADE_INIT)),
            .upgrade_free = (void (*)(void *))(void *)(X4P(UICONS_UPGRADE_FREE)),
            .upgrade_from =
                    (void (*)(void *, void *, const uicons_loadout1 *))(void *)(X4P(UICONS_UPGRADE_FROM)),
            .build_context = (void **(*)(void *, void **))(void *)(X4P(UICONS_BUILD_CONTEXT)),
            .allocate =
                    (void *(*)(size_t, uint64_t, uint64_t, uint64_t, uint32_t))(void *)(X4P(UICONS_ALLOCATE)),
            .build_task = (void *(*)(void *, void **, void **, void *, void *, uint32_t, uint64_t))(
                    void *)(X4P(UICONS_BUILD_TASK))};
}
/* The counters and the window at arming. */
static void uicons_reset(void) {
    uicons_captured = uicons_refused = uicons_ran = uicons_valid = uicons_skipped = 0;
    uicons_last_why = "-";
    uicons_cid_window = 0;
    uicons_cid_rewound = uicons_cid_rewinds = 0;
}
