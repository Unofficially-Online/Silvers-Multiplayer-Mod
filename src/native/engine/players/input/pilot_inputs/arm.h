/* Pilot inputs, part: arming, with the manifest, the config check and the delay the wire needs. */

/* ---- The manifest and the config ---- */

/* The slots' saved ship IDs: 16 hex digits each, comma separated, no zero and no repeat. */
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: window_arm.rs */
static int pilot_parse_manifest(const char *text, uint64_t saved[PILOT_SLOTS], unsigned *count) {
    unsigned n = 0;
    size_t at = 0;
    if (!text) {
        return 0;
    }
    for (;;) {
        uint64_t value = 0;
        for (unsigned i = 0; i < 16; i++) {
            char c = text[at + i];
            unsigned d = c >= '0' && c <= '9'   ? (unsigned)(c - '0')
                         : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10)
                                                : 16;
            if (d > 15) {
                return 0;
            }
            value = (value << 4) | d;
        }
        if (!value || n >= PILOT_SLOTS) {
            return 0;
        }
        for (unsigned j = 0; j < n; j++) {
            if (saved[j] == value) {
                return 0;
            }
        }
        saved[n++] = value;
        at += 16;
        if (!text[at]) {
            break;
        }
        if (text[at] != ',') {
            return 0;
        }
        ++at;
    }
    *count = n;
    return 1;
}
static int pilot_config_valid(unsigned count, unsigned source, unsigned delay, uint64_t start, uint64_t stop,
                              unsigned suppress) {
    if (!count || count > PILOT_SLOTS || suppress > 1 || stop < start || stop > PILOT_TICK_MAX ||
        start < PILOT_SUPPRESS_LEAD + 2) {
        return 0;
    }
    if (source == PILOT_SOURCE_SCRIPT) {
        return delay == 0;
    }
    return source == PILOT_SOURCE_WIRE && delay >= PILOT_DELAY_MIN && delay <= PILOT_DELAY_MAX &&
           start > delay;
}
#endif

/* ---- The delay the wire needs ---- */

/* A wire record must be staged before its apply tick; with native_gate_pilot_early
 * (players/input/pilot_early.h) before that tick's replay, so the delay may be one less. */
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: state.rs */
static int pilot_early;
#endif
/* C users: this module and players/input/pilot_native/pass.h */
#if !defined(X4MP_RUST_PILOT_INPUTS) || !defined(X4MP_RUST_PILOT_NATIVE)
static int pearly_stage(uint64_t tick, const char **why);
static void pearly_note(uint64_t tick);
static void pearly_delay(uint64_t tick);
#endif
#ifndef X4MP_RUST_PILOT_EARLY /* C users before players/input/pilot_early.h: pilot_stock's capture */
static int pearly_ledger_at(uint64_t tick, uint32_t *out);
#else
#include "players/input/pilot_early/rust_early.h"
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* only this module's C calls it before players/input/pilot_early.h */
static int pearly_ready(void);
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: window_arm.rs */
static int pilot_delay_covers(unsigned source, unsigned delay, unsigned lookahead) {
    return source != PILOT_SOURCE_WIRE || delay >= PILOT_DELAY_MIN - (pilot_early ? 1u : 0u) + lookahead;
}
#endif

/* ---- Arming ---- */

/* Slot ships resolved as highway traffic: resolves, the first tick and its slot, for the stop row. */
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: state.rs */
static volatile LONG64 pilot_highway_ticks;
static uint64_t pilot_highway_first;
static unsigned pilot_highway_slot; /* resolves as highway traffic */
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: window_arm.rs */
static int pilot_arm(const char *manifest, unsigned source, unsigned delay, uint64_t start, uint64_t stop,
                     unsigned suppress) {
    uint64_t saved[PILOT_SLOTS];
    unsigned count = 0;
    if (!pilot_parse_manifest(manifest, saved, &count) ||
        !pilot_config_valid(count, source, delay, start, stop, suppress) ||
        !pilot_delay_covers(source, delay, wire_lookahead)) {
        return 0;
    }
    if (pilot_armed) { /* Identical rerun after a loading-UI reload. */
        int same = count == pilot_slot_count && source == pilot_source && delay == pilot_delay &&
                   start == pilot_start && stop == pilot_stop && suppress == pilot_suppress;
        for (unsigned i = 0; same && i < count; i++) {
            same = saved[i] == pilot_slots[i].saved;
        }
        return same && stats.active;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || !path_installed || !(path_options & 1) || !world_identity_installed ||
        (boot_options & REQUEST_OPTION) || InterlockedCompareExchange(&pilot_entry_owner, 0, 0)) {
        return 0;
    }
    memset(pilot_slots, 0, sizeof(pilot_slots));
    memset(pilot_ring, 0, sizeof(pilot_ring));
    memset(pilot_locals, 0, sizeof(pilot_locals));
    pilot_dropped = 0;
    memset(pilot_drop_from, 0, sizeof(pilot_drop_from));
    pilot_drop_skips = 0;
    pilot_highway_ticks = 0;
    pilot_highway_first = 0;
    pilot_highway_slot = 0;
    for (unsigned i = 0; i < count; i++) {
        pilot_slots[i].saved = saved[i];
    }
    pilot_slot_count = count;
    pilot_source = source;
    pilot_delay = delay;
    pilot_start = start;
    pilot_stop = stop;
    pilot_suppress = suppress;
    pilot_delay_of = NULL;
    pilot_quiet_of = NULL;
    pilot_held = 0;
    pilot_armed = 1;
    pilot_stage = "armed";
    return 1;
}
#endif
