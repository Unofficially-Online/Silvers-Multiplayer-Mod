/* Gravidar wide, part: arming, check, restore and the status row. */

/* Before the first admitted frame, on the UI thread (idempotent on a loading-UI reload).
 * 'wide' patches the wide-list apply call; 'sort' needs the gated Gravidar publish. */
static int gwide_arm(int mode, int gated) {
    if (gwide_armed) {
        return stats.active && gwide_mode == mode && (mode != GWIDE_MODE_WIDE || gwide_installed);
    }
    if ((mode != GWIDE_MODE_WIDE && mode != GWIDE_MODE_SORT) || !stats.active || (boot_mode && boot_phase) ||
        stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (mode == GWIDE_MODE_WIDE && (!thunk || !thunk_slot_ready(GWIDE_THUNK))) {
        gwide_stage = "thunk";
        return 0;
    }
    if (mode == GWIDE_MODE_SORT && (!gated || !world_identity_installed)) {
        gwide_stage = "needs";
        return 0;
    }
    if (!gwide_pinned() || (mode == GWIDE_MODE_SORT && !gwide_sort_pinned())) {
        gwide_stage = "pins";
        return 0;
    }
    if (mode == GWIDE_MODE_WIDE && !gwide_prepare()) {
        gwide_stage = "site";
        return 0;
    }
    gwide_pending = gwide_last = 0;
    gwide_record = NULL;
    gwide_hint = 0;
    gwide_calls = gwide_kept = gwide_entries = gwide_flushes = gwide_direct = gwide_max = gwide_late = 0;
    gwide_failures = 0;
    gwide_sorted_count = gwide_perm_used = 0;
    gwide_permuted = 0;
    gwide_sorts = gwide_settles = gwide_moved = gwide_sectors = gwide_unmapped = 0;
    gwide_order_hash = 0;
    gwide_unnamed_now = gwide_sort_qpc = gwide_step_qpc = gwide_step_qpc_max = 0;
    gwide_plan_flush();
    gwide_plan_hits = gwide_plan_misses = gwide_plan_flushes = gwide_plan_asks = 0;
    gwide_mode = mode;
    InterlockedExchange(&gwide_active, 1);
    if (mode == GWIDE_MODE_WIDE && !gwide_swap(gwide_original_rel, gwide_patched_rel)) {
        InterlockedExchange(&gwide_active, 0);
        gwide_mode = GWIDE_MODE_OFF;
        gwide_stage = "swap";
        return 0;
    }
    gwide_installed = mode == GWIDE_MODE_WIDE;
    gwide_armed = 1;
    gwide_restored = 0;
    gwide_stage = "armed";
    return 1;
}
/* Main-thread tick check; any failure stops the gate with reason 150. */
static int gwide_check(void) {
    if (InterlockedCompareExchange64(&gwide_failures, 0, 0)) {
        return 0;
    }
    const char *why = !gwide_owned() ? "call_changed"
                      : !gwide_pinned() || (gwide_mode == GWIDE_MODE_SORT && !gwide_sort_pinned())
                              ? "pins_changed"
                              : NULL;
    if (why) {
        gwide_fail(why);
        return 0;
    }
    return 1;
}
static void gwide_restore(void) {
    if (!gwide_armed) {
        return;
    }
    InterlockedExchange(&gwide_active, 0);
    if (gwide_installed && gwide_swap(gwide_patched_rel, gwide_original_rel)) {
        gwide_installed = 0;
    }
    /* A pass may still run on the permuted groups: wait for it (bounded). */
    unsigned char *w = NULL;
    read_local(X4P(GWIDE_WORKER), &w, 8);
    for (ULONGLONG started = GetTickCount64(); w && gwide_permuted; Sleep(1)) {
        if (gwide_settle_worker(w) < 0 || GetTickCount64() - started >= 5000) {
            break;
        }
    }
    gwide_restored = !gwide_installed && !gwide_permuted;
}

/* ---- Status row ---- */

static int gwide_status(char *out, size_t cap) {
    uint64_t longest = gwide_qpc_us(gwide_step_qpc_max);
    status_row row = status_begin(out, cap);
    status_text(&row, "mode",
                gwide_mode == GWIDE_MODE_WIDE   ? "wide"
                : gwide_mode == GWIDE_MODE_SORT ? "sort"
                                                : "off");
    status_int(&row, "armed", gwide_armed);
    status_int(&row, "installed", gwide_installed);
    status_int(&row, "active", gwide_active);
    status_int(&row, "restored", gwide_restored);
    status_u64(&row, "calls", gwide_calls);
    status_u64(&row, "kept", gwide_kept);
    status_u64(&row, "entries", gwide_entries);
    status_u64(&row, "direct", gwide_direct);
    status_u64(&row, "flushes", gwide_flushes);
    status_u64(&row, "late", gwide_late);
    status_u64(&row, "max", gwide_max);
    status_uint(&row, "pending", gwide_pending);
    status_u64(&row, "sorts", gwide_sorts);
    status_u64(&row, "settles", gwide_settles);
    status_u64(&row, "sectors", gwide_sectors);
    status_u64(&row, "moved", gwide_moved);
    status_u64(&row, "unnamed", gwide_unmapped);
    status_hex64(&row, "order", gwide_order_hash);
    status_int(&row, "permuted", gwide_permuted);
    status_text(&row, "stage", gwide_stage);
    status_i64(&row, "failures", gwide_failures);
    status_uint(&row, "unnamed_now", gwide_unnamed_now > UINT_MAX ? UINT_MAX : gwide_unnamed_now);
    status_key(&row, "sort_us");
    status_append_u64(&row, gwide_qpc_us(gwide_sort_qpc));
    status_append_text(&row, "/");
    status_append_uint(&row, longest > UINT_MAX ? UINT_MAX : longest);
    status_key(&row, "plans");
    status_append_u64(&row, gwide_plan_hits);
    status_append_text(&row, "/");
    status_append_u64(&row, gwide_plan_misses);
    status_u64(&row, "asks", gwide_plan_asks);
    return status_end(&row);
}
