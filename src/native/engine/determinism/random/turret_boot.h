/* Turret boot: no turret weapon-mode update before the first admitted step.
 * X4's update sets a turret's next update time with a draw from the thread's own RNG word. Seven ship
 * moves run before the first step, outside any keyed scope, so each client gave its turrets other times.
 * Until the first step the update is skipped: a turret keeps the time it was built with.
 * On in every session: native_gate_turret_boot = true (Windows gate).
 * Limits: a hot joiner's turret times are not in the join package.
 * History: docs/native/history/turret_boot.md */

/* Entry points.
 *   tboot_arm()                   Lua gate.turret_boot(): before the load, on the UI thread
 *   tboot_check()                 core/gate.c, every gate tick: 0 stops with 257
 *   tboot_uninstall()             core/gate.c at the stop: X4's call back by compare-and-swap
 *   tboot_status(out, capacity)   Lua gate.turret_boot_status(): the TURRET_BOOT row
 *   tboot_update(manager, turret) called by X4: the turret pass's call, through the trampoline
 * The Lua methods are in determinism/random/lua/turret_boot_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_turret_boot   default on
 * Stop: 257 TBOOT_STOP_REASON, the call site is no longer ours (why site_lost). The arming refuses with
 * late, pins, page or site. */

/* ---- Stop reason and the X4 site ---- */

#define TBOOT_STOP_REASON 257u
#define TBOOT_SITE 0x4f0d7bu /* the ship update's call of the weapon-mode update */
#define TBOOT_UPDATE 0x4ef380u /* the weapon-mode update (the ship's turret manager, the turret) */
#define TBOOT_HEAD 0x4f0d71u /* the two moves before the call, pinned */
#define TBOOT_PAGE 0x1000u
typedef void (*tboot_update_fn)(void *, void *);
static const unsigned char tboot_head[10] = {0x48, 0x8b, 0x8b, 0xb0, 0x06, 0x00, 0x00, 0x48, 0x8b, 0xd7};
static int tboot_armed, tboot_installed;
static const char *tboot_why = "-", *tboot_check_why = "-";
static unsigned char *tboot_page;
static unsigned char tboot_patched[5];
static volatile LONG64 tboot_calls, tboot_run, tboot_skipped, tboot_foreign;
static tboot_update_fn tboot_original_test; /* tests: X4's update */
/* Before the first admitted step: the boot frames and the load. */
static int tboot_before_steps(void) {
    return stats.active && (boot_phase != 3 || !stats.issued);
}
/* The site's target (the trampoline jumps here with X4's arguments). */
static void tboot_update(void *manager, void *turret) {
    const tboot_update_fn original =
            tboot_original_test ? tboot_original_test : (tboot_update_fn)(void *)(X4P(TBOOT_UPDATE));
    InterlockedIncrement64(&tboot_calls);
    if (tboot_installed && tboot_before_steps()) {
        InterlockedIncrement64(&tboot_skipped);
        return;
    }
    if (tboot_installed && stats.active && GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&tboot_foreign);
    } else {
        InterlockedIncrement64(&tboot_run);
    }
    original(manager, turret);
}
/* jmp [rip]; abs64 tboot_update */
static void tboot_write_trampoline(unsigned char *p) {
    static const unsigned char code[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *t = (void *)tboot_update;
    memcpy(p, code, 6);
    memcpy(p + 6, &t, 8);
}
static void tboot_original(unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)(X4P(TBOOT_UPDATE)) - (intptr_t)(X4P(TBOOT_SITE) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &rel, 4);
}
static int tboot_pins(void) {
    unsigned char want[5], now[5], head[10];
    tboot_original(want);
    if (!read_local(X4P(TBOOT_HEAD), head, 10) || memcmp(head, tboot_head, 10)) {
        pin_failed_rva = TBOOT_HEAD;
        return 0;
    }
    if (!read_local(X4P(TBOOT_SITE), now, 5) || memcmp(now, want, 5)) {
        pin_failed_rva = TBOOT_SITE;
        return 0;
    }
    return 1;
}
static unsigned char *tboot_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(TBOOT_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), TBOOT_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(TBOOT_SITE) + 5);
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* The trampoline and the site (CAS of the call). 0 refused, nothing written. */
static int tboot_install(void) {
    if (tboot_installed) {
        return 1;
    }
    if (!tboot_page) {
        tboot_page = tboot_alloc_page();
    }
    if (!tboot_page) {
        tboot_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(tboot_page, TBOOT_PAGE, PAGE_READWRITE, &old)) {
        tboot_why = "page";
        return 0;
    }
    memset(tboot_page, 0xcc, 64);
    tboot_write_trampoline(tboot_page);
    if (!VirtualProtect(tboot_page, TBOOT_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        tboot_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), tboot_page, TBOOT_PAGE);
    unsigned char original[5];
    tboot_original(original);
    const int32_t rel = (int32_t)((intptr_t)tboot_page - (intptr_t)(X4P(TBOOT_SITE) + 5));
    tboot_patched[0] = 0xe8;
    memcpy(tboot_patched + 1, &rel, 4);
    tboot_installed = 1; /* before the site: a call that reaches it already decides */
    if (!view_cas_bytes(TBOOT_SITE, original, tboot_patched, 5)) {
        tboot_installed = 0;
        tboot_why = "site";
        return 0;
    }
    return 1;
}
static void tboot_uninstall(void) {
    if (!tboot_installed) {
        return;
    }
    tboot_installed = 0; /* every call runs X4's update from here on */
    unsigned char original[5];
    tboot_original(original);
    if (!view_cas_bytes(TBOOT_SITE, tboot_patched, original, 5)) {
        tboot_why = "restore";
    }
}
/* Every gate tick (core/gate.c, stop 257). */
static int tboot_check(void) {
    if (!tboot_installed) {
        return 1;
    }
    unsigned char now[5];
    if (read_local(X4P(TBOOT_SITE), now, 5) && !memcmp(now, tboot_patched, 5)) {
        return 1;
    }
    if (!strcmp(tboot_check_why, "-")) {
        tboot_check_why = "site_lost";
    }
    return 0;
}
/* gate.turret_boot(): before the snapshot load and the first admitted step, on the UI thread; 1 armed. */
static int tboot_arm(void) {
    if (tboot_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        tboot_why = "late";
        return 0;
    }
    if (!tboot_pins()) {
        tboot_why = "pins";
        return 0;
    }
    if (!tboot_install()) {
        return 0;
    }
    tboot_armed = 1;
    return 1;
}
static int tboot_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", tboot_installed);
    status_i64(&row, "calls", tboot_calls);
    status_i64(&row, "run", tboot_run);
    status_i64(&row, "skipped", tboot_skipped);
    status_i64(&row, "foreign", tboot_foreign);
    status_text(&row, "why", tboot_why);
    status_text(&row, "check", tboot_check_why);
    return status_end(&row);
}
