/* The identity table, rows and counters shared with the gate and tests. */

static bullet_identity bullet_registry[BULLET_CAP];
static bullet_event bullet_events[BULLET_EVENTS];
static unsigned bullet_event_count;
static uint64_t bullet_dropped;
static int bullet_installed, bullet_restored, bullet_seeded;
static uint64_t bullet_calls, bullet_created, bullet_failures, bullet_unknown, bullet_outside,
        bullet_unsupported;

/* While set (native_gate_join_hold_bullets, session/join/join.h), a bullet does not move: a joiner's
 * loading frames would fly it in a world the admission has not written yet. A held bullet keeps the state
 * the save gave it, which is the session's at T. */
static volatile LONG bullet_hold;
static volatile LONG64 bullet_held;
