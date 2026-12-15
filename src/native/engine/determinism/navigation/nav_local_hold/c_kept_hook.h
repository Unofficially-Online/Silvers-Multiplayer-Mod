/* The UI thread holds refreshes in its local phases. Other calls use the trampoline. */
static __attribute__((noinline)) uint64_t nrw_hook(void *nav, void *a2, void *a3, void *a4) {
    const DWORD me = GetCurrentThreadId();
    const int ui = me == ui_thread;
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
    return ((nrw_fn)(void *)(nrw_page + NRW_TRAMP))(nav, a2, a3, a4);
}
