/* Exact reciprocal: X4's approximate 1/x and 1/sqrt(x) instructions become exact division and square root.
 * Intel and AMD CPUs return different bits for those instructions, so Windows PCs of both kinds drift apart.
 * Use it in every session: a rewritten site gives the same bits on every x86-64 CPU, as Linux X4 computes.
 * Turn on: native_gate_exact_reciprocal = true; on by default.
 * Limits: arms only before the first admitted frame, with no thread inside a site; a changed site stops it.
 * History: docs/native/history/exact_reciprocal.md */

/* How it works.
 *   rcpss d, s                    d[0] = 1.0f / s[0]          (DIVSS)
 *   rsqrtss d, s                  d[0] = 1.0f / sqrt(s[0])    (SQRTSS, then DIVSS)
 *   rsqrtss d, s ... rcpss d, d   d[0] = sqrt(s[0])           (SQRTSS; the RCPSS emits nothing)
 * Lanes 1-3 of d and the flags are unchanged. Each window of whole instructions starts with a jmp to its
 * trampoline in our region. The windows are generated (exact_reciprocal_sites.h, gen_exact_reciprocal.py);
 * the trampolines come from src/native/portable_math/exact_reciprocal_emit.h, shared with Linux. */

/* Entry points (callers in core/gate.c; the lua_* ones in lua/exact_reciprocal_lua.h).
 *   xrcp_arm()                      lua_exact_reciprocal, from the probe: UI thread, before the first frame
 *   xrcp_check()                    gate_tick_body, on its check turns or after a failure; 0 stops the gate
 *   xrcp_owned()                    gate_sites_owned / gate_sites_unowned: every window and the region ours
 *   xrcp_overlaps, xrcp_unpatch_copy   the gate's patch view: X4's bytes over our windows, any thread
 *   xrcp_restore()                  finish, at the stop: X4's bytes back
 *   xrcp_status(out, size)          lua_exact_reciprocal_status: the EXACT_RECIPROCAL status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_exact_reciprocal  true: on in every session
 * Stop reason XRCP_STOP_REASON: a window or the region changed. */

#include "../portable_math/exact_reciprocal_emit.h"
#include "determinism/float/exact_reciprocal_sites.h"

/* ---- Stop reason and layout ---- */

#define XRCP_STOP_REASON 157u
#define XRCP_DROP 16u              /* no red zone on Windows */
#define XRCP_PAGE_ANCHOR 0xd00000u /* the region is allocated near the middle of X4's code */

/* ---- State ---- */

static unsigned char *xrcp_region;
static size_t xrcp_region_size;
static unsigned char xrcp_original[XRCP_WINDOWS][XRCP_MAX_WINDOW];
static volatile unsigned char xrcp_patched[XRCP_WINDOWS];
static unsigned char xrcp_sizes[XRCP_WINDOWS];
static volatile LONG xrcp_any;
static int xrcp_installed, xrcp_restored;
static unsigned xrcp_busy, xrcp_attempts;
static volatile LONG64 xrcp_failures;
static const char *xrcp_stage = "idle";

/* ---- Patch bytes ---- */

static void xrcp_patch_bytes(unsigned i, unsigned char out[XRCP_MAX_WINDOW]) {
    const xrcp_window *w = &xrcp_windows[i];
    int32_t rel = (int32_t)((intptr_t)(xrcp_region + XRCP_CONSTANTS + (size_t)i * XRCP_SLOT) -
                            (intptr_t)(X4P(w->rva) + 5));
    memset(out, 0xcc, XRCP_MAX_WINDOW);
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
}
/* 0 original, 1 ours, -1 anything else. */
static int xrcp_state(unsigned i) {
    const xrcp_window *w = &xrcp_windows[i];
    unsigned char ours[XRCP_MAX_WINDOW];
    const unsigned char *now =
            X4P(w->rva); /* the raw bytes (read_local shows the originals); code is always readable */
    if (!memcmp(now, xrcp_original[i], w->length)) {
        return 0;
    }
    if (!xrcp_region) {
        return -1;
    }
    xrcp_patch_bytes(i, ours);
    return memcmp(now, ours, w->length) ? -1 : 1;
}

/* ---- Original-byte view for the gate's code reads (forward declared in core/gate.c) ---- */

