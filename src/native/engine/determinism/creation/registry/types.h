/* Registry, part: the actor slots' numbers and roles; it defines no variable and no function.
 * Included first by registry.h, and by registry/rust.h when the module is Rust. */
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
