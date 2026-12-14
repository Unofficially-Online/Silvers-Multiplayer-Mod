/* Region camera, part: highway rows (diagnostic), every player's highway frame, the row arms. */
#ifndef X4MP_RUST_REGION_CAMERA /* this part's C; Rust: src/native/rust/engine */

/* highway_rows: the inputs and settings of the highway spline parameter, passed through. */
typedef struct {
    uint64_t tick, key;
    uint32_t site, attention, before, v[4];
    unsigned char mover;
} rc_hw_row_t;
static rc_hw_row_t rc_hw_ring[RC_HWROW_RING];
static volatile LONG64 rc_hw_rows;
static uint64_t rc_hw_from, rc_hw_to; /* the rows' tick window, inclusive; from 0: none */
typedef void (*rc_hw_set_fn)(void *, float);
static rc_probe_offset_fn rc_hw_offset_native; /* tests only: replaces GetOffset 0x97a300 */
static rc_hw_set_fn rc_hw_set_native; /* tests only: replaces 0x5f7a50 */
/* The highway is live in the native caller (rdi of Highway::vfunc674, rbx of UniverseFrameUpdate). */
static uint32_t rc_hw_param(void *highway) {
    return highway ? *(volatile uint32_t *)((unsigned char *)highway + 0x560) : 0u;
}
static void rc_hw_note(uint32_t site, void *highway, uint32_t before, const uint32_t v[4]) {
    const uint64_t tick = stats.issued;
    if (!rc_hw_from || tick < rc_hw_from || tick > rc_hw_to || !highway) {
        return;
    }
    rc_hw_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = tick;
    r.site = site;
    r.before = before;
    memcpy(r.v, v, sizeof(r.v));
    r.mover = (unsigned char)rc_thread_class();
    const unsigned char *p = highway;
    r.attention = *(volatile uint32_t *)(p + 0x1ec);
    const uint64_t runtime = *(volatile uint64_t *)(p + 8);
    unsigned klass;
    r.key = runtime ? world_identity_key(runtime, &klass) : 0;
    LONG64 index = InterlockedIncrement64(&rc_hw_rows) - 1;
    rc_hw_ring[(uint64_t)index % RC_HWROW_RING] = r;
}
/* 0x5f4d7a: GetOffset(camera, out, time, highway), the camera relative to the highway. */
static void *rc_hw_offset(void *camera, float *out, double time, void *highway) {
    InterlockedIncrement64(&rc_stub_calls[RC_HWROW_CALL]);
    const uint32_t before = rc_hw_param(highway);
    void *result = (rc_hw_offset_native ? rc_hw_offset_native
                                        : (rc_probe_offset_fn)(void *)(X4P(rc_calls[RC_HWROW_CALL].target)))(
            camera, out, time, highway);
    if (out) {
        uint32_t v[4];
        memcpy(v, out, sizeof(v));
        rc_hw_note(0, highway, before, v);
    }
    return result;
}
/* 0x5f4fee (k 1) and 0x9fe3fd (k 2): 0x5f7a50(highway, parameter). */
static void rc_hw_set(unsigned k, void *highway, float t) {
    InterlockedIncrement64(&rc_stub_calls[RC_HWROW_CALL + k]);
    const uint32_t before = rc_hw_param(highway);
    (rc_hw_set_native ? rc_hw_set_native
                      : (rc_hw_set_fn)(void *)(X4P(rc_calls[RC_HWROW_CALL + k].target)))(highway, t);
    uint32_t v[4] = {0, 0, 0, 0};
    memcpy(v, &t, 4);
    if (highway) {
        memcpy(v + 1, (unsigned char *)highway + 0x570, 12);
    }
    rc_hw_note(k, highway, before, v);
}
static void rc_hw_set_move(void *highway, float t) {
    rc_hw_set(1, highway, t);
}
static void rc_hw_set_frame(void *highway, float t) {
    rc_hw_set(2, highway, t);
}
/* Every player's highway frame: X4's block of UniverseFrameUpdate 0x9fe2e0..0x9fe402 (pinned) for one
 * controllable: its class-0x33 ancestor from its parent up, attention (+0x1ec) 8 or more; the controller
 * (+0x200) slot 6 (0x30) into an identity PosRot (translation 0, rows 0x22c01d0..0x22c01f0) at the thread's
 * game time with 1; the translation's z clamped to 0..1 as X4 does (min against 1, then max against 0, a NaN
 * kept); 0x5f7a50. */
