/* Registry: the gate's actor slots, the observer flag and the lean pathing switch every game reads.
 * Per-ship state everywhere is indexed by actor slot, so a slot's role must be one answer for every module.
 * Ask actor_role and actor_is_ship what a slot holds; the construction fixture adds dynamic ships (15 on).
 * Turn on: actor slots always; dynamic ships with native_gate_construction_test (D.EXCLUDED, off by default).
 * Limits: 30 slots; a slot number is storage, not a portable identity.
 * History: docs/native/history/registry.md */

/* How it works.
 * Slots 1..12 hold the battle fixture's ships, 13 and 14 its dock anchors, 15 on the dynamic ships the
 * construction fixture reserves (determinism/creation/registry_fixture.h, its state in
 * registry_fixture/state.h). Once a ship is reserved, the hooks of every per-ship module report each native
 * update of it; registry_is_observing tells them whether to. The registry's other files (native, raw, origin
 * identity, origin, md, creation) are included later by core/gate.c, after the hooks they need. */

/* Entry points.
 *   actor_role, actor_is_ship, actor_is_dock, actor_number_is_ship   across the gate: what a slot holds
 *   actor_rng_identity(actor)        determinism/random/seed.h: an actor's seed input, any simulation thread
 *   registry_is_observing()          every observer hook, any thread
 * Switch: native_gate_path_lean (on in every session) makes registry_is_observing a plain read. */

/* ---- Actor slots ---- */

#define ACTOR_FIXTURE_COUNT 12u
#define ACTOR_DOCK_FIRST 13u
#define ACTOR_DOCK_LAST 14u
#define ACTOR_DYNAMIC_FIRST 15u
#define ACTOR_DYNAMIC_COUNT 16u
#define ACTOR_CAPACITY (ACTOR_DYNAMIC_FIRST + ACTOR_DYNAMIC_COUNT - 1u)
enum actor_role {
    ACTOR_NONE,
    ACTOR_FIXTURE_SHIP,
    ACTOR_DOCK_ANCHOR,
    ACTOR_DYNAMIC_SHIP
};

/* ---- Dynamic ships (the construction fixture's) ---- */

#include "determinism/creation/registry_fixture/state.h"

/* ---- Observing ---- */

/* 1 once a ship is reserved: the hooks report updates of unbound reserved ships. */
static volatile LONG registry_observing;
/* native_gate_path_lean: 0 off, 1 on, 2 check (old and new computed side by side, lean_hint_bad counts the
 * differences). On, the pathing threads read the flag above plainly instead of by a locked exchange.
 * Also used by diagnostics/traces/request.h, determinism/random/actor_all.h and
 * determinism/navigation/path_parallel.h. */
static int lean_mode;
static volatile LONG64 lean_hint_bad;
static int registry_is_observing(void) {
    return lean_mode ? *(volatile LONG *)&registry_observing != 0
                     : InterlockedCompareExchange(&registry_observing, 0, 0) != 0;
}

/* ---- Actor roles ---- */

/* Each slot's bound X4 object and its runtime ID (slot k at index k - 1). */
static void *actor_components[ACTOR_CAPACITY];
static uint64_t actor_ids[ACTOR_CAPACITY];
static enum actor_role actor_role(unsigned actor) {
    if (actor >= 1 && actor <= ACTOR_FIXTURE_COUNT) {
        return ACTOR_FIXTURE_SHIP;
    }
    if (actor >= ACTOR_DOCK_FIRST && actor <= ACTOR_DOCK_LAST) {
        return ACTOR_DOCK_ANCHOR;
    }
    if (actor >= ACTOR_DYNAMIC_FIRST && actor <= ACTOR_CAPACITY &&
        dynamic_ships[actor - ACTOR_DYNAMIC_FIRST].handle) {
        return ACTOR_DYNAMIC_SHIP;
    }
    return ACTOR_NONE;
}
static int actor_is_ship(unsigned actor) {
    enum actor_role role = actor_role(actor);
    return role == ACTOR_FIXTURE_SHIP || role == ACTOR_DYNAMIC_SHIP;
}
static int actor_is_dock(unsigned actor) {
    return actor_role(actor) == ACTOR_DOCK_ANCHOR;
}
static int actor_number_is_ship(double actor) {
    return isfinite(actor) && actor >= 1 && actor <= ACTOR_CAPACITY && floor(actor) == actor &&
           actor_is_ship((unsigned)actor);
}
/* A dynamic ship's RNG identity is its handle with bit 63 set, never its slot. */
static uint64_t actor_rng_identity(unsigned actor) {
    if (actor_role(actor) == ACTOR_DYNAMIC_SHIP) {
        return 0x8000000000000000ULL | dynamic_ships[actor - ACTOR_DYNAMIC_FIRST].handle;
    }
    return actor;
}

/* ---- The construction fixture: observer prototypes, type headers, reservation ---- */

#include "determinism/creation/registry_fixture.h"
