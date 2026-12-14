/* The suit's bomb launcher of every player by its record (players/slots/pilot_bomb.h): synthetic owned memory, slots 1, 3 and 8;
 * the record's camera pick (players/input/pilot_stock.h PSTK_FLAG_PICK); the pins and both vtable slots against the image. */
static unsigned char test_pbomb_seen_bytes[4], *test_pbomb_seen_player, *test_pbomb_seen_component;
static float test_pbomb_seen_distance;
static unsigned test_pbomb_seen_scope, test_pbomb_calls;
static void *test_pbomb_seen_launcher;
static _Alignas(16) unsigned char test_pbomb_launchers[4][0x400], test_pbomb_players[PILOT_SLOTS + 1][0x7000],
        test_pbomb_universe[0x300], test_pbomb_components[2][0x40];
static int test_pbomb_leave_ok = 1;
static void test_pbomb_original(void *launcher, void *a2, void *a3, void *a4) {
    (void)a2;
    (void)a3;
    (void)a4;
    ++test_pbomb_calls;
    test_pbomb_seen_launcher = launcher;
    pbomb_bytes(test_pbomb_seen_bytes);
    test_pbomb_seen_player = pbomb_singleton();
    test_pbomb_seen_scope = pstk_scope_slot;
    test_pbomb_seen_component = NULL;
    test_pbomb_seen_distance = 0.0f;
    if (test_pbomb_seen_player) {
        memcpy(&test_pbomb_seen_distance, test_pbomb_seen_player + PBOMB_PICK + PBOMB_PICK_DISTANCE, 4);
        memcpy(&test_pbomb_seen_component, test_pbomb_seen_player + PBOMB_PICK + PBOMB_PICK_COMPONENT, 8);
    }
}
static unsigned test_pbomb_slot(unsigned char *l) {
    return l == test_pbomb_launchers[0]   ? 1u
           : l == test_pbomb_launchers[1] ? 3u
           : l == test_pbomb_launchers[2] ? 8u
                                          : 0u;
}
static unsigned char *test_pbomb_find(uint64_t pick) {
    return pick == 0x5101u ? test_pbomb_components[0] : pick == 0x5108u ? test_pbomb_components[1] : NULL;
}
static void test_pbomb_set_singleton(unsigned k) {
    unsigned char *p = test_pbomb_players[k];
    memcpy(test_pbomb_universe + PBOMB_PLAYER, &p, 8);
}
static int test_pbomb_enter(unsigned k) {
    test_pbomb_set_singleton(k);
    pstk_scope_slot = k;
    return 1;
}
static int test_pbomb_leave(unsigned k) {
    (void)k;
    test_pbomb_set_singleton(1);
    pstk_scope_slot = 0;
    return test_pbomb_leave_ok;
}
static uint64_t test_pbomb_portable(uint64_t runtime) {
    return runtime == 0x77u ? 0x5101u : 0u;
}
/* The scripted pick's world: the target at (100, 0, 50) of the zone, the player at (100, 0, 10); the zone is the player's. */
static unsigned char test_pbomb_zone[0x40], test_pbomb_target[0x40];
static unsigned char *test_pbomb_target_of(unsigned char *player) {
    (void)player;
    return test_pbomb_target;
}
static unsigned char *test_pbomb_zone_of(unsigned char *player) {
    (void)player;
    return test_pbomb_zone;
}
static void test_pbomb_transform(void *from, float *t, void *to, uint64_t flags) {
    (void)flags;
    assert(to == test_pbomb_zone);
    t[0] = 100.0f;
    t[1] = 0.0f;
    t[2] = from == (void *)test_pbomb_target ? 50.0f : 10.0f;
}
static void test_pbomb_slot_state(unsigned k, uint64_t tick, int fire, int fire2, uint64_t pick,
                                  float distance) {
    pstk_fire_tick[k - 1] = tick;
    pstk_fire_on[k - 1] = (unsigned char)fire;
    pstk_fire2_on[k - 1] = (unsigned char)fire2;
    pstk_pick_state *p = &pstk_picks[k - 1];
    memset(p, 0, sizeof(*p));
    p->tick = tick;
    p->pick = pick;
    p->distance = distance;
    for (unsigned i = 0; i < 4; i++) {
        p->point[i] = (float)(10 * k + i);
        p->vector[i] = (float)i - 1.5f;
    }
}
static void test_pbomb_call(unsigned launcher) {
    test_pbomb_calls = 0;
    test_pbomb_seen_player = NULL;
    memset(test_pbomb_seen_bytes, 0xee, 4);
    pbomb_move(test_pbomb_launchers[launcher], (void *)1, (void *)2, (void *)3);
}
static void test_pbomb_record(void) {
    pstk_record r, back;
    unsigned char bytes[PSTK_BYTES_MAX + PSTK_PICK];
    memset(&r, 0, sizeof(r));
    r.flags = PSTK_FLAG_FIRE | PSTK_FLAG_PICK;
    r.capture16 = 0x1234;
    r.count = 2;
    r.events[0].kind = PSTK_STATE;
    r.events[0].id = 0x11;
    r.events[0].value = 1;
    r.events[1].kind = PSTK_STATE;
    r.events[1].id = 0x11;
    r.events[1].value = 0;
    r.pick = 0x5101u;
    for (unsigned i = 0; i < 4; i++) {
        r.pick_point[i] = 100.0f + (float)i;
        r.pick_vector[i] = -(float)i;
    }
    r.pick_distance = 12.5f;
    unsigned n = pstk_encode(&r, bytes);
    assert(n == PSTK_HEAD + 2 * PSTK_EVENT + PSTK_PICK && bytes[0] == PSTK_VERSION && PSTK_VERSION == 5u &&
           PSTK_PICK_EVENTS_MAX == 23u);
    assert(pstk_decode(bytes, n, &back) && back.flags == r.flags && back.pick == 0x5101u &&
           back.pick_distance == 12.5f && !memcmp(back.pick_point, r.pick_point, 16) &&
           !memcmp(back.pick_vector, r.pick_vector, 16) && back.count == 2);
    assert(!pstk_decode(bytes, n - 1, &back) &&
           !pstk_decode(bytes, n - PSTK_PICK, &back)); /* the length goes with the flag */
    /* refused: a pick without the trigger, without a component, with a negative or a non-finite distance; an old kit */
    {
        pstk_record q = r;
        q.flags = PSTK_FLAG_PICK;
        n = pstk_encode(&q, bytes);
        assert(!pstk_decode(bytes, n, &back));
    }
    {
        pstk_record q = r;
        q.pick = 0;
        n = pstk_encode(&q, bytes);
        assert(!pstk_decode(bytes, n, &back));
    }
    {
        pstk_record q = r;
        q.pick_distance = -0.5f;
        n = pstk_encode(&q, bytes);
        assert(!pstk_decode(bytes, n, &back));
    }
    {
        pstk_record q = r;
        q.pick_vector[2] = INFINITY;
        n = pstk_encode(&q, bytes);
        assert(!pstk_decode(bytes, n, &back));
    }
    {
        n = pstk_encode(&r, bytes);
        bytes[0] = 4;
        assert(!pstk_decode(bytes, n, &back));
    }
    /* a pick leaves room in the blob: at most 23 events go with it */
    {
        pstk_record q = r;
        q.count = PSTK_PICK_EVENTS_MAX + 1u;
        for (unsigned i = 0; i < q.count; i++) {
            q.events[i] = r.events[i & 1];
        }
        n = pstk_encode(&q, bytes);
        assert(n > PSTK_BYTES_MAX && !pstk_decode(bytes, n, &back));
        q.count = PSTK_PICK_EVENTS_MAX;
        n = pstk_encode(&q, bytes);
        assert(n <= PSTK_BYTES_MAX && pstk_decode(bytes, n, &back));
    }
    /* without a pick: as before */
    {
        pstk_record q = r;
        q.flags = PSTK_FLAG_FIRE;
        n = pstk_encode(&q, bytes);
        assert(n == PSTK_HEAD + 2 * PSTK_EVENT && pstk_decode(bytes, n, &back) && !back.pick);
    }
    /* the replayed state of a slot */
    {
        pstk_pick_state kept[PILOT_SLOTS];
        memcpy(kept, pstk_picks, sizeof(kept));
        pstk_pick_replay(3, 77, &r);
        assert(pstk_picks[2].tick == 77 && pstk_picks[2].pick == 0x5101u && pstk_picks[2].distance == 12.5f);
        pstk_pick_replay(3, 78, NULL);
        assert(pstk_picks[2].tick == 78 && !pstk_picks[2].pick);
        memcpy(pstk_picks, kept, sizeof(kept));
    }
}
static void test_pbomb_slots(void) {
    const pbomb_move_fn original_was = pbomb_original;
    const DWORD ui_was = ui_thread;
    unsigned char *const base_was = pnat_base;
    const uint64_t issued_was = stats.issued;
    const unsigned scope_was = pstk_scope_slot;
    const int installed_was = pbomb_installed;
    unsigned char universe_was[8], bytes_was[4];
    pslot_slot pslots_was[PILOT_SLOTS + 1];
    pstk_pick_state picks_was[PILOT_SLOTS];
    uint64_t fire_tick_was[PILOT_SLOTS];
    unsigned char fire_was[PILOT_SLOTS], fire2_was[PILOT_SLOTS];
    memcpy(universe_was, X4P(PBOMB_UNIVERSE), 8);
    pbomb_bytes(bytes_was);
    memcpy(pslots_was, pslots, sizeof(pslots_was));
    memcpy(picks_was, pstk_picks, sizeof(picks_was));
    memcpy(fire_tick_was, pstk_fire_tick, sizeof(fire_tick_was));
    memcpy(fire_was, pstk_fire_on, sizeof(fire_was));
    memcpy(fire2_was, pstk_fire2_on, sizeof(fire2_was));
    pnat_base = image;
    pbomb_original = test_pbomb_original;
    pbomb_slot_test = test_pbomb_slot;
    pbomb_find_test = test_pbomb_find;
    pbomb_thread_any = 1;
    pbomb_live_any = 1;
    pbomb_enter_test = test_pbomb_enter;
    pbomb_leave_test = test_pbomb_leave;
    pbomb_portable_test = test_pbomb_portable;
    pstk_scope_slot = 0;
    {
        unsigned char *u = test_pbomb_universe;
        memcpy(X4P(PBOMB_UNIVERSE), &u, 8);
    }
    test_pbomb_set_singleton(1);
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        memset(test_pbomb_players[k], 0, sizeof(test_pbomb_players[k]));
        memset(test_pbomb_players[k] + PBOMB_PICK, 0x50 + (int)k, PBOMB_PICK_BYTES);
        if (k >= 2) {
            pslots[k].player = test_pbomb_players[k];
        }
    }
    {
        const unsigned char held[4] = {0xa1, 0, 0xa3, 0};
        pbomb_set_bytes(held);
    } /* what the bytes held before: back after each call */
    const unsigned char held[4] = {0xa1, 0, 0xa3, 0};
    pbomb_moves = pbomb_elsewhere = pbomb_other = pbomb_idle = pbomb_refused = pbomb_pick_lost =
            pbomb_leave_fails = pbomb_captured = pbomb_capture_none = pbomb_capture_unportable = 0;
    memset((void *)pbomb_capture_from, 0, sizeof(pbomb_capture_from));
    pbomb_capture_script = 0;
    memset((void *)pbomb_slots, 0, sizeof(pbomb_slots));
    memset((void *)pbomb_shots, 0, sizeof(pbomb_shots));
    memset((void *)pbomb_detonations, 0, sizeof(pbomb_detonations));
    memset((void *)pbomb_picks, 0, sizeof(pbomb_picks));
    memset((void *)pbomb_classes, 0, sizeof(pbomb_classes));
    const uint64_t T = 900;
    stats.issued = T;
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        test_pbomb_slot_state(k, T, 0, 0, 0, -1.0f);
    }
    unsigned char block[PBOMB_PICK_BYTES];
    /* Slot 3 holds the trigger with a pick: inside its scope, P_3 X4's player, its pick and its trigger; all back after. */
    test_pbomb_slot_state(3, T, 1, 0, 0x5101u, 12.5f);
    memcpy(block, test_pbomb_players[3] + PBOMB_PICK, sizeof(block));
    test_pbomb_call(1);
    assert(test_pbomb_calls == 1 && test_pbomb_seen_launcher == test_pbomb_launchers[1] &&
           test_pbomb_seen_player == test_pbomb_players[3] && test_pbomb_seen_scope == 3 &&
           test_pbomb_seen_bytes[0] == 1 && !test_pbomb_seen_bytes[1] && !test_pbomb_seen_bytes[2] &&
           !test_pbomb_seen_bytes[3] && test_pbomb_seen_distance == 12.5f &&
           test_pbomb_seen_component == test_pbomb_components[0]);
    {
        unsigned char now[4];
        pbomb_bytes(now);
        assert(!memcmp(now, held, 4));
    }
    assert(!memcmp(test_pbomb_players[3] + PBOMB_PICK, block, sizeof(block)) && !pstk_scope_slot &&
           pbomb_singleton() == test_pbomb_players[1]);
    assert(pbomb_slots[3] == 1 && pbomb_shots[3] == 1 && pbomb_picks[3] == 1 && !pbomb_detonations[3]);
    /* Slot 8 holds the secondary trigger, no pick: its bombs detonate (the secondary keys' byte), no pick written. */
    test_pbomb_slot_state(8, T, 0, 1, 0, -1.0f);
    test_pbomb_call(2);
    assert(test_pbomb_seen_player == test_pbomb_players[8] && test_pbomb_seen_scope == 8 &&
           !test_pbomb_seen_bytes[0] && test_pbomb_seen_bytes[2] == 1 && test_pbomb_seen_distance == -1.0f &&
           !test_pbomb_seen_component && pbomb_detonations[8] == 1 && !pbomb_shots[8] && !pbomb_picks[8]);
    /* A pick whose component is gone here: none written, counted. */
    test_pbomb_slot_state(8, T, 1, 0, 0x9999u, 3.0f);
    test_pbomb_call(2);
    assert(test_pbomb_seen_bytes[0] == 1 && test_pbomb_seen_distance == -1.0f && !test_pbomb_seen_component &&
           pbomb_pick_lost == 1);
    /* Slot 1: X4's own player, no scope; its pick (the local camera's on this client) replaced for the call and put back. */
    test_pbomb_slot_state(1, T, 1, 0, 0x5108u, 4.0f);
    memcpy(block, test_pbomb_players[1] + PBOMB_PICK, sizeof(block));
    test_pbomb_call(0);
    assert(test_pbomb_seen_player == test_pbomb_players[1] && !test_pbomb_seen_scope &&
           test_pbomb_seen_bytes[0] == 1 && test_pbomb_seen_component == test_pbomb_components[1] &&
           test_pbomb_seen_distance == 4.0f &&
           !memcmp(test_pbomb_players[1] + PBOMB_PICK, block, sizeof(block)) && pbomb_shots[1] == 1);
    /* A trigger of an earlier tick is no trigger now. */
    test_pbomb_slot_state(3, T - 1, 1, 1, 0x5101u, 12.5f);
    test_pbomb_call(1);
    assert(!test_pbomb_seen_bytes[0] && !test_pbomb_seen_bytes[2] && test_pbomb_seen_distance == -1.0f &&
           pbomb_shots[3] == 1);
    test_pbomb_slot_state(3, T, 1, 0, 0x5101u, 12.5f);
    /* No slot's launcher (an NPC's): X4's Move with the bytes as they are. */
    test_pbomb_call(3);
    assert(test_pbomb_calls == 1 && !memcmp(test_pbomb_seen_bytes, held, 4) && pbomb_other == 1);
    /* Another scope open: slot 3 cannot enter its own; X4's Move with the bytes 0, counted. */
    pstk_scope_slot = 5;
    test_pbomb_call(1);
    pstk_scope_slot = 0;
    assert(test_pbomb_calls == 1 && !test_pbomb_seen_bytes[0] && !test_pbomb_seen_bytes[2] &&
           pbomb_refused == 1);
    {
        unsigned char now[4];
        pbomb_bytes(now);
        assert(!memcmp(now, held, 4));
    }
    /* Off the frame thread: X4's Move as it is. */
    pbomb_thread_any = 0;
    ui_thread = GetCurrentThreadId() + 1u;
    test_pbomb_call(1);
    ui_thread = ui_was;
    pbomb_thread_any = 1;
    assert(test_pbomb_calls == 1 && !memcmp(test_pbomb_seen_bytes, held, 4) && pbomb_elsewhere == 1);
    /* Outside the live pilot window (the session's end): X4's Move with the bytes 0, no scope, counted. */
    {
        const LONG live_was = pnat_live;
        const uint64_t start_was = pilot_start, stop_was = pilot_stop;
        pbomb_live_any = 0;
        InterlockedExchange(&pnat_live, 1);
        pilot_start = 40;
        pilot_stop = T;
        test_pbomb_call(1); /* the window's last tick */
        assert(test_pbomb_calls == 1 && !test_pbomb_seen_bytes[0] && !test_pbomb_seen_scope &&
               pbomb_idle == 1);
        InterlockedExchange(&pnat_live, 0);
        pilot_stop = T + 100;
        test_pbomb_call(1);
        assert(pbomb_idle == 2 && !test_pbomb_seen_scope);
        InterlockedExchange(&pnat_live, 1);
        test_pbomb_call(1);
        assert(pbomb_idle == 2 && test_pbomb_seen_scope == 3 && test_pbomb_seen_bytes[0] == 1);
        InterlockedExchange(&pnat_live, live_was);
        pilot_start = start_was;
        pilot_stop = stop_was;
        pbomb_live_any = 1;
    }
    /* A scope that could not be left: the check stops (258). */
    {
        void **entry = pbomb_entry();
        void *was = *entry;
        *entry = (void *)pbomb_move;
        pbomb_installed = 1;
        assert(pbomb_check());
        test_pbomb_leave_ok = 0;
        test_pbomb_call(1);
        test_pbomb_leave_ok = 1;
        assert(pbomb_leave_fails == 1 && !strcmp(pbomb_check_why, "scope_leave") && !pbomb_check());
        pbomb_check_why = "-";
        *entry = was;
        assert(!pbomb_check() && !strcmp(pbomb_check_why, "slot_lost"));
        pbomb_check_why = "-";
        pbomb_installed = installed_was;
    }
    /* Capture: the presented player's pick with its component's portable ID; none, unportable and odd numbers refused. */
    {
        pstk_record r;
        unsigned char *was = pview_slot_player;
        unsigned char *p = test_pbomb_players[3], *c = test_pbomb_components[0];
        uint64_t runtime = 0x77u;
        float d = 7.0f, point[4] = {1, 2, 3, 0}, vector[4] = {0, 0, 1, 0};
        memcpy(c + PBOMB_ID, &runtime, 8);
        memcpy(p + PBOMB_PICK, point, 16);
        memcpy(p + PBOMB_PICK + PBOMB_PICK_VECTOR, vector, 16);
        memcpy(p + PBOMB_PICK + PBOMB_PICK_DISTANCE, &d, 4);
        memcpy(p + PBOMB_PICK + PBOMB_PICK_COMPONENT, &c, 8);
        pview_slot_player = p;
        memset(&r, 0, sizeof(r));
        assert(pbomb_capture_pick(&r) && r.pick == 0x5101u && r.pick_distance == 7.0f &&
               r.pick_point[2] == 3.0f && r.pick_vector[2] == 1.0f && pbomb_captured == 1);
        runtime = 0x78u;
        memcpy(c + PBOMB_ID, &runtime, 8);
        memset(&r, 0, sizeof(r));
        assert(!pbomb_capture_pick(&r) && !r.pick && pbomb_capture_unportable == 1);
        runtime = 0x77u;
        memcpy(c + PBOMB_ID, &runtime, 8);
        d = -1.0f;
        memcpy(p + PBOMB_PICK + PBOMB_PICK_DISTANCE, &d, 4);
        assert(!pbomb_capture_pick(&r) && pbomb_capture_none == 1);
        d = 7.0f;
        memcpy(p + PBOMB_PICK + PBOMB_PICK_DISTANCE, &d, 4);
        point[1] = NAN;
        memcpy(p + PBOMB_PICK, point, 16);
        assert(!pbomb_capture_pick(&r) && pbomb_capture_none == 2 && pbomb_capture_from[0] == 1 &&
               !pbomb_capture_from[1]);
        /* the presented player without a pick, X4's player with one (717ed0 wrote it from this client's camera): that one */
        {
            unsigned char *q = test_pbomb_players[1];
            point[1] = 5.0f;
            memcpy(q + PBOMB_PICK, point, 16);
            memcpy(q + PBOMB_PICK + PBOMB_PICK_VECTOR, vector, 16);
            memcpy(q + PBOMB_PICK + PBOMB_PICK_DISTANCE, &d, 4);
            memcpy(q + PBOMB_PICK + PBOMB_PICK_COMPONENT, &c, 8);
            memset(&r, 0, sizeof(r));
            assert(pbomb_capture_pick(&r) && r.pick == 0x5101u && r.pick_point[1] == 5.0f &&
                   pbomb_capture_from[1] == 1 && pbomb_captured == 2);
        }
        /* the scripted pick (test only): neither player has one; the soft target's origin in the zone frame, toward the player */
        {
            unsigned char *q = test_pbomb_players[1];
            float none = -1.0f;
            uint64_t rt = 0x77u;
            pstk_fns fn_was = pstk_fn;
            memcpy(q + PBOMB_PICK + PBOMB_PICK_DISTANCE, &none, 4);
            memcpy(test_pbomb_target + PBOMB_ID, &rt, 8);
            pstk_fn.transform = test_pbomb_transform;
            pstk_fn.zone = test_pbomb_zone_of;
            pbomb_target_test = test_pbomb_target_of;
            memset(&r, 0, sizeof(r));
            assert(!pbomb_capture_pick(&r) && !pbomb_capture_script); /* off: none */
            pbomb_script = 1;
            memset(&r, 0, sizeof(r));
            assert(pbomb_capture_pick(&r) && r.pick == 0x5101u && r.pick_distance == 40.0f &&
                   r.pick_point[0] == 100.0f && r.pick_point[2] == 50.0f && r.pick_vector[2] == -1.0f &&
                   !r.pick_vector[0] && pbomb_capture_script == 1);
            rt = 0x78u;
            memcpy(test_pbomb_target + PBOMB_ID, &rt, 8);
            memset(&r, 0, sizeof(r));
            assert(!pbomb_capture_pick(&r)); /* unportable */
            pbomb_script = 0;
            pbomb_target_test = NULL;
            pstk_fn = fn_was;
        }
        pview_slot_player = was;
    }
    {
        char row[640];
        assert(pbomb_status(row, sizeof(row)) && strstr(row, " refused=1 ") &&
               strstr(row, " capture=2/4/1/") && strstr(row, " from=1/1/1 ") && strstr(row, " idle=2 ") &&
               strstr(row, " script=0 ") && strstr(row, "slots=1/1/0/1,0/0/0/0,5/3/0/3,") &&
               strstr(row, ",2/1/1/0"));
    }
    memcpy(X4P(PBOMB_UNIVERSE), universe_was, 8);
    pbomb_set_bytes(bytes_was);
    memcpy(pslots, pslots_was, sizeof(pslots_was));
    memcpy(pstk_picks, picks_was, sizeof(picks_was));
    memcpy(pstk_fire_tick, fire_tick_was, sizeof(fire_tick_was));
    memcpy(pstk_fire_on, fire_was, sizeof(fire_was));
    memcpy(pstk_fire2_on, fire2_was, sizeof(fire2_was));
    pbomb_original = original_was;
    pbomb_slot_test = NULL;
    pbomb_find_test = NULL;
    pbomb_thread_any = 0;
    pbomb_live_any = 0;
    pbomb_enter_test = pbomb_leave_test = NULL;
    pbomb_portable_test = NULL;
    pnat_base = base_was;
    stats.issued = issued_was;
    pstk_scope_slot = scope_was;
    printf("pilot bomb launcher (each slot's trigger, secondary trigger and camera pick of the tick in its own scope, X4's Move as for its "
           "own player, all put back; no slot, another scope, another thread; the record's pick): slots 1, 3, 8 PASS\n");
}
static void test_pilot_bomb(void) {
    test_pbomb_record();
    test_pbomb_slots();
}
/* The image: the pins, the launcher's Move in its vtable slot 674 and the controller's slot 14, the four trigger bytes as
 * the two readers address them, Weapon::Move and the detonation as the launcher's Move calls them. */
