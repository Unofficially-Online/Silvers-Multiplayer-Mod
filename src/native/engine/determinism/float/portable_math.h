/* Portable math: X4's CRT math entries and sin/cos helpers run our library, the same bits on every CPU.
 * X4.exe's CRT picks an FMA3 or an SSE2 body by CPU, so two Windows PCs can compute different results.
 * 26 transcendental entries and three sin/cos helpers jump to src/native/portable_math, as on Linux.
 * Turn on: native_gate_portable_math = true; on by default (D.ON), armed before the first admitted step.
 * Limits: stops the gate (stop 156) if an entry or stub changes; fmod, sqrt and round stay native.
 * History: docs/native/history/portable_math.md */

#ifndef X4MP_RUST_PORTABLE_MATH /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Each entry's first five bytes become a jmp to a 16-byte stub on a private page within reach, which jumps on
 * to the library; the original body never runs again. The switch is written with every other thread
 * suspended and none inside a five-byte window. While an entry holds our jump, other modules' reads of it see
 * X4's original bytes (the gate's patch view). The thread freezer here also serves about fifteen modules. */

/* Entry points (callers in core/gate.c unless named; the lua_* ones in lua/portable_math_lua.h).
 *   pmath_arm()                    lua_portable_math, from the probe: UI thread, before the first frame
 *   pmath_check()                  gate_tick_body, every gate tick; 0 stops the gate with PMATH_STOP_REASON
 *   pmath_owned()                  gate_sites_owned: every entry and the stub page still ours
 *   pmath_restore()                finish, at the stop: X4's bytes back
 *   pmath_unpatch_copy(src, c, n)  the gate's patch view (fp_patch_view): every read of X4 code, any thread
 *   pmath_freeze(), pmath_thaw(), pmath_frozen*   other modules that write X4 code or MXCSR with the other
 *                                  threads stopped (decimal, exact_reciprocal, fp_env and more)
 *   pmath_acos_rows, _n, _dropped  the hot join watch's dump (session/join/join_world.h): JOIN_WATCHACOS rows
 *   pmath_status(out, size)        lua_portable_math_status: the PORTABLE_MATH status row
 *   the replacements and x4pm_*    called by X4 through the stubs, on every X4 thread */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_portable_math  true: on in every session
 * Stop reason PMATH_STOP_REASON: an entry or the stub page changed. */

#include "determinism/float/portable_math/types.h"

#include "determinism/float/portable_math/c_kept.h"

/* ---- State ---- */

static int pmath_installed, pmath_restored, pmath_fma3 = -1;
static unsigned char *pmath_page;
static unsigned char pmath_original[PMATH_COUNT][5];
static volatile LONG pmath_any;          /* an entry may hold our bytes: the view is on */
static uintptr_t pmath_lo, pmath_hi;      /* RVA span of the entries' first five bytes */
static uint64_t pmath_kat_value;
static unsigned pmath_busy, pmath_attempts;
static volatile LONG64 pmath_failures;
static const char *pmath_stage = "idle";

#include "determinism/float/portable_math/c_freezer.h"

/* 1 when no frozen thread stands inside any [entry+1, entry+5). */
static int pmath_windows_clear(void) {
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[i], &c)) {
            return 0;
        }
        for (unsigned k = 0; k < PMATH_COUNT; k++) {
            uintptr_t entry = (uintptr_t)(X4P(pmath_sites[k].rva));
            if (c.Rip > entry && c.Rip < entry + 5) {
                return 0;
            }
        }
    }
    return 1;
}

/* ---- Jump and stub bytes ---- */

