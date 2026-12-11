/* Region camera, part: mining near the view points; highway speed seeds and their jump thunks. */
#ifndef X4MP_RUST_REGION_CAMERA /* this part's C but the thunks' bytes; Rust: src/native/rust/engine */

static volatile LONG64 rc_mining_calls, rc_mining_near_count, rc_mining_foreign;
static int rc_mining_near(void *cluster, const float *pos, void *frame) {
    InterlockedIncrement64(&rc_mining_calls);
    const LONG count = InterlockedCompareExchange(&rc_shape_count, 0, 0);
    float best = -1.0f;
    int candidates = 0;
    if (cluster && pos && frame) {
        if (!rc_is_below(frame, cluster)) {
            InterlockedIncrement64(&rc_mining_foreign);
        } else {
            const double now = rc_thread_time();
            __declspec(align(16)) float f[16];
            int have_frame = 0;
            const LONG own = InterlockedCompareExchange(&rc_shape_own, 0, 0);
            for (LONG i = 0; i < count && i < (LONG)VIEW_MAX; i++) {
                void *point = rc_shape_points[i];
                if (!point || rc_shape_clusters[i] != cluster) {
                    continue;
                }
                if (i == own && !hyb_inside(frame)) {
                    continue; /* hybrid: the owner's ship counts inside its sector only */
                }
                if (!have_frame) {
                    rc_gtr(frame, f, now, cluster);
                    have_frame = 1;
                }
                __declspec(align(16)) float v[16];
                rc_gtr(point, v, now, cluster);
                const float d = rc_mining_dist2(f, v, pos);
                ++candidates;
                if (best < 0 || d < best) {
                    best = d;
                }
            }
        }
    }
    const int is_near = rc_mining_is_near(best);
    if (is_near) {
        InterlockedIncrement64(&rc_mining_near_count);
    }
    if (rc_pick_rows_ticks && cluster) {
        const float row[3] = {best, (float)candidates, (float)is_near};
        rc_pick_note_pos(0x109u, cluster, RC_OBJ_R12, is_near, row);
    }
    return is_near;
}
/* highway_speed: the seed of an AI ship's tube speed jitter, from the runtime ID the native code loaded
 * (rbp). */
static volatile LONG64 rc_hw_speed_keyed, rc_hw_speed_unmapped;
static uint64_t rc_hw_speed_seed(uint64_t runtime) {
    unsigned klass = WORLD_KEY_NONE;
    const uint64_t key = runtime ? world_identity_key(runtime, &klass) : 0;
    InterlockedIncrement64(key ? &rc_hw_speed_keyed : &rc_hw_speed_unmapped);
    return key;
}
#endif
/* The three thunks' bytes stay C in both builds (they take the Rust export's address). */
/* The jump thunk of 0xeb0a2c: rbp = rc_hw_speed_seed(rbp), xmm0 (the tube factor) kept, the multiplier in rax as the
 * replaced movabs leaves it, and back to the imul at resume. Volatile registers are not read after the site. */
static unsigned rc_hw_speed_stub_bytes(unsigned char *p, const void *resume) {
    static const unsigned char head[] = {0x48, 0x83, 0xec, 0x30, 0xf3, 0x0f, 0x11, 0x44,
                                         0x24, 0x20, 0x48, 0x89, 0xe9, 0x48, 0xb8};
    static const unsigned char tail[] = {0xff, 0xd0, 0x48, 0x89, 0xc5, 0xf3, 0x0f, 0x10, 0x44, 0x24, 0x20,
                                         0x48, 0x83, 0xc4, 0x30, 0x48, 0xb8, 0x2d, 0x7f, 0x95, 0x4c, 0x2d,
                                         0xf4, 0x51, 0x58, 0xff, 0x25, 0,    0,    0,    0};
    unsigned n = 0;
    void *fn = (void *)rc_hw_speed_seed;
    memcpy(p + n, head, sizeof(head));
    n += sizeof(head);
    memcpy(p + n, &fn, 8);
    n += 8;
    memcpy(p + n, tail, sizeof(tail));
    n += sizeof(tail);
    memcpy(p + n, &resume, 8);
    n += 8;
    return n;
}
/* The jump thunk of 0x78854a: rc_mining_near(rdi, r13, rsi), then the native no-reference state and back to
 * resume. */
/* A thunk made of head, rc_hw_speed_seed, tail, resume. */
static unsigned rc_hw_seed_thunk(unsigned char *p, const unsigned char *head, unsigned heads,
                                 const unsigned char *tail, unsigned tails, const void *resume) {
    unsigned n = 0;
    void *fn = (void *)rc_hw_speed_seed;
    memcpy(p + n, head, heads);
    n += heads;
    memcpy(p + n, &fn, 8);
    n += 8;
    memcpy(p + n, tail, tails);
    n += tails;
    memcpy(p + n, &resume, 8);
    n += 8;
    return n;
}
/* 0xeb0f19: [rsp+0x38] (the wobble's FloatState state) = rc_hw_speed_seed([rax+8]); xmm1, FloatState's range, kept. */
static unsigned rc_hw_wobble_stub_bytes(unsigned char *p, const void *resume) {
    static const unsigned char head[] = {0x48, 0x83, 0xec, 0x30, 0xf3, 0x0f, 0x7f, 0x4c,
                                         0x24, 0x20, 0x48, 0x8b, 0x48, 0x08, 0x48, 0xb8};
    static const unsigned char tail[] = {0xff, 0xd0, 0xf3, 0x0f, 0x6f, 0x4c, 0x24, 0x20,
                                         0x48, 0x89, 0x44, 0x24, 0x68, 0x48, 0x83, 0xc4,
                                         0x30, 0xff, 0x25, 0,    0,    0,    0};
    return rc_hw_seed_thunk(p, head, sizeof(head), tail, sizeof(tail), resume);
}
/* 0xeb1092: rdx = rc_hw_speed_seed([rcx+8]) and test rdx,rdx for the js at the resume; xmm4 kept, xmm1 zero again. */
static unsigned rc_hw_bump_stub_bytes(unsigned char *p, const void *resume) {
    static const unsigned char head[] = {0x48, 0x83, 0xec, 0x30, 0xf3, 0x0f, 0x7f, 0x64,
                                         0x24, 0x20, 0x48, 0x8b, 0x49, 0x08, 0x48, 0xb8};
    static const unsigned char tail[] = {0xff, 0xd0, 0x48, 0x89, 0xc2, 0xf3, 0x0f, 0x6f, 0x64,
                                         0x24, 0x20, 0x0f, 0x57, 0xc9, 0x48, 0x83, 0xc4, 0x30,
                                         0x48, 0x85, 0xd2, 0xff, 0x25, 0,    0,    0,    0};
    return rc_hw_seed_thunk(p, head, sizeof(head), tail, sizeof(tail), resume);
}
