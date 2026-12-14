/* Registry fixture, part: the construction fixture's reserved dynamic ships and the registry lock.
 * Included through determinism/creation/registry/c_shared.h before the actor slots, which read a dynamic
 * slot's handle. */

/* ---- Dynamic ships and the registry lock ---- */

/* One reserved ship: its agreed handle, when it was reserved, bound, prepared and first updated. */
typedef struct {
    uint64_t handle, reserved_tick, bound_tick, prepared_tick, first_update_tick;
    unsigned first_update_kind, late_updates;
    char macro[64], owner[32];
} dynamic_ship;
static dynamic_ship dynamic_ships[ACTOR_DYNAMIC_COUNT];
static unsigned dynamic_ship_count;
static volatile LONG64 registry_failures;
static SRWLOCK registry_lock = SRWLOCK_INIT;
