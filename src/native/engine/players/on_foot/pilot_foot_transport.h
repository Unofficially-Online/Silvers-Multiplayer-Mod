/* Foot transport: players 2..N on foot travel by X4's transporter as player 1 does.
 * X4's carry searches the container's tree for who stands on the transporter. A walking player 2..N is not in
 * that tree, so it was never carried. Here the carry of a slot's own travel moves that slot's player.
 * Turn on: part of native_gate_pilot_foot_bodies (on by default); captured through native_gate_ui_compslot.
 * Limits: others on the transporter are not carried by a slot's event; a slot is not carried by another's.
 * History: docs/native/history/pilot_foot_transport.md */

#ifndef X4MP_RUST_PILOT_FOOT_TRANSPORT /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * A walking slot's "Travel to" runs X4's own export in the slot's scope, and the gate notes the slot and the
 * target. The event's dispatch points at a wrapper: an event whose target a slot noted is that slot's. For
 * a slot's event the handler's call of X4's carry points at a wrapper that carries the slot's player: the
 * same transforms X4 takes, then the upward pointer to the target's room and X4's own room handler. A carry
 * that cannot be made is counted, and the player stays where it is. */

/* Entry points.
 *   pftr_install(on)       players/on_foot/pilot_foot_body.h pfbody_moves_install: at arming and restore,
 *                          before the doors part (which needs pftr_relative)
 *   pftr_note(slot, to)    presentation/ui/menus/ui_compslot.h: the apply of a "Travel to", UI thread,
 *                          before X4's export runs; its record takes the booth doors the press locked
 *                          (ui_compslot/c_kept_booth.h pftr_after)
 *   pftr_door_held(c, t)   players/on_foot/pilot_foot_doors.h pfdoor_present: a locked booth's door sees
 *                          nobody nearby until the transition takes the note
 *   pftr_dispatch(...)     called by X4: the event's dispatch, its vtable slot swapped; main thread
 *   pftr_carry(...)        called by X4: the container handler's patched call, inside that dispatch
 *   pftr_relative, pftr_identity
 *                          players/on_foot/pilot_foot_doors.h; pftr_relative also in
 *                          players/on_foot/lua/pilot_foot_transport_lua.h (gate.pilot_foot_place) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_foot_bodies   on by default; this part is installed with its room change
 *   native_gate_ui_compslot         on by default; captures a walking slot's "Travel to"
 *   X4LS_BOOTH_DOORS=0      restores the old door pass during a carry (default on)
 *   No stop reason: when a pin differs, slots 2..N are not carried.
 *   Status: travel=installed/noted/carried/skipped/idle in the bodies' row (pfbody_status). idle: the slot
 *   did not stand on the source transporter; in a small ship the menu's only target is its own cockpit. */

#include "players/on_foot/pilot_foot_transport/types.h"
#include "players/on_foot/pilot_foot_transport/c_shared.h"

/* ---- State ---- */

/* X4's functions, set at install (a test may set its own), and the carry site's call. The installed flag
 * and the counters are declared in pilot_foot_body.h: its status row prints them. */
static pftr_connection_fn pftr_connection;
static pftr_relative_fn pftr_relative;
static pfbody_room_fn pftr_room_handler;
static unsigned char pftr_site_patched[5];
/* The noted travels: written at the apply (UI thread), taken in the dispatch (main thread). */
static pftr_wait pftr_waits[PFTR_WAITS];
static unsigned pftr_current; /* the slot whose event is being dispatched (main thread) */

/* ---- Noted travels ---- */

/* At the apply, before X4's export runs: this slot travels to the target with that ID. Slot 1 is noted
 * too, so its own event is not taken for a slot's that goes to the same place. The record, NULL none. */
static pftr_wait *pftr_note(unsigned slot, uint64_t to) {
    unsigned at = 0;
    if (!pftr_installed || !slot || !to) {
        return NULL;
    }
    for (unsigned i = 0; i < PFTR_WAITS; i++) {
        if (!pftr_waits[i].slot || pftr_waits[i].tick + PFTR_WAIT_TICKS < stats.issued) {
            at = i;
            break;
        }
        if (pftr_waits[i].tick < pftr_waits[at].tick) {
            at = i; /* full: the oldest goes */
        }
    }
    pftr_waits[at] = (pftr_wait){.slot = slot, .to = to, .tick = stats.issued};
    InterlockedIncrement64(&pftr_notes);
    return &pftr_waits[at];
}
/* A locked booth must see nobody nearby until the transition consumes the note. The normal door pass then
 * runs its own closing animation. No lock is left on a player or a saved room. */
