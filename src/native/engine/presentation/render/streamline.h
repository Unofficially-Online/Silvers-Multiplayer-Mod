/* On failure keep the graphics runtime loaded for late queries, with its features off.
 * An earlier session may have left the guard installed. Verify the whole function
 * before adopting it. The control restores the original bytes at stop. */
#include "x4/graphics/streamline.h"
static int sl_setup_installed;      /* this DLL copy's session holds the guard */
static LONG sl_setup_kept, sl_setup_adopted, sl_setup_rearmed;
static int sl_setup_keep_test = -1;   /* tests: -1 reads X4LS_SL_GUARD_KEEP */

static int sl_setup_owned(void) {
    return !sl_setup_installed || sl_setup_guarded();
}
static void sl_setup_note(const char *what) {
    char line[160];
    const int n = snprintf(line, sizeof(line),
                           "[X4LAN] NATIVE_GATE SL_GUARD what=%s tick=%llu "
                           "kept=%ld adopted=%ld rearmed=%ld\r\n",
                           what, (unsigned long long)stats.issued, (long)sl_setup_kept,
                           (long)sl_setup_adopted, (long)sl_setup_rearmed);
    if (n > 0 && (size_t)n < sizeof(line)) {
        crash_note_write(line, n);
    }
}
static int sl_setup_arm(void) {
    if (sl_setup_installed) {
        return sl_setup_owned();
    }
    if (!sl_setup_pins()) {
        return 0;
    }
    if (sl_setup_guarded()) {
        sl_setup_installed = 1;
        InterlockedIncrement(&sl_setup_adopted);
        sl_setup_note("adopted");
        return 1;
    }
    if (!view_cas_bytes(SL_SETUP_SITE, sl_setup_original, sl_setup_failure, sizeof(sl_setup_failure))) {
        return 0;
    }
    sl_setup_installed = 1;
    return 1;
}
static int sl_setup_restore(void) {
    if (!sl_setup_installed) {
        return 1;
    }
    if (!view_cas_bytes(SL_SETUP_SITE, sl_setup_failure, sl_setup_original, sizeof(sl_setup_original))) {
        return 0;
    }
    sl_setup_installed = 0;
    return 1;
}
static int sl_setup_keep_on(void) {
    if (sl_setup_keep_test >= 0) {
        return sl_setup_keep_test;
    }
    char text[8];
    const DWORD n = GetEnvironmentVariableA("X4LS_SL_GUARD_KEEP", text, sizeof(text));
    return !(n == 1 && text[0] == '0');
}
/* finish(): the guard stays (kept) while it is still the guard; restored only for the control. */
static int sl_setup_stop(void) {
    if (!sl_setup_installed) {
        return 1;
    }
    if (!sl_setup_keep_on()) {
        return sl_setup_restore();
    }
    if (!sl_setup_owned()) {
        return 0;
    }
    sl_setup_installed = 0;
    InterlockedIncrement(&sl_setup_kept);
    sl_setup_note("kept");
    return 1;
}

/* When the start menu restores the original image, put back a retained guard
 * only if the pins still match. The next session can then adopt it. */
static int sl_setup_after_unhook(void) {
    if (!sl_setup_kept || sl_setup_installed || !sl_setup_keep_on()) {
        return 1;
    }
    if (sl_setup_guarded()) {
        return 1;
    }
    if (!sl_setup_pins() ||
        !view_cas_bytes(SL_SETUP_SITE, sl_setup_original, sl_setup_failure, sizeof(sl_setup_failure))) {
        sl_setup_note("rearm_refused");
        return 0;
    }
    InterlockedIncrement(&sl_setup_rearmed);
    sl_setup_note("rearmed");
    return 1;
}

/* Test only. X4LS_TEST_DEVICE_REBUILD_MS=N: N ms after this DLL copy's first stop, set X4's
 * device-lost bit as EndFrameSubmitPresent does, so X4 rebuilds its graphics device in the menu
 * (the 000848 chain without a real lost device). Refused unless X4's own write is where pinned. */
static LONG sl_rebuild_started;
static DWORD WINAPI sl_rebuild_thread(void *arg) {
    const DWORD ms = (DWORD)(uintptr_t)arg;
    Sleep(ms);
    char line[200];
    int n;
    if (!sl_rebuild_pins()) {
        n = snprintf(line, sizeof(line), "[X4LAN] NATIVE_GATE SL_TEST_REBUILD refused ms=%lu\r\n",
                     (unsigned long)ms);
    } else {
        const unsigned sl = sl_active_byte();
        const unsigned guard = sl_setup_guarded();
        sl_test_mark_device_lost();
        n = snprintf(line, sizeof(line), "[X4LAN] NATIVE_GATE SL_TEST_REBUILD set ms=%lu sl=%u guard=%u\r\n",
                     (unsigned long)ms, sl, guard);
    }
    if (n > 0 && (size_t)n < sizeof(line)) {
        crash_note_write(line, n);
    }
    return 0;
}
static void sl_rebuild_after_stop(void) {
    char text[16];
    const DWORD n = GetEnvironmentVariableA("X4LS_TEST_DEVICE_REBUILD_MS", text, sizeof(text));
    if (!n || n >= sizeof(text)) {
        return;
    }
    char *end = NULL;
    const unsigned long ms = strtoul(text, &end, 10);
    if (!stats.issued || !end || *end || !ms || ms > 600000ul ||
        InterlockedExchange(&sl_rebuild_started, 1)) {
        return;
    }
    HANDLE thread = CreateThread(NULL, 0, sl_rebuild_thread, (void *)(uintptr_t)ms, 0, NULL);
    if (thread) {
        CloseHandle(thread);
    }
}
