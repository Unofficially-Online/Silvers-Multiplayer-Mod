/* People on foot drawn moving between the steps and the per-frame walk trace (presentation/render/render_foot.h), on
 * presentation/render/tests/test_render_display.h's fake engine through the real render RNG split wrapper: stand-in figures (U::NPC in a room,
 * named by the probe, found through presentation/render/tests/test_render_shots.h's fake registry), their bodies' animation controls through a
 * fake asset manager (GetAssetIntern's tables), the walking players' controllers; 'observe' rows (step and render-only
 * frames: the camera in its zone, each figure's drawn place, its place in the zone, its player's place, its animations), 'move'
 * (extrapolate and interpolate, this client's own figure left alone, stale, gone, snap, re-parented, foreign fails closed,
 * exception unwind, nesting), the walking camera (stage 2: entries from the room up follow the walk, entry 1 stays; snap,
 * room change, seated), arming, status, rows; with X4.exe the pins and the layouts the reads replicate. */
enum {
    TRFT_A,
    TRFT_B,
    TRFT_OWN,
    TRFT_COUNT
}; /* the figures of slots 2, 3 and 1 */
static const unsigned test_rft_slot[TRFT_COUNT] = {2, 3, 1};
static __declspec(align(16)) unsigned char test_rft_npc[TRFT_COUNT][0x600],
        test_rft_pose[TRFT_COUNT][RDISP_BLOCK_BYTES], test_rft_room[0x200],
        test_rft_room_block[RDISP_BLOCK_BYTES];
static __declspec(align(16)) unsigned char test_rft_room2[0x200], test_rft_state[0x200], test_rft_node[0x80],
        test_rft_inst[0x200], test_rft_holder[0x300], test_rft_list[0x20];
static __declspec(align(16)) unsigned char test_rft_ctl[2][0x100], test_rft_motion[0x100],
        test_rft_mdata[2][0x80], test_rft_fpc[PILOT_SLOTS + 1][0x300], test_rft_p1[0x300];
static __declspec(align(16)) unsigned char test_rft_foreign_block[RDISP_BLOCK_BYTES], test_rft_player[0x200],
        test_rft_player_block[RDISP_BLOCK_BYTES];
