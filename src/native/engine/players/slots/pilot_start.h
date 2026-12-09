/* Pilot start: a continued session puts players 2..N back where they were saved: in their suit or on foot.
 * suit: the slot's hull is the saved suit, so it is marked out in its suit, with the ship it left as home.
 * foot: two ticks into the window the slot stands up and is put into the saved room at the saved place, as
 * the board does; at a saved post aboard another ship of its faction it sits there in the same step.
 * Turn on: always, from the save (gate.pilot_slot_start_foot / _suit before the first seat). What the save
 * named is gone: the slot keeps its seat (event nostart).
 * History: docs/native/history/pilot_start.md */

#ifndef X4MP_RUST_PILOT_START /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   pstart_pass(k, tick)       players/slots/pilot_death.h, the slot pass: every admitted tick while
 * pstart[k]
 *                              is pending, k >= 2, outside every scope
 *   pstart_posrot(place, out)  also the teleport tests: a saved place as X4's PosRot
 * The pending starts pstart[] (pilot_slots.h) come from pilot_start_lua gate.pilot_slot_start_foot / _suit,
 * at the same tick on every client, and for a joiner from its package (pilot_join_modules.h m5). */

/* ---- Constants and test hook ---- */

#include "players/slots/pilot_start/types.h" /* PSTART_LAG */
static uint64_t (*pstart_reverse_test)(uint64_t saved); /* tests: in place of the world's identities */
static uint64_t pstart_runtime(uint64_t saved) {
    return !saved ? 0 : pstart_reverse_test ? pstart_reverse_test(saved) : pilot_reverse(saved);
}

/* ---- Helpers ---- */

static int pstart_drop(unsigned k) {
    memset(&pstart[k], 0, sizeof(pstart[k]));
    pdeath_event("nostart", k);
    return 1;
}
/* x, y, z and the forward axis' x and z as X4's PosRot: the position, then the rows right, up, forward. */
static void pstart_posrot(const float place[5], float out[16]) {
    const float s = place[3], c = place[4];
    memset(out, 0, 16 * sizeof(float));
    out[0] = place[0];
    out[1] = place[1];
    out[2] = place[2];
    out[4] = c;
    out[6] = -s;
    out[9] = 1.0f;
    out[12] = s;
    out[14] = c;
}

/* ---- The pass ---- */

/* From the death module's pass, outside every scope: 1 done or not yet, 0 failed (pdeath_why names it). */
static int pstart_pass(unsigned k, uint64_t tick) {
    const pstart_slot p = pstart[k];
    pslot_slot *x = &pslots[k];
    pdeath_slot *d = &pdeath_slots[k - 1];
    if (pilot_slots[k - 1].dead || d->lost) {
        memset(&pstart[k], 0, sizeof(pstart[k]));
        return 1;
    }
    if (!x->seated || !x->ship) {
        return 1;
    }
    if (p.kind == PSTART_SUIT) {
        void *vtable = NULL;
        if (d->out || !read_local(x->ship, &vtable, 8) ||
            vtable != (void *)(X4B(pnat_base, PVEH_SUIT_VTABLE))) {
            return pstart_drop(k);
        }
        memset(&pstart[k], 0, sizeof(pstart[k]));
        d->home = pstart_runtime(p.id);
        d->out = 2;
        d->suit = 0;
        d->suit_tick = 0;
        d->ask = d->ranged = 0;
        d->dock_tick = 0;
        d->arrive = 0;
        d->arrive_room = NULL;
        pvehk_watch_start(k, x->ship, tick);
        pdeath_event("suited", k);
        return 1;
    }
    if (p.kind != PSTART_FOOT) {
        return pstart_drop(k);
    }
    if (tick < pilot_start + PSTART_LAG) {
        return 1;
    }
    unsigned char *room = NULL, *const old = x->room, life = 1, in = 0;
    uint64_t at = 0;
    const uint64_t id = pstart_runtime(p.id);
    double now = 0;
    int fault = 0;
    if (!ptele_board_on() || x->walking || x->controller || !x->player || !id || !pdeath_find ||
        !(room = pdeath_find(pdeath_map, id, 4)) || !read_local(room + 8, &at, 8) || at != id ||
        !read_local(room + PFBODY_LIFECYCLE, &life, 1) || life || !read_local(room + PFBODY_PLACED, &in, 1) ||
        !in || pfbody_up_id(room, 0x54) != id || !pnat_fn.time(&now)) {
        return pstart_drop(k);
    }
    memset(&pstart[k], 0, sizeof(pstart[k]));
    __attribute__((aligned(16))) float place[16];
    pstart_posrot(p.place, place);
    if (!pfbody_release_slot(k)) {
        pdeath_why = pfbody_why;
        return 0;
    } /* none (pfbody_seat_ok); for the order */
    if (!pslot_enter(k)) {
        pdeath_why = "start_scope";
        return 0;
    }
    const int stood = pfslot_stand(k, now, 0, NULL);
    if (stood) {
        x->docked = 0;
        x->at_post = 0;
        x->aboard = NULL;
        /* in the universe for X4 and MD (its seat never had a body to say so), before the handler's events */
        pfbody_place_seat(k);
        *(unsigned char *volatile *)(x->player + 0x70) = room;
        x->walk_room = room == x->room ? NULL : room;
        __try {
            ptele_room_handler(x->player, x->player, now, room, place, 1, 1);
        } /* X4's own: P_k in that room, the place */
        __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                   : EXCEPTION_CONTINUE_SEARCH) {
            fault = 1;
        }
        if (!fault && old != room) {
            pfbody_room_notice(k, old, room);
        }
        if (!fault && p.post[0]) {
            unsigned char *const ship = pfslot_ship_here(k);
            const int position = pslot_post_index(p.post);
            int pilot = 0;
            if (ship && position && read_local(X4B(pnat_base, PSLOT_PILOT_POSITION), &pilot, 4) &&
                position != pilot && pfslot_may_post(k, ship)) {
                (void)pfslot_sit_post_aboard(k, position, ship);
            }
        }
    }
    const int left = pslot_leave(k);
    if (!stood) {
        pdeath_why = pfslot_why;
        return 0;
    }
    if (fault) {
        pdeath_why = "start_fault";
        return 0;
    }
    if (!left) {
        pdeath_why = pslot_leave_named("start_leave");
        return 0;
    }
    pdeath_event("board", k);
    return 1;
}
#else
#include "players/slots/pilot_start/rust.h"
#endif
