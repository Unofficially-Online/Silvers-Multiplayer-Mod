/* Death, part: the vtable entries, X4's listener and wreck pose, their types and the fixture's death record
 * (determinism/random/death.h). Both builds include it: the C module and the Rust shell. */

/* ---- The X4 sites ---- */

#define DEATH_ENTRY 0x2b7fef8u
#define DEATH_XL_ENTRY 0x2b99ac8u
/* 'all' (determinism/random/death/death_all.h): the same listener in ShipMedium's and ShipLarge's slot 8. */
#define DEATH_M_ENTRY (X4_RVA_SHIP_MEDIUM_VTABLE + 0x40u)
#define DEATH_L_ENTRY (X4_RVA_SHIP_LARGE_VTABLE + 0x40u)
#define DEATH_LISTENER 0x7cd610u

/* ---- Fixture deaths ---- */

#define DEATH_EVENTS 64u
typedef void (*death_fn)(void *, void *, double, unsigned, void *);
typedef struct {
    uint64_t tick, call, time, before, after;
    unsigned actor, reason;
} death_event;

/* ---- Wreck clock (diagnostic) ---- */

/* The wreck controller's pose slot swapped to a recorder; the rows are in death_all.h. */
#define WRECK_CLOCK_SLOT \
    (X4_RVA_LINEAR_DECELERATION_CONTROLLER_VTABLE + X4_SLOT_MOVEMENT_CONTROLLER_INTERFACE_POSE * 8u)
#define WRECK_CLOCK_POSE 0xe27580u
typedef uint64_t (*wreck_pose_fn)(void *, void *, double, uint64_t);