static unsigned char *test_rft_controls[2];
static unsigned char *test_rft_mgr, *test_rft_entries[16];
static unsigned char *test_rft_seen[TRFT_COUNT];
static float test_rft_seen_pose[TRFT_COUNT][16], test_rft_seen_entries[5][16];
static int test_rft_foreign, test_rft_walk_bank, test_rft_follow_on;
static rdisp_xf test_rft_room_xf, test_rft_c;
#define TRFT_CHAR (((uint64_t)3u << 32) | 5u)
#define TRFT_MOTION (((uint64_t)4u << 32) | 7u)
static uint64_t test_rft_id(unsigned i) {
    return (3ull << 25) | (uint64_t)(1u + 9u + i);
}
static unsigned char *test_rft_vc(unsigned char *object) {
    return object + RDISP_VC + TRD_BANK * RDISP_VC_STRIDE;
}
/* Find's layout (test_rs_live's), the figures at registry indices 9.. of the same block. */
static void test_rft_live(unsigned i, int live) {
    const unsigned index = 9u + i, k = index / 3u, e = index % 3u;
    unsigned char *bucket = test_rs_block + 32u * k;
    uint32_t flags;
    uint16_t generation = 3;
    unsigned char *object = test_rft_npc[i];
    memcpy(bucket + 8u * e, &object, 8);
    memcpy(bucket + 0x18 + 2u * e, &generation, 2);
    memcpy(&flags, bucket + 0x1c, 4);
    flags &= ~(15u << (16u + 4u * e));
    if (live) {
        flags |= 5u << (16u + 4u * e);
    }
    memcpy(bucket + 0x1c, &flags, 4);
}
/* Figure i at step n in its room: walking along x and z, turning about y. */
static void test_rft_figure_xf(unsigned i, double n, rdisp_xf *x) {
    test_rd_xf(x, 1, 0.3 + 0.05 * n + 0.2 * i, 1.0 + 0.04 * n + i, 0, -2.0 + 0.03 * n);
}
/* The walking camera's player at step n in its room (test_rft_walker_y: its height over 1.5 at step n, a jump's). */
static double (*test_rft_walker_y)(double n);
static void test_rft_walker_xf(double n, rdisp_xf *x) {
    test_rd_xf(x, 1, 0.4 + 0.06 * n, 3.0 + 0.05 * n, 1.5 + (test_rft_walker_y ? test_rft_walker_y(n) : 0.0),
               4.0 - 0.07 * n);
}
/* Slot 2's player's own place at step n (its FPC pose in the room), for the follow. */
static void test_rft_place_xf(double n, rdisp_xf *x) {
    test_rd_xf(x, 1, 0.9 + 0.02 * n, 1.5 + 0.05 * n, 1.5, -2.5 + 0.04 * n);
}
static void test_rft_world(double n) {
    for (unsigned i = 0; i < TRFT_COUNT; i++) {
        rdisp_xf x;
        float f[16];
        test_rft_figure_xf(i, n, &x);
        test_rd_floats(&x, f);
        memcpy(test_rft_pose[i], f, 64);
    }
    if (test_rft_follow_on) {
        rdisp_xf x;
        float f[16];
        test_rft_place_xf(n, &x);
        test_rd_floats(&x, f);
        memcpy(test_rft_fpc[2] + RFOOT_FPC_POSE, f, 64);
    }
    if (!test_rft_walk_bank) {
        return;
    }
    /* The view bank of a walking player (camera hangs on it: its own pose): root, player, room, zone, sector. */
    rdisp_xf p, m[5];
    float f[16];
    test_rft_walker_xf(n, &p);
    test_rd_floats(&p, f);
    memcpy(test_rft_player_block, f, 64);
    unsigned char *table = test_rd_camera + RDISP_TABLE + TRD_BANK * RDISP_TABLE_STRIDE;
    m[1] = test_rft_c;
    rdisp_compose(&m[1], &p, &m[2]);
    rdisp_compose(&m[2], &test_rft_room_xf, &m[3]);
    rdisp_compose(&m[3], &test_rd_z, &m[4]);
    rdisp_compose(&m[4], &test_rd_q, &m[0]);
    unsigned char *keys[5] = {NULL, test_rft_player, test_rft_room, test_rd_objects[TRD_ZONE],
                              test_rd_objects[TRD_SECTOR]};
    *(unsigned char **)table = test_rft_player;
    *(uint64_t *)(table + RDISP_TABLE_COUNT) = 5;
    for (unsigned i = 0; i < 5; i++) {
        memcpy(table + RDISP_TABLE_ENTRIES + i * RDISP_ENTRY, &keys[i], 8);
        test_rd_floats(&m[i], f);
        memcpy(test_rd_entry(i), f, 64);
    }
}
static void test_rft_engine(void) {
    memset(test_rft_npc, 0, sizeof(test_rft_npc));
    memset(test_rft_pose, 0, sizeof(test_rft_pose));
    memset(test_rft_room, 0, sizeof(test_rft_room));
    memset(test_rft_room2, 0, sizeof(test_rft_room2));
    memset(test_rft_state, 0, sizeof(test_rft_state));
    memset(test_rft_node, 0, sizeof(test_rft_node));
    memset(test_rft_inst, 0, sizeof(test_rft_inst));
    memset(test_rft_holder, 0, sizeof(test_rft_holder));
    memset(test_rft_list, 0, sizeof(test_rft_list));
    memset(test_rft_ctl, 0, sizeof(test_rft_ctl));
    memset(test_rft_motion, 0, sizeof(test_rft_motion));
    memset(test_rft_fpc, 0, sizeof(test_rft_fpc));
    memset(test_rft_p1, 0, sizeof(test_rft_p1));
    memset(test_rft_player, 0, sizeof(test_rft_player));
    /* The room: a child of the zone (a station's room would be the station's: the composition walks any parents). */
    test_rd_xf(&test_rft_room_xf, 1, 0.6, -40, 5, 120);
    {
        float f[16];
        test_rd_floats(&test_rft_room_xf, f);
        memcpy(test_rft_room_block, f, 64);
    }
    *(unsigned char **)test_rft_vc(test_rft_room) = test_rd_objects[TRD_ZONE];
    *(unsigned char **)(test_rft_vc(test_rft_room) + RDISP_VC_BLOCK) = test_rft_room_block;
    *(unsigned char **)test_rft_vc(test_rft_room2) = test_rd_objects[TRD_ZONE];
    *(unsigned char **)(test_rft_vc(test_rft_room2) + RDISP_VC_BLOCK) = test_rft_room_block;
    *(unsigned char **)test_rft_vc(test_rft_player) = test_rft_room;
    *(unsigned char **)(test_rft_vc(test_rft_player) + RDISP_VC_BLOCK) = test_rft_player_block;
    /* The body's animation: state -> map (key 1: the character's handle), motion handle; the asset manager's tables. */
    *(unsigned char **)(test_rft_state + RFOOT_STATE_MAP + 8) = test_rft_node;
    *(int32_t *)(test_rft_node + 0x20) = 1;
    *(uint64_t *)(test_rft_node + 0x68) = TRFT_CHAR;
    *(uint64_t *)(test_rft_state + RFOOT_STATE_MOTION) = TRFT_MOTION;
    if (!test_rft_mgr) {
        test_rft_mgr = VirtualAlloc(NULL, (RFOOT_ASSET_TABLES + 16u) * 0x18u, MEM_COMMIT | MEM_RESERVE,
                                    PAGE_READWRITE);
    }
    assert(test_rft_mgr);
    *(unsigned char **)(X4P(RFOOT_ASSETS)) = test_rft_mgr;
    for (unsigned t = 3; t <= 4; t++) {
        if (!test_rft_entries[t]) {
            test_rft_entries[t] = calloc(8, RFOOT_ASSET_ENTRY);
        }
        *(unsigned char **)(test_rft_mgr + (RFOOT_ASSET_TABLES + t) * 0x18u) = test_rft_entries[t];
        *(uint64_t *)(X4P(RFOOT_ASSET_COUNTS) + 8u * t) = 8;
    }
    *(unsigned char **)(test_rft_entries[3] + 5u * RFOOT_ASSET_ENTRY) = test_rft_inst;
    *(unsigned char **)(test_rft_entries[4] + 7u * RFOOT_ASSET_ENTRY) = test_rft_motion;
    *(unsigned char **)(test_rft_motion + RFOOT_MOTION_DATA) = test_rft_mdata[1];
    *(unsigned char **)(test_rft_inst + RFOOT_INSTANCE_CONTROLS) = test_rft_holder;
    *(unsigned char **)(test_rft_holder + RFOOT_CONTROLS) = test_rft_list;
    test_rft_controls[0] = test_rft_ctl[0];
    test_rft_controls[1] = test_rft_ctl[1];
    *(unsigned char ***)(test_rft_list + 8) = test_rft_controls;
    *(uint32_t *)(test_rft_list + 0x10) = 2;
    for (unsigned c = 0; c < 2; c++) {
        *(unsigned char **)(test_rft_ctl[c] + RFOOT_CONTROL_MOTION) = test_rft_mdata[c];
        *(float *)(test_rft_ctl[c] + RFOOT_CONTROL_ELAPSED) = 0.25f + c;
    }
    for (unsigned i = 0; i < TRFT_COUNT; i++) {
        unsigned char *npc = test_rft_npc[i];
        *(unsigned char **)npc = X4P(RFOOT_NPC_VTABLE);
        *(uint64_t *)(npc + RDISP_ID) = test_rft_id(i);
        *(unsigned char **)test_rft_vc(npc) = test_rft_room;
        *(unsigned char **)(test_rft_vc(npc) + RDISP_VC_BLOCK) = test_rft_pose[i];
        *(unsigned char **)(npc + RFOOT_NPC_BODY + RFOOT_BODY_STATE) = test_rft_state;
        memset(test_rft_pose[i] + 0x40, 0x6c, RDISP_BLOCK_BYTES - 0x40);
        test_rft_live(i, 1);
    }
    /* Slot 2 walks (its FirstPersonController); slot 3 does not; slot 1 is X4's player with an FPC as its movement controller. */
    pfslot_armed = 1;
    memset(pfslots, 0, sizeof(pfslots));
    pfslots[2].walking = 1;
    pfslots[2].fpc = test_rft_fpc[2];
    {
        rdisp_xf x;
        float f[16];
        test_rd_xf(&x, 1, 0.9, 1.5, 1.5, -2.5);
        test_rd_floats(&x, f);
        memcpy(test_rft_fpc[2] + RFOOT_FPC_POSE, f, 64);
        memcpy(test_rft_fpc[1] + RFOOT_FPC_POSE, f, 64);
    }
    *(unsigned char **)test_rft_fpc[1] = X4P(RFOOT_FPC_VTABLE);
    *(unsigned char **)(test_rft_p1 + RFOOT_MOVEMENT) = test_rft_fpc[1];
    pslot_p1 = test_rft_p1;
    test_rft_fpc[1][RFOOT_FPC_GROUND] = test_rft_fpc[2][RFOOT_FPC_GROUND] =
            1; /* both on the ground (their vertical speed 0) */
    test_rd_xf(&test_rft_c, 0, 0, 0, 0, 0);
}
static void test_rft_original(void *self) {
    for (unsigned i = 0; i < TRFT_COUNT; i++) {
        test_rft_seen[i] = *(unsigned char **)(test_rft_vc(test_rft_npc[i]) + RDISP_VC_BLOCK);
        assert(!((uintptr_t)test_rft_seen[i] & 15));
        memcpy(test_rft_seen_pose[i], test_rft_seen[i], 64);
        if (test_rft_seen[i] != test_rft_foreign_block) {
            assert(!memcmp(test_rft_seen[i] + 0x40, test_rft_pose[i] + 0x40, RDISP_BLOCK_BYTES - 0x40));
        }
    }
    for (unsigned i = 0; i < 5; i++) {
        memcpy(test_rft_seen_entries[i], test_rd_entry(i), 64);
    }
    if (test_rft_foreign) {
        *(unsigned char **)(test_rft_vc(test_rft_npc[TRFT_B]) + RDISP_VC_BLOCK) = test_rft_foreign_block;
    }
    if (test_rft_walk_bank) {
        ++test_rd_calls;
        memset(test_rd_camera + RDISP_EYE, 0xab, RDISP_EYE_BYTES);
        if (test_rd_throw) {
            RaiseException(0xe0525232, 0, 0, NULL);
        }
    } else {
        test_rd_original(self);
    }
}
static void test_rft_slot10(int render) {
    volatile uint64_t word = 1;
    InterlockedExchange(&rf_frame_open, render);
    render_rng_execute(test_rft_original, NULL, &word, NULL);
    InterlockedExchange(&rf_frame_open, 0);
}
static int test_rft_slot10_throwing(void) {
    int caught = 0;
    volatile uint64_t word = 1;
    InterlockedExchange(&rf_frame_open, 1);
    __try {
        render_rng_execute(test_rft_original, NULL, &word, NULL);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        caught = 1;
    }
    InterlockedExchange(&rf_frame_open, 0);
    return caught;
}
static void test_rft_step(uint64_t tick, double n) {
    stats.issued = tick;
    if (!test_rft_walk_bank) {
        test_rd_world(n);
    }
    test_rft_world(n);
    test_rft_slot10(0);
}
static void test_rft_render(double s) {
    test_rd_timing(s);
    test_rft_slot10(1);
}
static int test_rft_engine_blocks(void) {
    for (unsigned i = 0; i < TRFT_COUNT; i++) {
        if (*(unsigned char **)(test_rft_vc(test_rft_npc[i]) + RDISP_VC_BLOCK) != test_rft_pose[i]) {
            return 0;
        }
    }
    return 1;
}
static int test_rft_drawn_at(unsigned i, double n, double tolerance) {
    rdisp_xf x;
    test_rft_figure_xf(i, n, &x);
    return test_rd_near(test_rft_seen_pose[i], &x, tolerance);
}
static void test_rft_reset(int mode) {
    rfoot_mode = mode;
    rfoot_armed = 1;
    rfoot_pending = 0;
    rfoot_active = 1;
    rfoot_failures = 0;
    rfoot_stage = "armed";
    rfoot_why = "-";
    rfoot_open = 0;
    rfoot_restored = 1;
    memset(rfoot_items, 0, sizeof(rfoot_items));
    rfoot_window = 0;
    rfoot_swap_count = 0;
    rdisp_walk_on = mode == RFOOT_MOVE;
    rfoot_samples = rfoot_sampled = rfoot_dead = rfoot_not_npc = rfoot_no_block = rfoot_first = rfoot_moved =
            rfoot_still = rfoot_snaps = rfoot_reparented = 0;
    rfoot_frames = rfoot_swapped = rfoot_restores = rfoot_stale = rfoot_foreign = rfoot_nested =
            rfoot_rows_n = rfoot_anim_reads = rfoot_anim_fail = 0;
    rfoot_disp_max = 0;
    rfoot_places = rfoot_place_other_room = rfoot_place_snaps = rfoot_followed = rfoot_place_across = 0;
    rdisp_walk_frames = rdisp_walk_resets = rdisp_walk_snaps = rdisp_walk_steps = 0;
    rdisp_walk_m_max = 0;
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        rfoot_ids[k] = 0;
    }
    for (unsigned i = 0; i < TRFT_COUNT; i++) {
        assert(rfoot_figure(test_rft_slot[i], test_rft_id(i)));
    }
    test_rft_foreign = 0;
}
/* The row with this seq as text (asserted present). */
static const char *test_rft_row(uint64_t seq) {
    static char text[768];
    uint64_t next = 0;
    assert(rfoot_row_text(seq, text, sizeof(text), &next) && next == seq + 1);
    return text;
}
static void test_rft_observe(void) {
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, RDISP_EXTRAPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_OBSERVE);
    assert(rfoot_rows_arm(0) && rfoot_rows_on);
    rfoot_row_seq = 0;
    rfoot_t0 = rf_qpc();
    test_rft_step(10, 1);
    test_rft_step(11, 2);
    /* Two step frames: samples and motion, nothing drawn differently; own figure (slot 1) never sampled. */
    assert(rfoot_samples == 2 && rfoot_sampled == 4 && rfoot_first == 2 && rfoot_moved == 2 &&
           !rfoot_frames && test_rft_engine_blocks());
    assert(test_rft_seen[TRFT_A] == test_rft_pose[TRFT_A] && rfoot_items[2].motion && rfoot_items[3].motion &&
           !rfoot_items[1].valid);
    test_rft_render(0.5);
    assert(!rfoot_frames && test_rft_seen[TRFT_A] == test_rft_pose[TRFT_A] && test_rft_engine_blocks());
    assert(rfoot_row_seq == 3 && rfoot_rows_n == 3);
    /* The rows: step, step, render; the camera's zone entry (entry 2 of the fake bank), the two other figures. */
    const char *row = test_rft_row(1);
    assert(strstr(row, "seq=1 tick=11 kind=step ") && strstr(row, " pus=") && strstr(row, " m=observe ") &&
           strstr(row, " walk=0 cam=") && !strstr(row, "cam=-") && strstr(row, " p2=") &&
           strstr(row, " p3=") && !strstr(row, " p1="));
    {
        rdisp_xf a, z, cz;
        test_rft_figure_xf(TRFT_A, 2, &a);
        rdisp_compose(&a, &test_rft_room_xf, &z);
        float f[16];
        memcpy(f, test_rd_entry(2), 64);
        rdisp_xf_from(f, &cz);
        char want[256];
        snprintf(want, sizeof(want), " p2=%06x:0:%.0f,%.0f,%.0f:%.0f:%.0f,%.0f,%.0f:",
                 (unsigned)(test_rft_id(TRFT_A) & 0xffffffu), (float)a.t[0] * 1000.0f,
                 (float)a.t[1] * 1000.0f, (float)a.t[2] * 1000.0f,
                 (float)atan2((float)a.r[6], (float)a.r[8]) * 1000.0f, (float)z.t[0] * 1000.0f,
                 (float)z.t[1] * 1000.0f, (float)z.t[2] * 1000.0f);
        assert(strstr(row, want));
        snprintf(want, sizeof(want), "cam=%.0f,%.0f,%.0f,", (float)cz.t[0] * 1000.0f,
                 (float)cz.t[1] * 1000.0f, (float)cz.t[2] * 1000.0f);
        assert(strstr(row, want));
        /* slot 2's player walks (its FPC), slot 3's does not; the animations: two controls, the second the current motion */
        snprintf(want, sizeof(want), "%04x/2500,%04x/12500*1",
                 (unsigned)(uint16_t)((uintptr_t)test_rft_mdata[0] >> 4),
                 (unsigned)(uint16_t)((uintptr_t)test_rft_mdata[1] >> 4));
        assert(strstr(row, want) && strstr(row, ":1500,1500,-2500:"));
        const char *p3 = strstr(row, " p3=");
        assert(p3 && strstr(p3, ":-:-:"));
    }
    assert(strstr(test_rft_row(2), "seq=2 tick=11 kind=render ") && rfoot_anim_reads == 6 &&
           !rfoot_anim_fail);
    /* An animation the reads cannot follow: the map without key 1 takes the default handle (none here: no type), counted. */
    *(int32_t *)(test_rft_node + 0x20) = 2;
    *(uint64_t *)(X4P(RFOOT_DEFAULT_HANDLE)) = ((uint64_t)0xffu << 32);
    test_rft_render(0.5);
    assert(rfoot_anim_fail == 2 && !strstr(test_rft_row(3), "*1"));
    *(int32_t *)(test_rft_node + 0x20) = 1;
    *(uint64_t *)(X4P(RFOOT_DEFAULT_HANDLE)) = 0;
    /* This client as slot 2: slot 1's figure is another player's (its place: X4's player's FPC), slot 2's own is left out. */
    pstk_capture_slot = 2;
    test_rft_render(0.5);
    row = test_rft_row(4);
    assert(strstr(row, " p1=") && strstr(row, " p3=") && !strstr(row, " p2=") &&
           strstr(row, ":1500,1500,-2500:"));
    pstk_capture_slot = 1;
    /* A midstep frame (presentation/render/render_midstep.h: rmid_open for its slot 10) is a row of its own kind. */
    InterlockedExchange(&rmid_open, 1);
    test_rft_render(0.5);
    InterlockedExchange(&rmid_open, 0);
    assert(strstr(test_rft_row(5), "seq=5 tick=11 kind=mid "));
    /* The oldest row kept when the cursor fell behind; none past the last. */
    {
        char text[768];
        uint64_t next = 0;
        assert(!rfoot_row_text(6, text, sizeof(text), &next) &&
               rfoot_row_text(0, text, sizeof(text), &next) && next == 1);
    }
}
static void test_rft_move(int interpolate) {
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, interpolate ? RDISP_INTERPOLATE : RDISP_EXTRAPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_MOVE);
    test_rft_step(20, 1);
    test_rft_step(21, 2);
    if (interpolate) {
        /* The step frame draws the previous step; the own figure as simulated. */
        assert(rfoot_frames == 1 && test_rft_drawn_at(TRFT_A, 1, 1e-5) &&
               test_rft_drawn_at(TRFT_B, 1, 1e-5) && test_rft_seen[TRFT_OWN] == test_rft_pose[TRFT_OWN]);
        test_rft_render(0.5);
        assert(test_rft_drawn_at(TRFT_A, 1.5, 1e-5) && test_rft_drawn_at(TRFT_B, 1.5, 1e-5) &&
               test_rft_engine_blocks());
        return;
    }
    assert(!rfoot_frames && test_rft_seen[TRFT_A] == test_rft_pose[TRFT_A]);
    test_rft_render(0.5);
    assert(rfoot_frames == 1 && rfoot_swapped == 2 && rfoot_restores == 2 && test_rft_engine_blocks() &&
           rfoot_check());
    assert(test_rft_drawn_at(TRFT_A, 2.5, 1e-5) && test_rft_drawn_at(TRFT_B, 2.5, 1e-5) &&
           test_rft_seen[TRFT_OWN] == test_rft_pose[TRFT_OWN]);
    assert(fabs(rfoot_disp_max - 0.5 * sqrt(0.04 * 0.04 + 0.03 * 0.03)) < 1e-6);
    /* Stale (the pose written after the sample) and gone (the registry's slot no longer live): left alone. */
    test_rft_pose[TRFT_A][0] += 1.0f;
    test_rft_live(TRFT_B, 0);
    uint64_t stale = rfoot_stale;
    test_rft_render(0.5);
    assert(rfoot_stale == stale + 2 && test_rft_engine_blocks() &&
           test_rft_seen[TRFT_A] == test_rft_pose[TRFT_A] && test_rft_seen[TRFT_B] == test_rft_pose[TRFT_B]);
    test_rft_pose[TRFT_A][0] -= 1.0f;
    test_rft_live(TRFT_B, 1);
    /* An exception in slot 10: the wrapper's __finally puts every pointer back. */
    test_rd_throw = 1;
    assert(test_rft_slot10_throwing() && test_rft_engine_blocks() && !rfoot_open && rfoot_check());
    test_rd_throw = 0;
    render_rng_failures = 0;
    render_rng_stage = "idle";
    /* Fail closed: a foreign pointer where ours was stays and stops the gate (234). */
    test_rft_foreign = 1;
    test_rft_render(0.5);
    test_rft_foreign = 0;
    assert(!rfoot_check() && !strcmp(rfoot_why, "block_foreign") && rfoot_foreign == 1 &&
           *(unsigned char **)(test_rft_vc(test_rft_npc[TRFT_B]) + RDISP_VC_BLOCK) == test_rft_foreign_block);
    *(unsigned char **)(test_rft_vc(test_rft_npc[TRFT_B]) + RDISP_VC_BLOCK) = test_rft_pose[TRFT_B];
    rfoot_failures = 0;
    rfoot_why = "-";
    rfoot_stage = "live";
    /* Nested. */
    rfoot_window = 1;
    rfoot_s = 0.5;
    rfoot_open = 1;
    assert(!rfoot_enter() && rfoot_nested == 1 && !rfoot_check());
    rfoot_open = 0;
    rfoot_failures = 0;
    rfoot_why = "-";
    /* At the sample: a placement (snap), a room change (re-parented), a step missed (first again): nothing drawn moved. */
    test_rft_step(22, 3);
    stats.issued = 23;
    test_rd_world(4);
    test_rft_world(4);
    {
        float f[16];
        memcpy(f, test_rft_pose[TRFT_A], 64);
        f[0] += 5.0f;
        memcpy(test_rft_pose[TRFT_A], f, 64);
    }
    *(unsigned char **)test_rft_vc(test_rft_npc[TRFT_B]) = test_rft_room2;
    uint64_t snaps = rfoot_snaps, moved = rfoot_moved;
    test_rft_slot10(0);
    assert(rfoot_snaps == snaps + 1 && rfoot_reparented == 1 && rfoot_moved == moved && rfoot_items[2].snap &&
           !rfoot_items[3].motion);
    uint64_t frames = rfoot_frames;
    test_rft_render(0.5);
    assert(rfoot_frames == frames && test_rft_engine_blocks());
    *(unsigned char **)test_rft_vc(test_rft_npc[TRFT_B]) = test_rft_room;
    test_rft_step(25, 5);
    assert(!rfoot_items[2].motion && rfoot_first >= 4);
    /* Not a U::NPC: never sampled. */
    *(unsigned char **)test_rft_npc[TRFT_A] = X4P(0x1234);
    test_rft_step(26, 6);
    assert(rfoot_not_npc == 1 && !rfoot_items[2].valid);
    *(unsigned char **)test_rft_npc[TRFT_A] = X4P(RFOOT_NPC_VTABLE);
}
/* A fall: 0.2 m a step down from step 20 to 22, level afterwards. */
static double test_rft_fall(double n) {
    return n <= 20 ? 0.6 : n <= 22 ? 0.6 - 0.2 * (n - 20) : 0.2;
}
/* Entry 2 of the last drawn frame (the camera in the room, the camera on the player: identity) is the walker advanced s along
 * its motion from step n-1 to n (flat: without the motion's vertical part). */