static int xrcp_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&xrcp_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    return p < X4P(0x6fa9000) && p + bytes > image;
}
static void xrcp_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!xrcp_overlaps(source, bytes)) {
        return;
    }
    uintptr_t lo = X4R((uintptr_t)source), hi = lo + bytes;
    unsigned first = 0, last = XRCP_WINDOWS; /* windows are sorted by RVA */
    while (first < last) {
        unsigned mid = (first + last) / 2;
        if (xrcp_windows[mid].rva + (uintptr_t)xrcp_windows[mid].length <= lo) {
            first = mid + 1;
        } else {
            last = mid;
        }
    }
    for (unsigned i = first; i < XRCP_WINDOWS && xrcp_windows[i].rva < hi; i++) {
        if (!xrcp_patched[i]) {
            continue;
        }
        const xrcp_window *w = &xrcp_windows[i];
        for (unsigned k = 0; k < w->length; k++) {
            uintptr_t at = w->rva + k;
            if (at >= lo && at < hi) {
                ((unsigned char *)copy)[at - lo] = xrcp_original[i][k];
            }
        }
    }
}

/* ---- Pins ---- */

/* A window's digest in the running build: the table's (9.00), or the build's from x4/build_table.h (0:
 * never). */
static uint64_t xrcp_digest(unsigned i) {
    const x4_build_info *b = &x4_builds[x4_build];
    if (!b->xrcp) {
        return xrcp_windows[i].digest;
    }
    return b->nxrcp == XRCP_WINDOWS ? b->xrcp[i] : 0;
}
static int xrcp_pins(void) {
    for (unsigned i = 0; i < XRCP_WINDOWS; i++) {
        const xrcp_window *w = &xrcp_windows[i];
        SIZE_T got = 0;
        if (w->length < 5 || w->length > XRCP_MAX_WINDOW ||
            (i && w->rva < xrcp_windows[i - 1].rva + xrcp_windows[i - 1].length)) {
            return 0;
        }
        if (!ReadProcessMemory(GetCurrentProcess(), X4P(w->rva), xrcp_original[i], w->length, &got) ||
            got != w->length || !xrcp_digest(i) || xrcp_fnv(xrcp_original[i], w->length) != xrcp_digest(i)) {
            return 0;
        }
    }
    return 1;
}

/* ---- Trampoline region: constants at offset 0, 16-aligned for ANDPS/ORPS, then a slot per window ---- */

