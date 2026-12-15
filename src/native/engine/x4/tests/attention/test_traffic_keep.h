/* traffic_keep: X4's distance of a temp component (0x8be887), the nearer view point of its sector
 * when X4's is beyond the traffic distance; 'observe' counts; off and before a latch X4's own. */
static __declspec(align(16)) unsigned char test_tk_component[0x100], test_tk_point_a[0x100],
        test_tk_point_b[0x100], test_tk_point_c[0x100], test_tk_parameters[0x6000];
static float test_tk_native_d, test_tk_b_x;
static unsigned test_tk_natives, test_tk_gtrs;
static void *test_tk_camera;
static float test_tk_native(void *component, void *camera) {
    assert(component == test_tk_component);
    test_tk_camera = camera;
    ++test_tk_natives;
    return test_tk_native_d;
}
static void test_tk_gtr(void *self, float *out, double time, void *ancestor, unsigned char flag) {
    (void)time;
    (void)flag;
    assert(ancestor == test_rc_sector);
    ++test_tk_gtrs;
    const float x = self == test_tk_component ? 100.0f
                    : self == test_tk_point_a ? 10100.0f
                    : self == test_tk_point_c ? 3100.0f
                                              : test_tk_b_x;
    const float m[16] = {x, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    memcpy(out, m, 64);
}

static void test_tk_views(unsigned char *camera) {
    /* X4 keeps it (within the distance itself): its answer, no transform asked */
    test_tk_native_d = 2.4e7f;
    assert(tk_distance(test_tk_component, camera) == 2.4e7f && !test_tk_gtrs && !tk_far);
    /* X4 would remove it, B is 1 km away: B's squared distance, kept for view point 2 (latch index 1) */
    test_tk_native_d = 1.0e8f;
    assert(tk_distance(test_tk_component, camera) == 1.0e6f && tk_far == 1 && tk_kept == 1 && tk_by[1] == 1 &&
           !tk_removed);
    assert(test_tk_gtrs == 3); /* the component once, both view points */
    /* B 9 km away: still the nearest, beyond the distance (X4's own compare removes it) */
    test_tk_b_x = 9100.0f;
    assert(tk_distance(test_tk_component, camera) == 8.1e7f && tk_removed == 1 && tk_kept == 1);
    /* B in another sector: only A counts, X4's answer (A's own distance is X4's, 1e8) */
    rc_shape_sectors[1] = test_rc_zone;
    test_tk_b_x = 1100.0f;
    assert(tk_distance(test_tk_component, camera) == 1.0e8f && tk_removed == 2);
    rc_shape_sectors[1] = test_rc_sector;
    /* three view points: the nearest wins */
    rc_shape_points[2] = test_tk_point_c;
    rc_shape_sectors[2] = test_rc_sector;
    InterlockedExchange(&rc_shape_count, 3);
    test_tk_b_x = 4100.0f;
    assert(tk_distance(test_tk_component, camera) == 9.0e6f && tk_by[2] == 1 &&
           tk_kept == 2); /* C 3 km, B 4 km */
    InterlockedExchange(&rc_shape_count, 2);
    rc_shape_points[2] = NULL;
    rc_shape_sectors[2] = NULL;
    /* no latch yet (count -1) or the parameters unread: X4's answer */
    InterlockedExchange(&rc_shape_count, -1);
    assert(tk_distance(test_tk_component, camera) == 1.0e8f);
    InterlockedExchange(&rc_shape_count, 2);
    *(void **)(X4P(TK_PARAMETERS)) = NULL;
    assert(tk_distance(test_tk_component, camera) == 1.0e8f && tk_unread == 1);
    *(void **)(X4P(TK_PARAMETERS)) = test_tk_parameters;
}

static void test_tk_modes(void) {
    static unsigned char camera;
    const LONG64 calls = rc_stub_calls[TK_CALL];
    /* off: X4's answer, nothing else asked */
    test_tk_native_d = 1.0e8f;
    test_tk_b_x = 1100.0f;
    assert(tk_distance(test_tk_component, &camera) == 1.0e8f && test_tk_camera == &camera && !test_tk_gtrs);
    /* the arm: after the traffic rows group, before the first tick; a re-arm only with the same mode */
    const uint64_t saved_issued = stats.issued;
    const uint32_t saved_active = stats.active;
    stats.active = 1;
    stats.issued = 0;
    rc_armed_groups = 0;
    assert(!tk_arm(TK_ON) && tk_mode == TK_OFF);
    rc_armed_groups = 1u << RC_TRAFFIC_ROWS;
    stats.issued = 5;
    assert(!tk_arm(TK_ON));
    stats.issued = 0;
    assert(!tk_arm(3) && !tk_arm(0));
    assert(tk_arm(TK_ON) && tk_mode == TK_ON && tk_arm(TK_ON) && !tk_arm(TK_OBSERVE) && tk_mode == TK_ON);
    test_tk_views(&camera);
    /* 'observe': counts what it would keep, answers X4's */
    tk_reset();
    rc_armed_groups = 1u << RC_TRAFFIC_ROWS;
    assert(tk_arm(TK_OBSERVE));
    test_tk_b_x = 1100.0f;
    assert(tk_distance(test_tk_component, &camera) == 1.0e8f && tk_far == 1 && tk_kept == 1 && tk_by[1] == 1);
    char status[640];
    assert(tk_status(status, sizeof(status)) > 0 && strstr(status, "mode=observe calls=") &&
           strstr(status, " far=1 kept=1 removed=0 by=0/1/0/0/0/0/0/0 unread=0 installed="));
    assert(rc_stub_calls[TK_CALL] == calls + 9);
    assert(!tk_status(status, 40)); /* too small: no row */
    tk_reset();
    assert(tk_status(status, sizeof(status)) > 0 && !strncmp(status, "mode=off calls=", 15));
    stats.issued = saved_issued;
    stats.active = saved_active;
}

static void test_rc_traffic_keep(void) {
    const unsigned saved_armed = rc_armed_groups;
    void *const saved_zone_parent = *(void **)(test_rc_zone + 0x70);
    const LONG saved_count = rc_shape_count;
    void *const vt = test_rc_vtable;
    test_rc_vtable[0x11e8 / 8] = (void *)test_rc_is_class;
    memcpy(test_rc_zone, &vt, 8);
    memcpy(test_rc_sector, &vt, 8);
    *(void **)(test_rc_zone + 0x70) = test_rc_sector;
    *(void **)(test_rc_sector + 0x70) = NULL;
    memcpy(test_tk_component, &vt, 8);
    *(void **)(test_tk_component + 0x70) = test_rc_zone;
    void *const saved_parameters = *(void **)(X4P(TK_PARAMETERS));
    const float limit = 5000.0f;
    memcpy(test_tk_parameters + TK_DISTANCE, &limit, 4);
    *(void **)(X4P(TK_PARAMETERS)) = test_tk_parameters;
    assert(rc_calls[TK_CALL].rva == 0x8be887u && rc_calls[TK_CALL].target == 0x3e3a60u &&
           rc_calls[TK_CALL].group == RC_TRAFFIC_ROWS && !rc_stub_move(TK_CALL) &&
           rc_stub_target(TK_CALL) == (void *)tk_distance);
    tk_reset();
    tk_distance_native = test_tk_native;
    rc_gtr_native = test_tk_gtr;
    /* Two view points of the component's sector: A (view point 1, 10 km away: X4's camera) and B. */
    rc_shape_points[0] = test_tk_point_a;
    rc_shape_sectors[0] = test_rc_sector;
    rc_shape_points[1] = test_tk_point_b;
    rc_shape_sectors[1] = test_rc_sector;
    InterlockedExchange(&rc_shape_count, 2);
    test_tk_modes();
    rc_armed_groups = saved_armed;
    tk_distance_native = NULL;
    rc_gtr_native = NULL;
    rc_shape_points[0] = rc_shape_points[1] = NULL;
    rc_shape_sectors[0] = rc_shape_sectors[1] = NULL;
    InterlockedExchange(&rc_shape_count, saved_count);
    *(void **)(X4P(TK_PARAMETERS)) = saved_parameters;
    *(void **)(test_rc_zone + 0x70) = saved_zone_parent;
    puts("traffic keep: X4's distance kept within it, the nearest view point of the sector beyond it,"
         " observe, arm and status verified");
}

/* Check the full distance call and the parameter lookup on the mapped test image. */
static void test_tk_image(void) {
    assert(!memcmp(X4P(0x8be884), "\x48\x8b\xcf\xe8", 4) &&
           X4REL(0x8be88cu, *(int32_t *)(X4P(0x8be888))) == 0x3e3a60u &&
           !memcmp(X4P(0x8be88c), "\x48\x8b\x05", 3) &&
           X4REL(0x8be893u, *(int32_t *)(X4P(0x8be88f))) == TK_PARAMETERS &&
           !memcmp(X4P(0x8be893),
                   "\xf3\x0f\x10\x88\x58\x53\x00\x00\xf3\x0f\x59\xc9\xf3\x0f\x59\xcf\x0f\x2f\xc1\x0f\x86",
                   21) &&
           TK_DISTANCE == 0x5358u);
}
