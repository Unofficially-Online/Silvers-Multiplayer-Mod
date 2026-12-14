/* Physics calls: X4's physics step without two needless system calls; the simulation is unchanged.
 * X4 calls Sleep(0) after every Jolt job, though all jobs run on the simulation thread. It also signals
 * an event at the end of every read of its collision-ignore map, though no writer waits. Both calls go
 * to small stubs instead: a spin, and a signal only while a writer holds the lock.
 * On in every session (Windows gate, a client's own choice): native_gate_physics_calls = true.
 * Limits: a site someone else changes is left alone and counted; nothing stops.
 * History: docs/native/history/physics_calls.md */

#ifndef X4MP_RUST_PHYSICS_CALLS /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Each call's displacement is pointed at a slot near the image that holds the stub's address. The sites
 * are checked first (the code in front, the import), switched with every other thread suspended and none
 * inside the six bytes, and put back at the stop. Other modules' pins read X4's own bytes. */

/* Entry points.
 *   phyc_arm()                            Lua gate.physics_calls(), UI thread
 *   phyc_check()                          every gate tick: a site no longer ours is counted once
 *   phyc_restore()                        at the stop
 *   phyc_overlaps(), phyc_unpatch_copy()  core/gate.c's pin view: X4's original bytes for other modules' pins
 *   phyc_status(out, capacity)            Lua gate.physics_calls_status: the PHYSICS_CALLS row
 * The Lua methods are in determinism/physics/lua/physics_calls_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_physics_calls   default on (Windows gate): the probe arms it */

/* ---- Sites and state ---- */

#include "determinism/physics/physics_calls/types.h"
#include "determinism/physics/physics_calls/c_shared.h"
static unsigned char phyc_original[PHYC_SITES][6], phyc_patched[PHYC_SITES][6];
static volatile LONG phyc_any;
static int phyc_installed, phyc_restored, phyc_intact;
static unsigned phyc_busy;
static uint64_t phyc_failures;
static const char *phyc_stage = "idle";
#include "determinism/physics/physics_calls/c_shared_test.h"

/* ---- The pin view: X4's own bytes for other modules ---- */

static int phyc_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&phyc_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        const unsigned char *at = X4P(phyc_sites[i].rva);
        if (p < at + 6 && p + bytes > at) {
            return 1;
        }
    }
    return 0;
}
static void phyc_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!*(volatile LONG *)&phyc_any || !image || !source || !bytes) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        const unsigned char *at = X4P(phyc_sites[i].rva);
        if (!(p < at + 6 && p + bytes > at)) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + 6 > p + bytes ? (size_t)(p + bytes - at) : 6;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, phyc_patched[i] + lo, hi - lo)) {
            memcpy(c, phyc_original[i] + lo, hi - lo);
        }
    }
}

#include "determinism/physics/physics_calls/c_kept.h"

/* ---- Arm, check, restore ---- */

/* Every gate tick: a site that is no longer ours is counted once; its calls are whoever's they are. */
static void phyc_check(void) {
    if (!phyc_installed || !phyc_intact) {
        return;
    }
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        if (memcmp(X4P(phyc_sites[i].rva), phyc_patched[i], 6)) {
            phyc_intact = 0;
            phyc_stage = "site_changed";
            ++phyc_failures;
            return;
        }
    }
}
/* The stop: X4's calls back. The pages stay: a thread may stand in a stub, or behind it in SetEvent. */
static void phyc_restore(void) {
    if (!phyc_installed) {
        return;
    }
    int clean = 1;
    for (unsigned i = PHYC_SITES; i-- > 0;) {
        if (!memcmp(X4P(phyc_sites[i].rva), phyc_original[i], 6)) {
            continue;
        }
        if (memcmp(X4P(phyc_sites[i].rva), phyc_patched[i], 6) ||
            !phyc_switch(i, phyc_patched[i], phyc_original[i])) {
            clean = 0;
        }
    }
    if (!clean) {
        phyc_stage = "restore_foreign";
        phyc_intact = 0;
        return;
    }
    InterlockedExchange(&phyc_any, 0);
    phyc_installed = 0;
    phyc_restored = 1;
    phyc_stage = "restored";
}
#include "determinism/physics/physics_calls/c_kept_site.h"
static int phyc_arm(void) {
    if (phyc_installed) {
        return 1;
    }
    if (!stats.active || !image || GetCurrentThreadId() != ui_thread) {
        phyc_stage = "state";
        return 0;
    }
    PHYC_WANTS(want)
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        if (phyc_import_test[i]) {
            want[i] = phyc_import_test[i];
        }
        if (!want[i] || !phyc_site_ok(i, want[i])) {
            pin_failed_rva = phyc_sites[i].rva;
            phyc_stage = "pins";
            return 0;
        }
    }
    PHYC_PAGE_WRITE(want[1], phyc_stage = "page";)
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        unsigned char *at = X4P(phyc_sites[i].rva);
        phyc_live->slot[i] = phyc_page + 0x40u * i;
        const int32_t d = (int32_t)((unsigned char *)&phyc_live->slot[i] - (at + 6));
        memcpy(phyc_original[i], at, 6);
        phyc_patched[i][0] = 0xff;
        phyc_patched[i][1] = 0x15;
        memcpy(phyc_patched[i] + 2, &d, 4);
    }
    phyc_failures = 0;
    phyc_restored = 0;
    InterlockedExchange(&phyc_any, 1);
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        if (!phyc_switch(i, phyc_original[i], phyc_patched[i])) {
            int left = 0;
            for (unsigned k2 = i; k2-- > 0;) {
                if (!phyc_switch(k2, phyc_patched[k2], phyc_original[k2])) {
                    left = 1;
                }
            }
            if (!left) {
                InterlockedExchange(&phyc_any, 0);
            }
            phyc_stage = "busy";
            return 0;
        }
    }
    phyc_installed = phyc_intact = 1;
    phyc_stage = "armed";
    return 1;
}

/* ---- Status ---- */

static int phyc_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", phyc_installed);
    status_int(&row, "intact", phyc_intact);
    status_text(&row, "stage", phyc_stage);
    status_u64(&row, "yields", phyc_live ? (unsigned long long)phyc_live->yields : 0ull);
    status_u64(&row, "spared", phyc_live ? (unsigned long long)phyc_live->spared : 0ull);
    status_u64(&row, "signalled", phyc_live ? (unsigned long long)phyc_live->signalled : 0ull);
    status_u64(&row, "failures", phyc_failures);
    status_uint(&row, "busy", phyc_busy);
    status_int(&row, "restored", phyc_restored);
    return status_end(&row);
}
#else
#include "determinism/physics/physics_calls/rust.h"
#endif