static void test_pilot_bomb_image(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_SECTION_HEADER sections[32];
    assert(fread(&dos, 1, sizeof(dos), f) == sizeof(dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
           !fseek(f, dos.e_lfanew, SEEK_SET));
    assert(fread(&nt, 1, sizeof(nt), f) == sizeof(nt) && x4_select_timestamp(nt.FileHeader.TimeDateStamp) &&
           nt.FileHeader.NumberOfSections <= 32);
    const unsigned count = nt.FileHeader.NumberOfSections;
    assert(fread(sections, sizeof(*sections), count, f) == count);
    static unsigned char bytes[0x900];
    for (unsigned i = 0; i < PBOMB_PIN_COUNT; i++) {
        assert(test_pnat_file_bytes(f, sections, count, pbomb_pins_list[i].rva, pbomb_pins_list[i].size,
                                    bytes) &&
               hash_ok(bytes, pbomb_pins_list[i].size, pbomb_pins_list[i].sha));
    }
    {
        uint64_t entry;
        assert(test_pnat_file_bytes(f, sections, count, PBOMB_LAUNCHER_VTABLE + 8u * PBOMB_MOVE_SLOT, 8u,
                                    bytes));
        memcpy(&entry, bytes, 8);
        assert(entry - nt.OptionalHeader.ImageBase == x4_rva(PBOMB_MOVE));
        assert(test_pnat_file_bytes(f, sections, count, PBOMB_CONTROLLER_VTABLE + 8u * PBOMB_SHOOT_SLOT, 8u,
                                    bytes));
        memcpy(&entry, bytes, 8);
        assert(entry - nt.OptionalHeader.ImageBase == x4_rva(PBOMB_SHOOT));
    }
    /* slot 14: cmp byte [rip+d],0 twice (the primary trigger's keys, then its axes) */
    {
        int32_t d;
        assert(test_pnat_file_bytes(f, sections, count, PBOMB_SHOOT, 0x18u, bytes) && bytes[0] == 0x80 &&
               bytes[1] == 0x3d && bytes[9] == 0x80 && bytes[10] == 0x3d);
        memcpy(&d, bytes + 2, 4);
        assert(X4REL(PBOMB_SHOOT + 7u, d) == PBOMB_FIRE_KEYS);
        memcpy(&d, bytes + 11, 4);
        assert(X4REL(PBOMB_SHOOT + 16u, d) == PBOMB_FIRE_AXES);
    }
    /* the launcher's Move: Weapon::Move, the secondary trigger's two bytes, then the detonation of the universe's player's bombs */
    {
        int32_t d;
        assert(test_pnat_file_bytes(f, sections, count, PBOMB_MOVE, 0x4cu, bytes) && bytes[4] == 0xe8 &&
               bytes[9] == 0x80 && bytes[0x12] == 0x80 && bytes[0x42] == 0xe9);
        memcpy(&d, bytes + 5, 4);
        assert(X4REL(PBOMB_MOVE + 9u, d) == 0x8132d0u);
        memcpy(&d, bytes + 0x0b, 4);
        assert(X4REL(PBOMB_MOVE + 0x10u, d) == PBOMB_FIRE2_KEYS);
        memcpy(&d, bytes + 0x14, 4);
        assert(X4REL(PBOMB_MOVE + 0x19u, d) == PBOMB_FIRE2_AXES);
        memcpy(&d, bytes + 0x43, 4);
        assert(X4REL(PBOMB_MOVE + 0x47u, d) == 0x710970u);
    }
    fclose(f);
    printf("pinned native image pilot bomb launcher (4 pins, vtable slots 674 and 14, the four trigger bytes, Weapon::Move and the "
           "detonation) verified\n");
}
