/* ---- Trace records ---- */

/* The vtable slot of NavigationController::SetVelocity, and the function it holds. */
#define VELOCITY_ENTRY 0x2c51198u
#define VELOCITY_MOVE 0xea5790u
#define VELOCITY_MAX 32u /* calls kept per ship and tick */
typedef void (*velocity_fn)(void *, const void *);
typedef struct {
    uint64_t source, time;
    uint32_t input[8], before[8], after[8];
} velocity_record;
typedef struct {
    uint64_t tick;
    unsigned count;
    velocity_record records[VELOCITY_MAX];
} velocity_trace;
