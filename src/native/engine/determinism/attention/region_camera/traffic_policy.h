/* Region camera, part: the policy's mass traffic calls: zone test, activation, collection, lane camera. */
static uint64_t tp_thread_word(void);
static void tp_build_dump(unsigned char *traffic); /* determinism/attention/traffic_rows.h */
#ifndef X4MP_RUST_REGION_CAMERA /* this part's C; Rust: src/native/rust/engine (traffic policy) */

/* The stand-in a camera belongs to (either buffer): 1..7, 0 for view point 1's or another. */
static int rc_camera_k(const void *camera) {
    if (!rc_page || !camera) {
        return 0;
    }
    for (unsigned k = 1; k < VIEW_MAX; k++) {
        if (camera == rc_page + rc_k_cameras[k] || camera == rc_page + rc_k_cameras[k] + RC_CAMERA_SIZE) {
            return k == 1 || (LONG)k < 2 + rc_more ? (int)k : 0;
        }
    }
    return 0;
}
/* A stand-in camera other than view point 1's. */
static int rc_is_camera2(const void *camera) {
    return rc_camera_k(camera) != 0;
}
typedef void (*rc_zone_test_fn)(void *, float *, void *);
static rc_zone_test_fn rc_zone_test_native; /* tests only: replaces 0x3e35d0 */
/* 0x83ef20's zone test (0x83f26f): view point 2 from the simulation's transforms. */
static void rc_zone_test(void *component, float *out, void *camera) {
    InterlockedIncrement64(&rc_stub_calls[RC_ZONE_TEST_CALL]);
    const int k = rc_policy ? rc_camera_k(camera) : 0, two = k != 0;
    void *vp2 = NULL, *cluster = k ? rc_k_cluster_of((unsigned)k) : NULL;
    if (two) {
        memcpy(&vp2, (unsigned char *)camera + 0x770, 8);
    }
    if (two && vp2 && cluster && component) {
        __declspec(align(16)) float a[16], b[16];
        double now = rc_thread_time();
        rc_gtr(component, a, now, cluster);
        rc_gtr(vp2, b, now, cluster);
        memcpy(out, a, 64);
        out[0] = a[0] - b[0];
        out[1] = a[1] - b[1];
        out[2] = a[2] - b[2];
        out[3] = 0;
    } else {
        (rc_zone_test_native ? rc_zone_test_native
                             : (rc_zone_test_fn)(void *)(X4P(rc_calls[RC_ZONE_TEST_CALL].target)))(
                component, out, camera);
    }
    if (rc_pick_rows_ticks && camera) {
        rc_pick_note_pos(0x103u, component, RC_OBJ_R12, two, out);
    }
}
typedef void (*rc_activate_fn)(void *);
static rc_activate_fn rc_activate_native; /* tests only: replaces 0x8aacb0 */
/* A traffic object switched on (diagnostic): +0x1d0 before and after, +0x228. */
static void rc_activate(unsigned call, uint32_t site, unsigned char *traffic) {
    InterlockedIncrement64(&rc_stub_calls[call]);
    unsigned before = traffic ? *(volatile unsigned char *)(traffic + 0x1d0) : 0;
    (rc_activate_native ? rc_activate_native : (rc_activate_fn)(void *)(X4P(rc_calls[call].target)))(traffic);
    if (rc_pick_rows_ticks && traffic) {
        rc_pick_note_ab(site, traffic, RC_OBJ_R12_TRAFFIC, rc_object_two(traffic, RC_OBJ_R12_TRAFFIC), before,
                        *(volatile unsigned char *)(traffic + 0x1d0),
                        *(volatile unsigned char *)(traffic + 0x228));
        if (!before && *(volatile unsigned char *)(traffic + 0x1d0)) {
            tp_build_dump(traffic); /* switched on just now ('view' only) */
        }
    }
}
static void rc_activate_pass(void *traffic) {
    rc_activate(RC_ACTIVATE_CALL, 0x105u, traffic);
}
static void rc_activate_update_a(void *traffic) {
    rc_activate(RC_ACTIVATE_CALL + 1, 0x106u, traffic);
}
static void rc_activate_update_b(void *traffic) {
    rc_activate(RC_ACTIVATE_CALL + 2, 0x107u, traffic);
}
typedef void *(*rc_collect_fn)(void *, void **);
static rc_collect_fn rc_collect_native; /* tests only: replaces 0x8afaf0 */
/* The build's objects with cached waypoints (diagnostic): how many it found. */
static void *rc_collect(void *traffic, void **vector) {
    InterlockedIncrement64(&rc_stub_calls[RC_COLLECT_CALL]);
    void *result = (rc_collect_native ? rc_collect_native
                                      : (rc_collect_fn)(void *)(X4P(rc_calls[RC_COLLECT_CALL].target)))(
            traffic, vector);
    if (rc_pick_rows_ticks && traffic && vector) {
        uint64_t count = vector[1] >= vector[0] ? ((uintptr_t)vector[1] - (uintptr_t)vector[0]) / 8 : 0;
        const uint64_t word = tp_thread_word(); /* b= pend= the thread's RNG word before this build */
        rc_pick_note_ab(0x108u, traffic, RC_OBJ_R12_TRAFFIC, rc_object_two(traffic, RC_OBJ_R12_TRAFFIC),
                        (uint32_t)count, (uint32_t)word, (uint32_t)(word >> 32));
    }
    return result;
}
typedef void *(*rc_lane_camera_fn)(void *, float *, void *);
static rc_lane_camera_fn rc_lane_camera_native; /* tests only: replaces 0x979ef0 */
/* 0x8ab1e0's camera in the frame zone (0x8ab419): view point 2's own transform there. */
static void *rc_lane_camera(void *camera, float *out, void *frame_zone) {
    InterlockedIncrement64(&rc_stub_calls[RC_LANE_CAMERA_CALL]);
    void *vp2 = NULL, *result = out;
    const int two = rc_policy && rc_is_camera2(camera);
    if (two) {
        memcpy(&vp2, (unsigned char *)camera + 0x770, 8);
    }
    if (two && vp2 && frame_zone) {
        __declspec(align(16)) float m[16];
        rc_gtr(vp2, m, rc_thread_time(), frame_zone);
        memcpy(out, m, 64);
    } else {
        result = (rc_lane_camera_native
                          ? rc_lane_camera_native
                          : (rc_lane_camera_fn)(void *)(X4P(rc_calls[RC_LANE_CAMERA_CALL].target)))(
                camera, out, frame_zone);
    }
    if (rc_pick_rows_ticks && camera) {
        rc_pick_note_pos(0x104u, frame_zone, RC_OBJ_R12, two, out);
    }
    return result;
}
#endif
