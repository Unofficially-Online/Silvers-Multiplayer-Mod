/* Limit the map's scene and script updates while a fullscreen menu is visible.
 * native_gate_ui_half is off by default. A whole number from 1 to 120 sets updates per second.
 * Repeat layout passes within the burst window still run. Lua managers and the simulation
 * frame keep their normal cadence. Stop 277 if either hook changes. */
#include "x4/ui/half_access.h"

static uint64_t uhf_now_us(void) {
    static LARGE_INTEGER frequency;
    LARGE_INTEGER now;
    if (!frequency.QuadPart) {
        QueryPerformanceFrequency(&frequency);
    }
    QueryPerformanceCounter(&now);
    return (uint64_t)((double)now.QuadPart * 1e6 / (double)frequency.QuadPart);
}
/* The rule, pure: skip a call that comes after the burst window and before the interval since
 * the object's last update. */
static int uhf_skip_due(uint64_t now_us, uint64_t last_end_us, uint64_t interval_us) {
    if (!last_end_us || now_us < last_end_us || !interval_us) {
        return 0;
    }
    const uint64_t since = now_us - last_end_us;
    return since >= UHF_BURST_US && since < interval_us;
}
/* The object's slot (found or new); NULL when the table is full (that object always runs). */
static uint64_t *uhf_slot(const uhf_object *object) {
    for (unsigned i = 0; i < UHF_OBJECTS; i++) {
        if (uhf.last[i].object == object) {
            return &uhf.last[i].last_end_us;
        }
    }
    for (unsigned i = 0; i < UHF_OBJECTS; i++) {
        if (!uhf.last[i].object) {
            uhf.last[i].object = object;
            uhf.last[i].last_end_us = 0;
            return &uhf.last[i].last_end_us;
        }
    }
    return NULL;
}
/* 1: this call is skipped. Only on the UI thread with a fullscreen menu shown. */
static int uhf_skip(const uhf_object *object, uint64_t **slot_out) {
    *slot_out = NULL;
    if (!uhf.hz) {
        return 0;
    }
    if (GetCurrentThreadId() != ui_thread) {
        ++uhf.foreign;
        return 0;
    }
    if (!uhf.menu_shown || !uhf.menu_shown()) {
        ++uhf.no_menu;
        return 0;
    }
    uint64_t *slot = uhf_slot(object);
    if (!slot) {
        ++uhf.full;
        return 0;
    }
    *slot_out = slot;
    return uhf_skip_due(uhf_now_us(), *slot, uhf.interval_us);
}

#include "x4/ui/half_sites.h"

static int uhf_owned(void) {
    return !uhf.installed || (uhf_call_state() == 1 && uhf_stub_owned() && uhf_slot_state() == 1);
}
/* Main-thread tick check; a lost site stops the gate with reason 277. */
static int uhf_check(void) {
    if (InterlockedCompareExchange64(&uhf.failures, 0, 0)) {
        return 0;
    }
    if (!uhf_owned()) {
        uhf.stage = "site_changed";
        InterlockedIncrement64(&uhf.failures);
        return 0;
    }
    return 1;
}
static int uhf_status(char *out, size_t cap) {
    const int n = snprintf(out, cap,
                           "hz=%u installed=%u scene=%llu/%llu engines=%llu/%llu lua=%llu no_menu=%llu "
                           "foreign=%llu full=%llu "
                           "restored=%u stage=%s failures=%lld",
                           uhf.hz, uhf.installed, (unsigned long long)uhf.scene_runs,
                           (unsigned long long)uhf.scene_skips, (unsigned long long)uhf.engine_runs,
                           (unsigned long long)uhf.engine_skips, (unsigned long long)uhf.engine_lua,
                           (unsigned long long)uhf.no_menu, (unsigned long long)uhf.foreign,
                           (unsigned long long)uhf.full, uhf.restored, uhf.stage, (long long)uhf.failures);
    return n > 0 && (size_t)n < cap ? n : 0;
}
