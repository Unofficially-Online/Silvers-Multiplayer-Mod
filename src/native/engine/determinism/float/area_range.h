/* Use the exact radius when the stored approximation is within tolerance.
 * The range correction is optional. A changed site stops the correction and is reported in the status row. */
#include "x4/physics/area_sensor.h"
/* After xrcp_arm (UI thread, before the first admitted frame); a rerun is accepted. A refusal is counted in
 * area_failures (the watcher's DEGRADED row) and leaves X4's values: nothing else stops. */
static int arng_arm(void) {
    if (arng_installed) {
        return 1;
    }
    if (!stats.active || !image || GetCurrentThreadId() != ui_thread) {
        arng_stage = "state";
        return 0;
    }
    if (!arng_pins_ok()) {
        arng_stage = "pins";
        ++arng_failures;
        return 0;
    }
    DWORD old;
    if (!arng_page && !(arng_page = arng_alloc())) {
        arng_stage = "page";
        ++arng_failures;
        return 0;
    }
    _Static_assert(sizeof(arng_data) <= ARNG_PAGE, "the data fits its page");
    arng_live = (arng_data *)(arng_page + ARNG_PAGE);
    for (unsigned i = 0; i < 4; i++) {
        arng_live->absmask[i] = 0x7fffffffu;
    }
    arng_live->tolerance = ARNG_TOLERANCE;
    arng_live->calls = arng_live->applied = arng_live->changed = arng_live->refused = 0;
    arng_live->back = X4P(ARNG_SITE + ARNG_SIZE);
    if (!VirtualProtect(arng_page, ARNG_PAGE, PAGE_READWRITE, &old)) {
        arng_stage = "page";
        ++arng_failures;
        return 0;
    }
    memset(arng_page, 0xcc, 0x200);
    arng_code_size = arng_write(arng_page, arng_live);
    if (arng_code_size > 0x200 || !VirtualProtect(arng_page, ARNG_PAGE, PAGE_EXECUTE_READ, &old)) {
        arng_stage = "page";
        ++arng_failures;
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), arng_page, 0x200);
    memset(arng_patched, 0xcc, ARNG_SIZE);
    arng_patched[0] = 0xe9;
    {
        const int32_t d = (int32_t)((intptr_t)arng_page - (intptr_t)(X4P(ARNG_SITE) + 5));
        memcpy(arng_patched + 1, &d, 4);
    }
    arng_restored = 0;
    InterlockedExchange(&arng_any, 1);
    if (!arng_switch(arng_head, arng_patched)) {
        if (!memcmp(X4P(ARNG_SITE), arng_head, ARNG_SIZE)) {
            InterlockedExchange(&arng_any, 0);
        }
        arng_stage = "busy";
        ++arng_failures;
        return 0;
    }
    arng_installed = arng_intact = 1;
    arng_stage = "armed";
    return 1;
}
static void arng_check(void) {
    if (!arng_installed || !arng_intact) {
        return;
    }
    if (memcmp(X4P(ARNG_SITE), arng_patched, ARNG_SIZE)) {
        arng_intact = 0;
        arng_stage = "site_changed";
        ++arng_failures;
    }
}
/* The stop: X4's code back; the page stays (a thread may be in the stub). */
static void arng_restore(void) {
    if (!arng_installed) {
        return;
    }
    if (memcmp(X4P(ARNG_SITE), arng_head, ARNG_SIZE) && !arng_switch(arng_patched, arng_head)) {
        arng_stage = "restore_foreign";
        arng_intact = 0;
        return;
    }
    InterlockedExchange(&arng_any, 0);
    arng_installed = 0;
    arng_restored = 1;
    arng_stage = "restored";
}
/* Appended to the EXACT_RECIPROCAL status row. */
static int arng_status(char *out, size_t capacity) {
    const arng_data *d = arng_live;
    const int n = snprintf(
            out, capacity,
            " area_installed=%d area_stage=%s area_calls=%llu area_applied=%llu area_changed=%llu "
            "area_refused=%llu area_failures=%llu area_busy=%u area_restored=%d",
            arng_installed, arng_stage, d ? (unsigned long long)d->calls : 0ull,
            d ? (unsigned long long)d->applied : 0ull, d ? (unsigned long long)d->changed : 0ull,
            d ? (unsigned long long)d->refused : 0ull, (unsigned long long)arng_failures, arng_busy,
            arng_restored);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
