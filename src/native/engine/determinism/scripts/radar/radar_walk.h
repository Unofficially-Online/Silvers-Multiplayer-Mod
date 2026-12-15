/* Radar walk: the radar scan's search for its objects, the same answer in less time. X4's walk over a
 * zone's published children misses the cache at every child: half the radar thread's time. Our copy
 * of the walk fetches the next children ahead and asks X4's own filters in the same order, so the
 * scan gets the same objects in the same order. A client's own choice: nothing simulated depends on
 * it. Turn on: native_gate_radar_walk = 'lean' (session default) | 'lean_check' | true (prefetch
 * only) | 'check' (compares with X4's walk; a difference turns it off for the session). History:
 * docs/native/history/radar_walk.md */

#ifndef X4MP_RUST_RADAR_WALK /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/lua/radar_walk_lua.h.
 *   rwalk_arm(mode)                  lua_radar_walk, UI thread before the first step: pins, page, the call
 *   rwalk_entry(...)                 called by X4 instead of its walk: the sector scan, radar thread
 *   rwalk_check()                    every gate tick: a changed site is counted once, ends nothing
 *   rwalk_restore()                  at the stop: X4's call back; the page stays
 *   rwalk_overlaps(source, bytes)    the gate's copy helpers: other modules' pins read X4's bytes
 *   rwalk_unpatch_copy(...)          the same helpers: X4's bytes back into a copy
 *   rwalk_status(out, capacity)      the RADAR_WALK row (lua_radar_walk_status) */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_radar_walk   'lean' | 'lean_check' | true | 'check' | false
 *   native_gate_radar_warm   true (session default) | false, independent of the walk */

/* ---- X4's walk and its site ---- */

#include "determinism/scripts/radar/radar_walk/types.h"
#include "determinism/scripts/radar/radar_walk/c_kept_site.h"

/* State. The mode: interlocked (arm and restore write it, the radar thread turns it off in check mode). */
static volatile LONG rwalk_mode;
/* The site's stage: UI thread (arm, restore) and the gate tick (check). */
static int rwalk_installed, rwalk_restored, rwalk_intact;
static const char *rwalk_stage = "idle";
/* Counters of the status row: the radar thread's walks. */
static volatile LONG64 rwalk_walks, rwalk_children, rwalk_taken, rwalk_checked, rwalk_bad;
static uint64_t rwalk_failures;
static volatile LONG64 rwalk_known_count, rwalk_asked;
static int rwalk_lean_pinned;
static rwalk_grow_fn rwalk_grow_test; /* tests only: in place of X4's growth */
static rwalk_fn rwalk_native_test; /* tests only: in place of X4's walk */
static int rwalk_bank_test = -1; /* tests only: the bank */
static void *rwalk_own[RWALK_CHECK_MAX]; /* check mode: this walk's vector (the radar thread's alone) */

/* ---- Copies of X4's bytes ---- */

#include "determinism/scripts/radar/radar_walk/c_kept_copy.h"

/* ---- The walk with prefetch ---- */

static inline unsigned char rwalk_ask(void *filter, void *object) {
    return ((rwalk_filter_fn)(*(void ***)filter)[3])(filter, object);
}
static inline void rwalk_push(rwalk_vector *v, void *object, int own) {
    if (v->end != v->room) {
        *v->end++ = object;
        return;
    }
    if (own) {
        ++v->end;
        return;
    } /* check mode past its own room: counted by the difference */
    void *value = object;
    (rwalk_grow_test ? rwalk_grow_test : (rwalk_grow_fn)(void *)(X4P(RWALK_GROW)))(v, v->end, &value);
}
/* The children ahead of place i: the object's two lines, its vector's first entries, the first of those.
 * Every load here is one the walk makes itself a moment later, and only of lines already asked for. */
static inline void rwalk_ahead(void **at, void **end, size_t bank) {
    if (at + 8 < end && at[8]) {
        __builtin_prefetch(at[8]);
        __builtin_prefetch((unsigned char *)at[8] + RWALK_CHILDREN + bank);
    }
    if (at + 4 < end && at[4]) {
        __builtin_prefetch(*(void **)((unsigned char *)at[4] + RWALK_CHILDREN + bank));
    }
    if (at + 2 < end && at[2]) {
        void **const b = *(void ***)((unsigned char *)at[2] + RWALK_CHILDREN + bank),
                     **const e = *(void ***)((unsigned char *)at[2] + RWALK_CHILDREN + 8 + bank);
        /* The vector's first entry is read only when it has one. */
        if (b != e && b[0]) {
            __builtin_prefetch(b[0]);
            __builtin_prefetch((unsigned char *)b[0] + RWALK_CHILDREN + bank);
        }
    }
}
static void rwalk_run(void *component, rwalk_vector *out, void *accept, rwalk_descend *descend, size_t bank,
                      int own, LONG64 *children, LONG64 *taken) {
    void **at = *(void ***)((unsigned char *)component + RWALK_CHILDREN + bank),
         **const end = *(void ***)((unsigned char *)component + RWALK_CHILDREN + 8 + bank);
    for (void **p = at; p < end && p < at + 8; p++) {
        if (*p) {
            __builtin_prefetch(*p);
            __builtin_prefetch((unsigned char *)*p + RWALK_CHILDREN + bank);
        }
    }
    for (; at != end; at++) {
        void *const child = *at;
        rwalk_ahead(at, end, bank);
        if (!child) {
            continue;
        }
        ++*children;
        if (descend && !descend->after && rwalk_ask(descend->filter, child)) {
            continue;
        }
        if (rwalk_ask(accept, *at)) {
            rwalk_push(out, *at, own);
            ++*taken;
        }
        if (descend && descend->after && rwalk_ask(descend->filter, *at)) {
            continue;
        }
        rwalk_run(*at, out, accept, descend, bank, own, children, taken);
    }
}
#else
#include "determinism/scripts/radar/radar_walk/rust.h"
#endif
#include "x4/radar/lean_walk.h"
#ifndef X4MP_RUST_RADAR_WALK
/* The view cache bank this thread reads: the MoveWorker has its own. */
static size_t rwalk_bank(void) {
    if (rwalk_bank_test >= 0) {
        return (size_t)rwalk_bank_test << 7;
    }
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    const uint32_t mover = *(uint32_t *)((unsigned char *)tls[0] + X4_OFF_THREAD_STATE_VIEW_SELECTOR);
    return (size_t)*(volatile uint32_t *)(X4P(mover ? RWALK_BANK_MOVER : RWALK_BANK)) << 7;
}

