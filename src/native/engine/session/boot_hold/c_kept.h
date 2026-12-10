/* Boot hold, part: the Windows patch of X4's call (the pins, the 8-byte compare-and-swap of the call's
 * word under VirtualProtect, the arm, the check and the restore). It stays C while the core has no call-site
 * kind that swaps a whole aligned word (CORE-REQUESTS.md "session lane, session/boot_hold"). The C module
 * includes this file at the section's old spot; with the module in Rust the generated rust.h includes it and
 * the code reaches the Rust state by its C names. */

#ifndef BOOT_HOLD_OWN_PLATFORM
/* The caller (three loads and the call) and Move's wake-vector prologue. */
static int boot_hold_pinned(void) {
    return hash_ok(X4P(0x9fe074), 36, "499df8a5f99493b2b3199842ef4b9d513dc97e0f97ced81291dfd3c826f3e2b7") &&
           hash_ok(X4P(BOOT_HOLD_MOVE), 150,
                   "f00ec65bb7ea48bf27342be60901603dded6d715d074d47300c7780c8ddc378b");
}
static int boot_hold_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(BOOT_HOLD_WORD), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(BOOT_HOLD_WORD)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(BOOT_HOLD_WORD), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(BOOT_HOLD_WORD), 8);
    return actual == expected;
}
static int boot_hold_owned(void) {
    return !boot_hold_installed || *(uint64_t *)(X4P(BOOT_HOLD_WORD)) == boot_hold_patched_word;
}
/* Armed once at boot, before load (idempotent on a loading-UI reload). */
static int boot_hold_arm(void) {
    if (boot_hold_armed) {
        return stats.active && boot_hold_installed;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || !boot_hold_pinned() || !thunk_slot_ready(BOOT_HOLD_THUNK)) {
        return 0;
    }
    unsigned char call[5];
    int32_t rel;
    if (!read_local(X4P(BOOT_HOLD_SITE), call, 5) || call[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, call + 1, 4);
    if ((uintptr_t)(X4P(BOOT_HOLD_SITE) + 5) + (intptr_t)rel != (uintptr_t)(X4P(BOOT_HOLD_MOVE))) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + BOOT_HOLD_THUNK) - (intptr_t)(X4P(BOOT_HOLD_SITE) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    memcpy(&boot_hold_original_word, X4P(BOOT_HOLD_WORD), 8);
    boot_hold_patched_word = boot_hold_original_word;
    rel = (int32_t)distance;
    memcpy((unsigned char *)&boot_hold_patched_word + (BOOT_HOLD_SITE + 1 - BOOT_HOLD_WORD), &rel, 4);
    if (!boot_hold_swap(boot_hold_original_word, boot_hold_patched_word)) {
        return 0;
    }
    boot_hold_installed = 1;
    boot_hold_armed = 1;
    boot_hold_stage = "armed";
    InterlockedExchange(&boot_hold_active, 1);
    return 1;
}
static void boot_hold_restore(void) {
    if (!boot_hold_armed) {
        return;
    }
    InterlockedExchange(&boot_hold_active, 0);
    if (boot_hold_installed && boot_hold_swap(boot_hold_patched_word, boot_hold_original_word)) {
        boot_hold_installed = 0;
    }
    boot_hold_restored = !boot_hold_installed;
}
#endif
