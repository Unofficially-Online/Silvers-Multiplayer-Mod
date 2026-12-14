/* Pilot room attention: the room a player 2..N sits or walks in gets the attention X4 gives its own player's.
 * X4 keeps its own player's room "in room", so the player and its ship computer keep their attention through
 * zone changes; players 2..N's rooms followed the zone, and their autopilot scripts stopped unheard.
 * Hooks the room classes' attention slot and recomputes a seated player's room once (simulation state only).
 * Turn on: native_gate_pilot_slots_room_attention (on in every session); installed with the slots' hooks.
 * History: docs/native/history/pilot_room_attention.md */

#ifndef X4MP_RUST_PILOT_ROOM_ATTENTION /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in players/slots/pilot_slots.h unless named).
 *   prat_arm_check(base, &rva)   pilot_room_attention_lua gate.pilot_slots_room_attention(1): arming
 *                                (UI thread)
 *   prat_install(), prat_restore(), prat_intact(), prat_reset()   with the slots' hooks: seat, stop, tick
 * check
 *   prat_pass()                  pslot_pass: frame thread, live window, no scope open
 *   prat_status(out, size, n)    the pilot slots row: rat= and rat_why=
 *   prat_room_attention(room)    called by X4: slot 703 of the three room classes (any thread computing
 * attention)
 *   prat_on                      also pilot_join_modules.h (module bit 128) */

/* Switches.
 *   native_gate_pilot_slots_room_attention   on in every session */

/* ---- X4 code: the room compute, SetAttention, the room vtables ---- */
#include "players/slots/pilot_room_attention/types.h"

/* ---- State ---- */

#include "players/slots/pilot_room_attention/c_shared.h"
static prat_compute_fn prat_compute_override; /* tests: in place of X4's compute */
static prat_set_fn prat_set_override; /* tests: in place of X4's SetAttention */
static volatile LONG64 prat_asked, prat_raised, prat_recomputed;

/* ---- Entries and a player's room ---- */

#include "players/slots/pilot_room_attention/c_kept_entry.h"
/* The seated slot 2..N whose player has this room among its ancestors, 0 none. */
static unsigned prat_holder(const unsigned char *room) {
    if (!room) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        const pslot_slot *s = &pslots[k];
        unsigned char *at = NULL;
        if (!s->player || !s->seated || !pilot_slot_someone(k, stats.issued) ||
            !read_local(s->player + PRAT_PARENT, &at, 8)) {
            continue; /* nobody at the slot (native_gate_view_present): its room is like any other */
        }
        for (unsigned depth = 0; at && depth < PRAT_DEPTH; depth++) {
            if (at == room) {
                return k;
            }
            if (!read_local(at + PRAT_PARENT, &at, 8)) {
                break;
            }
        }
    }
    return 0;
}

/* ---- The hook ---- */

/* Slot 703 of the room classes: X4's answer, or inroom for a room a slot's player is in. */
static int32_t prat_room_attention(void *room) {
    prat_compute_fn original = prat_compute_override;
    if (!original) {
        original = (prat_compute_fn)(void *)(X4B(pnat_base, PRAT_ROOM_COMPUTE));
    }
    const int32_t level = original(room);
    InterlockedIncrement64(&prat_asked);
    if (level < PRAT_INROOM && prat_holder((const unsigned char *)room)) {
        InterlockedIncrement64(&prat_raised);
        return PRAT_INROOM;
    }
    return level;
}

/* ---- The pass ---- */

/* 1 when this component is one of the hooked room classes (by its vtable). */
static int prat_is_room(const unsigned char *component) {
    uintptr_t vtable = 0;
    if (!component || !read_local(component, &vtable, 8)) {
        return 0;
    }
    for (unsigned i = 0; i < PRAT_VTABLES; i++) {
        if (vtable == (uintptr_t)(X4B(pnat_base, prat_vtables[i]))) {
            return 1;
        }
    }
    return 0;
}
/* The pass (pslot_pass, live window, frame thread, no scope open): each seated slot's room below inroom is
 * recomputed by X4, once it answers inroom it is left alone. */
static void prat_pass(void) {
    if (!prat_installed) {
        return;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        const pslot_slot *s = &pslots[k];
        unsigned char *room = NULL;
        int32_t level = PRAT_INROOM;
        unsigned char live = 0;
        if (!s->player || !s->seated || !pilot_slot_someone(k, stats.issued) ||
            !read_local(s->player + PRAT_PARENT, &room, 8) || !prat_is_room(room) ||
            !read_local(room + PRAT_ATTENTION, &level, 4) || level >= PRAT_INROOM ||
            !read_local(room + PRAT_LIVE, &live, 1) || !live) {
            continue;
        }
        prat_set_fn set = prat_set_override;
        if (!set) {
            set = (prat_set_fn)(void *)(X4B(pnat_base, PRAT_SET_ATTENTION));
        }
        set(room, 1);
        InterlockedIncrement64(&prat_recomputed);
    }
}

#include "players/slots/pilot_room_attention/c_kept.h"
static void prat_reset(void) {
    prat_asked = 0;
    prat_raised = 0;
    prat_recomputed = 0;
}

/* ---- Status ---- */

/* The status's part, after n bytes of it: the new length, 0 when it does not fit; nothing while the option is
 * off. */
static int prat_status(char *out, size_t capacity, int n) {
    char why[32];
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    if (!prat_on && !prat_installed) {
        return n;
    }
    if (!strcmp(prat_why, "pins")) {
        snprintf(why, sizeof(why), "pins:%x", prat_failed_rva);
    } else {
        snprintf(why, sizeof(why), "%s", prat_why);
    }
    const int more =
            snprintf(out + n, capacity - (size_t)n, " rat=%d:%lld/%lld/%lld rat_why=%s", prat_installed,
                     (long long)prat_asked, (long long)prat_raised, (long long)prat_recomputed, why);
    if (more < 0 || (size_t)(n + more) >= capacity) {
        return 0;
    }
    return n + more;
}
#else
#include "players/slots/pilot_room_attention/rust.h"
#endif