static int test_rft_walk_drawn_at(double n, double s, int flat) {
    rdisp_xf a, b, want;
    double dp[3], w[3];
    test_rft_walker_xf(n - 1, &a);
    test_rft_walker_xf(n, &b);
    rdisp_motion_of(&a, &b, dp, w);
    if (flat) {
        dp[1] = 0;
    }
    rdisp_advance(&b, dp, w, s, &want);
    rdisp_compose(&test_rft_c, &want, &want);
    return test_rd_near(test_rft_seen_entries[2], &want, 1e-5);
}
/* The walking camera: this client's player walks (slot 1, X4's player: the camera's anchor); stage 2 extrapolates. */
static void test_rft_walk(void) {
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, RDISP_INTERPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_MOVE);
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        rfoot_ids[k] = 0; /* no figures: the camera alone */
    }
    test_rft_walk_bank = 1;
    int saved_foot = pfoot_armed;
    unsigned saved_state = pfoot_state;
    pfoot_armed = 1;
    pfoot_state = PFOOT_WALKING;
    pstk_capture_slot = 1;
    test_rft_step(30, 1);
    test_rft_step(31, 2);
    assert(rdisp_walk_steps == 1 && rdisp_walk_motion && !rdisp_walk_frames);
    unsigned char before[5][64];
    for (unsigned i = 0; i < 5; i++) {
        memcpy(before[i], test_rd_entry(i), 64);
    }
    memset(test_rd_camera + RDISP_EYE, 0x33, RDISP_EYE_BYTES);
    test_rft_render(0.5);
    { /* entry 1 (the camera on the player) as it was; from the room up the camera half a step further along the walk */
        rdisp_xf p, m2, m3, m4, m0;
        test_rft_walker_xf(2.5, &p);
        rdisp_compose(&test_rft_c, &p, &m2);
        rdisp_compose(&m2, &test_rft_room_xf, &m3);
        rdisp_compose(&m3, &test_rd_z, &m4);
        rdisp_compose(&m4, &test_rd_q, &m0);
        rdisp_xf m1;
        float f1[16];
        memcpy(f1, before[1], 64);
        rdisp_xf_from(f1, &m1); /* the same values (a zero may change its sign) */
        assert(test_rd_near(test_rft_seen_entries[1], &m1, 1e-7) &&
               test_rd_near(test_rft_seen_entries[2], &m2, 1e-5) &&
               test_rd_near(test_rft_seen_entries[3], &m3, 1e-5));
        assert(test_rd_near(test_rft_seen_entries[4], &m4, 1e-5) &&
               test_rd_near(test_rft_seen_entries[0], &m0, 1e-5));
    }
    unsigned char eye[RDISP_EYE_BYTES];
    memset(eye, 0x33, sizeof(eye));
    for (unsigned i = 0; i < 5; i++) {
        assert(!memcmp(test_rd_entry(i), before[i], 64));
    }
    assert(!memcmp(test_rd_camera + RDISP_EYE, eye, sizeof(eye)) && rdisp_walk_frames == 1 && rdisp_check() &&
           fabs(rdisp_walk_m_max - 0.5 * sqrt(0.05 * 0.05 + 0.07 * 0.07)) < 1e-5);
    /* The step frame (extrapolate: offset 0): the bank as refilled. */
    test_rft_step(32, 3);
    assert(rdisp_walk_frames == 1 && !memcmp(test_rft_seen_entries[2], test_rd_entry(2), 64));
    /* A placement (more than 2 m in a step) is drawn as simulated; then a room change (another key at 2) starts again. */
    stats.issued = 33;
    test_rft_world(3);
    {
        float *e = test_rd_entry(2);
        e[0] += 3.0f;
    }
    test_rft_slot10(0);
    assert(rdisp_walk_snaps == 1 && !rdisp_walk_motion);
    test_rft_render(0.5);
    assert(rdisp_walk_frames == 1 && !memcmp(test_rft_seen_entries[2], test_rd_entry(2), 64));
    test_rft_step(34, 4);
    assert(rdisp_walk_snaps == 2 && !rdisp_walk_motion); /* back from the placement: a snap again */
    test_rft_step(35, 5);
    assert(rdisp_walk_motion);
    {
        unsigned char *table = test_rd_camera + RDISP_TABLE + TRD_BANK * RDISP_TABLE_STRIDE;
        unsigned char *key = test_rft_room2;
        stats.issued = 36;
        test_rft_world(6);
        memcpy(table + RDISP_TABLE_ENTRIES + 2 * RDISP_ENTRY, &key, 8);
        *(unsigned char **)test_rft_vc(test_rft_player) = test_rft_room2;
        test_rft_slot10(0);
    }
    assert(rdisp_walk_resets == 1 && !rdisp_walk_motion);
    *(unsigned char **)test_rft_vc(test_rft_player) = test_rft_room;
    /* Seated (not walking): stage 2 as before, the walk neither sampled nor drawn. */
    test_rft_step(37, 7);
    assert(rdisp_walk_resets == 2 && !rdisp_walk_motion);
    test_rft_step(38, 8);
    assert(rdisp_walk_motion);
    pfoot_state = PFOOT_SEATED;
    test_rft_step(39, 9);
    assert(!rdisp_walk_motion && !rdisp_walk_last_valid);
    uint64_t walked = rdisp_walk_frames;
    test_rft_render(0.5);
    assert(rdisp_walk_frames == walked && !memcmp(test_rft_seen_entries[2], test_rd_entry(2), 64));
    /* A landing (the jump): the step at which the own player lands keeps the walk along the floor, not the fall. */
    pfoot_state = PFOOT_WALKING;
    test_rft_walker_y = test_rft_fall;
    rfoot_landings = 0;
    unsigned char *own_fpc = test_rft_fpc[1];
    own_fpc[RFOOT_FPC_GROUND] = 0;
    test_rft_step(50, 20);
    test_rft_step(51, 21); /* in the air: the fall drawn on */
    test_rft_render(0.5);
    assert(test_rft_walk_drawn_at(21, 0.5, 0) && !rfoot_landings);
    own_fpc[RFOOT_FPC_GROUND] = 1;
    test_rft_step(52, 22); /* landed: along the floor only */
    test_rft_render(0.5);
    assert(test_rft_walk_drawn_at(22, 0.5, 1) && rfoot_landings == 1);
    test_rft_step(53, 23);
    test_rft_render(0.5);
    assert(test_rft_walk_drawn_at(23, 0.5, 0) && rfoot_landings == 1); /* on the ground: all of it */
    own_fpc[RFOOT_FPC_GROUND] = 0;
    test_rft_step(54, 24);
    own_fpc[RFOOT_FPC_GROUND] = 1;
    stats.issued = 56;
    test_rft_world(26);
    test_rft_slot10(0);
    assert(rfoot_landings == 1); /* a step missed between: no landing */
    test_rft_walker_y = NULL;
    own_fpc[RFOOT_FPC_GROUND] = 1;
    /* 'observe' never moves the camera. */
    pfoot_state = PFOOT_WALKING;
    test_rft_reset(RFOOT_OBSERVE);
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        rfoot_ids[k] = 0;
    }
    test_rft_step(40, 10);
    test_rft_step(41, 11);
    test_rft_render(0.5);
    assert(!rdisp_walk_frames && !rdisp_walk_steps);
    test_rft_walk_bank = 0;
    pfoot_armed = saved_foot;
    pfoot_state = saved_state;
}
/* 'follow': slot 2's figure drawn RFOOT_BACK behind its player's own place at the frame's time, its own height and turn; slot
 * 3's (its player not walking) as 'move'; a player in another room than its figure: as 'move'. */
