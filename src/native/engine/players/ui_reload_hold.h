/* UI reload hold: X4's whole-UI reload waits until the session ends.
 * A reload ends the probe's Lua state and the client leaves. In the live pilot window X4's branch to the
 * reload is a jump past it; at the stop X4's bytes go back and X4 reloads in its next frame.
 * Turn on: native_gate_ui_reload_hold = true (default; needs native_gate_ui_guard and stock piloting).
 * Limits: a window resize or UI scale change shows only after the session.
 * History: docs/native/history/ui_reload_hold.md */

/* Entry points.
 *   uirh_arm()                ui_guard_lua gate.ui_reload_hold: after gate.pilot_stock, before the first tick
 *   uirh_pass(tick)           pilot_native: every live pass of the pilot window; 0 fails it with uirh_why
 *   uirh_uninstall()          pilot_native: at the stop and on any abort, before X4 runs on
 *   uirh_status(out, size)    ui_replay: the reload_hold= field of UI_REPLAY_STATUS */

/* Switches.
 *   native_gate_ui_reload_hold   default on; needs native_gate_ui_guard */

/* ---- X4 code: the frame update's test of the reload flag ---- */

#define UIRH_PIN 0x9fe750u
#define UIRH_PIN_SIZE 0x40u
#define UIRH_PIN_SHA "61bf9d8cdac18431880d89e6c9e1328dad2b8090ac047ac1a9b01ae2339517be"
#define UIRH_JUMP 0x9fe761u
#define UIRH_FLAG 0x3d19908u
/* 74 0e | e8 d8 34 0b 00 | c6: je 9fe771; call ab1c40; mov byte ... */
#define UIRH_ORIGINAL 0xc6000b34d8e80e74ULL
#define UIRH_PATCHED 0xc6000b34d8e80eebULL /* eb 0e: jmp 9fe771 */

/* ---- State ---- */

static int uirh_armed, uirh_patched, uirh_held;
static unsigned char *uirh_site; /* UIRH_JUMP in the image, or a test's site */
static const volatile unsigned char *uirh_flag; /* UIRH_FLAG in the image, or a test's byte */
static uint64_t uirh_first_tick, uirh_passes;
static const char *uirh_why = "-";

/* ---- The site ---- */

static int uirh_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!uirh_site || !VirtualProtect(uirh_site, 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)uirh_site, (LONG64)value,
                                                             (LONG64)expected);
    VirtualProtect(uirh_site, 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), uirh_site, 8);
    return actual == expected;
}
/* Every live pass of the pilot window: the hold is in place and intact; a reload asked for is counted. */
static int uirh_pass(uint64_t tick) {
    if (!uirh_armed) {
        return 1;
    }
    if (!uirh_patched) {
        if (!uirh_swap(UIRH_ORIGINAL, UIRH_PATCHED)) {
            uirh_why = "reload_hold_install";
            return 0;
        }
        uirh_patched = 1;
    } else {
        uint64_t now = 0;
        if (!read_local(uirh_site, &now, 8) || now != UIRH_PATCHED) {
            uirh_why = "reload_hold_lost";
            return 0;
        }
    }
    if (uirh_flag && *uirh_flag) {
        if (!uirh_held) {
            uirh_held = 1;
            uirh_first_tick = tick;
        }
        ++uirh_passes;
    }
    return 1;
}
/* At the stop and on an abort, before X4 runs on: X4's own bytes again; the flag is X4's to act on. */
static int uirh_uninstall(void) {
    if (uirh_patched && uirh_swap(UIRH_PATCHED, UIRH_ORIGINAL)) {
        uirh_patched = 0;
    }
    return !uirh_patched;
}
/* gate.ui_reload_hold(): after gate.pilot_stock, before the first tick. */
static int uirh_arm(void) {
    if (uirh_armed) {
        return 1;
    }
    if (stats.issued) {
        uirh_why = "reload_hold_after_first_tick";
        return 0;
    }
    if (!pnat_armed || pnat_mode != PNAT_MODE_STOCK) {
        uirh_why = "reload_hold_without_stock";
        return 0;
    }
    if (!hash_ok(X4P(UIRH_PIN), UIRH_PIN_SIZE, UIRH_PIN_SHA)) {
        uirh_why = "reload_hold_pins";
        return 0;
    }
    uirh_site = X4P(UIRH_JUMP);
    uirh_flag = X4P(UIRH_FLAG);
    uirh_patched = 0;
    uirh_held = 0;
    uirh_first_tick = 0;
    uirh_passes = 0;
    uirh_why = "-";
    uirh_armed = 1;
    return 1;
}

/* ---- Status: armed:patched:held:first_tick:passes ---- */

static int uirh_status(char *out, size_t capacity) {
    int n = snprintf(out, capacity, " reload_hold=%d:%d:%d:%llu:%llu", uirh_armed, uirh_patched, uirh_held,
                     (unsigned long long)uirh_first_tick, (unsigned long long)uirh_passes);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