static void pmath_patch_bytes(unsigned i, unsigned char out[5]) {
    int32_t rel =
            (int32_t)((intptr_t)(pmath_page + i * PMATH_STUB) - (intptr_t)(X4P(pmath_sites[i].rva) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
}
static void pmath_stub_bytes(unsigned i, unsigned char out[PMATH_STUB]) {
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *target = pmath_sites[i].target;
    memcpy(out, jump, 6);
    memcpy(out + 6, &target, 8);
    out[14] = out[15] = 0xcc;
}

/* ---- Original-byte view (core/gate.c fp_patch_view) ---- */

static int pmath_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&pmath_any || !image || !source || !bytes || !pmath_page) {
        return 0;
    }
    const unsigned char *p = source;
    return p < X4P(pmath_hi) && p + bytes > X4P(pmath_lo);
}
/* Bytes of 'copy' (read from 'source') that hold our jump read as the originals. */
static void pmath_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!pmath_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < PMATH_COUNT; i++) {
        const unsigned char *at = X4P(pmath_sites[i].rva);
        if (at >= p + bytes || at + 5 <= p) {
            continue;
        }
        size_t lo = at < p ? (size_t)(p - at) : 0, hi = at + 5 > p + bytes ? (size_t)(p + bytes - at) : 5;
        unsigned char ours[5], *c = (unsigned char *)copy + (at + lo - p);
        pmath_patch_bytes(i, ours);
        if (!memcmp(c, ours + lo, hi - lo)) {
            memcpy(c, pmath_original[i] + lo, hi - lo);
        }
    }
}
static void pmath_bounds(void) {
    pmath_lo = UINTPTR_MAX;
    pmath_hi = 0;
    for (unsigned i = 0; i < PMATH_COUNT; i++) {
        if (pmath_sites[i].rva < pmath_lo) {
            pmath_lo = pmath_sites[i].rva;
        }
        if (pmath_sites[i].rva + 5u > pmath_hi) {
            pmath_hi = pmath_sites[i].rva + 5u;
        }
    }
}

/* ---- Install and restore ---- */

/* 0 original, 1 ours, -1 anything else (needs the page and the captured originals). It reads the raw bytes:
 * read_local shows the originals of our own patch, and code is always readable. */
