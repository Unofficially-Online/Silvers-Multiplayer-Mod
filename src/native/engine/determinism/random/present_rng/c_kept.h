/* Present RNG, part kept in C in both builds: the near page (a stub per entry jumping to the handler, a
 * trampoline with the entry's first bytes and a jump back), the pins, the five-byte entry jumps through
 * view_cas_bytes, the arming, the per-tick check and the uninstall. The core has no entry-jump site kind and
 * no copied-prologue trampoline on an own near page yet (RESHAPE/CORE-REQUESTS.md "present_rng"). */

static const void *prng_handler(unsigned i) {
    return i == 0 ? (const void *)prng_effect : (const void *)prng_combat;
}

/* Both heads as expected, the first 0x40 bytes pinned, the five-byte jump in one 16-byte block. */
static int prng_pins(void) {
    for (unsigned i = 0; i < PRNG_ENTRIES; i++) {
        if (memcmp(X4P(prng_entries[i].rva), prng_entries[i].bytes, prng_entries[i].head) ||
            !hash_ok(X4P(prng_entries[i].rva), 0x40, prng_entries[i].sha)) {
            pin_failed_rva = prng_entries[i].rva;
            return 0;
        }
        if (((prng_entries[i].rva + 4u) & ~15u) != (prng_entries[i].rva & ~15u)) {
            pin_failed_rva = prng_entries[i].rva;
            return 0;
        }
    }
    return 1;
}

/* A page within a near jump's reach of both entries. */
static unsigned char *prng_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(prng_entries[0].rva)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), PRNG_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int fits = 1;
            for (unsigned i = 0; i < PRNG_ENTRIES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(prng_entries[i].rva) + 5);
                if (!(d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000)) {
                    fits = 0;
                }
            }
            if (fits) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}

/* An absolute jump through rax (12 bytes). */
static void prng_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}

/* The page: per entry a stub that jumps to the handler, and a trampoline with the entry's first bytes and
 * a jump back to the entry after them. */
static void prng_write_page(void) {
    memset(prng_page, 0xcc, 0x100);
    for (unsigned i = 0; i < PRNG_ENTRIES; i++) {
        prng_abs_jump(prng_page + 0x20u * i, prng_handler(i));
        unsigned char *t = prng_page + 0x40u + 0x40u * i;
        const void *back = X4P(prng_entries[i].rva) + prng_entries[i].head;
        memcpy(t, prng_entries[i].bytes, prng_entries[i].head);
        t += prng_entries[i].head;
        t[0] = 0xff;
        t[1] = 0x25;
        memset(t + 2, 0, 4);
        memcpy(t + 6, &back, 8);
    }
}

static void prng_uninstall(void) {
    if (rid_assign_observer == prng_assign_seen) {
        rid_assign_observer = NULL;
    }
    for (unsigned i = 0; i < PRNG_ENTRIES; i++) {
        if ((prng_on & (1u << i)) &&
            view_cas_bytes(prng_entries[i].rva, prng_patched[i], prng_entries[i].bytes, 5)) {
            prng_on &= ~(1u << i);
        }
    }
    if (!prng_on) {
        prng_installed = 0;
    } else {
        prng_why = "restore"; /* the page stays: a thread inside a trampoline finishes there */
    }
}

/* gate.present_rng(): before the snapshot load and the first admitted frame, on the UI thread; 1 armed. */
static int prng_arm_mode(unsigned swap);
__attribute__((unused)) static int prng_arm(void) {
    return prng_arm_mode(3u);
} /* both entries (tests) */
static int prng_arm_mode(unsigned swap) {
    if (prng_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        prng_why = "late";
        return 0;
    }
    if (!prng_pins()) {
        prng_why = "pins";
        return 0;
    }
    if (!prng_page) {
        prng_page = prng_alloc_page();
    }
    if (!prng_page) {
        prng_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(prng_page, PRNG_PAGE, PAGE_READWRITE, &old)) {
        prng_why = "page";
        return 0;
    }
    prng_write_page();
    if (!VirtualProtect(prng_page, PRNG_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        prng_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), prng_page, PRNG_PAGE);
    memset(prng_calls, 0, sizeof(prng_calls));
    memset(prng_drew, 0, sizeof(prng_drew));
    memset(prng_draws, 0, sizeof(prng_draws));
    prng_failures = prng_foreign = prng_unpicked = 0;
    prng_check_why = "-";
    prng_swap = swap & 3u;
    prng_installed = 1; /* before the entries: a call that reaches a stub already takes its word */
    rid_assign_observer = prng_assign_seen;
    prng_rows = 0;
    prng_ids_shared = prng_ids_local = 0;
    memset(&prng_effect_ids, 0, sizeof(prng_effect_ids));
    for (unsigned i = 0; i < PRNG_ENTRIES; i++) {
        const int32_t rel =
                (int32_t)((intptr_t)(prng_page + 0x20u * i) - (intptr_t)(X4P(prng_entries[i].rva) + 5));
        prng_patched[i][0] = 0xe9;
        memcpy(prng_patched[i] + 1, &rel, 4);
        if (!view_cas_bytes(prng_entries[i].rva, prng_entries[i].bytes, prng_patched[i], 5)) {
            prng_uninstall();
            prng_installed = 0;
            prng_why = "entry";
            return 0;
        }
        prng_on |= 1u << i;
    }
    return 1;
}

/* Every gate tick (core/gate.c, stop 251). */
static int prng_check(void) {
    if (!prng_installed) {
        return 1;
    }
    if (InterlockedCompareExchange64(&prng_failures, 0, 0)) {
        prng_check_why = "exception";
        return 0;
    }
    for (unsigned i = 0; i < PRNG_ENTRIES; i++) {
        unsigned char now[5];
        if ((prng_on & (1u << i)) &&
            (!read_local(X4P(prng_entries[i].rva), now, 5) || memcmp(now, prng_patched[i], 5))) {
            prng_check_why = "entry_lost";
            return 0;
        }
    }
    return 1;
}
