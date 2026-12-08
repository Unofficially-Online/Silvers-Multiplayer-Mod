/* Traffic rows, part: the render pass's calls, routed. */

/* ---- The render pass's calls, routed ---- */

static void *tp_target(unsigned call) {
    return X4P(rc_calls[call].target);
}
/* 0x3dde10(a, out, b, flag): a's transform in b's frame. Ours: from the simulation, both in a's cluster at
 * the thread's time. The same float sums on every client: keep their order. */
static void *tp_relative_at(void *a, float *out, void *b, unsigned char flag, unsigned call) {
    InterlockedIncrement64(&rc_stub_calls[call]);
    void *const cluster = a && b && tp_ours() ? rc_ancestor(a, 0xf) : NULL;
    if (!cluster || rc_ancestor(b, 0xf) != cluster) {
        return (tp_relative_native ? tp_relative_native : (tp_relative_fn)tp_target(call))(a, out, b, flag);
    }
    InterlockedIncrement64(&tp_relative);
    __declspec(align(16)) float ta[16], tb[16];
    const double now = rc_thread_time();
    rc_gtr(a, ta, now, cluster);
    rc_gtr(b, tb, now, cluster);
    const float d[3] = {ta[0] - tb[0], ta[1] - tb[1], ta[2] - tb[2]};
    float m[16];
    for (unsigned j = 0; j < 3; j++) {
        m[j] = d[0] * tb[4 + 4 * j] + d[1] * tb[5 + 4 * j] + d[2] * tb[6 + 4 * j];
    }
    m[3] = 0;
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            m[4 + 4 * i + j] = ta[4 + 4 * i] * tb[4 + 4 * j] + ta[5 + 4 * i] * tb[5 + 4 * j] +
                               ta[6 + 4 * i] * tb[6 + 4 * j];
        }
        m[7 + 4 * i] = 0;
    }
    memcpy(out, m, sizeof(m));
    return out;
}
static void *tp_relative_a(void *a, float *out, void *b, unsigned char flag) {
    return tp_relative_at(a, out, b, flag, TP_RELATIVE_CALL);
}
static void *tp_relative_b(void *a, float *out, void *b, unsigned char flag) {
    return tp_relative_at(a, out, b, flag, TP_RELATIVE_CALL + 1);
}
static void *tp_relative_c(void *a, float *out, void *b, unsigned char flag) {
    return tp_relative_at(a, out, b, flag, TP_RELATIVE_CALL + 2);
}
/* 0x6e59b0(ship, position, transform, parent): a real traffic ship placed on its lane. */
static void tp_place_at(void *ship, void *pos, void *posrot, void *parent, unsigned call) {
    InterlockedIncrement64(&rc_stub_calls[call]);
    const int ours = tp_ours();
    if (tp_skip(ours)) {
        InterlockedIncrement64(&tp_place_skipped);
        return;
    }
    InterlockedIncrement64(&tp_place[ours]);
    /* Policy rows: the ship and where. */
    if (rc_pick_rows_ticks && ship && pos) {
        rc_pick_note_pos(0x10fu, ship, RC_OBJ_R12, ours, (const float *)pos);
    }
    (tp_place_native ? tp_place_native : (tp_place_fn)tp_target(call))(ship, pos, posrot, parent);
}
static void tp_place_a(void *ship, void *pos, void *posrot, void *parent) {
    tp_place_at(ship, pos, posrot, parent, TP_PLACE_CALL);
}
static void tp_place_b(void *ship, void *pos, void *posrot, void *parent) {
    tp_place_at(ship, pos, posrot, parent, TP_PLACE_CALL + 1);
}
/* 0x8c0180(traffic, ship, now, start, end, lane): a real traffic ship's collision-ignore pairs (result unused
 * at the call). */
static void *tp_filter_call(void *traffic, void *ship, double now, double start, double end, void *lane) {
    InterlockedIncrement64(&rc_stub_calls[TP_FILTER_CALL]);
    const int ours = tp_ours();
    if (tp_skip(ours)) {
        InterlockedIncrement64(&tp_filter_skipped);
        return NULL;
    }
    InterlockedIncrement64(&tp_filter[ours]);
    return (tp_filter_native ? tp_filter_native : (tp_filter_fn)tp_target(TP_FILTER_CALL))(traffic, ship, now,
                                                                                           start, end, lane);
}
/* 0xfb36d0: an instance drawn for the view; never for the pass's views. */
static void tp_draw(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g,
                    uint64_t h) {
    InterlockedIncrement64(&rc_stub_calls[TP_DRAW_CALL]);
    if (tp_ours()) {
        InterlockedIncrement64(&tp_draw_skipped);
        return;
    }
    (tp_draw_native ? tp_draw_native : (tp_draw_fn)tp_target(TP_DRAW_CALL))(a, b, c, d, e, f, g, h);
}
/* 0x8abd6f: the two replaced moves, then past the slot-16 hook when this thread is in an 'observe' pass (r11
 * is dead here). */
static unsigned tp_hook_stub_bytes(unsigned char *p) {
    static const unsigned char head[] = {0x41, 0x0f, 0x28, 0xd4, 0x48, 0x8b, 0xd6, 0x49, 0xbb};
    static const unsigned char mid[] = {0x45, 0x8b, 0x1b, 0x65, 0x44, 0x3b, 0x1c, 0x25, 0x48, 0,
                                        0,    0,    0x74, 0x0e, 0xff, 0x25, 0,    0,    0,    0};
    static const unsigned char jump[] = {0xff, 0x25, 0, 0, 0, 0};
    void *flag = (void *)&tp_hook_thread, *call = X4P(TP_HOOK_CALL), *after = X4P(TP_HOOK_AFTER);
    unsigned n = 0;
    memcpy(p + n, head, sizeof(head));
    n += sizeof(head);
    memcpy(p + n, &flag, 8);
    n += 8;
    memcpy(p + n, mid, sizeof(mid));
    n += sizeof(mid);
    memcpy(p + n, &call, 8);
    n += 8;
    memcpy(p + n, jump, sizeof(jump));
    n += sizeof(jump);
    memcpy(p + n, &after, 8);
    n += 8;
    return n;
}