static int test_rft_followed_at(double n, double s, double tolerance) {
    rdisp_xf a, b, fig;
    float fa[16], fb[16];
    test_rft_place_xf(n - 1, &a);
    test_rft_place_xf(n, &b);
    test_rd_floats(&a, fa);
    test_rd_floats(&b, fb);
    const double ya = atan2((double)fa[12], (double)fa[14]), yb = atan2((double)fb[12], (double)fb[14]),
                 heading = yb + s * (yb - ya);
    test_rft_figure_xf(TRFT_A, n + s, &fig);
    fig.t[0] = (double)fb[0] + s * ((double)fb[0] - (double)fa[0]) - RFOOT_BACK * sin(heading);
    fig.t[2] = (double)fb[2] + s * ((double)fb[2] - (double)fa[2]) - RFOOT_BACK * cos(heading);
    return test_rd_near(test_rft_seen_pose[TRFT_A], &fig, tolerance);
}
static void test_rft_follow(void) {
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, RDISP_EXTRAPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_FOLLOW);
    static pslot_slot saved[PILOT_SLOTS + 1];
    memcpy(saved, pslots, sizeof(saved));
    memset(pslots, 0, sizeof(pslots));
    pslots[2].room = test_rft_room;
    test_rft_follow_on = 1;
    test_rft_step(50, 1);
    /* The first step: no motion yet, but slot 2's figure already drawn at its player's place (the step frame too). */
    assert(rfoot_followed == 1 && rfoot_places == 1 && test_rft_engine_blocks() &&
           test_rft_seen[TRFT_B] == test_rft_pose[TRFT_B]);
    {
        rdisp_xf b, fig;
        float fb[16];
        test_rft_place_xf(1, &b);
        test_rd_floats(&b, fb);
        const double h = atan2((double)fb[12], (double)fb[14]);
        test_rft_figure_xf(TRFT_A, 1, &fig);
        fig.t[0] = (double)fb[0] - RFOOT_BACK * sin(h);
        fig.t[2] = (double)fb[2] - RFOOT_BACK * cos(h);
        assert(test_rd_near(test_rft_seen_pose[TRFT_A], &fig, 1e-5));
    }
    test_rft_step(51, 2);
    assert(test_rft_followed_at(2, 0, 1e-5) && test_rft_seen[TRFT_B] == test_rft_pose[TRFT_B]);
    test_rft_render(0.5);
    assert(test_rft_followed_at(2, 0.5, 1e-5) && test_rft_drawn_at(TRFT_B, 2.5, 1e-5) &&
           test_rft_engine_blocks() && rfoot_check());
    /* The player in another room than its figure that does not compose to the zone (no published parent): drawn as 'move'. */
    *(unsigned char **)test_rft_vc(test_rft_room2) = NULL;
    pslots[2].walk_room = test_rft_room2;
    test_rft_step(52, 3);
    test_rft_render(0.5);
    assert(rfoot_place_other_room == 1 && !rfoot_place_across && test_rft_drawn_at(TRFT_A, 3.5, 1e-5));
    *(unsigned char **)test_rft_vc(test_rft_room2) = test_rd_objects[TRD_ZONE];
    test_rft_follow_on = 0;
    memcpy(pslots, saved, sizeof(saved));
    char text[1600];
    assert(rfoot_status(text, sizeof(text)) && strstr(text, "mode=follow ") &&
           strstr(text, " follow=2/1/0/3") && strstr(text, " across=0"));
}
/* #107: the player in another room than its figure (slot 1 on the Argon wharf's pads, 28 Nov: its figure in the dock's
 * room, the player on the pad's), both rooms in the zone: its place is followed through the two rooms' published
 * transforms, the same as in one room when they coincide. */
