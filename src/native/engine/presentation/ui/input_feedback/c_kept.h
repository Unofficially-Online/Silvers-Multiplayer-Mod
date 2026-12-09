/* Input feedback, kept C part: the worker's entry (its return address and the input's caller by the
 * unwinder), the near page (VirtualAlloc within rel32 reach, VirtualProtect, the stub and the trampoline)
 * and the entry's jump by CAS. It stays C until the core offers near-page code and a return address
 * (RESHAPE CORE-REQUESTS.md, lane ui-b, input_feedback); the C module includes it at this spot, the Rust
 * module's shell at its end. */

static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n); /* determinism/attention/view_points/view_points.h */

/* X4's worker comes here (the stub's jump): the entry it returns to, and that entry's caller (the input). */
__attribute__((noinline)) static void ifb_worker(void *manager, int line, int text, int voice, void *data,
                                                 float value) {
    const uintptr_t site = (uintptr_t)__builtin_return_address(0);
    uintptr_t caller = 0;
    if (image && !ifb_original_test) {
        void *frames[6];
        const USHORT got = unwind_capture(0, 6, frames, NULL);
        for (USHORT i = 0, seen = 0; i < got; i++) {
            const uintptr_t f = (uintptr_t)frames[i];
            if (f < (uintptr_t)image || f >= (uintptr_t)X4P(0x6fa9000u)) {
                continue;
            }
            if (seen++) {
                caller = f;
                break;
            } /* the first in the image is the entry (site), the next its caller */
        }
    }
    ifb_dispatch(site, caller, manager, line, text, voice, data, value);
}

/* ---- Install and restore ---- */

/* A page within reach of a rel32 jump from the worker. */
static unsigned char *ifb_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(IFB_WORKER)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 0x1000,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(IFB_WORKER));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static void ifb_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}
/* With speech_local's lines (spl_lines_install: the game's thread, the session's first steps). */
static int ifb_install(void) {
    if (ifb_installed) {
        return 1;
    }
    if (!image || !ifb_pins_at(image)) {
        ifb_why = "pins";
        return 0;
    }
    if (!ifb_page && !(ifb_page = ifb_alloc_page())) {
        ifb_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(ifb_page, 0x1000, PAGE_READWRITE, &old)) {
        ifb_why = "page";
        return 0;
    }
    memset(ifb_page, 0xcc, 0x1000);
    ifb_abs_jump(ifb_page + IFB_STUB, (const void *)ifb_worker);
    memcpy(ifb_page + IFB_TRAMPOLINE, ifb_head, IFB_FIRST);
    ifb_abs_jump(ifb_page + IFB_TRAMPOLINE + IFB_FIRST, X4P(IFB_WORKER) + IFB_FIRST);
    if (!VirtualProtect(ifb_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        ifb_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), ifb_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)(ifb_page + IFB_STUB) - (intptr_t)(X4P(IFB_WORKER) + 5));
    ifb_patched[0] = 0xe9;
    memcpy(ifb_patched + 1, &rel, 4);
    ifb_own = ifb_held = ifb_passed = ifb_voiced = ifb_drew = 0;
    ifb_rows_written = ifb_rows_read = 0;
    if (!view_cas_bytes(IFB_WORKER, ifb_head, ifb_patched, 5)) {
        ifb_why = "entry";
        return 0;
    }
    ifb_installed = 1;
    ifb_why = "-";
    return 1;
}
