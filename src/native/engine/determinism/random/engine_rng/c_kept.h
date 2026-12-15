/* Engine RNG, part kept in C in both builds (Windows): the near page's trampoline to erng_draw (mov r8, rsi
 * hands the ship over), the call site's state, the pins of the listener's blocks and the draw, the page and
 * the 4-byte displacement swap through view_cas_bytes. The core has no near-page trampoline with a register
 * move or call-site swap yet (RESHAPE/CORE-REQUESTS.md "engine_rng"); the Rust module calls these by their C
 * names. */

static int32_t erng_rel(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(ERNG_SITE) + 5));
}

/* ---- Trampoline ---- */

/* Hands the ship, which X4's listener holds, to erng_draw as its third argument, then jumps there. */
static void erng_write_trampoline(unsigned char *p) {
    static const unsigned char code[9] = {0x4c, 0x8b, 0xc6, 0xff, 0x25, 0, 0, 0, 0};
    void *t = (void *)erng_draw;
    memcpy(p, code, 9);
    memcpy(p + 9, &t, 8);
}
static int erng_trampoline_ok(const unsigned char *p) {
    unsigned char want[17];
    erng_write_trampoline(want);
    return p && !memcmp(p, want, 17);
}

/* ---- The call site ---- */

/* 0 original, 1 ours, -1 anything else. */
static int erng_state(void) {
    unsigned char now[5];
    if (!read_local(X4P(ERNG_SITE), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == erng_rel(X4P(ERNG_DRAW))) {
        return 0;
    }
    if (erng_page && d == erng_rel(erng_page)) {
        return 1;
    }
    return -1;
}
/* The listener's two blocks around the call, with our displacement read as X4's, and the draw itself. */
static int erng_pins(void) {
    static unsigned char copy[0xd9];
    if (erng_state() < 0 ||
        !hash_ok(X4P(X4_RVA_NAVIGATION_CONTROLLER_ON_UPDATE_ENGINE_PARAMETERS), 0x2a,
                 "972959c3540466f2dce7bd97d07c4cfa3e74047b237c8a6b098d406062e1ade6") ||
        !read_local(X4P(0xea1d9f), copy, 0xd9)) {
        return 0;
    }
    int32_t d = erng_rel(X4P(ERNG_DRAW));
    memcpy(copy + (ERNG_SITE - 0xea1d9fu) + 1, &d, 4);
    return hash_ok(copy, 0xd9, "8a7377b01030ca412452d976698b4fa071b41c8a2e7af5598e025a6bbb917f76") &&
           hash_ok(X4P(ERNG_DRAW), 0x78, "584854a7bdbf956043c7756157888674152bd0ffc0a307c00f29537332e8780e");
}
/* A page within reach of the call's 32-bit displacement. */
static unsigned char *erng_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(ERNG_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(ERNG_SITE) + 5);
            if (d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int erng_cas(int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(ERNG_SITE + 1, e, v, 4);
}
#ifdef X4_RUST_BRIDGE /* in every Rust build: x4/rust_imports.h calls it, this module C or Rust */
/* The Rust arming's step, C's erng_arm statements as they stand there (the page's 4096 bytes): the page
 * writable, the trampoline, executable again, the cache flushed; 0 when a protection change failed. */
static int erng_page_write(void) {
    DWORD old, ignored;
    if (!VirtualProtect(erng_page, 4096, PAGE_READWRITE, &old)) {
        return 0;
    }
    erng_write_trampoline(erng_page);
    if (!VirtualProtect(erng_page, 4096, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), erng_page, 4096);
    return 1;
}
#endif

#include "x4/random/engine_attach.h"
