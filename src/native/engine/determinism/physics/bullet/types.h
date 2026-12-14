/* Bullet records and the cadence and render declarations. */

#define BULLET_CAP 16384u
#define BULLET_EVENTS 2048u
#define BULLET_CREATE 0x83b500u
#define BULLET_MOVE X4_RVA_BULLET_MOVE
static const unsigned bullet_entries[2] = {0x2b67d90u, 0x2c43fd8u};
typedef void **(*bullet_create_fn)(void *, void **, uintptr_t, uintptr_t);
/* Hit-test cadence counters (determinism/physics/bullet_cadence.h); inert unless armed. */
typedef struct {
    double now, next, last;
    unsigned valid;
} bullet_cadence_sample;
static void bullet_cadence_enter(const void *bullet, bullet_cadence_sample *c);
static void bullet_cadence_leave(const void *bullet, const bullet_cadence_sample *c, unsigned other);
/* Render shots (presentation/render/render_shots.h): the bullets that move in this step; inert unless
 * armed. */
static void rshot_note(void *bullet);

/* ---- Records and state ---- */

typedef struct {
    void *object;
    uint64_t id, spawn, tick, calls;
    unsigned actor, slot;
} bullet_identity;
typedef struct {
    uint64_t tick, spawn, call, before, after, check_before, check_after;
    unsigned actor, slot, created;
    int hits_before, hits_after;
} bullet_event;