static int pftr_door_held(const void *component, const void *trigger) {
    if (!pftr_doors_on || !pftr_installed || !pftr_door_until || stats.issued > pftr_door_until ||
        !component || !trigger) {
        return 0;
    }
    for (unsigned i = 0; i < PFTR_WAITS; i++) {
        const pftr_wait *w = &pftr_waits[i];
        if (w->slot < 2 || stats.issued - w->tick > PFTR_DOOR_TICKS) {
            continue;
        }
        for (unsigned b = 0; b < 2; b++) {
            const void *connection = NULL;
            if (w->doors[b].component != component || !read_local(trigger, &connection, 8) || !connection ||
                connection != w->doors[b].connection) {
                continue;
            }
            return 1;
        }
    }
    return 0;
}
/* The oldest noted travel to that target: its slot (0: none), taken. */
static unsigned pftr_take(uint64_t to) {
    int best = -1;
    for (unsigned i = 0; i < PFTR_WAITS; i++) {
        if (!pftr_waits[i].slot || pftr_waits[i].to != to ||
            pftr_waits[i].tick + PFTR_WAIT_TICKS < stats.issued) {
            continue;
        }
        if (best < 0 || pftr_waits[i].tick < pftr_waits[best].tick) {
            best = (int)i;
        }
    }
    if (best < 0) {
        return 0;
    }
    const unsigned slot = pftr_waits[best].slot;
    pftr_waits[best].slot = 0;
    return slot;
}

/* ---- Transforms ---- */

/* X4's re-expression (0x445fc0): a transform in the source room, relative to the source transporter, put at
 * the target transporter in the target's room. PosRots: translation, then three rows; w lanes stay. */
static void pftr_place(const float entity[16], const float from[16], const float to[16], float out[16]) {
    float r[16];
    const float d[3] = {entity[0] - from[0], entity[1] - from[1], entity[2] - from[2]};
    float local[3];
    for (unsigned i = 0; i < 3; i++) {
        local[i] = d[0] * from[4 * (i + 1)] + d[1] * from[4 * (i + 1) + 1] + d[2] * from[4 * (i + 1) + 2];
    }
    for (unsigned j = 0; j < 3; j++) {
        r[j] = local[0] * to[4 + j] + local[1] * to[8 + j] + local[2] * to[12 + j] + to[j];
    }
    r[3] = entity[3];
    for (unsigned row = 1; row < 4; row++) {
        for (unsigned i = 0; i < 3; i++) {
            local[i] = entity[4 * row] * from[4 * (i + 1)] + entity[4 * row + 1] * from[4 * (i + 1) + 1] +
                       entity[4 * row + 2] * from[4 * (i + 1) + 2];
        }
        for (unsigned j = 0; j < 3; j++) {
            r[4 * row + j] = local[0] * to[4 + j] + local[1] * to[8 + j] + local[2] * to[12 + j];
        }
        r[4 * row + 3] = entity[4 * row + 3];
    }
    memcpy(out, r, sizeof(r));
}
/* The identity PosRot: zero translation, three unit rows. */
static void pftr_identity(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[4] = m[9] = m[14] = 1.0f;
}

/* ---- Rooms ---- */