static int pmath_state(unsigned i) {
    unsigned char now[5], ours[5];
    memcpy(now, X4P(pmath_sites[i].rva), 5);
    if (!memcmp(now, pmath_original[i], 5)) {
        return 0;
    }
    if (!pmath_page) {
        return -1;
    }
    pmath_patch_bytes(i, ours);
    return memcmp(now, ours, 5) ? -1 : 1;
}
/* Every entry function hashes to its pin, with our five bytes read as the originals. */
static int pmath_pins(void) {
    static unsigned char copy[0x2000];
    for (unsigned i = 0; i < PMATH_COUNT; i++) {
        const pmath_site *s = &pmath_sites[i];
        if (s->size > sizeof(copy)) {
            return 0;
        }
        memcpy(copy, X4P(s->rva), s->size);  /* raw */
        if (pmath_installed) {
            unsigned char ours[5];
            pmath_patch_bytes(i, ours);
            if (memcmp(copy, ours, 5)) {
                return 0;
            }
            memcpy(copy, pmath_original[i], 5);
        }
        if (!hash_ok(copy, s->size, s->sha)) {
            return 0;
        }
    }
    return 1;
}
static int pmath_page_ok(void) {
    if (!pmath_page) {
        return 0;
    }
    for (unsigned i = 0; i < PMATH_COUNT; i++) {
        unsigned char want[PMATH_STUB];
        pmath_stub_bytes(i, want);
        if (memcmp(pmath_page + i * PMATH_STUB, want, PMATH_STUB)) {
            return 0;
        }
    }
    return 1;
}
static unsigned char *pmath_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(PMATH_PAGE_ANCHOR)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reach = 1;
            for (unsigned i = 0; i < PMATH_COUNT; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(pmath_sites[i].rva) + 5);
                if (d <= INT32_MIN + 0x2000 || d >= INT32_MAX - 0x2000) {
                    reach = 0;
                }
            }
            if (reach) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int pmath_write_page(void) {
    DWORD old, ignored;
    if (!VirtualProtect(pmath_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(pmath_page, 0xcc, 0x1000);
    for (unsigned i = 0; i < PMATH_COUNT; i++) {
        pmath_stub_bytes(i, pmath_page + i * PMATH_STUB);
    }
    if (!VirtualProtect(pmath_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pmath_page, 0x1000);
    return 1;
}
/* All windows from one state to the other with every other thread suspended; a partial write is rolled back.
 * 1 done, 0 refused (nothing changed), -1 partial and stuck. */
static int pmath_switch_once(int install);
static int pmath_switch(int install) {
    if (install) {
        pmath_bounds();
        InterlockedExchange(&pmath_any, 1);
    }
    int r = pmath_switch_once(install);
    if (install ? r == 0 : r == 1) {
        InterlockedExchange(&pmath_any, 0); /* every entry original again */
    }
    return r;
}
static int pmath_switch_once(int install) {
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        ++pmath_attempts;
        if (!pmath_freeze()) {
            return 0;
        }
        if (!pmath_windows_clear()) {
            pmath_thaw();
            ++pmath_busy;
            Sleep(1);
            continue;
        }
        unsigned done = 0;
        int ok = 1;
        for (; done < PMATH_COUNT; done++) {
            unsigned char ours[5];
            pmath_patch_bytes(done, ours);
            if (!view_cas_bytes(pmath_sites[done].rva, install ? pmath_original[done] : ours,
                                install ? ours : pmath_original[done], 5)) {
                ok = 0;
                break;
            }
        }
        int stuck = 0;
        if (!ok) {
            for (unsigned i = 0; i < done; i++) {
                unsigned char ours[5];
                pmath_patch_bytes(i, ours);
                if (!view_cas_bytes(pmath_sites[i].rva, install ? ours : pmath_original[i],
                                    install ? pmath_original[i] : ours, 5)) {
                    stuck = 1;
                }
            }
        }
        pmath_thaw();
        return ok ? 1 : stuck ? -1 : 0;
    }
    return 0;
}

/* ---- Arm, check, restore ---- */

/* UI thread, before the first admitted frame. */
static int pmath_arm(void) {
    if (pmath_installed) {
        return stats.active != 0;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        pmath_stage = "state";
        return 0;
    }
    pmath_kat_value = x4pm_kat();
    if (pmath_kat_value != X4PM_KAT_EXPECTED) {
        pmath_stage = "kat";
        return 0;
    }
    if (!pmath_pins()) {
        pmath_stage = "pins";
        return 0;
    }
    for (unsigned i = 0; i < PMATH_COUNT; i++) {
        memcpy(pmath_original[i], X4P(pmath_sites[i].rva), 5); /* raw, just pinned */
    }
    if (!pmath_page) {
        pmath_page = pmath_alloc_page();
    }
    if (!pmath_page || !pmath_write_page() || !pmath_page_ok()) {
        pmath_stage = "page";
        return 0;
    }
    int flag = -1;
    if (read_local(X4P(PMATH_FMA3_FLAG), &flag, 4)) {
        pmath_fma3 = flag;
    }
    pmath_failures = 0;
    pmath_restored = 0;
    int r = pmath_switch(1);
    if (r != 1) {
        pmath_stage = r < 0 ? "stuck" : "busy";
        if (r < 0) {
            InterlockedIncrement64(&pmath_failures);
        }
        return 0;
    }
    pmath_installed = 1;
    pmath_stage = "armed";
    return 1;
}
static int pmath_owned(void) {
    if (!pmath_installed) {
        return 1;
    }
    for (unsigned i = 0; i < PMATH_COUNT; i++) {
        if (pmath_state(i) != 1) {
            return 0;
        }
    }
    return pmath_page_ok();
}
/* Gate tick: any change stops the gate with reason 156. */
static int pmath_check(void) {
    if (InterlockedCompareExchange64(&pmath_failures, 0, 0)) {
        return 0;
    }
    if (!pmath_owned()) {
        pmath_stage = "site_changed";
        InterlockedIncrement64(&pmath_failures);
        return 0;
    }
    return 1;
}
static void pmath_restore(void) {
    if (!pmath_installed) {
        return;
    }
    for (unsigned i = 0; i < PMATH_COUNT; i++) {
        if (pmath_state(i) != 1) {
            pmath_stage = "restore_foreign";
            return;
        }
    }
    int r = pmath_switch(0);
    if (r == 1) {
        pmath_installed = 0;
        pmath_restored = 1;
        pmath_stage = "restored";
    } else {
        pmath_stage = r < 0 ? "restore_stuck" : "restore_busy";
    }
}

/* ---- Status row ---- */

static int pmath_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", pmath_installed);
    status_uint(&row, "sites", PMATH_COUNT);
    status_int(&row, "fma3", pmath_fma3);
    status_hex64(&row, "kat", pmath_kat_value);
    status_int(&row, "restored", pmath_restored);
    status_text(&row, "stage", pmath_stage);
    status_uint(&row, "attempts", pmath_attempts);
    status_uint(&row, "busy", pmath_busy);
    status_uint(&row, "threads", pmath_frozen_max);
    status_i64(&row, "failures", pmath_failures);
    return status_end(&row);
}
#else
#include "determinism/float/portable_math/rust.h"
#endif
