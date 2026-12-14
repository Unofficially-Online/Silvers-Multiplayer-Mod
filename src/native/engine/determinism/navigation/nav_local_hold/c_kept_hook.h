/* Nav local hold, C build only (Rust since part 2): X4's refresh entered through the
 * stub. */

/* ---- The hook's dispatch ---- */

/* X4's refresh, entered through the stub: the store owner, the hold, then the watch; else X4's original. */
static __attribute__((noinline)) uint64_t nrw_hook(void *nav, void *a2, void *a3, void *a4) {
    const DWORD me = GetCurrentThreadId();
    const int ui = me == ui_thread;
    if ((nst_counting || nst_owner_on) && !nst_walk_call(me)) {
        double now = 0.0;
        nrw_before b;
        const int have_now = nrw_thread_now(&now);
        nrw_read_before((const unsigned char *)nav, *nrw_selector, have_now, now, &b);
        if (b.ok && b.refresh) {
            const int held = nst_holds(me);
            const uintptr_t caller = X4R((uintptr_t)__builtin_return_address(0));
            if (nst_counting) {
                nst_note(me, caller, (uintptr_t)nav, held, stats.issued);
            }
            if (held) {
                if (nrw_watching && nrw_to && stats.issued >= nrw_from && stats.issued <= nrw_to &&
                    (!nrw_owner_only || b.owner == nrw_owner_only)) {
                    char frames[NRW_FRAMES * 12 + 4];
                    frames[0] = 0;
                    if (nrw_owner_only) {
                        nrw_frames(frames, sizeof(frames));
                    }
                    char row[600];
                    const int n = nrw_row_kind(row, sizeof(row), "NAV_REFRESH", stats.issued, ui, caller, &b,
                                               0, 1, "owner", frames);
                    if (n) {
                        nrw_append(row, n);
                    } else {
                        InterlockedIncrement64(&nrw_dropped);
                    }
                }
                return 0; /* as the original returns when the cursor is current: nothing written */
            }
        }
    }
    if (ui && nlh_on) {
        const unsigned scope = nlh_scope();
        if (scope) {
            double now = 0.0;
            nrw_before b;
            const int have_now = nrw_thread_now(&now);
            if (nlh_hold((const unsigned char *)nav, scope, *nrw_selector, have_now, now, stats.issued,
                         X4R((uintptr_t)__builtin_return_address(0)), &b)) {
                return 0; /* as the original returns when the cursor is current: nothing written */
            }
        }
    }
    if (!nrw_watching) {
        return ((nrw_fn)(void *)(nrw_page + NRW_TRAMP))(nav, a2, a3, a4);
    }
    InterlockedIncrement64(ui ? &nrw_calls_ui : &nrw_calls_other);
    uint32_t sel = 0;
    double now = 0.0;
    nrw_before b;
    const int have_now = nrw_thread_now(&now);
    sel = *(volatile uint32_t *)(X4P(NRW_SELECTOR));
    nrw_read_before((const unsigned char *)nav, sel, have_now, now, &b);
    const uintptr_t caller = X4R((uintptr_t)__builtin_return_address(0));
    const uint64_t result = ((nrw_fn)(void *)(nrw_page + NRW_TRAMP))(nav, a2, a3, a4);
    if (b.ok && b.refresh) {
        InterlockedIncrement64(ui ? &nrw_refresh_ui : &nrw_refresh_other);
        const uint32_t after = *(volatile uint32_t *)((unsigned char *)nav + NRW_CURSOR);
        const int won = after == sel;
        if (!won) {
            InterlockedIncrement64(&nrw_lost);
        }
        const uint64_t tick = stats.issued;
        if (nrw_to && tick >= nrw_from && tick <= nrw_to && (!nrw_owner_only || b.owner == nrw_owner_only)) {
            char frames[NRW_FRAMES * 12 + 4];
            frames[0] = 0;
            if (nrw_owner_only) {
                nrw_frames(frames, sizeof(frames));
            }
            char row[512];
            const int n = nrw_row(row, sizeof(row), tick, ui, caller, &b, won, frames);
            if (n) {
                nrw_append(row, n);
            } else {
                InterlockedIncrement64(&nrw_dropped);
            }
        }
    }
    return result;
}
