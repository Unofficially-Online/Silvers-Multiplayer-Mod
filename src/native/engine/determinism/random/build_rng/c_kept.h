/* Build RNG, part kept in C in both builds: the near page's trampoline to brng_draw (mov r8, rdi hands the
 * storage over), the call site's state, the pins of the scheduler and the draw, the page and the 4-byte
 * displacement swap through view_cas_bytes. The core has no near-page trampoline with a register move or
 * call-site swap yet (RESHAPE/CORE-REQUESTS.md "build_rng"); the Rust module calls these by their C names. */

static int32_t brng_rel(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(BRNG_SITE) + 5));
}

/* ---- The trampoline ---- */

/* mov r8, rdi; jmp [rip]; abs64 brng_draw */
static void brng_write_trampoline(unsigned char *p) {
    static const unsigned char code[9] = {0x4c, 0x8b, 0xc7, 0xff, 0x25, 0, 0, 0, 0};
    void *t = (void *)brng_draw;
    memcpy(p, code, 9);
    memcpy(p + 9, &t, 8);
}
static int brng_trampoline_ok(const unsigned char *p) {
    unsigned char want[17];
    brng_write_trampoline(want);
    return p && !memcmp(p, want, 17);
}

/* ---- The site ---- */

/* 0 original, 1 ours, -1 anything else. */
static int brng_state(void) {
    unsigned char now[5];
    if (!read_local(X4P(BRNG_SITE), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == brng_rel(X4P(BRNG_DRAW))) {
        return 0;
    }
    if (brng_page && d == brng_rel(brng_page)) {
        return 1;
    }
    return -1;
}
/* The scheduler with our displacement read as the original, and X4's draw. */
static int brng_pins(void) {
    static unsigned char copy[0x170];
    if (brng_state() < 0 || !read_local(X4P(BRNG_SCHEDULER), copy, sizeof(copy))) {
        return 0;
    }
    int32_t d = brng_rel(X4P(BRNG_DRAW));
    memcpy(copy + (BRNG_SITE - BRNG_SCHEDULER) + 1, &d, 4);
    return hash_ok(copy, sizeof(copy), "33a993a1da6cfc2c3ec78e34133f0d8eba867b88e67b22b9bbbd596468a49a11") &&
           hash_ok(X4P(BRNG_DRAW), 0x78, "584854a7bdbf956043c7756157888674152bd0ffc0a307c00f29537332e8780e");
}
static unsigned char *brng_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(BRNG_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(BRNG_SITE) + 5);
            if (d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int brng_cas(int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(BRNG_SITE + 1, e, v, 4);
}
#ifdef X4_RUST_BRIDGE /* in every Rust build: x4/rust_imports.h calls it, this module C or Rust */
/* The Rust arming's step, C's brng_arm statements as they stand there (the page's 4096 bytes): the page
 * writable, the trampoline, executable again, the cache flushed; 0 when a protection change failed. */
static int brng_page_write(void) {
    DWORD old, ignored;
    if (!VirtualProtect(brng_page, 4096, PAGE_READWRITE, &old)) {
        return 0;
    }
    brng_write_trampoline(brng_page);
    if (!VirtualProtect(brng_page, 4096, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), brng_page, 4096);
    return 1;
}
#endif
