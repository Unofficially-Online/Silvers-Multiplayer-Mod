/* Shared actor slots. Actor role and seed readers still use the dynamic handle and prepared tick. */
typedef struct {
    uint64_t handle, prepared_tick;
} dynamic_ship;
static dynamic_ship dynamic_ships[ACTOR_DYNAMIC_COUNT];