/* ---- The scan's call ---- */

/* 'check': X4's walk fills the scan's vector, ours its own, and the two are compared. */
static __attribute__((noinline)) void rwalk_entry(void *component, rwalk_vector *out, void *accept,
                                                  rwalk_descend *descend, unsigned char clear) {
    const rwalk_fn native = rwalk_native_test ? rwalk_native_test : (rwalk_fn)(void *)(X4P(RWALK_WALK));
    const LONG mode = rwalk_mode;
    LONG64 children = 0, taken = 0;
    if (mode == RWALK_OFF) {
        native(component, out, accept, descend, clear);
        return;
    }
    InterlockedIncrement64(&rwalk_walks);
    const int lean = mode == RWALK_LEAN || mode == RWALK_LEAN_CHECK;
    LONG64 known = 0, asked = 0;
    rwalk_known k;
    const rwalk_known *kp = lean && rwalk_known_of(descend, &k) ? &k : NULL;
    if (mode == RWALK_ON || mode == RWALK_LEAN) {
        if (clear) {
            out->end = out->begin;
        }
        if (lean) {
            rwalk_run_lean(component, out, accept, descend, kp, rwalk_bank(), 0, &children, &taken, &known,
                           &asked);
        } else {
            rwalk_run(component, out, accept, descend, rwalk_bank(), 0, &children, &taken);
        }
    } else {
        rwalk_vector mine = {rwalk_own, rwalk_own, rwalk_own + RWALK_CHECK_MAX};
        if (lean) {
            rwalk_run_lean(component, &mine, accept, descend, kp, rwalk_bank(), 1, &children, &taken, &known,
                           &asked);
        } else {
            rwalk_run(component, &mine, accept, descend, rwalk_bank(), 1, &children, &taken);
        }
        const size_t had = clear ? 0 : (size_t)(out->end - out->begin);
        native(component, out, accept, descend, clear);
        const size_t n = (size_t)(out->end - out->begin) - had;
        InterlockedIncrement64(&rwalk_checked);
        if ((LONG64)n != taken ||
            (n <= RWALK_CHECK_MAX && memcmp(out->begin + had, rwalk_own, n * sizeof(void *)))) {
            InterlockedIncrement64(&rwalk_bad);
            InterlockedExchange(&rwalk_mode, RWALK_OFF);
            rwalk_stage = "differs";
            ++rwalk_failures;
        }
    }
    InterlockedExchangeAdd64(&rwalk_children, children);
    InterlockedExchangeAdd64(&rwalk_taken, taken);
    if (known) {
        InterlockedExchangeAdd64(&rwalk_known_count, known);
    }
    if (asked) {
        InterlockedExchangeAdd64(&rwalk_asked, asked);
    }
}

/* ---- Install, check, restore ---- */

#include "determinism/scripts/radar/radar_walk/c_kept.h"

/* ---- Status row ---- */

static int rwalk_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", rwalk_installed);
    const LONG mode = rwalk_mode;
    status_text(&row, "mode",
                mode == RWALK_LEAN         ? "lean"
                : mode == RWALK_LEAN_CHECK ? "lean_check"
                : mode == RWALK_ON         ? "on"
                : mode == RWALK_CHECK      ? "check"
                                           : "off");
    status_int(&row, "intact", rwalk_intact);
    status_text(&row, "stage", rwalk_stage);
    status_i64(&row, "walks", rwalk_walks);
    status_i64(&row, "children", rwalk_children);
    status_i64(&row, "taken", rwalk_taken);
    status_i64(&row, "checked", rwalk_checked);
    status_i64(&row, "bad", rwalk_bad);
    status_u64(&row, "failures", rwalk_failures);
    status_int(&row, "restored", rwalk_restored);
    status_i64(&row, "known", rwalk_known_count);
    status_i64(&row, "asked", rwalk_asked);
    status_int(&row, "lean_pins", rwalk_lean_pinned);
    return status_end(&row);
}
#endif