/* X4's own class test of a component (vtable +0x11e8); 0 also when it cannot be asked. */
static int pftr_is(unsigned char *c, int cls) {
    void **vt = NULL;
    unsigned char is = 0;
    int fault = 0;
    if (!c || !read_local(c, &vt, 8) || !vt) {
        return 0;
    }
    __try {
        is = ((unsigned char (*)(void *, int))vt[0x11e8 / 8])(c, cls);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    return !fault && is;
}
/* The walkable room among the direct children of `parent` (its child table: blocks of child pointers), the
 * lowest runtime ID when there are several (the same on every PC); NULL when none or nothing can be read.
 * Bounded reads. */
static unsigned char *pftr_kid_room(unsigned char *parent) {
    unsigned char *table = NULL, *begin = NULL, *end = NULL, *best = NULL;
    uint64_t best_id = 0;
    if (!parent || !x4_component_read_children_at(parent, &table, 8) || !table ||
        !x4_component_children_read_blocks_begin_at(table, &begin, 8) ||
        !x4_component_children_read_blocks_end_at(table, &end, 8) || !begin || end < begin ||
        (size_t)(end - begin) % X4_COMPONENT_CHILDREN_BLOCK_SIZE ||
        (size_t)(end - begin) / X4_COMPONENT_CHILDREN_BLOCK_SIZE > PSLOT_KIDS_BUCKETS) {
        return NULL;
    }
    for (unsigned char *b = begin; b < end; b += X4_COMPONENT_CHILDREN_BLOCK_SIZE) {
        unsigned char *at = NULL, *last = NULL;
        if (!x4_component_children_block_read_begin_at(b, &at, 8) ||
            !x4_component_children_block_read_end_at(b, &last, 8) || !at || last < at ||
            (size_t)(last - at) % 8u || (size_t)(last - at) / 8u > PSLOT_KIDS_PER_BUCKET) {
            continue;
        }
        for (unsigned char *p = at; p < last; p += 8) {
            unsigned char *kid = NULL;
            uint64_t id = 0;
            if (read_local(p, &kid, 8) && kid && pftr_is(kid, X4_CLASS_ID_ROOM) &&
                x4_component_read_runtime_id_at(kid, &id, 8) && (!best || id < best_id)) {
                best = kid;
                best_id = id;
            }
        }
    }
    return best;
}
/* The room a transporter's entities stand in, as X4's carry finds it: the nearest walkable room up to the
 * container. Where there is none (a dock area's docking bay hangs straight under the dock area's module), the
 * walkable room of the nearest part below the container that has one among its children: the bay's own dock
 * area, where X4 shows the row. Else the container's own room, but only a SHIP's (a small ship's cockpit).
 * X4's rule took a station's own room here, its control room in another module, and the bay's place in that
 * room put a second player in the air of the station's other part (live, 0.27.1). No room: the carry refuses
 * the trip and the player stays. */
static unsigned char *pftr_room_of(unsigned char *transporter) {
    unsigned char *container = transporter, *c = transporter, *room = NULL;
    for (unsigned depth = 0; container && !pftr_is(container, X4_CLASS_ID_CONTAINER); depth++) {
        if (depth >= 32 || !x4_component_read_parent_at(container, &container, 8)) {
            return NULL;
        }
    }
    if (!container) {
        return NULL;
    }
    for (unsigned depth = 0; c && c != container && depth < 32; depth++) {
        if (pftr_is(c, X4_CLASS_ID_ROOM)) {
            return c;
        }
        if (!x4_component_read_parent_at(c, &c, 8)) {
            return NULL;
        }
    }
    c = transporter;
    for (unsigned depth = 0; c && c != container && depth < 32; depth++) {
        if ((room = pftr_kid_room(c)) != NULL) {
            return room;
        }
        if (!x4_component_read_parent_at(c, &c, 8)) {
            return NULL;
        }
    }
    room = NULL;
    if (!pftr_is(container, X4_CLASS_ID_SHIP) || !read_local(container + PSLOT_ROOM, &room, 8) || !room ||
        !pftr_is(room, X4_CLASS_ID_CONTROLROOM)) {
        return NULL;
    }
    return room;
}

/* ---- Carrying a slot's player ---- */

/* A second player's departure door that only it has finishes its uncounted close once X4 unlocked it
 * (presentation/ui/menus/ui_compslot/c_kept_booth.h). */
static void uics_departure_rest(unsigned char *player, unsigned char *component, unsigned char *connection);
/* End both effects before unlocking the terminals, even when the rider stepped away. */
static void pftr_end_effects(pftr_object player, pftr_object from, pftr_object from_connection,
                             pftr_object to, pftr_object to_connection) {
    pftr_deactivate(player, from, from_connection);
    pftr_deactivate(player, to, to_connection);
    pftr_unlock(player, from, from_connection);
    pftr_unlock(player, to, to_connection);
}
/* Slot k's carry: 1 carried; 2 the player does not stand on the source transporter, so X4 would carry
 * nobody either; 0 it could not be made. */
static int pftr_slot_carry(unsigned k, unsigned char *from, void *from_connection, unsigned char *to,
                           void *to_connection, double time) {
    pslot_slot *s = &pslots[k];
    unsigned char *parent = NULL, life = 1, in = 0;
    double now = 0;
    int fault = 0, ride = 0;
    /* As 0x445fc0 asks: the part under the player is in the source's group and has the transporter tag. */
    {
        unsigned char *fpc = pfslot_walking_fpc(k), *part = NULL, *under = NULL;
        int group = 0, want = -1;
        uint64_t tags = 0;
        if (!fpc || !from_connection || !read_local(fpc + 0x398, &part, 8) || !part ||
            !read_local(part + 0x170, &under, 8) || !under || !read_local(under + 0x120, &group, 4) ||
            !read_local((unsigned char *)from_connection + 0x120, &want, 4) ||
            !read_local(under + 0xf0, &tags, 8)) {
            return 0;
        }
        ride = group == want && (tags & 0x800000000000000ULL);
    }
    __attribute__((aligned(16))) float pad_from[16], pad_to[16], entity[16], place[16];
    if (!pftr_connection || !pftr_relative || !pftr_room_handler || !pfslot_walking_fpc(k) || !s->walking ||
        (pfbody_mask >> (k - 1) & 1u) || pilot_slots[k - 1].dead || pslot_ship_dying(s) || !from || !to ||
        !to_connection || !pftr_deactivate || !pftr_unlock || !pnat_fn.time || !pnat_fn.time(&now)) {
        return 0;
    }
    unsigned char *const room_from = pftr_room_of(from), *const room_to = pftr_room_of(to);
    if (!room_from || !room_to || !read_local(s->player + 0x70, &parent, 8) || parent != pslot_at(s) ||
        (ride && parent != room_from)) {
        return 0;
    }
    if (!read_local(room_to + PFBODY_LIFECYCLE, &life, 1) || life ||
        !read_local(room_to + PFBODY_PLACED, &in, 1) || !in) {
        return 0;
    }
    const int own = pstk_scope_slot == k;
    if (!own && (pstk_scope_slot || !pslot_enter(k))) {
        return 0;
    }
    pftr_identity(pad_from);
    pftr_identity(pad_to);
    pftr_identity(entity);
    __try {
        pftr_end_effects(s->player, from, from_connection, to, to_connection);
        uics_departure_rest(s->player, from, from_connection);
        uics_transporter_rest(s->player, from, from_connection);
        uics_transporter_rest(s->player, to, to_connection);
        if (ride) {
            pftr_connection(from, pad_from, from_connection, now, 1, 1, NULL);
            pftr_relative(from, pad_from, time, room_from, 0);
            pftr_connection(to, pad_to, to_connection, now, 1, 1, NULL);
            pftr_relative(to, pad_to, time, room_to, 0);
            pftr_relative(s->player, entity, now, room_from, 0);
            pftr_place(entity, pad_from, pad_to, place);
            *(unsigned char *volatile *)(s->player + 0x70) = room_to;
            s->walk_room = room_to == s->room ? NULL : room_to;
            pftr_room_handler(s->player, s->player, time, room_to, place, 1,
                              1); /* X4's own: it is in that room, so the place and the events */
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (!own && !pslot_leave(k)) {
        pslot_async("travel_leave");
    }
    if (fault) {
        pslot_async("travel_fault");
        return 0;
    }
    if (!ride) {
        return 2;
    }
    pfbody_room_notice(k, parent, room_to);
    return 1;
}

/* ---- X4's event and carry, wrapped ---- */

/* The event's dispatch: an event whose target a slot noted is that slot's for the length of X4's dispatch. */
static void pftr_dispatch(void *event, void *listener, void *target, double time) {
    uint64_t to = 0;
    unsigned k = 0;
    if (pftr_installed && event && read_local((unsigned char *)event + PFTR_EVENT_TARGET, &to, 8) && to) {
        k = pftr_take(to);
    }
    const unsigned was = pftr_current;
    pftr_current = k >= 2 && k <= PILOT_SLOTS ? k : 0;
    ((pftr_dispatch_fn)(X4P(PFTR_EVENT_DISPATCH)))(event, listener, target, time);
    pftr_current = was;
}
/* Diagnostics (status booth=): the trip's booth entries (presentation/ui/menus/ui_compslot/c_kept_booth.h). */
static void pftr_snap(unsigned which, unsigned slot, unsigned char *from, unsigned char *from_connection,
                      unsigned char *to, unsigned char *to_connection);
/* Guest and native trips both finish the idle entries at the two terminals. */
static void pftr_rest_after(unsigned char *from, unsigned char *source, unsigned char *to,
                            unsigned char *target) {
    const unsigned rested = uics_transporter_rest_all(from, source, to, target);
    InterlockedIncrement64(&pftr_rest_carries);
    InterlockedAdd64(&pftr_rested, (LONG64)rested);
    InterlockedExchange64(&pftr_rest_last, (LONG64)rested);
}
/* The handler's call of X4's carry: a slot's event carries that slot's player instead of X4's search. */
static void pftr_carry(void *container, void *out, void *from, void *from_connection, void *to,
                       void *to_connection, void *entity, double time) {
    const unsigned k = pftr_current;
    pftr_snap(PFTR_SNAP_CARRY, k ? k : 1, (unsigned char *)from, (unsigned char *)from_connection,
              (unsigned char *)to, (unsigned char *)to_connection);
    if (k && !entity) {
        const int did = pftr_slot_carry(k, from, from_connection, to, to_connection, time);
        InterlockedIncrement64(did == 1 ? &pftr_carried : did == 2 ? &pftr_idle : &pftr_skipped);
    } else {
        ((pftr_carry_fn)(X4P(PFTR_CARRY)))(container, out, from, from_connection, to, to_connection, entity,
                                           time);
    }
    pftr_rest_after(from, from_connection, to, to_connection);
    pftr_snap(PFTR_SNAP_CARRIED, k ? k : 1, (unsigned char *)from, (unsigned char *)from_connection,
              (unsigned char *)to, (unsigned char *)to_connection);
}

/* ---- Install and restore ---- */

/* on: pins checked, the carry's call site and the dispatch's vtable slot re-pointed. off: both back. */
static void pftr_install(int on) {
    if (on && !pftr_installed) {
        if (!pfbody_room_installed || !pnat_base || (!pslot_page && !(pslot_page = pslot_alloc_page()))) {
            return;
        }
        if (!hash_ok(X4P(PFTR_EVENT_DISPATCH), PFTR_EVENT_DISPATCH_SIZE, PFTR_EVENT_DISPATCH_SHA) ||
            !hash_ok(X4P(PFTR_HANDLER), PFTR_HANDLER_SIZE, PFTR_HANDLER_SHA) ||
            !hash_ok(X4P(PFTR_EXECUTE), PFTR_EXECUTE_SIZE, PFTR_EXECUTE_SHA) ||
            !hash_ok(X4P(PFTR_CONNECTION), PFTR_CONNECTION_SIZE, PFTR_CONNECTION_SHA) ||
            !hash_ok(X4P(PFTR_RELATIVE), PFTR_RELATIVE_SIZE, PFTR_RELATIVE_SHA) || !pftr_effects_bind()) {
            return;
        }
        pftr_connection = (pftr_connection_fn)(X4P(PFTR_CONNECTION));
        pftr_relative = (pftr_relative_fn)(X4P(PFTR_RELATIVE));
        pftr_room_handler = (pfbody_room_fn)(X4P(PFBODY_ROOM_HANDLER));
        memset(pftr_waits, 0, sizeof(pftr_waits));
        pftr_current = 0;
        pftr_notes = pftr_carried = pftr_skipped = pftr_idle = 0;
        pftr_rest_carries = pftr_rested = pftr_rest_last = 0;
        char setting[8];
        pftr_doors_on = !(GetEnvironmentVariableA("X4LS_BOOTH_DOORS", setting, sizeof(setting)) == 1 &&
                          setting[0] == '0');
        pftr_door_until = 0;
        pftr_door_hits = pftr_door_closing = 0;
        if (!pres_site_install(PFTR_CARRY_SITE, PFTR_CARRY, PFTR_CARRY_STUB, (void *)pftr_carry,
                               pftr_site_patched)) {
            return;
        }
        if (!script_rng_slot_swap(PFTR_EVENT_DISPATCH_SLOT, X4P(PFTR_EVENT_DISPATCH),
                                  (void *)pftr_dispatch)) {
            (void)pres_site_uninstall(PFTR_CARRY_SITE, PFTR_CARRY, pftr_site_patched);
            return;
        }
        pftr_installed = 1;
    } else if (!on && pftr_installed) {
        if (script_rng_slot_swap(PFTR_EVENT_DISPATCH_SLOT, (void *)pftr_dispatch, X4P(PFTR_EVENT_DISPATCH)) &&
            pres_site_uninstall(PFTR_CARRY_SITE, PFTR_CARRY, pftr_site_patched)) {
            pftr_installed = 0;
        }
    }
}
#else
#include "players/on_foot/pilot_foot_transport/rust.h"
#endif
