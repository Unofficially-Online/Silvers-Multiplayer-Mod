/* A client records its own steering choice. Peers replay the selected axis
 * identically with either local preference. All input and settings are synthetic. */
static unsigned test_pstk_replay_range(unsigned char *map, unsigned char *input, const pstk_event *x,
                                       unsigned char adaptive, test_pstk_call *out) {
    unsigned char keep[3];
    memcpy(keep, input + 0x9129, 3);
    memset(input + 0x9129, adaptive, 3);
    test_pstk_call_count = 0;
    pstk_replay_walk(map + 0x40 * PSTK_RANGE, x->kind, (int)x->id, x->value);
    assert(test_pstk_call_count <= 4);
    memcpy(out, test_pstk_calls, sizeof(*out) * test_pstk_call_count);
    memcpy(input + 0x9129, keep, 3);
    return test_pstk_call_count;
}
static int test_pstk_same_call(const test_pstk_call *a, const test_pstk_call *b) {
    return a->what == b->what && a->id == b->id && a->value == b->value && a->flight == b->flight &&
           a->object == b->object;
}

static void test_pstk_preferences(unsigned char *region, unsigned char *input, uint64_t fp) {
    for (unsigned o = 0x9129; o <= 0x912b; o++) {
        input[o] ^= 1;
        assert(pstk_settings_using(region) == fp);
        input[o] ^= 1;
    }
}
static void test_pstk_preferences_in_menu(unsigned char *region, unsigned char *input, uint64_t fp) {
    const LONG64 back = pstk_held_back;
    unsigned char keep[2];
    memcpy(keep, input + 0x9129, 2);
    input[0x9129] ^= 1;
    input[0x912a] ^= 1;
    pstk_settings_after_ui();
    pstk_settings_hold(region);
    assert(input[0x9129] == (keep[0] ^ 1) && input[0x912a] == (keep[1] ^ 1) && pstk_held_back == back &&
           pstk_settings_using(region) == fp);
    memcpy(input + 0x9129, keep, 2);
}
static void test_pstk_adaptive_replay(unsigned char *map, unsigned char *input, unsigned char *region,
                                      unsigned char *player) {
    test_pnat_insert(map + 0x40 * PSTK_RANGE, 1, (void *)test_pstk_range);
    test_pnat_insert(map + 0x40 * PSTK_RANGE, 3, (void *)test_pstk_range);
    for (unsigned a = 0; a < 2; a++) {
        input[0x9129] = (unsigned char)a;
        region[0x2f4b787] = 0;
        if (player) {
            player[0x6ab0] = 0;
        }
        memset(&pstk_build, 0, sizeof(pstk_build));
        memset(pstk_axis_drives, 0, sizeof(pstk_axis_drives));
        pnat_dispatch_range(map, 0x15, 0.5f);
        assert(pstk_build.count == 1 && pstk_build.events[0].kind == PSTK_RANGE &&
               pstk_build.events[0].id == (a ? 3u : 1u) &&
               pstk_build.events[0].value == test_pstk_bits(0.5f));
        unsigned char wire[PSTK_BYTES_MAX];
        pstk_record back;
        const unsigned n = pstk_encode(&pstk_build, wire);
        assert(pstk_decode(wire, n, &back) && back.count == 1 &&
               back.events[0].id == pstk_build.events[0].id);
        test_pstk_call off[4], on[4];
        assert(test_pstk_replay_range(map, input, &back.events[0], 0, off) == 1 &&
               test_pstk_replay_range(map, input, &back.events[0], 1, on) == 1);
        assert(off[0].what == 'g' && off[0].id == (a ? 3 : 1) && off[0].value == 0.5f &&
               test_pstk_same_call(&off[0], &on[0]));
    }
    input[0x9129] = 0;
    memset(&pstk_build, 0, sizeof(pstk_build));
    memset(pstk_axis_drives, 0, sizeof(pstk_axis_drives));
    test_pstk_call_count = 0;
}

/* Slot k uses its recorded axis even when the local and remote switches differ. */
static void test_pstk_adaptive_slot(unsigned char *map, unsigned char *input, unsigned k, unsigned at) {
    {
        test_pstk_call off[4], on[4];
        assert(test_pstk_replay_range(map, input, &pstk_build.events[0], 0, off) == 1 &&
               test_pstk_replay_range(map, input, &pstk_build.events[0], 1, on) == 1 && off[0].id == 1 &&
               off[0].value == 0.5f && test_pstk_same_call(&off[0], &on[0]));
    }
    input[0x9129] = 0;
    memset(&pstk_build, 0, sizeof(pstk_build));
    memset(pstk_axis_drives, 0, sizeof(pstk_axis_drives)); /* this player's off */
    pnat_dispatch_range(map, 0x15, 0.5f);
    assert(pstk_build.count == 1 && pstk_build.events[0].id == 1); /* toggle 0: primary yaw */
    pslots[k].store[at] = 0;
    memset(&pstk_build, 0, sizeof(pstk_build));
    memset(pstk_axis_drives, 0, sizeof(pstk_axis_drives));
    input[0x9129] = 1;
    pnat_dispatch_range(map, 0x15, 0.5f);
    assert(pstk_build.count == 1 && pstk_build.events[0].id == 3); /* on, mode 0: roll */
    {
        test_pstk_call off[4], on[4];
        assert(test_pstk_replay_range(map, input, &pstk_build.events[0], 0, off) == 1 &&
               test_pstk_replay_range(map, input, &pstk_build.events[0], 1, on) == 1 && off[0].id == 3 &&
               test_pstk_same_call(&off[0], &on[0]));
    }
    pslots[k].store[at] = 1;
    input[0x9129] = 1;
    memset(&pstk_build, 0, sizeof(pstk_build));
    memset(pstk_axis_drives, 0, sizeof(pstk_axis_drives));
}
