/* Registry fixture: the construction fixture's reservation of dynamic ships in actor slots 15 and on.
 * A new ship gets a slot by an agreed handle; while one is reserved, every per-ship hook reports its updates.
 * Use it through gate.ship_reserve, ship_bind, ship_status and ship_raw_motion (lua/registry_fixture_lua.h).
 * Turn on: native_gate_construction_test (D.EXCLUDED, off by default); a game without it reserves nothing.
 * Limits: 16 dynamic ships, never recycled; a slot number is storage, not a portable identity.
 * History: docs/native/history/registry.md */

/* How it works.
 * Its state (the reserved ships and the registry lock) is the part registry_fixture/state.h, included by
 * registry.h (through registry/c_shared.h) before the actor slots; core/gate.c includes this file right after
 * registry.h.
 * It holds the observer prototypes every per-ship hook calls (bodies in registry_native.h and registry_md.h,
 * after the hooks), the registry's type headers, and the reservation itself. The registry's other fixture
 * files (native, raw, origin identity, origin, md, creation) are included later by core/gate.c. */

/* Entry points (the lua_* ones in lua/registry_fixture_lua.h).
 *   registry_handle, registry_find, registry_reserve   lua_ship_reserve and lua_ship_bind,
 *                                    UI thread, construction fixture
 *   the observer prototypes          every per-ship hook, any thread (they return at once while nothing
 *                                    is reserved)
 * Switch: native_gate_construction_test (excluded: the two-player fixture). */

/* ---- Observing ---- */

/* Which hook saw the update. */
enum registry_update_kind {
    REGISTRY_SHIP = 1,
    REGISTRY_NAV,
    REGISTRY_AGENT,
    REGISTRY_FLIGHT,
    REGISTRY_SPLINE,
    REGISTRY_AI,
    REGISTRY_ATTENTION,
    REGISTRY_SHAPE,
    REGISTRY_RADAR,
    REGISTRY_GRAVIDAR,
    REGISTRY_WEAPON,
    REGISTRY_DAMAGE,
    REGISTRY_DEATH,
    REGISTRY_MASS,
    REGISTRY_VELOCITY,
    REGISTRY_CONTACT,
    REGISTRY_PARAMS
};
/* The observers: bodies in determinism/creation/registry_native.h and registry_md.h, after the hooks. */
static void registry_observe_object(void *, unsigned);
static void registry_observe_owner(void *, unsigned, unsigned);
static void registry_observe_chain(void *, unsigned);
static void registry_observe_runtime(uint64_t, unsigned);
static void registry_nav_observe(unsigned, const void *);
static void registry_observe_ai(void *, void *, void *);
static uint64_t registry_md_next_order(void);

/* ---- The registry's type headers and the creation evidence's prototypes ---- */

#include "determinism/creation/registry_origin_scope.h"
#include "determinism/creation/registry_creation_contract.h"
static void registry_creation_observe(void *, uint64_t, unsigned);
static void registry_creation_origin_end(registry_origin_scope *, uint64_t, int);
static void registry_creation_origin_enter(registry_origin_scope *);
static void registry_creation_trace(unsigned, unsigned);
static void registry_creation_stop(void);
static int registry_creation_rng_preimage(const char *, size_t, const char *, size_t);
static int registry_creation_attachment_snapshot(registry_creation_attachment *);

/* ---- Reserving a dynamic ship ---- */

/* An agreed handle: 16 lower-case hex digits; tick in the high 32 bits, kind byte at most 2, a serial. */
static int registry_handle(const char *text, size_t length, uint64_t *out) {
    if (!text || length != 16) {
        return 0;
    }
    uint64_t value = 0;
    for (unsigned i = 0; i < 16; i++) {
        unsigned d = text[i] >= '0' && text[i] <= '9'   ? text[i] - '0'
                     : text[i] >= 'a' && text[i] <= 'f' ? text[i] - 'a' + 10
                                                        : 16;
        if (d > 15) {
            return 0;
        }
        value = (value << 4) | d;
    }
    if (value >> 63 || !(value >> 32) || ((value >> 24) & 255) > 2 || !(value & 0xffffff)) {
        return 0;
    }
    *out = value;
    return 1;
}
/* A macro or owner name: lower-case letters, digits and underscores. */
static int registry_name(const char *text, size_t length, size_t capacity) {
    if (!text || !length || length >= capacity) {
        return 0;
    }
    for (size_t i = 0; i < length; i++) {
        if (!((text[i] >= 'a' && text[i] <= 'z') || (text[i] >= '0' && text[i] <= '9') || text[i] == '_')) {
            return 0;
        }
    }
    return 1;
}
static unsigned registry_find(uint64_t handle) {
    for (unsigned i = 0; i < dynamic_ship_count; i++) {
        if (dynamic_ships[i].handle == handle) {
            return i + ACTOR_DYNAMIC_FIRST;
        }
    }
    return 0;
}
/* Handles arrive in ascending order; a repeat must repeat the same tick, macro and owner. */
static unsigned registry_reserve_record(uint64_t handle, const char *macro, size_t ml, const char *owner,
                                        size_t ol, uint64_t tick) {
    if (!tick || tick != handle >> 32 || handle >> 63 || ((handle >> 24) & 255) > 2 || !(handle & 0xffffff) ||
        !registry_name(macro, ml, 64) || !registry_name(owner, ol, 32)) {
        return 0;
    }
    unsigned existing = registry_find(handle);
    if (existing) {
        dynamic_ship *s = &dynamic_ships[existing - ACTOR_DYNAMIC_FIRST];
        return s->reserved_tick == tick && strlen(s->macro) == ml && strlen(s->owner) == ol &&
                               !memcmp(s->macro, macro, ml) && !memcmp(s->owner, owner, ol)
                       ? existing
                       : 0;
    }
    if (dynamic_ship_count == ACTOR_DYNAMIC_COUNT ||
        (dynamic_ship_count && dynamic_ships[dynamic_ship_count - 1].handle >= handle)) {
        return 0;
    }
    dynamic_ship *s = &dynamic_ships[dynamic_ship_count];
    s->handle = handle;
    s->reserved_tick = tick;
    memcpy(s->macro, macro, ml);
    memcpy(s->owner, owner, ol);
    return ACTOR_DYNAMIC_FIRST + dynamic_ship_count++;
}
static unsigned registry_reserve(uint64_t handle, const char *macro, size_t ml, const char *owner, size_t ol,
                                 uint64_t tick) {
    AcquireSRWLockExclusive(&registry_lock);
    unsigned actor = registry_reserve_record(handle, macro, ml, owner, ol, tick);
    if (actor) {
        InterlockedExchange(&registry_observing, 1);
    }
    ReleaseSRWLockExclusive(&registry_lock);
    return actor;
}
