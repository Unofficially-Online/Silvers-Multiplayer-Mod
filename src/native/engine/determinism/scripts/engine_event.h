/* Engine event: a ship keeps its engine-parameter refresh when a player takes or leaves its controls.
 * Far from every player a ship gets its engine parameters (travel drive too) only from a chain of refresh
 * events; X4 drops the chain at a change of controller and mends it only when a map shows the ship.
 * Keeps the event at a handover; every 5 minutes, posts any that is missing, on every client.
 * On in every session: native_gate_engine_event (needs native_gate_engine_refresh_rng); off in mixed
 * Windows/Linux sessions (no Linux twin). History: docs/native/history/engine_event.md */

#ifndef X4MP_RUST_ENGINE_EVENT /* the C module; Rust: src/native/rust/engine */
/* How it works.
 *   keep    ClearOwner's removal call goes through a stub to eev_clear: a controller that handed its pathing
 *           agent on (EEV_OWNS_AGENT clear) removes nothing. Every other ClearOwner is as before.
 *   repair  EEV_REPAIR_AFTER ticks into the window and every EEV_PERIOD ticks after, on every client: each ship
 *           with a pathing agent and a bound controller but no refresh event pending gets one, due in EEV_DUE.
 *           A joiner takes over the session's events and checks at the same ticks. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/lua/engine_event_lua.h.
 *   eev_install()             gate.engine_event(1): after the engine refresh RNG, before the first tick
 *   eev_clear(...)            called by X4 through the stub at ClearOwner's removal, on the simulation threads
 *   eev_pass(tick, take)      players/slots/pilot_slots.h: every tick of the window, frame thread, no slot scope
 *   eev_owned()               every gate tick, with the other sites
 *   eev_restore()             at the stop
 *   eev_status(out, cap)      appended to the ENGINE_REFRESH_RNG status row
 * Status: event=installed/kept/removed repair=ships/missing/posted/tick (the last pass) all=passes/posted
 * us=the slowest pass's, then why. */

/* ---- X4 facts ---- */

#include "determinism/scripts/engine_event/types.h"

/* ---- State ---- */

static unsigned char *eev_page;
static unsigned char eev_original[5], eev_patched[5];
static int eev_installed;
static const char *eev_why = "off";
static volatile LONG64 eev_kept, eev_removed;
static uint64_t eev_ships, eev_missing, eev_posted, eev_repair_tick, eev_passes, eev_all, eev_us;
static eev_remove_fn eev_remove_test; /* tests: in place of X4's removal */
/* This header precedes join_world. A static declaration here would hide the Rust call slots. */
#ifdef X4MP_RUST_JOIN_WORLD
#define EEV_JOIN_SLOT extern _Alignas(16)
#else
#define EEV_JOIN_SLOT static
#endif
EEV_JOIN_SLOT void *(*join_flight_alloc)(size_t); /* X4's allocator */
EEV_JOIN_SLOT void (*join_evqt_post)(void *, void *, double, char); /* PostEvent */
#undef EEV_JOIN_SLOT

/* ---- Keep the event at a handover ---- */

__attribute__((noinline)) static void eev_clear(void *source, int type, double before,
                                                const unsigned char *controller) {
    unsigned char owns = 1;
    if (controller && read_local(controller + EEV_OWNS_AGENT, &owns, 1) && !owns) {
        InterlockedIncrement64(&eev_kept);
        return;
    }
    InterlockedIncrement64(&eev_removed);
    (eev_remove_test ? eev_remove_test : (eev_remove_fn)(void *)(X4P(EEV_REMOVE)))(source, type, before);
}

/* ---- Find the ships without one ---- */

/* X4's tree node after this one (parent +0, left +8, right +0x10; the root is the header's left); NULL unreadable. */
static unsigned char *eev_next(unsigned char *node) {
    unsigned char *next = NULL, *left = NULL;
    if (!x4_x4_tree_node_read_right_at(node, &next, 8)) {
        return NULL;
    }
    if (next) {
        for (unsigned depth = 0; depth < 128u; depth++) {
            if (!x4_x4_tree_node_read_left_at(next, &left, 8)) {
                return NULL;
            }
            if (!left) {
                return next;
            }
            next = left;
        }
        return NULL;
    }
    for (unsigned depth = 0; depth < 128u; depth++) {
        if (!read_local(node, &next, 8) || !next || !x4_x4_tree_node_read_left_at(next, &left, 8)) {
            return NULL;
        }
        if (left == node) {
            return next;
        }
        node = next;
    }
    return NULL;
}
/* An engine-parameter refresh pending on this ship: 1 yes, 0 no, -1 unreadable. */
static int eev_pending(const unsigned char *ship) {
    unsigned char *queue = NULL, *node = NULL, *event = NULL;
    uint64_t count = 0;
    void *vtable = NULL;
    if (!x4_event_source_read_queue_at(ship, &queue, 8)) {
        return -1;
    }
    if (!queue) {
        return 0;
    }
    if (!x4_event_queue_read_count_at(queue, &count, 8) || count > EEV_EVENTS_MAX ||
        (count && !x4_event_queue_read_first_at(queue, &node, 8))) {
        return -1;
    }
    for (uint64_t i = 0; i < count; i++) {
        if (!node || node == queue || !x4_event_queue_node_read_event_at(node, &event, 8) || !event ||
            !read_local(event, &vtable, 8)) {
            return -1;
        }
        if (vtable == (void *)(X4P(EEV_EVENT))) {
            return 1;
        }
        if (i + 1u < count) {
            node = eev_next(node);
        }
    }
    return 0;
}
/* The ship's bound controller of the class that listens for the event (the chain the take and the release walk). */
static int eev_bound(unsigned char *ship) {
    unsigned char *c = NULL, *owner = NULL;
    if (!x4_positional_read_movement_controller_at(ship, &c, 8)) {
        return 0;
    }
    for (unsigned steps = 0; c && steps < 16u; steps++) {
        void **vtable = NULL;
        if (!read_local(c, &vtable, 8) || !vtable) {
            return 0;
        }
        if (((unsigned char (*)(void *, int))vtable[X4_SLOT_CONTROLLER_IS_CLASS])(c, EEV_CONTROLLER_CLASS)) {
            return x4_controller_read_object_at(c, &owner, 8) && owner == ship;
        }
        c = ((void *(*)(void *))vtable[X4_SLOT_CONTROLLER_NEXT])(c);
    }
    return 0;
}

