/* Texture find: X4's search for a UI texture by name starts where it found that name last.
 * Every UI element asks for its texture by path in every UI update, and X4 walks its texture table from the
 * start each time: about 0.6 ms of the simulation thread's step with no menu open.
 * Two small stubs remember the place per hash; anything unexpected falls back to X4's own search.
 * Turn on: native_gate_texture_find (on in every session; Windows gate; this client's speed only).
 * Limits: a changed site is counted (failures) and nothing stops; the stub pages stay after the restore.
 * History: docs/native/history/texture_find.md */

#ifndef X4MP_RUST_TEXTURE_FIND /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c; the Lua surface is presentation/render/lua/texture_find_lua.h).
 *   txf_arm()                          gate.texture_find: at arming (UI thread)
 *   txf_check()                        every gate tick: a changed site is counted
 *   txf_restore()                      at the stop
 *   txf_overlaps(), txf_unpatch_copy() other modules' pin checks: X4's own bytes under our sites
 *   txf_status(out, capacity)          gate.texture_find_status: the TEXTURE_FIND row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_texture_find   default on (Windows gate) */

#include "presentation/render/texture_find/types.h"
#include "presentation/render/texture_find/c_shared.h"

/* ---- State ---- */

/* The patch: the UI thread at arming, the main thread at the check and the stop. */
static unsigned char txf_patched[2][7];
static volatile LONG txf_any;
static int txf_installed, txf_restored, txf_intact;
static unsigned txf_busy;
static uint64_t txf_failures;
static const char *txf_stage = "idle";

/* ---- Other modules' pins: the original bytes ---- */

static int txf_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&txf_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < 2; i++) {
        const unsigned char *at = X4P(txf_sites[i].rva);
        if (p < at + txf_sites[i].size && p + bytes > at) {
            return 1;
        }
    }
    return 0;
}
static void txf_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!txf_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < 2; i++) {
        const unsigned char *at = X4P(txf_sites[i].rva);
        const size_t size = txf_sites[i].size;
        if (!(p < at + size && p + bytes > at)) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + size > p + bytes ? (size_t)(p + bytes - at) : size;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, txf_patched[i] + lo, hi - lo)) {
            memcpy(c, txf_sites[i].head + lo, hi - lo);
        }
    }
}

#include "presentation/render/texture_find/c_kept.h"

/* ---- Arm, check, restore ---- */

static int txf_arm(void) {
    if (txf_installed) {
        return 1;
    }
    if (!stats.active || !image || GetCurrentThreadId() != ui_thread) {
        txf_stage = "state";
        return 0;
    }
    if (TXF_PINS_BAD()) {
        pin_failed_rva = TXF_FN;
        txf_stage = "pins";
        return 0;
    }
    TXF_PAGE_WRITE(txf_stage = "page";)
    for (unsigned i = 0; i < 2; i++) {
        memset(txf_patched[i], 0x90, 7);
        txf_patched[i][0] = 0xe9;
        const int32_t d = (int32_t)((intptr_t)(txf_page + 0x80u * i) - (intptr_t)(X4P(txf_sites[i].rva) + 5));
        memcpy(txf_patched[i] + 1, &d, 4);
    }
    txf_failures = 0;
    txf_restored = 0;
    InterlockedExchange(&txf_any, 1);
    /* the note first: a look without places misses, which is X4's search */
    if (!txf_switch(1, txf_note_head, txf_patched[1]) || !txf_switch(0, txf_look_head, txf_patched[0])) {
        const int back =
                !memcmp(X4P(TXF_NOTE), txf_note_head, 6) || txf_switch(1, txf_patched[1], txf_note_head);
        if (back) {
            InterlockedExchange(&txf_any, 0);
        }
        txf_stage = "busy";
        return 0;
    }
    txf_installed = txf_intact = 1;
    txf_stage = "armed";
    return 1;
}
static void txf_check(void) {
    if (!txf_installed || !txf_intact) {
        return;
    }
    for (unsigned i = 0; i < 2; i++) {
        if (memcmp(X4P(txf_sites[i].rva), txf_patched[i], txf_sites[i].size)) {
            txf_intact = 0;
            txf_stage = "site_changed";
            ++txf_failures;
            return;
        }
    }
}
/* The stop: X4's code back; the pages stay (a thread may be in a stub). */
static void txf_restore(void) {
    if (!txf_installed) {
        return;
    }
    int clean = 1;
    for (unsigned i = 0; i < 2; i++) {
        if (!memcmp(X4P(txf_sites[i].rva), txf_sites[i].head, txf_sites[i].size)) {
            continue;
        }
        if (!txf_switch(i, txf_patched[i], txf_sites[i].head)) {
            clean = 0;
        }
    }
    if (!clean) {
        txf_stage = "restore_foreign";
        txf_intact = 0;
        return;
    }
    InterlockedExchange(&txf_any, 0);
    txf_installed = 0;
    txf_restored = 1;
    txf_stage = "restored";
}

/* ---- Status ---- */

static int txf_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", txf_installed);
    status_int(&row, "intact", txf_intact);
    status_text(&row, "stage", txf_stage);
    status_u64(&row, "hits", txf_live ? (unsigned long long)txf_live->hits : 0ull);
    status_u64(&row, "misses", txf_live ? (unsigned long long)txf_live->misses : 0ull);
    status_u64(&row, "failures", txf_failures);
    status_uint(&row, "busy", txf_busy);
    status_int(&row, "restored", txf_restored);
    return status_end(&row);
}
#else
#include "presentation/render/texture_find/rust.h"
#endif
