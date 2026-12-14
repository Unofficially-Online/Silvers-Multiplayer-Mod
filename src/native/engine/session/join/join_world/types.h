/* Join world types part: the record types C and the Rust shell share, declared before either uses them.
 * Included by session/join/join_world_parts.h in the C build, by the Rust shell rust.h otherwise. */

/* One carried range of a steering model or behaviour (steering.h's tables). */
typedef struct {
    uint16_t at, len;
    uint8_t vectors;
} join_steer_range; /* vectors: 16-byte groups, their x, y, z lanes carried */

/* A VIEWK candidate: a component with a pending view flag (capture/views_weapons.h). */
typedef struct {
    uint64_t portable;
    unsigned char *object;
} join_viewk_cand;
/* One view cache specification entry as X4 holds it (capture/views_weapons.h's SPEC). */
typedef struct {
    uint32_t kind, flags, klass, trunc;
    uint64_t interval, last;
} join_spec_entry;

/* A set of listener pointers, open addressing. A source's vectors repeat a listener once per event type:
 * collected whole, they overran JOIN_MAX_RECORDS. */
typedef struct {
    uintptr_t *slot;
    uint32_t cap, n;
} join_srcs_set;