#define RC_HW_CLASS 0x33
#define RC_HW_ATTENTION 0x1ecu
#define RC_HW_CONTROLLER 0x200u
#define RC_HW_SETTER 0x5f7a50u
static const double *rc_hw_now_test; /* tests only: the game time in place of the thread's */
static unsigned char *rc_hw_highway_of(unsigned char *controllable) {
    unsigned char *h = NULL;
    int attention = 0;
    if (!controllable || !read_local(controllable + 0x70, &h, 8)) {
        return NULL;
    }
    while (h && !rc_is_class(h, RC_HW_CLASS)) {
        if (!read_local(h + 0x70, &h, 8)) {
            return NULL;
        }
    }
    return h && read_local(h + RC_HW_ATTENTION, &attention, 4) && attention >= 8 ? h : NULL;
}
static int rc_hw_follow(unsigned char *controllable, unsigned char *highway) {
    unsigned char *controller = NULL;
    void **vtable = NULL;
    void *pose_at = NULL;
    if (!read_local(controllable + RC_HW_CONTROLLER, &controller, 8) || !controller ||
        !read_local(controller, &vtable, 8) || !vtable ||
        !read_local((unsigned char *)vtable + 0x30, &pose_at, 8) || !pose_at) {
        return 0;
    }
    __attribute__((aligned(16))) float pose[32] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    ((void (*)(void *, float *, double, unsigned char))pose_at)(
            controller, pose, rc_hw_now_test ? *rc_hw_now_test : rc_thread_time(), 1);
    const float z = pose[2], below = !(z > 1.0f) ? z : 1.0f, t = !(0.0f > below) ? below : 0.0f;
    const uint32_t before = rc_hw_param(highway);
    (rc_hw_set_native ? rc_hw_set_native : (rc_hw_set_fn)(void *)(X4P(RC_HW_SETTER)))(highway, t);
    uint32_t v[4] = {0, 0, 0, 0};
    memcpy(v, &t, 4);
    memcpy(v + 1, highway + 0x570, 12);
    rc_hw_note(2, highway, before, v);
    return 1;
}
static void rc_hw_others(void *first) {
    unsigned char *done[VIEW_MAX];
    unsigned n = 0;
    unsigned char *own = rc_hw_highway_of(rc_controllable_of(first)); /* X4's block sets it next */
    if (own) {
        done[n++] = own;
    }
    const unsigned count = 2u + (unsigned)rc_more;
    for (unsigned k = 1; k < count && k < VIEW_MAX; k++) {
        void *camera = k == 1 ? rc_standin(rc_manager2_camera()) : rc_standin(rc_k_manager_camera(k));
        if (!camera) {
            continue;
        }
        InterlockedIncrement64(&rc_hw_others_asked);
        unsigned char *controllable = rc_controllable_of(camera), *highway = rc_hw_highway_of(controllable);
        int seen = !highway;
        for (unsigned i = 0; !seen && i < n; i++) {
            seen = done[i] == highway;
        }
        if (seen) {
            continue;
        }
        done[n++] = highway;
        if (rc_hw_follow(controllable, highway)) {
            InterlockedIncrement64(&rc_hw_others_set);
        }
    }
}
static int rc_hw_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&rc_hw_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)RC_HWROW_RING && index < (uint64_t)(count - (LONG64)RC_HWROW_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const rc_hw_row_t *r = &rc_hw_ring[index % RC_HWROW_RING];
    static const char *const sites[3] = {"offset", "move", "frame"};
    float f[4], b;
    memcpy(f, r->v, sizeof(f));
    memcpy(&b, &r->before, 4);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_text(&row, "site", r->site < 3 ? sites[r->site] : "?");
    status_hex64(&row, "key", r->key);
    status_uint(&row, "attention", r->attention);
    status_uint(&row, "mover", r->mover);
    status_hex_digits(&row, "before", r->before, 8);
    status_key(&row, "v");
    status_append_hex_digits(&row, r->v[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->v[1], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->v[2], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->v[3], 8);
    status_key(&row, "f");
    status_append_general(&row, f[0], 9);
    status_append_text(&row, ",");
    status_append_general(&row, f[1], 9);
    status_append_text(&row, ",");
    status_append_general(&row, f[2], 9);
    status_append_text(&row, ",");
    status_append_general(&row, f[3], 9);
    status_general(&row, "b", (double)b, 9);
    return status_end(&row);
}
/* Before the first admitted frame, with the group armed: rows for ticks from..from+ticks-1. */
static int rc_hw_rows_arm(unsigned ticks, unsigned from) {
    if (rc_hw_from) {
        return stats.active && rc_hw_from == from && rc_hw_to == (uint64_t)from + ticks - 1;
    }
    if (!(rc_armed_groups & (1u << RC_HIGHWAY_ROWS)) || !stats.active || !boot_mode || boot_phase ||
        stats.issued || GetCurrentThreadId() != ui_thread || !ticks || ticks > 3600 || !from ||
        from > 1000000) {
        return 0;
    }
    rc_hw_rows = 0;
    rc_hw_from = from;
    rc_hw_to = (uint64_t)from + ticks - 1;
    return 1;
}
static int rc_pick_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&rc_pick_rows, 0, 0);
    if ((LONG64)index >= count) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    if (count > (LONG64)RC_PICK_ROWS && index < (uint64_t)(count - (LONG64)RC_PICK_ROWS)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const rc_pick_row_t *r = &rc_pick_ring[index % RC_PICK_ROWS];
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex(&row, "site", r->site);
    status_uint(&row, "two", r->two);
    status_hex64(&row, "key", r->key);
    status_hex_u64(&row, "runtime", r->runtime);
    status_uint(&row, "mover", r->mover);
    if (r->has_pos && status_fits(&row)) {
        status_key(&row, "pos");
        status_append_fixed(&row, r->pos[0], 3);
        status_append_text(&row, ",");
        status_append_fixed(&row, r->pos[1], 3);
        status_append_text(&row, ",");
        status_append_fixed(&row, r->pos[2], 3);
    }
    if (r->has_ab && status_fits(&row)) {
        status_uint(&row, "a", r->a);
        status_uint(&row, "b", r->b);
        status_uint(&row, "pend", r->pend);
    }
    return status_end(&row);
}
/* Before the first admitted frame, with the policy armed: rows for ticks 1..ticks, or with from > 0 for
 * from..from+ticks (then also on a joiner, whose first frame is not tick 1). */
static int rc_pick_rows_arm(unsigned ticks, uint64_t from) {
    if (rc_pick_rows_ticks) {
        return stats.active && rc_pick_rows_ticks == ticks && rc_pick_rows_from == from;
    }
    if (!(rc_policy || (rc_armed_groups & ((1u << RC_MINING) | (1u << RC_XS)))) || !stats.active ||
        !boot_mode || boot_phase || (!from && stats.issued) || GetCurrentThreadId() != ui_thread || !ticks ||
        ticks > 600) {
        return 0;
    }
    rc_pick_rows = 0;
    rc_pick_rows_ticks = ticks;
    rc_pick_rows_from = from;
    return 1;
}
#endif
