/* Ship open: the ship a player 2..N sits in is open to that player, so sounds outside it are not muffled.
 * X4 muffles a sound by the hulls between it and the listener, and a ship counts as open only when its pilot
 * post holds its controller; players 2..N are no child of their ship, so their ship stayed closed to them.
 * Here the ship's "is open" answer says yes for a seated player's ship, the same on every client.
 * Turn on: native_gate_ship_sound_open (on in every session; needs native_gate_pilot_present).
 * Limits: presentation only; the answer reaches the sound's occlusion and nothing else.
 * History: docs/native/history/ship_open.md */

#ifndef X4MP_RUST_SHIP_OPEN /* the C module; Rust: src/native/rust/engine */
/* Entry points (the Lua surface is presentation/ui/lua/ship_open_lua.h).
 *   sopen_pins(), sopen_install()   gate.ship_sound_open(1): at arming
 *   sopen_wrapper(ship)             called by X4: ship vtable slot 1147, from the sound's occlusion
 *   sopen_intact()                  players/slots/pilot_death.h psnd_check, every gate tick: else stop 221
 *   sopen_restore()                 core/gate.c, at the stop
 *   sopen_status(out, capacity)     gate.player_sound_status: the open= part of PLAYER_SOUND */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ship_sound_open   default on; needs native_gate_pilot_present. Stop 221: open_slot_lost. */

#include "presentation/ui/ship_open/types.h"
#include "presentation/ui/ship_open/c_shared.h"

/* ---- State ---- */

/* The switch, and whether the six entries are ours: the binding at arming (UI thread), the stop. */
static int sopen_on, sopen_installed;
static unsigned char sopen_swapped[SOPEN_VTABLES]; /* which vtable entries are ours */
/* Calls of the answer, and the yeses for a seated slot: any thread, interlocked. */
static volatile LONG64 sopen_calls, sopen_slot_answers;
static sopen_fn sopen_original_override; /* tests: in place of X4's slot-1147 function */

/* ---- Pins ---- */

/* 1 when X4's answer, its four callers and their calls are the pinned ones. */
static int sopen_pins(void) {
    if (!hash_ok(X4P(SOPEN_FN), SOPEN_FN_SIZE, SOPEN_FN_SHA)) {
        return 0;
    }
    for (unsigned i = 0; i < 4; i++) {
        if (!hash_ok(X4P(sopen_users[i].rva), sopen_users[i].size, sopen_users[i].sha) ||
            memcmp(X4P(sopen_calls_at[i]), sopen_call_bytes, 6)) {
            return 0;
        }
    }
    return 1;
}

/* ---- The answer ---- */

/* The slot (2..N) whose player sits in this ship now; 0 none. */
static unsigned sopen_slot_of(const void *ship) {
    if (!ship) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].seated && pslots[k].ship == ship) {
            return k;
        }
    }
    return 0;
}
/* X4's "is the ship open": yes for a seated slot's ship, as for a ship whose pilot sits at its post. */
static __attribute__((noinline)) unsigned char sopen_wrapper(void *ship) {
    InterlockedIncrement64(&sopen_calls);
    if (sopen_slot_of(ship)) {
        InterlockedIncrement64(&sopen_slot_answers);
        return 1;
    }
    return (sopen_original_override ? sopen_original_override : (sopen_fn)(void *)(X4P(SOPEN_FN)))(ship);
}

/* ---- The six vtable entries ---- */

/* 1 when every entry we swapped still points at the wrapper. */
static int sopen_owned(void) {
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        if (sopen_swapped[i] &&
            *(void *volatile *)(X4P(sopen_vtables[i]) + SOPEN_SLOT) != (void *)sopen_wrapper) {
            return 0;
        }
    }
    return 1;
}
/* X4's value back into every entry we swapped; 0 when one is no longer ours. */
static int sopen_unswap(void) {
    int all = 1;
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        if (sopen_swapped[i]) {
            if (script_rng_slot_swap(sopen_vtables[i] + SOPEN_SLOT, (void *)sopen_wrapper, X4P(SOPEN_FN))) {
                sopen_swapped[i] = 0;
            } else {
                all = 0;
            }
        }
    }
    return all;
}
/* The six entries made ours, on every client before the session runs; 0 when an entry is not X4's. */
static int sopen_install(void) {
    if (sopen_installed) {
        return 1;
    }
    for (unsigned i = 0; i < SOPEN_VTABLES; i++) {
        void *entry = NULL;
        if (!read_local(X4P(sopen_vtables[i]) + SOPEN_SLOT, &entry, 8) || entry != (void *)(X4P(SOPEN_FN))) {
            sopen_unswap();
            return 0;
        }
        if (!script_rng_slot_swap(sopen_vtables[i] + SOPEN_SLOT, X4P(SOPEN_FN), (void *)sopen_wrapper)) {
            sopen_unswap();
            return 0;
        }
        sopen_swapped[i] = 1;
    }
    sopen_installed = 1;
    return 1;
}
static void sopen_restore(void) {
    if (!sopen_installed) {
        return;
    }
    if (sopen_unswap()) {
        sopen_installed = 0; /* a foreign value stays: the tick check names it */
    }
}
static int sopen_intact(void) {
    return !sopen_installed || sopen_owned();
}

/* ---- Status ---- */

/* Appends " open=on/installed/calls/slot_answers"; the length, 0 when it does not fit. */
static int sopen_status(char *out, size_t capacity) {
    status_row row = status_continue(out, capacity);
    status_key(&row, "open");
    status_append_int(&row, sopen_on);
    status_append_text(&row, "/");
    status_append_int(&row, sopen_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, sopen_calls);
    status_append_text(&row, "/");
    status_append_i64(&row, sopen_slot_answers);
    return status_end(&row);
}
#else
#include "presentation/ui/ship_open/rust.h"
#endif
