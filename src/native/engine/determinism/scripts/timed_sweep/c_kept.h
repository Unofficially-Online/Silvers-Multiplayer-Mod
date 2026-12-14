/* Timed sweep, kept C part (both builds; RESHAPE CORE-REQUESTS timed_sweep): X4 enters tsw_entry through a
 * jump at the sweep's entry (an entry-jump site, which the core does not offer); the pins, the page, the
 * jumps, arming and the intact check. */
__attribute__((noinline)) static void tsw_entry(void *list) {
    tsw_dispatch(list);
}

/* ---- Install ---- */

static int tsw_pins(void) {
    return image && !memcmp(X4P(TSW_ENTRY), tsw_pin_a, TSW_PIN_A) &&
           !memcmp(X4P(TSW_ENTRY) + TSW_PIN_B_AT, tsw_pin_b, TSW_PIN_B);
}
static unsigned char *tsw_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(TSW_ENTRY)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(TSW_ENTRY));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static void tsw_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}
/* gate.timed_sweep(mode): 1 on, 2 observe, 0 off. Before the first tick, on the frame thread. 1: as asked. */
static int tsw_arm(int mode) {
    if (!InterlockedCompareExchange(&tsw_lock_ready, 0, 0)) {
        InitializeCriticalSection(&tsw_lock);
        InterlockedExchange(&tsw_lock_ready, 1);
    }
    if (mode == TSW_OFF) {
        if (tsw_installed && view_cas_bytes(TSW_ENTRY, tsw_patched, tsw_pin_a, 5)) {
            tsw_installed = 0;
            tsw_why = "off";
        } else if (tsw_installed) {
            tsw_why = "restore";
            return 0;
        }
        tsw_mode = TSW_OFF;
        return 1;
    }
    tsw_mode = mode == TSW_OBSERVE ? TSW_OBSERVE : TSW_ON;
    if (tsw_installed) {
        return 1;
    }
    if (!tsw_pins()) {
        tsw_why = "pins";
        tsw_mode = TSW_OFF;
        return 0;
    }
    if (!tsw_page && !(tsw_page = tsw_alloc_page())) {
        tsw_why = "page";
        tsw_mode = TSW_OFF;
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(tsw_page, 0x1000, PAGE_READWRITE, &old)) {
        tsw_why = "page";
        tsw_mode = TSW_OFF;
        return 0;
    }
    memset(tsw_page, 0xcc, 0x1000);
    tsw_abs_jump(tsw_page + TSW_STUB, (const void *)tsw_entry);
    memcpy(tsw_page + TSW_TRAMPOLINE, tsw_pin_a, TSW_HEAD);
    tsw_abs_jump(tsw_page + TSW_TRAMPOLINE + TSW_HEAD, X4P(TSW_ENTRY) + TSW_HEAD);
    if (!VirtualProtect(tsw_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        tsw_why = "page";
        tsw_mode = TSW_OFF;
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), tsw_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)(tsw_page + TSW_STUB) - (intptr_t)(X4P(TSW_ENTRY) + 5));
    tsw_patched[0] = 0xe9;
    memcpy(tsw_patched + 1, &rel, 4);
    if (!view_cas_bytes(TSW_ENTRY, tsw_pin_a, tsw_patched, 5)) {
        tsw_why = "entry";
        tsw_mode = TSW_OFF;
        return 0;
    }
    tsw_installed = 1;
    tsw_why = "-";
    return 1;
}
/* 1 while the entry is ours (or the hook is off). */
static int tsw_intact(void) {
    return !tsw_installed || !memcmp(X4P(TSW_ENTRY), tsw_patched, 5);
}
