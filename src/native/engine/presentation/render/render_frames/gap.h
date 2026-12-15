/* Render frames, part: the slot table's mask, the pass holds and the dt word of a render-only frame;
 * closing the gap and restore. */

/* ---- The slot table ---- */

static int rf_mask_apply(void) {
    unsigned char *table = NULL;
    int loading = 1;
    if (!read_local(X4P(TABLE_RVA), &table, 8) || !table || !read_local(table + RF_LOADING, &loading, 4) ||
        loading) {
        return rf_fail("table");
    }
    if (!read_local(table, rf_saved, sizeof(rf_saved)) || !rf_saved[RF_RENDER_SLOT]) {
        return rf_fail("render_slot");
    }
    rf_table = table;
    rf_masked_count = 0;
    rf_masked = 1;
    for (unsigned i = 0; i < RF_SLOTS; i++) {
        if (i == RF_RENDER_SLOT || !rf_saved[i]) {
            continue;
        }
        if (InterlockedCompareExchangePointer((void *volatile *)(table + 8 * i), NULL, rf_saved[i]) !=
            rf_saved[i]) {
            rf_saved[i] = NULL;
            return rf_fail("table_changed");
        }
        ++rf_masked_count;
    }
    return 1;
}
static int rf_mask_intact(void) {
    if (!rf_masked) {
        return 1;
    }
    void *now[RF_SLOTS];
    if (!read_local(rf_table, now, sizeof(now)) || now[RF_RENDER_SLOT] != rf_saved[RF_RENDER_SLOT]) {
        return 0;
    }
    for (unsigned i = 0; i < RF_SLOTS; i++) {
        if (i != RF_RENDER_SLOT && rf_saved[i] && now[i]) {
            return 0;
        }
    }
    return 1;
}
/* Every masked entry back by CAS (MoveWorker past its slot loop); a foreign value stays. */
static int rf_mask_restore(void) {
    if (!rf_masked) {
        return 1;
    }
    int ok = 1;
    for (unsigned i = 0; i < RF_SLOTS; i++) {
        if (i == RF_RENDER_SLOT || !rf_saved[i]) {
            continue;
        }
        if (InterlockedCompareExchangePointer((void *volatile *)(rf_table + 8 * i), rf_saved[i], NULL) !=
            NULL) {
            ok = 0;
        } else {
            rf_saved[i] = NULL;
        }
    }
    if (ok) {
        rf_masked = 0;
        rf_masked_count = 0;
    }
    return ok;
}
/* A synced pass that runs right now (not held, its ready byte 0). No extra frame starts beside one: a frame
 * may ask live objects for transforms that X4 caches without a lock, and the display layers swap pose blocks
 * the passes read. The frames' places already rule it out; this check counts a look (pass_live, expected 0).
 */
static uint64_t rf_pass_live;
static int rf_pass_running(void) {
    for (int i = 0; i < 2; i++) {
        mt_pass *p = i ? &mt_region : &mt_traffic;
        unsigned char *task;
        if (p->mode == MT_SYNC && !p->held && (task = mt_task(p)) && !mt_ready(p, task)) {
            return 1;
        }
    }
    return 0;
}

/* ---- The pass holds (MoveWorker parked in its frame-start wait, passes joined) ---- */

static void rf_hold(void) {
    if (mt_traffic.mode == MT_SYNC && mt_task(&mt_traffic) && !mt_traffic.held) {
        mt_hold(&mt_traffic);
        rf_held_traffic = 1;
        ++rf_holds;
    }
    if (mt_region.mode == MT_SYNC && mt_task(&mt_region) && !mt_region.held) {
        mt_hold(&mt_region);
        rf_held_region = 1;
        ++rf_holds;
    }
}
static int rf_release_holds(int wait) {
    if (!rf_held_traffic && !rf_held_region) {
        return 1;
    }
    if (wait) {
        /* The last render-only frame's tail kicks must have passed (found the bytes at 0). */
        ULONGLONG started = GetTickCount64();
        while (!mt_worker_parked()) {
            if (GetTickCount64() - started >= RF_PARK_MS) {
                return rf_fail("worker_park");
            }
            SwitchToThread();
        }
    }
    if (rf_held_traffic) {
        mt_unhold(&mt_traffic);
        rf_held_traffic = 0;
    }
    if (rf_held_region) {
        mt_unhold(&mt_region);
        rf_held_region = 0;
    }
    return 1;
}

/* ---- The dt word for one FrameTick ---- */

static int rf_dt_zero_set(void) {
    static const double zero = 0.0;
    uint64_t z;
    memcpy(&z, &zero, 8);
    if ((uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(RF_DT_WORD)), (LONG64)z,
                                               (LONG64)fixed_dt_bits) != fixed_dt_bits) {
        return rf_fail("dt_word");
    }
    rf_dt_zero = 1;
    return 1;
}
static int rf_dt_back(void) {
    if (!rf_dt_zero) {
        return 1;
    }
    static const double zero = 0.0;
    uint64_t z;
    memcpy(&z, &zero, 8);
    if ((uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(RF_DT_WORD)), (LONG64)fixed_dt_bits,
                                               (LONG64)z) != z) {
        return rf_fail("dt_word_back");
    }
    rf_dt_zero = 0;
    return 1;
}
/* Close the gap before a step (MoveWorker joined): holds back, then the table. */
static int rf_close_gap(void) {
    if (!rf_gap) {
        return 1;
    }
    stall_end_gap(); /* presentation/ui/stall_ui.h */
    int ok = rf_release_holds(1) && rf_mask_restore();
    if (!ok) {
        return rf_fail("restore");
    }
    rf_gap = 0;
    rf_stage = "step";
    return 1;
}
/* finish(): everything back, whatever thread stops (a foreign value is never overwritten). */
static void rf_restore(void) {
    stall_unlisten();
    InterlockedExchange(&rf_frame_open, 0);
    int ok = rf_dt_back();
    if (!rf_release_holds(0)) {
        ok = 0;
    }
    if (!rf_mask_restore()) {
        ok = 0;
    }
    rf_gap = 0;
    rf_restored = ok;
    if (rf_fps && strcmp(rf_stage, "failed")) {
        rf_stage = "stopped";
    }
}