static unsigned char *xrcp_alloc_region(size_t size) {
    uintptr_t at = (uintptr_t)(X4P(XRCP_PAGE_ANCHOR)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t far_low = (intptr_t)p - (intptr_t)(X4P(xrcp_windows[0].rva));
            intptr_t far_high = (intptr_t)(p + size) - (intptr_t)(X4P(xrcp_windows[XRCP_WINDOWS - 1].rva));
            if (far_low > INT32_MIN / 2 && far_low < INT32_MAX / 2 && far_high > INT32_MIN / 2 &&
                far_high < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int xrcp_build(void) {
    size_t size = XRCP_CONSTANTS + (size_t)XRCP_WINDOWS * XRCP_SLOT;
    size = (size + 0xffff) & ~(size_t)0xffff;
    if (!xrcp_region) {
        xrcp_region = xrcp_alloc_region(size);
        xrcp_region_size = size;
    }
    if (!xrcp_region) {
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(xrcp_region, xrcp_region_size, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(xrcp_region, 0xcc, xrcp_region_size);
    memcpy(xrcp_region, xrcp_constants, sizeof(xrcp_constants));
    for (unsigned i = 0; i < XRCP_WINDOWS; i++) {
        unsigned size_used;
        if (!xrcp_emit_window(xrcp_region + XRCP_CONSTANTS + (size_t)i * XRCP_SLOT, &xrcp_windows[i],
                              xrcp_original[i], X4P(xrcp_windows[i].rva), xrcp_region, XRCP_DROP,
                              &size_used)) {
            VirtualProtect(xrcp_region, xrcp_region_size, PAGE_EXECUTE_READ, &ignored);
            return 0;
        }
        xrcp_sizes[i] = (unsigned char)size_used;
    }
    if (!VirtualProtect(xrcp_region, xrcp_region_size, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), xrcp_region, xrcp_region_size);
    return 1;
}

/* ---- Switching ---- */

/* 1 when no frozen thread stands strictly inside a window (needs pmath_freeze). */
static int xrcp_windows_clear(void) {
    for (unsigned t = 0; t < pmath_frozen_count; t++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[t], &c)) {
            return 0;
        }
        if (c.Rip <= (uintptr_t)image || c.Rip >= (uintptr_t)X4P(0x6fa9000)) {
            continue;
        }
        uintptr_t rva = X4R(c.Rip);
        unsigned first = 0, last = XRCP_WINDOWS;
        while (first < last) {
            unsigned mid = (first + last) / 2;
            if (xrcp_windows[mid].rva + (uintptr_t)xrcp_windows[mid].length <= rva) {
                first = mid + 1;
            } else {
                last = mid;
            }
        }
        if (first < XRCP_WINDOWS && rva > xrcp_windows[first].rva &&
            rva < xrcp_windows[first].rva + (uintptr_t)xrcp_windows[first].length) {
            return 0;
        }
    }
    return 1;
}
/* Every window from one state to the other with the other threads frozen; 1 done, 0 nothing changed, -1
 * partial and stuck. */
static int xrcp_switch(int install) {
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        ++xrcp_attempts;
        if (!pmath_freeze()) {
            return 0;
        }
        if (!xrcp_windows_clear()) {
            pmath_thaw();
            ++xrcp_busy;
            Sleep(1);
            continue;
        }
        unsigned done = 0;
        int ok = 1;
        for (; done < XRCP_WINDOWS; done++) {
            unsigned char ours[XRCP_MAX_WINDOW];
            xrcp_patch_bytes(done, ours);
            const xrcp_window *w = &xrcp_windows[done];
            if (!view_cas_bytes(w->rva, install ? xrcp_original[done] : ours,
                                install ? ours : xrcp_original[done], w->length)) {
                ok = 0;
                break;
            }
            xrcp_patched[done] = (unsigned char)(install != 0);
            if (install) {
                InterlockedExchange(&xrcp_any, 1);
            }
        }
        int stuck = 0;
        if (!ok) {
            for (unsigned i = 0; i < done; i++) {
                unsigned char ours[XRCP_MAX_WINDOW];
                xrcp_patch_bytes(i, ours);
                const xrcp_window *w = &xrcp_windows[i];
                if (view_cas_bytes(w->rva, install ? ours : xrcp_original[i],
                                   install ? xrcp_original[i] : ours, w->length)) {
                    xrcp_patched[i] = (unsigned char)!install;
                } else {
                    stuck = 1;
                }
            }
        }
        int any = 0;
        for (unsigned i = 0; i < XRCP_WINDOWS; i++) {
            any |= xrcp_patched[i];
        }
        InterlockedExchange(&xrcp_any, any);
        pmath_thaw();
        return ok ? 1 : stuck ? -1 : 0;
    }
    return 0;
}

/* ---- Arm, check, restore ---- */

/* UI thread, before the first admitted frame. */
static int xrcp_arm(void) {
    if (xrcp_installed) {
        return stats.active != 0;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        xrcp_stage = "state";
        return 0;
    }
    if (InterlockedCompareExchange(&xrcp_any, 0, 0)) {
        xrcp_stage = "stuck";
        return 0;
    }
    if (!xrcp_pins()) {
        xrcp_stage = "pins";
        return 0;
    }
    if (!xrcp_build()) {
        xrcp_stage = "build";
        return 0;
    }
    for (unsigned i = 0; i < XRCP_WINDOWS; i++) {
        if (xrcp_state(i) != 0) {
            xrcp_stage = "site";
            return 0;
        }
    }
    xrcp_failures = 0;
    xrcp_restored = 0;
    int r = xrcp_switch(1);
    if (r != 1) {
        xrcp_stage = r < 0 ? "stuck" : "busy";
        if (r < 0) {
            InterlockedIncrement64(&xrcp_failures);
        }
        return 0;
    }
    xrcp_installed = 1;
    xrcp_stage = "armed";
    return 1;
}
static int xrcp_owned(void) {
    if (!xrcp_installed) {
        return 1;
    }
    for (unsigned i = 0; i < XRCP_WINDOWS; i++) {
        if (xrcp_state(i) != 1) {
            return 0;
        }
    }
    return xrcp_region && !memcmp(xrcp_region, xrcp_constants, sizeof(xrcp_constants));
}
/* On the gate's check turns: any change stops the gate with reason 157. */
static int xrcp_check(void) {
    if (InterlockedCompareExchange64(&xrcp_failures, 0, 0)) {
        return 0;
    }
    if (!xrcp_owned()) {
        xrcp_stage = "site_changed";
        InterlockedIncrement64(&xrcp_failures);
        return 0;
    }
    return 1;
}
static void xrcp_restore(void) {
    if (!xrcp_installed) {
        return;
    }
    for (unsigned i = 0; i < XRCP_WINDOWS; i++) {
        if (xrcp_state(i) != 1) {
            xrcp_stage = "restore_foreign";
            return;
        }
    }
    int r = xrcp_switch(0);
    if (r == 1) {
        xrcp_installed = 0;
        xrcp_restored = 1;
        xrcp_stage = "restored";
    } else {
        xrcp_stage = r < 0 ? "restore_stuck" : "restore_busy";
    }
}

/* ---- Status row ---- */

static int xrcp_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", xrcp_installed);
    status_uint(&row, "windows", XRCP_WINDOWS);
    status_uint(&row, "rewritten", XRCP_REWRITTEN);
    status_int(&row, "restored", xrcp_restored);
    status_text(&row, "stage", xrcp_stage);
    status_uint(&row, "attempts", xrcp_attempts);
    status_uint(&row, "busy", xrcp_busy);
    status_i64(&row, "failures", xrcp_failures);
    return status_end(&row);
}
