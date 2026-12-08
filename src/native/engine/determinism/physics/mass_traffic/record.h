/* Mass traffic, part: the region thread's wait for the park (native_gate_tempzone_record).
 * The MoveWorker kicks the region pass and parks right after, so the pass's first cells could come before the
 * park was counted. The region thread waits for it here, at most MT_RECORD_WAIT_US: every request of a synced
 * pass is then a synced request on every client. */

#define MT_RECORD_WAIT_US 20000u
/* this thread is the RegionManager (by its X4 name); -1 not asked */
static _Thread_local int mt_region_self = -1;
static volatile LONG64 mt_record_waits, mt_record_wait_max_us;
static int mt_on_region_thread(void) {
    if (mt_region_self < 0) {
        typedef LONG(WINAPI * name_fn)(HANDLE, PWSTR *);
        name_fn describe =
                (name_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription");
        PWSTR name = NULL;
        mt_region_self = describe && describe(GetCurrentThread(), &name) >= 0 && name &&
                         !wcscmp(name, mt_region.thread);
        if (name) {
            LocalFree(name);
        }
    }
    return mt_region_self;
}
/* 1: a region request now is part of the synced pass. 0: the pass is not synced, or another thread asks.
 * 2: the region thread's synced pass, but the MoveWorker did not park in time or the world is going. */
static int mt_region_synced_now(void) {
    if (!InterlockedCompareExchange(&mt_active, 0, 0) || mt_region.mode != MT_SYNC) {
        return 0;
    }
    if (mt_worker_parked()) {
        return 1;
    }
    if (!mt_on_region_thread()) {
        return 0;
    }
    LARGE_INTEGER frequency, t0, t;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&t0);
    for (;;) {
        uint32_t flags = 0;
        if (read_local(X4P(MT_APP_FLAGS), &flags, sizeof(flags)) && (flags & MT_TEARDOWN)) {
            return 2;
        }
        QueryPerformanceCounter(&t);
        const LONG64 us = frequency.QuadPart
                                  ? (LONG64)((t.QuadPart - t0.QuadPart) * 1000000 / frequency.QuadPart)
                                  : (LONG64)MT_RECORD_WAIT_US;
        if (mt_worker_parked()) {
            InterlockedIncrement64(&mt_record_waits);
            if (us > InterlockedCompareExchange64(&mt_record_wait_max_us, 0, 0)) {
                InterlockedExchange64(&mt_record_wait_max_us, us);
            }
            return 1;
        }
        if (us >= (LONG64)MT_RECORD_WAIT_US) {
            return 2;
        }
        SwitchToThread();
    }
}
static void mt_record_wait_stats(LONG64 *waits, LONG64 *max_us) {
    *waits = InterlockedCompareExchange64(&mt_record_waits, 0, 0);
    *max_us = InterlockedCompareExchange64(&mt_record_wait_max_us, 0, 0);
}