static void test_rft_follow_across(void) {
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, RDISP_EXTRAPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_FOLLOW);
    static pslot_slot saved[PILOT_SLOTS + 1];
    memcpy(saved, pslots, sizeof(saved));
    memset(pslots, 0, sizeof(pslots));
    pslots[2].room = test_rft_room;
    test_rft_follow_on = 1;
    rfoot_place_across = 0;
    /* room2: the same zone, turned and moved against the figure's room */
    static __declspec(align(16)) unsigned char room2_block[RDISP_BLOCK_BYTES];
    rdisp_xf room2_xf;
    float f[16];
    test_rd_xf(&room2_xf, 1, 0.6 + 0.4, -40 + 3.0, 5 - 1.5, 120 + 2.0);
    test_rd_floats(&room2_xf, f);
    memcpy(room2_block, f, 64);
    *(unsigned char **)(test_rft_vc(test_rft_room2) + RDISP_VC_BLOCK) = room2_block;
    pslots[2].walk_room = test_rft_room2;
    test_rft_step(60, 1);
    assert(rfoot_place_across == 1 && rfoot_items[2].place_ok &&
           rfoot_items[2].place_room == test_rft_room2 && !rfoot_place_other_room);
    { /* the place it followed: the player's pose composed into the zone by room2, out of it by the figure's room */
        rdisp_xf p, z, inv, q;
        float place[16], there[16];
        memcpy(place, test_rft_fpc[2] + RFOOT_FPC_POSE, 64);
        rdisp_xf_from(place, &p);
        rdisp_compose(&p, &room2_xf, &z);
        assert(rdisp_inverse(&test_rft_room_xf, &inv));
        rdisp_compose(&z, &inv, &q);
        memcpy(there, place, 64);
        rdisp_xf_to(&q, there);
        assert(fabs(rfoot_items[2].place[0] - there[0]) < 1e-4 &&
               fabs(rfoot_items[2].place[1] - there[2]) < 1e-4 &&
               fabs(rfoot_items[2].place[2] - atan2((double)there[12], (double)there[14])) < 1e-4);
        assert(fabs(rfoot_items[2].place[0] - place[0]) + fabs(rfoot_items[2].place[1] - place[2]) +
                       fabs(rfoot_items[2].place[2] - atan2((double)place[12], (double)place[14])) >
               0.3);
    } /* not the place as it stands in its own room */
    test_rft_step(61, 2);
    assert(rfoot_place_across == 2 && rfoot_items[2].place_motion); /* consecutive: its motion followed */
    /* the same transform in both rooms: the same place as one room */
    *(unsigned char **)(test_rft_vc(test_rft_room2) + RDISP_VC_BLOCK) = test_rft_room_block;
    test_rft_step(62, 3);
    {
        float place[16];
        memcpy(place, test_rft_fpc[2] + RFOOT_FPC_POSE, 64);
        assert(fabs(rfoot_items[2].place[0] - place[0]) < 1e-4 &&
               fabs(rfoot_items[2].place[1] - place[2]) < 1e-4);
    }
    test_rft_follow_on = 0;
    memcpy(pslots, saved, sizeof(saved));
    char text[1600];
    assert(rfoot_status(text, sizeof(text)) && strstr(text, " across=3"));
    printf("render foot follow across rooms: the player's place through both rooms' published transforms, its motion consecutive; tests PASS\n");
}
/* The jump ('follow'): slot 2's player in the air is drawn as high above its floor as that player is above its own. */
static float test_rft_figure_drop; /* the figure's published height this much lower at the next step (#107) */
static void test_rft_jump_step(uint64_t tick, double n, double height, unsigned char ground, float speed) {
    stats.issued = tick;
    test_rd_world(n);
    test_rft_world(n);
    if (test_rft_figure_drop != 0) {
        float *figure = (float *)test_rft_pose[TRFT_A];
        figure[1] -= test_rft_figure_drop;
        test_rft_figure_drop = 0;
    }
    float *pose = (float *)(test_rft_fpc[2] + RFOOT_FPC_POSE);
    pose[1] = (float)(1.5 + height); /* the figure stands at 0, its player's eye at 1.5 */
    test_rft_fpc[2][RFOOT_FPC_GROUND] = ground;
    memcpy(test_rft_fpc[2] + RFOOT_FPC_VSPEED, &speed, 4);
    test_rft_slot10(0);
}
static int test_rft_lifted_at(double n, double s, double lift) {
    float saved[16];
    memcpy(saved, test_rft_seen_pose[TRFT_A], 64);
    const int at_place = (test_rft_seen_pose[TRFT_A][1] -= (float)lift, test_rft_followed_at(n, s, 1e-5));
    memcpy(test_rft_seen_pose[TRFT_A], saved, 64);
    return at_place && fabs((double)test_rft_seen_pose[TRFT_A][1] - lift) < 1e-5;
}
static const char *test_rft_last_row(void) {
    return test_rft_row((uint64_t)rfoot_row_seq - 1u);
}
static void test_rft_jump(int interpolate) {
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, interpolate ? RDISP_INTERPOLATE : RDISP_EXTRAPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_FOLLOW);
    static pslot_slot saved[PILOT_SLOTS + 1];
    memcpy(saved, pslots, sizeof(saved));
    memset(pslots, 0, sizeof(pslots));
    pslots[2].room = test_rft_room;
    test_rft_follow_on = 1;
    rfoot_floors = rfoot_airborne = rfoot_no_floor = rfoot_lift_wild = rfoot_lifted = 0;
    rfoot_lift_max = 0;
    memset(rfoot_floor_room, 0, sizeof(rfoot_floor_room));
    if (interpolate) {
        /* the step frame draws the step before: up with the first step in the air, down to the floor with the landing */
        /* (a render-only frame at 0.5 of the gap draws half a step before the last step: s = -0.5) */
        test_rft_jump_step(60, 1, 0, 1, 0);
        test_rft_jump_step(61, 2, 0, 0, 3.0f);
        test_rft_jump_step(62, 3, 0.3, 0, 2.5f);
        assert(test_rft_lifted_at(3, -1, 0));
        test_rft_jump_step(63, 4, 0.5, 0, 0.5f);
        assert(test_rft_lifted_at(4, -1, 0.3));
        test_rft_render(0.5);
        assert(test_rft_lifted_at(4, -0.5, 0.4));
        test_rft_jump_step(64, 5, 0, 1, -3.0f);
        assert(test_rft_lifted_at(5, -1, 0.5) && rfoot_items[2].lift == 0);
        test_rft_render(0.5);
        assert(test_rft_lifted_at(5, -0.5, 0.25));
        test_rft_jump_step(65, 6, 0, 1, 0);
        assert(test_rft_lifted_at(6, -1, 0));
        test_rft_follow_on = 0;
        memcpy(pslots, saved, sizeof(saved));
        return;
    }
    /* in the air before any step on the ground: no floor yet, drawn on its own floor */
    test_rft_jump_step(59, 0, 0.2, 0, 1.0f);
    assert(rfoot_no_floor == 1 && !rfoot_items[2].lift && test_rft_lifted_at(0, 0, 0));
    /* on the ground: its floor (the eye 1.5 m over the figure); the step it jumps from (still on the ground, rising fast) keeps it */
    test_rft_jump_step(60, 1, 0, 1, 0);
    assert(rfoot_floors == 1 && fabs(rfoot_floor[2] - 1.5) < 1e-6 && test_rft_lifted_at(1, 0, 0));
    assert(strstr(test_rft_last_row(), " j2=0:1"));
    test_rft_jump_step(61, 2, 0.1, 1, 3.0f);
    assert(rfoot_floors == 1 && test_rft_lifted_at(2, 0, 0));
    /* in the air: the lift over the floor at the step, along its change between the steps */
    test_rft_jump_step(62, 3, 0.3, 0, 2.5f);
    assert(rfoot_airborne == 2 && test_rft_lifted_at(3, 0, 0.3) && strstr(test_rft_last_row(), " j2=300:0"));
    test_rft_render(0.5);
    assert(test_rft_lifted_at(3, 0.5, 0.45) && test_rft_engine_blocks() && rfoot_check() &&
           strstr(test_rft_last_row(), " j2=450:0"));
    test_rft_jump_step(63, 4, 0.45, 0, 0.5f);
    test_rft_render(0.5);
    assert(test_rft_lifted_at(4, 0.5, 0.525));
    /* coming down: an extrapolation below the floor is not drawn */
    test_rft_jump_step(64, 5, 0.2, 0, -2.5f);
    test_rft_render(0.9);
    assert(test_rft_lifted_at(5, 0.9, 0) && !rfoot_drawn_lift[2]);
    /* landed (fast: the floor stays); then on the ground again */
    test_rft_jump_step(65, 6, 0, 1, -2.5f);
    assert(rfoot_floors == 1 && test_rft_lifted_at(6, 0, 0));
    test_rft_render(0.5);
    assert(test_rft_lifted_at(6, 0.5, 0));
    test_rft_jump_step(66, 7, 0, 1, 0);
    assert(rfoot_floors == 2);
    /* too high (more than RFOOT_LIFT_MAX over the floor): not drawn, counted */
    test_rft_jump_step(67, 8, RFOOT_LIFT_MAX + 1.0, 0, 1.0f);
    assert(rfoot_lift_wild == 1 && test_rft_lifted_at(8, 0, 0));
    /* the ground unknown (not a flag): no lift, no ground in the row */
    test_rft_jump_step(68, 9, 0.4, 7, 1.0f);
    assert(test_rft_lifted_at(9, 0, 0) && !strstr(test_rft_last_row(), " j2="));
    /* its player in another room: no follow, no lift (drawn as 'move') */
    *(unsigned char **)test_rft_vc(test_rft_room2) = NULL; /* a room that does not compose to the zone */
    pslots[2].walk_room = test_rft_room2;
    test_rft_jump_step(69, 10, 0.4, 0, 1.0f);
    assert(!rfoot_items[2].place_ok && !rfoot_items[2].lift);
    test_rft_render(0.5);
    assert(test_rft_drawn_at(TRFT_A, 10.5, 1e-5));
    pslots[2].walk_room = NULL;
    *(unsigned char **)test_rft_vc(test_rft_room2) = test_rd_objects[TRD_ZONE];
    /* 'move' never lifts */
    test_rft_reset(RFOOT_MOVE);
    test_rft_jump_step(70, 11, 0, 1, 0);
    test_rft_jump_step(71, 12, 0.4, 0, 1.0f);
    test_rft_render(0.5);
    assert(test_rft_drawn_at(TRFT_A, 12.5, 1e-5) && !rfoot_items[2].lift);
    test_rft_follow_on = 0;
    memcpy(pslots, saved, sizeof(saved));
    char text[1600];
    assert(rfoot_status(text, sizeof(text)) && strstr(text, " jump=2/5/1/1/5/525"));
}
/* #107: the figure's own height plays no part in its lift. At a step in the air the figure's published pose 0.9 m lower
 * (its render pose behind on a stair, a placement): the lift is still its player's height over its own floor; until
 * 28 Nov it was 0.45 + 0.9 m (drawn: under the old 3 m limit). */
