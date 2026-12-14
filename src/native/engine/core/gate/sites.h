/* Gate, part: the gate's own patch sites (the frame call's word, the pathing release, the fixed dt, the
 * dt branch), the boot's phases and the UI thread's adoption. */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (sites_swap) */
/* Each write is a compare-and-swap: a word that is not what we expect is never overwritten. */
static int swap_word(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(WORD_RVA), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(WORD_RVA)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(WORD_RVA), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(WORD_RVA), 8);
    return actual == expected;
}
#endif
/* The pathing release's 16 bytes: C in both builds (an unsigned __int128 crosses no Rust shell; its callers
 * finish and start_gate are C). */
static int swap_path(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(0xef4610), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(0xef4610)), expected, value);
    VirtualProtect(X4P(0xef4610), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(0xef4610), 16);
    return actual == expected;
}
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (sites_swap) */
static int swap_dt_branch(unsigned short expected, unsigned short value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(0xfa3302), 2, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned short actual = (unsigned short)InterlockedCompareExchange16((volatile SHORT *)(X4P(0xfa3302)),
                                                                         (SHORT)value, (SHORT)expected);
    VirtualProtect(X4P(0xfa3302), 2, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(0xfa3302), 2);
    return actual == expected;
}
/* FrameTick takes a fixed dt when its movie-capture branch is a nop: the branch, and 1/hz in its word. */
static void restore_dt(void) {
    if (!dt_installed) {
        return;
    }
    /* A foreign owner must never be overwritten, including the data word. */
    int branch = swap_dt_branch(0x9066, 0x0874);
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(0x6adfc60)),
                                                             (LONG64)saved_dt_bits, (LONG64)fixed_dt_bits);
    dt_restored = branch && actual == fixed_dt_bits;
    if (dt_restored) {
        dt_installed = 0;
    }
}
static int install_dt(void) {
    if (GetModuleHandleW(L"x4lan_fixedtick_64.dll") || *(unsigned char *)(X4P(0x6adfc58)) ||
        !hash_ok(X4P(0xfa32d2), 58, "a5bc59769a92153bec1c80192aa0d71459768e85442c9c5b8d2c72536701bfd7")) {
        return 0;
    }
    double fixed = gate_tick_dt();
    memcpy(&fixed_dt_bits, &fixed, 8);
    memcpy(&saved_dt_bits, X4P(0x6adfc60), 8);
    if (!isfinite(*(double *)(X4P(0x6adfc60)))) {
        return 0;
    }
    if ((uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(0x6adfc60)), (LONG64)fixed_dt_bits,
                                               (LONG64)saved_dt_bits) != saved_dt_bits) {
        return 0;
    }
    if (!swap_dt_branch(0x0874, 0x9066)) {
        InterlockedCompareExchange64((volatile LONG64 *)(X4P(0x6adfc60)), (LONG64)saved_dt_bits,
                                     (LONG64)fixed_dt_bits);
        return 0;
    }
    dt_installed = 1;
    return 1;
}
/* The dynamic step rate (core/tick_rate.h): the dt word from 1/old to 1/hz, only while it is ours. */
static int trate_dt_write(unsigned hz) {
    if (!dt_installed || !gate_tick_hz_valid(hz)) {
        return 0;
    }
    double d = 1.0 / (double)hz;
    uint64_t bits;
    memcpy(&bits, &d, 8);
    if ((uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(0x6adfc60)), (LONG64)bits,
                                               (LONG64)fixed_dt_bits) != fixed_dt_bits) {
        return 0;
    }
    fixed_dt_bits = bits;
    return 1;
}

/* ---- Boot phases and the UI thread ---- */

static int boot_next(int phase, int loading) {
    if (phase == 1 && loading) {
        return 2;
    }
    if (phase == 2 && !loading) {
        return 3;
    }
    return phase;
}
/* In the boot the MoveWorker becomes the UI thread at the first admitted step: its view selector is 1. */
static int accept_ui(void) {
    DWORD thread = GetCurrentThreadId();
    if (thread == ui_thread) {
        return 1;
    }
    if (boot_mode && boot_phase == 3 && !boot_adopted && stats.issued && thread != main_thread) {
        void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
        if (slots && slots[0] && *((unsigned char *)slots[0] + 0x314) == 1) {
            ui_thread = thread;
            boot_adopted = 1;
            return 1;
        }
    }
    return 0;
}
#endif
