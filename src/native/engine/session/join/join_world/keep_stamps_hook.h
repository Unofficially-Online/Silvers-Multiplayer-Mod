/* Join world part: the keep-stamps hold in X4's PropagateCacheFlags calls (join_pcf_hook). Included by
 * session/join/join_world.h only. */

/* ---- The keep-stamps hold ---- */

/* native_gate_join_keep_stamps (a join default): a navigation controller's stamp is written only while the
 * game time is past it and the read bank differs from its cursor. A load leaves every component pending, so
 * the joiner's first republication asks each object for its transform and stamps controllers the session
 * leaves alone. The admission lists the NAV controllers with relation 0 that the session has neither pending
 * (PEND) nor under a due cache specification of an ancestor (SPEC). In step T+1 alone this hook on
 * PropagateCacheFlags' call sites sets a listed controller's cursor to the read bank around X4's call and
 * puts it back after it. The transforms returned are the same, since the getter reads the bank by the global
 * selector. Status keep_stamps=on:listed:held set:pending:spec:missing:over:seen:kept. Windows only (the call
 * sites). */
#define JOIN_KS_MAX 1024u
#define JOIN_KS_CURSOR 0xc8u
#define JOIN_KS_SELECTOR 0x38f4ee4u /* g_PathingStateBufferIndex (JOIN_READ_SELECTOR, PATH_DET_READ_BANK) */
/* The hold's list: built at the admission on the main thread; read by join_pcf_hook on X4's frame threads,
 * whose counters are Interlocked. */
static int join_ks_on;
static unsigned char *join_ks_controller[JOIN_KS_MAX];
static uint32_t join_ks_n;
static volatile LONG64 join_ks_tick, join_ks_seen, join_ks_kept; /* the step the hold acts in (T+1; 0 none) */
static uint64_t join_ks_listed, join_ks_pending, join_ks_spec, join_ks_missing, join_ks_over;
static int join_ks_has(const unsigned char *controller) {
    uint32_t lo = 0, hi = join_ks_n;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        if (join_ks_controller[mid] < controller) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return lo < join_ks_n && join_ks_controller[lo] == controller;
}
static volatile LONG64 join_pcf_calls, join_pcf_dropped;
static void join_pcf_native(void *object, uint32_t view, const uint32_t *flags) {
    ((void (*)(void *, uint32_t, const uint32_t *))(void *)(X4P(JOIN_PCF_FN)))(object, view, flags);
}
static void (*join_pcf_call)(void *, uint32_t, const uint32_t *) = join_pcf_native; /* tests replace it */
static __attribute__((noinline)) void join_pcf_hook(void *object, uint32_t view, const uint32_t *flags) {
    InterlockedIncrement64(&join_pcf_calls);
    /* native_gate_join_keep_stamps: step T+1 alone */
    if (object && join_ks_n && (uint64_t)InterlockedCompareExchange64(&join_ks_tick, 0, 0) == stats.issued) {
        unsigned char *c = NULL;
        if (join_read((unsigned char *)object + JOIN_CONTROLLER, &c, 8) && c && join_ks_has(c)) {
            const uint32_t bank = *(volatile uint32_t *)(X4P(JOIN_KS_SELECTOR));
            uint32_t cursor = 0;
            InterlockedIncrement64(&join_ks_seen);
            if (bank <= 1u && join_read(c + JOIN_KS_CURSOR, &cursor, 4) && cursor != bank) {
                *(volatile uint32_t *)(c + JOIN_KS_CURSOR) = bank;
                join_pcf_call(object, view, flags);
                if (*(volatile uint32_t *)(c + JOIN_KS_CURSOR) == bank) {
                    *(volatile uint32_t *)(c + JOIN_KS_CURSOR) = cursor;
                }
                InterlockedIncrement64(&join_ks_kept);
                return;
            }
        }
    }
    if (flags && (*flags & 8u)) {
        for (unsigned i = 0; i < join_watch.n && i < JOIN_WATCH_MAX; i++) {
            if (!object || join_watch.object[i] != (unsigned char *)object) {
                continue;
            }
            const LONG k = InterlockedIncrement(&join_pcf_n) - 1;
            if (k < 0 || (ULONG)k >= JOIN_PCF_ROWS) {
                InterlockedIncrement64(&join_pcf_dropped);
                break;
            }
            const uintptr_t ret = (uintptr_t)__builtin_return_address(0);
            join_pcf_rows[k] = (join_pcf_row){
                    stats.issued, ret >= (uintptr_t)image ? (uint32_t)(X4R(ret)) : 0u, *flags, view, i};
            break;
        }
    }
    join_pcf_call(object, view, flags);
}