static void test_rft_jump_low(void) {
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, RDISP_EXTRAPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_FOLLOW);
    static pslot_slot saved[PILOT_SLOTS + 1];
    memcpy(saved, pslots, sizeof(saved));
    memset(pslots, 0, sizeof(pslots));
    pslots[2].room = test_rft_room;
    test_rft_follow_on = 1;
    rfoot_floors = rfoot_airborne = rfoot_no_floor = rfoot_lift_wild = rfoot_lifted = 0;
    rfoot_lift_max = 0;
    memset(rfoot_floor_room, 0, sizeof(rfoot_floor_room));
    test_rft_jump_step(60, 1, 0, 1, 0);
    assert(rfoot_floors == 1 && fabs(rfoot_floor[2] - 1.5) < 1e-6);
    test_rft_jump_step(61, 2, 0.3, 0, 2.5f);
    assert(fabs(rfoot_items[2].lift - 0.3) < 1e-6);
    test_rft_figure_drop = 0.9f;
    test_rft_jump_step(62, 3, 0.45, 0, 0.5f);
    assert(fabs(rfoot_items[2].lift - 0.45) < 1e-6 && fabs(rfoot_items[2].lift_d - 0.15) < 1e-6 &&
           !rfoot_lift_wild);
    test_rft_render(0.5);
    assert(fabs(rfoot_drawn_lift[2] - 0.525) < 1e-5);
    /* on the ground on another level (a step up the stair, the figure where it was): the floor follows its player */
    test_rft_jump_step(63, 4, 0.25, 1, 0);
    assert(rfoot_floors == 2 && fabs(rfoot_floor[2] - 1.75) < 1e-6 && !rfoot_items[2].lift);
    test_rft_jump_step(64, 5, 0.55, 0, 2.0f);
    assert(fabs(rfoot_items[2].lift - 0.3) < 1e-6);
    test_rft_follow_on = 0;
    memcpy(pslots, saved, sizeof(saved));
    printf("render foot jump: the lift is the player's own height over its floor, the figure's published height plays no part; tests PASS\n");
}
/* 'cycle': observe, move, follow in turn by the tick (RFOOT_CYCLE_TICKS each), the walking camera on outside observe. */
static void test_rft_cycle(void) {
    test_rd_engine();
    test_rd_reset(RDISP_EXTRAPOLATE, RDISP_EXTRAPOLATE);
    test_rs_engine();
    test_rft_engine();
    test_rft_reset(RFOOT_CYCLE);
    stats.issued = 0;
    assert(rfoot_mode_now() == RFOOT_OBSERVE);
    stats.issued = RFOOT_CYCLE_TICKS;
    assert(rfoot_mode_now() == RFOOT_MOVE);
    stats.issued = 2 * RFOOT_CYCLE_TICKS + 5;
    assert(rfoot_mode_now() == RFOOT_FOLLOW);
    stats.issued = 3 * RFOOT_CYCLE_TICKS;
    assert(rfoot_mode_now() == RFOOT_OBSERVE);
    /* observe's turn: nothing drawn moved, the walking camera off */
    test_rft_step(10, 1);
    test_rft_step(11, 2);
    test_rft_render(0.5);
    assert(!rfoot_frames && !rdisp_walk_on && test_rft_seen[TRFT_A] == test_rft_pose[TRFT_A]);
    /* move's turn */
    test_rft_step(RFOOT_CYCLE_TICKS + 1, 3);
    test_rft_step(RFOOT_CYCLE_TICKS + 2, 4);
    test_rft_render(0.5);
    assert(rfoot_frames == 1 && rdisp_walk_on && test_rft_drawn_at(TRFT_A, 4.5, 1e-5) &&
           test_rft_engine_blocks());
    stats.issued = 0;
}
static void test_rft_arm(void) {
    int saved_pins = rfoot_pins_checked, saved_rdisp = rdisp_pins_checked, camera = rdisp_camera_mode,
        motion = rdisp_motion_mode;
    rfoot_armed = 0;
    rfoot_active = 0;
    rfoot_mode = RFOOT_OFF;
    rfoot_rows_on = 0;
    assert(rfoot_mode_of("move", 4) == RFOOT_MOVE && rfoot_mode_of("observe", 7) == RFOOT_OBSERVE &&
           !rfoot_mode_of("true", 4));
    assert(rfoot_mode_of("follow", 6) == RFOOT_FOLLOW && rfoot_mode_of("cycle", 5) == RFOOT_CYCLE &&
           !strcmp(rfoot_mode_name(RFOOT_CYCLE), "cycle"));
    assert(!rfoot_rows_arm(0) && !rfoot_figure(2, 5)); /* rows and names need the arm */
    rdisp_camera_mode = RDISP_OFF;
    assert(!rfoot_arm(RFOOT_MOVE, 0) && !strcmp(rfoot_stage, "refused"));
    rdisp_camera_mode = camera;
    rdisp_motion_mode = RDISP_OFF;
    assert(!rfoot_arm(RFOOT_MOVE, 0));
    rfoot_pins_checked = 1;
    rdisp_pins_checked = 1;
    assert(rfoot_arm(RFOOT_OBSERVE, 0) && rfoot_pending && !rfoot_active && !rdisp_walk_on);
    rdisp_camera_mode = rdisp_motion_mode = RDISP_EXTRAPOLATE;
    assert(rfoot_arm(RFOOT_MOVE, 0) && rdisp_walk_on && rfoot_rows_arm(0) && !rfoot_figure(0, 5) &&
           !rfoot_figure(PILOT_SLOTS + 1, 5) && rfoot_figure(4, 77));
    assert(rfoot_check() && rfoot_active && !strcmp(rfoot_stage, "armed") && rfoot_arm(RFOOT_MOVE, 1) &&
           !rfoot_arm(RFOOT_OBSERVE, 1) && rfoot_rows_arm(1));
    rfoot_restore();
    assert(!rfoot_active && rfoot_restored && !strcmp(rfoot_stage, "stopped") && !rdisp_walk_on);
    rfoot_pins_checked = -1;
    assert(!rfoot_arm(RFOOT_MOVE, 0));
    rfoot_pins_checked = 0;
    assert(rfoot_arm(RFOOT_MOVE, 0));
    {
        unsigned char *prior = image;
        image = NULL;
        assert(!rfoot_check() && !strcmp(rfoot_why, "pins"));
        image = prior;
    }
    rfoot_pins_checked = saved_pins;
    rdisp_pins_checked = saved_rdisp;
    rdisp_camera_mode = camera;
    rdisp_motion_mode = motion;
    rfoot_armed = 0;
    rfoot_active = 0;
    rfoot_mode = RFOOT_OFF;
    rfoot_stage = "off";
    rfoot_why = "-";
    rfoot_failures = 0;
    rfoot_rows_on = 0;
    rfoot_ids[4] = 0;
}
static void test_render_foot(void) {
    unsigned saved_hz = gate_tick_hz, saved_fps = rf_fps, saved_capture = pstk_capture_slot;
    int saved_mode = render_rng_mode, saved_pfslot = pfslot_armed;
    uint64_t saved_issued = stats.issued;
    unsigned char *saved_registry = *(unsigned char **)(X4P(RSHOT_REGISTRY)), *saved_p1 = pslot_p1;
    unsigned saved_count = pilot_slot_count;
    pilot_slot saved_slots[PILOT_SLOTS];
    memcpy(saved_slots, pilot_slots, sizeof(saved_slots));
    gate_tick_hz = 30;
    rf_fps = 60;
    stats.active = 1;
    render_rng_mode = RENDER_RNG_SPLIT;
    rf_ready_flag = 1;
    rdisp_is_a_override = test_rd_is_a;
    pstk_capture_slot = 1;
    test_rft_arm();
    test_rft_observe();
    test_rft_move(0);
    test_rft_move(1);
    test_rft_follow();
    test_rft_follow_across();
    test_rft_jump(0);
    test_rft_jump(1);
    test_rft_jump_low();
    test_rft_cycle();
    test_rft_walk();
    /* Status. */
    char text[1600];
    assert(rfoot_status(text, sizeof(text)) && strstr(text, "mode=observe armed=1 active=1 ") &&
           strstr(text, " failures=0 restored=1 ") && strlen(text) < 900);
    assert(!rfoot_status(text, 64));
    rfoot_armed = 0;
    rfoot_active = 0;
    rfoot_mode = RFOOT_OFF;
    rfoot_stage = "off";
    rfoot_why = "-";
    rfoot_failures = 0;
    rfoot_rows_on = 0;
    rdisp_walk_on = 0;
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        rfoot_ids[k] = 0;
    }
    memset(pfslots, 0, sizeof(pfslots));
    pfslot_armed = saved_pfslot;
    memcpy(pilot_slots, saved_slots, sizeof(saved_slots));
    pilot_slot_count = saved_count;
    pslot_p1 = saved_p1;
    pstk_capture_slot = saved_capture;
    test_rd_reset(RDISP_OFF, RDISP_OFF);
    rdisp_armed = 0;
    rdisp_active = 0;
    rdisp_stage = "off";
    rdisp_is_a_override = NULL;
    rf_ready_flag = 0;
    rf_gap_first = rf_interval = rf_estimate = rf_frame_start = 0;
    *(unsigned char **)(X4P(RDISP_UNIVERSE)) = NULL;
    *(uint32_t *)(X4P(RDISP_VIEW_INDEX)) = 0;
    *(unsigned char **)(X4P(RSHOT_REGISTRY)) = saved_registry;
    *(unsigned char **)(X4P(RFOOT_ASSETS)) = NULL;
    for (unsigned t = 3; t <= 4; t++) {
        *(uint64_t *)(X4P(RFOOT_ASSET_COUNTS) + 8u * t) = 0;
    }
    gate_tick_hz = saved_hz;
    rf_fps = saved_fps;
    render_rng_mode = saved_mode;
    stats.issued = saved_issued;
    stats.active = 0;
    render_rng_calls = render_rng_steps = render_rng_unknown = render_rng_ids = 0;
    render_rng_frame = UINT64_MAX;
    rf_slot10_r_us = rf_slot10_step_us = rf_slot10_r_calls = 0;
    puts("render foot: the other players' figures sampled live in their rooms and drawn at the world's display time in slot 10, "
         "put back by compare-and-swap (extrapolate, interpolate, own figure left alone, stale, gone, snap, re-parented, not an NPC, "
         "foreign fails closed, exception unwind, nesting), the walking camera (entries from the room up follow the walk, entry 1 "
         "and the eye kept; snap, room change, seated, observe), the per-frame rows (camera in its zone, figures' drawn and zone "
         "places, players' places, animation controls through the asset tables), the jump (the floor on the ground, the lift in the "
         "air along its change, no floor yet, too high, the ground unknown, another room, move, interpolated landing), arming, status PASS");
}
static void test_render_foot_native_image(const char *path) {
    unsigned char *prior = image;
    int saved = rfoot_pins_checked;
    image = test_pmath_map(path);
    rfoot_pins_checked = 0;
    assert(rfoot_pins());
    /* The NPC's body at +0x4e0 (the draw entry's lea), BodyClass::Move: the state at +0xc0, its map at +0xe0 (root at +8, the key
     * at +0x20, left +8 / right +0x10, the handle at +0x68 under key 1), the default handle, the motion handle at +0x190. */
    assert(!memcmp(X4P(0x6bee87), "\x4d\x8d\xb7\xe0\x04\x00\x00", 7));
    assert(!memcmp(X4P(0x380e44), "\x4c\x8b\x81\xc0\x00\x00\x00", 7) &&
           !memcmp(X4P(0x380e54), "\x49\x8d\x88\xe0\x00\x00\x00", 7));
    assert(!memcmp(X4P(0x380e5e), "\x48\x8b\x41\x08", 4) && !memcmp(X4P(0x380e67), "\x83\x78\x20\x01", 4) &&
           !memcmp(X4P(0x380e70), "\x48\x8b\x40\x08", 4));
    assert(!memcmp(X4P(0x380e76), "\x48\x8b\x40\x10", 4) && !memcmp(X4P(0x380e8a), "\x48\x8b\x7f\x68", 4));
    {
        int32_t d;
        memcpy(&d, X4P(0x380e93), 4);
        assert(X4REL(0x380e97u, d) == RFOOT_DEFAULT_HANDLE);
    }
    assert(!memcmp(X4P(0x38118b), "\x4d\x8b\x80\x90\x01\x00\x00", 7));
    /* GetAssetIntern: the type 1..15 (byte 4), the count per type, the table [manager + (0xad68 + type) * 0x18], entries of 0x58. */
    {
        int32_t d;
        memcpy(&d, X4P(0x14babde), 4);
        assert(X4REL(0x14babe2u, d) == RFOOT_ASSET_COUNTS);
    }
    assert(!memcmp(X4P(0x14babf1), "\x48\x05\x68\xad\x00\x00", 6) &&
           !memcmp(X4P(0x14babfb), "\x48\x6b\xf2\x58", 4));
    {
        int32_t d;
        memcpy(&d, X4P(0x12a5444), 4);
        assert(X4REL(0x12a5448u, d) == RFOOT_ASSETS);
    }
    /* The control lookup: [[instance+0x110]+0x228], the array at +8, the count at +0x10, a control's motion data +0xa8 (the motion
     * asset's +0xc0), its elapsed +0x44. */
    assert(!memcmp(X4P(0x12a5472), "\x48\x8b\x98\xc0\x00\x00\x00", 7) &&
           !memcmp(X4P(0x12a5495), "\x48\x8b\x87\x10\x01\x00\x00", 7));
    assert(!memcmp(X4P(0x12a549c), "\x4c\x8b\x98\x28\x02\x00\x00", 7) &&
           !memcmp(X4P(0x12a54a3), "\x45\x8b\x4b\x10", 4) && !memcmp(X4P(0x12a54b2), "\x4d\x8b\x5b\x08", 4));
    assert(!memcmp(X4P(0x12a5504), "\x49\x39\x98\xa8\x00\x00\x00", 7) &&
           !memcmp(X4P(0x12a5539), "\xf3\x41\x0f\x10\x70\x44", 6));
    /* The FPC's pose from +0x20 (d81ec0, not seated); its update's ground flag +0x220 (the controller's ground state at
     * [[+0x270]]+8 +0x54 not 3) and vertical speed +0x94. */
    assert(!memcmp(X4P(0xd820d1), "\x0f\x10\x47\x20", 4));
    assert(!memcmp(X4P(0xd80c62), "\x8b\x48\x54\x83\xf9\x03", 6) &&
           !memcmp(X4P(0xd80c76), "\x0f\x95\xc0\x88\x86\x20\x02\x00\x00", 9));
    assert(!memcmp(X4P(0xd811c9), "\xf3\x0f\x11\x9e\x94\x00\x00\x00", 8));
    X4P(0x6bee8a)[0] ^= 1;
    rfoot_pins_checked = 0;
    assert(!rfoot_pins());
    X4P(0x6bee8a)[0] ^= 1;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    rfoot_pins_checked = saved;
    puts("render foot on X4.exe: the NPC's body, BodyClass::Move's state reads, GetAssetIntern's tables and the control lookup pinned "
         "with the layouts the walk trace replicates, the FPC's ground flag and vertical speed");
}