/* ---- Repair pass ---- */

static void eev_repair(uint64_t tick, double now) {
    unsigned char *manager = NULL, *node = NULL, *left = NULL;
    eev_ships = eev_missing = eev_posted = 0;
    eev_repair_tick = tick;
    if (!read_local(X4P(EEV_MANAGER), &manager, 8) || !manager) {
        eev_why = "manager";
        return;
    }
    unsigned char *const head = manager + EEV_TREE;
    if (!read_local(head + 8, &node, 8)) {
        eev_why = "tree";
        return;
    }
    if (!node) {
        return;
    }
    for (unsigned depth = 0; depth < 128u && x4_x4_tree_node_read_left_at(node, &left, 8) && left; depth++) {
        node = left;
    }
    for (unsigned n = 0; node != head; n++) {
        unsigned char *agent = NULL, *ship = NULL;
        uint64_t key = 0, id = 0;
        if (!node || n >= EEV_NODES_MAX || !x4_agent_node_read_pathing_agent_node_ship_id_at(node, &key, 8) ||
            !x4_agent_node_read_pathing_agent_node_agent_at(node, &agent, 8)) {
            eev_why = "tree";
            return;
        }
        if (agent && read_local(agent + EEV_AGENT_SHIP, &ship, 8) && ship &&
            x4_component_read_runtime_id_at(ship, &id, 8) && id == key) {
            ++eev_ships;
            if (!eev_pending(ship) && eev_bound(ship)) {
                ++eev_missing;
                uint64_t *event = (uint64_t *)join_flight_alloc(X4_UPDATE_ENGINE_PARAMETERS_EVENT_SIZE);
                if (event) {
                    event[0] = (uint64_t)(uintptr_t)(X4P(EEV_EVENT));
                    event[1] = 0;
                    event[2] = 0;
                    join_evqt_post(ship, event, now + EEV_DUE, 1);
                    ++eev_posted;
                    ++eev_all;
                }
            }
        }
        node = eev_next(node);
    }
}
/* The slots' pass (frame thread, no scope open, every tick of the window). */
static void eev_pass(uint64_t tick, uint64_t take) {
    double now = 0;
    LARGE_INTEGER a, b, hz;
    if (!eev_installed || tick < take + EEV_REPAIR_AFTER || (tick - take - EEV_REPAIR_AFTER) % EEV_PERIOD ||
        pstk_scope_slot) {
        return;
    }
    if (!pnat_fn.time(&now)) {
        eev_why = "time";
        return;
    }
    QueryPerformanceCounter(&a);
    eev_repair(tick, now);
    QueryPerformanceCounter(&b);
    QueryPerformanceFrequency(&hz);
    const uint64_t us = hz.QuadPart > 0 ? (uint64_t)((b.QuadPart - a.QuadPart) * 1000000 / hz.QuadPart) : 0;
    if (us > eev_us) {
        eev_us = us;
    }
    ++eev_passes;
}

#include "determinism/scripts/engine_event/c_kept.h"

/* ---- Status ---- */

static int eev_status(char *out, size_t cap) {
    status_row row = status_continue(out, cap);
    status_key(&row, "event");
    status_append_int(&row, eev_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, eev_kept);
    status_append_text(&row, "/");
    status_append_i64(&row, eev_removed);
    status_key(&row, "repair");
    status_append_u64(&row, eev_ships);
    status_append_text(&row, "/");
    status_append_u64(&row, eev_missing);
    status_append_text(&row, "/");
    status_append_u64(&row, eev_posted);
    status_append_text(&row, "/");
    status_append_u64(&row, eev_repair_tick);
    status_key(&row, "all");
    status_append_u64(&row, eev_passes);
    status_append_text(&row, "/");
    status_append_u64(&row, eev_all);
    status_u64(&row, "us", eev_us);
    status_separate(&row);
    status_append_text(&row, eev_why);
    return status_end(&row);
}
#else
#include "determinism/scripts/engine_event/rust.h"
#endif
