/* Join world types part: the record types C and the Rust shell share, declared before either uses them.
 * Included by session/join/join_world_parts.h in the C build, by the Rust shell rust.h otherwise. */

#ifndef X4MP_RUST_JOIN_WORLD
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

/* An SHGR retry: a shield group the admission writes later (capture/ship_state.h; runtime IDs). */
typedef struct {
    uint64_t container, child;
    uint32_t key, pad;
    double value, changed;
} join_shgr_wait_rec; /* runtime IDs */

/* A settled pose the admission restores after the steps T+1 and T+2 (poses.h). */
typedef struct {
    uint64_t runtime;
    uint32_t slot, dropped;
    const unsigned char *pose;
    unsigned char *parent;
    unsigned char own0[0x40];
    int seen, extra;
    uint32_t head;
} join_gravp_settled;

/* A cached parent the admission puts back after the steps T+1 and T+2 (poses.h's GRAVD keep). */
typedef struct {
    uint64_t runtime, want;
    unsigned char *live;
    uint32_t slot, word, has_word, dropped;
} join_gravd_keep_rec;
#endif

/* ---- The records of state C declared without a name (state.rs's hubs) ---- */

#ifndef X4MP_RUST_JOIN_WORLD
/* A level fix at level 7 or more the admission kept (admit/attention.h). */
typedef struct {
    uint64_t portable;
    uint32_t from, to;
} join_attn_high_id;

/* X4's Junction functions HWCF calls (admit/hwcf.h). */
typedef void *(*join_hwcf_ctor_fn)(void *self, float fraction, void *highway);
typedef void *(*join_hwcf_insert_fn)(void *vector, void *at, const float *fraction, void *const *highway);
typedef void *(*join_hwcf_dtor_fn)(void *self, unsigned flags);
typedef struct {
    join_hwcf_ctor_fn ctor;
    join_hwcf_insert_fn insert;
    join_hwcf_dtor_fn dtor;
    int pinned;
} join_hwcf_calls;

/* One line of VIEWF's histogram (admit/views.h). */
typedef struct {
    uint32_t rel, have, want;
    uint64_t n;
} join_viewf_hist_rec;

/* The T+1 probe's linear models and counts, its steering and spline rows (agent.h). */
typedef struct {
    uint64_t runtime;
    unsigned char target[0x40];
} join_t1_item;
typedef struct {
    join_t1_item *items;
    uint32_t n, cap, listed;
    int armed;
    uint64_t tick, probed, stepped, newleg, pending, retarget, missing;
} join_t1_state;
#define JOIN_T1X 32u
typedef struct {
    uint64_t runtime[JOIN_T1X], portable[JOIN_T1X];
    unsigned n, nrows;
    char rows[JOIN_T1X][300];
} join_t1x_rows;

/* X4's allocator SMOV builds a movement with (capture/objects_2.h). */
typedef void *(*join_smov_alloc_fn)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned);
typedef struct {
    join_smov_alloc_fn alloc;
    int pinned;
} join_smov_calls;

/* An OMGS mask: a controller range the capture zeroes (capture/objects_2.h). */
typedef struct {
    uint16_t at, len;
} join_omgs_mask_t;

/* BUPD's class test of one vtable (capture/walk.h). */
typedef struct {
    uintptr_t vtable;
    int bupd;
} join_bupd_seen_rec;

/* A SHOOT record whose controller the joiner lacked at the admission (capture/views_weapons.h). */
typedef struct {
    uint64_t runtime;
    uint32_t ctl_vt;
} join_shoot_late_rec;
#endif

/* native_gate_join_storage_ticks (admit/anit.h): a source's type-19 listeners as inspected, every class kept,
 * the fields of the known layouts read (state key; fence: target; storage: ship, storage and bay, their runtime
 * IDs; retrieval: bay), portable keys; missing: bit 1 target, 2 storage, 4 bay unread or unkeyed. */
#define JOIN_ANIT_LIMIT 8u
#ifndef X4MP_RUST_JOIN_WORLD
typedef struct {
    uint64_t key, target, storage, bay, ship_id, storage_id;
    uint32_t cls, missing;
} join_anit_listener;
typedef struct {
    join_anit_listener item[JOIN_ANIT_LIMIT];
    uint32_t count, partial, bay_state;
} join_anit_list;
/* The joiner's runtime IDs a restored storage or retrieval listener names. */
typedef struct {
    uint64_t ship, storage, bay;
} join_anit_refs;
#endif

/* State both builds keep in C (the Rust join world reads it through its imports): DOCKP's switch and counters
 * (steering.h; native_gate_join_dockp, default on) and STEER's uncarried behaviour classes in first-seen order,
 * shared with the JOIN status reader (admit/steer.h). */
static int join_dockp_on = 1;
static uint64_t join_dockp_written, join_dockp_equal, join_dockp_missing, join_dockp_unmapped;
#define JOIN_STEER_OTHER_CLASSES 12u
static struct {
    uint32_t vtable, n;
} join_steer_other_cls[JOIN_STEER_OTHER_CLASSES];
