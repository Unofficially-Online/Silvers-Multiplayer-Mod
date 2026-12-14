/* native_gate_gravidar_players (determinism/scripts/radar/gravidar_players.h): the list made from the view points' sectors (each once, player 1's
 * and unlisted ones left out, slot order), and the two stubs run as X4's radar pass would: the code around the sites is a
 * stand-in in the test image that logs each scan of the player's entry and comes back to the first stub. On X4.exe's bytes: the
 * pin, the sites and the patch view. No X4 code runs. */
static void *tgpl_sectors[8];
static void *tgpl_sector(unsigned point) {
    return tgpl_sectors[point];
}
static void tgpl_place(uint32_t rva, const void *code, size_t n) {
    DWORD old;
    assert(VirtualProtect(X4P(rva), n, PAGE_EXECUTE_READWRITE, &old));
    memcpy(X4P(rva), code, n);
    FlushInstructionCache(GetCurrentProcess(), X4P(rva), n);
}
static void test_gravidar_players(void) {
    unsigned char *worker = calloc(1, 0x8000);
    static unsigned char sectors[6][16];
    static void *records[4 * 6];
    assert(worker);
    /* Six records; the sector at each is sectors[5 - i], so an index is not a slot. */
    for (unsigned i = 0; i < 6; i++) {
        records[4 * i] = sectors[5 - i];
    }
    void **begin = records, **end = records + 4 * 6;
    memcpy(worker + GPLAY_W_LIST, &begin, 8);
    memcpy(worker + GPLAY_W_LIST + 8, &end, 8);
    uint64_t own = 2;
    memcpy(worker + GPLAY_W_ENTRY, &own, 8); /* player 1 in sectors[3] */
    const int installed = gplay_installed;
    gplay_sector_test = tgpl_sector;
    void *elsewhere = (void *)0x77;
    void *where[7] = {sectors[3], sectors[0], sectors[5], sectors[0], NULL, elsewhere, sectors[3]};
    memcpy(tgpl_sectors, where, sizeof(where));
    gplay_points_test = 7;
    gplay_installed = 0;
    gplay_state.count = 9;
    gplay_kick(worker);
    assert(gplay_state.count == 9 && !gplay_passes); /* not armed: nothing */
    gplay_installed = 1;
    gplay_kick(worker);
    assert(gplay_state.count == 2 && gplay_state.own == 2 && !gplay_state.pos && gplay_state.index[0] == 5 &&
           gplay_state.index[1] == 0);
    assert(gplay_passes == 1 && gplay_extra == 2 && gplay_last == 2 && gplay_shared == 3 &&
           gplay_nowhere == 2);
    /* native_gate_gravidar_scanned: the cursor's turn, player 1's entry and the others' of 25 records; a cursor past the list. */
    {
        static void *list[4 * 25];
        static unsigned char others[25][16];
        void **b = list, **e = list + 4 * 25;
        unsigned char marks[26];
        for (unsigned i = 0; i < 25; i++) {
            list[4 * i] = others[i];
        }
        memcpy(worker + GPLAY_W_LIST, &b, 8);
        memcpy(worker + GPLAY_W_LIST + 8, &e, 8);
        own = 3;
        memcpy(worker + GPLAY_W_ENTRY, &own, 8);
        tgpl_sectors[0] = others[3];
        tgpl_sectors[1] = others[17];
        gplay_points_test = 2;
        const LONG armed = ai_sched_armed;
        const unsigned mask = ai_sched_mask;
        unsigned char *bound = ai_sched_worker;
        volatile uint64_t *slot = ai_sched_slot;
        const int admitted = ai_sched_admitted, pending = ai_sched_pending;
        const uint64_t sample = ai_sched_sample_tick, at = ai_sched_cursor;
        uint64_t cursor = 24;
        ai_sched_armed = 1;
        ai_sched_mask = 7;
        ai_sched_worker = worker;
        ai_sched_slot = &cursor;
        ai_sched_admitted = ai_sched_pending = 1;
        ai_sched_sample_tick = stats.issued;
        ai_sched_cursor = 24;
        assert(!gscan_marks(worker, 25, marks) && !gscan_all);
        gscan_on = 1;
        marks[25] = 9;
        assert(gscan_marks(worker, 25, marks) && marks[25] == 9 && gscan_steps == 1 && gscan_sorted == 4);
        for (unsigned i = 0; i < 25; i++) {
            assert(marks[i] ==
                   (i == 24 || i == 0 || i == 3 || i == 17)); /* 25/10 = two entries from 24 on: 24, 0 */
        }
        cursor = ai_sched_cursor = 40;
        assert(gscan_marks(worker, 25, marks) && marks[0] && !marks[1] &&
               !marks[24]); /* past the list: skipped, then 0 */
        own = UINT64_MAX;
        memcpy(worker + GPLAY_W_ENTRY, &own, 8);
        cursor = ai_sched_cursor = 5;
        assert(gscan_marks(worker, 25, marks) && marks[5] && marks[6] && marks[3] && marks[17] &&
               !marks[7]); /* player 1 in no sector: the view points' */
        gplay_installed = 0;
        assert(gscan_marks(worker, 25, marks) && marks[5] && marks[6] && !marks[3] && !marks[17]);
        gplay_installed = 1;
        cursor = 6;
        assert(!gscan_marks(worker, 25, marks) &&
               gscan_all == 1); /* not the cursor that was checked: every sector */
        cursor = 5;
        ai_sched_sample_tick = stats.issued + 1;
        assert(!gscan_marks(worker, 25, marks) && gscan_all == 2);
        char tail[64];
        assert(gscan_status(tail, sizeof(tail)) > 0 && !strcmp(tail, " scanned=4/13/2 turn=10"));
        ai_sched_armed = armed;
        ai_sched_mask = mask;
        ai_sched_worker = bound;
        ai_sched_slot = slot;
        ai_sched_admitted = admitted;
        ai_sched_pending = pending;
        ai_sched_sample_tick = sample;
        ai_sched_cursor = at;
        gscan_on = 0;
        gscan_steps = gscan_sorted = gscan_all = 0;
        assert(!gscan_status(tail, sizeof(tail)));
        own = 2;
        memcpy(worker + GPLAY_W_ENTRY, &own, 8);
        memcpy(worker + GPLAY_W_LIST, &begin, 8);
        memcpy(worker + GPLAY_W_LIST + 8, &end, 8);
        memcpy(tgpl_sectors, where, sizeof(where));
        gplay_points_test = 7;
        assert(gplay_passes == 1 && gplay_shared == 3 && gplay_nowhere == 2);
    } /* the pass's counters are the pass's */
    /* The stubs. */
    unsigned char *page = VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    assert(page);
    gplay_code(page);
    // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    unsigned char saved[4][0x40];const uint32_t at[4]={GPLAY_BLOCK,GPLAY_MORE+GPLAY_MORE_SIZE,GPLAY_TURN+GPLAY_TURN_SIZE,GPLAY_NEXT};
    for(unsigned i=0;i<4;i++) memcpy(saved[i],X4P(at[i]),sizeof(saved[i]));
    unsigned char block[0x40];unsigned n=0;
    n=gplay_put(block,n,"\x49\x8b\x94\x24\xd0\x68\x00\x00",8);   /* mov rdx,[r12+0x68d0] */
    n=gplay_put(block,n,"\x49\x8b\x8c\x24\x00\x70\x00\x00",8);   /* mov rcx,[r12+0x7000] */
    // clang-format on
    n = gplay_put(block, n, "\x49\x89\x94\xcc\x08\x70\x00\x00", 8); /* mov [r12+rcx*8+0x7008],rdx */
    n = gplay_put(block, n, "\x49\xff\x84\x24\x00\x70\x00\x00", 8); /* inc qword [r12+0x7000] */
    n = gplay_jump(block, n, page);
    tgpl_place(GPLAY_BLOCK, block, n);
    tgpl_place(GPLAY_MORE + GPLAY_MORE_SIZE, "\x48\x01\xc8\x41\x5f\x41\x5c\xc3",
               8); /* add rax,rcx: X4's constant and ecx = 1; the registers back; ret */
    tgpl_place(GPLAY_TURN + GPLAY_TURN_SIZE, "\xb8\x01\x00\x00\x00\x41\x5f\x41\x5c\xc3", 10); /* scanned: 1 */
    tgpl_place(GPLAY_NEXT, "\x31\xc0\x41\x5f\x41\x5c\xc3", 7); /* left out: 0 */
    unsigned char *entry = page + 0x800;
    n = 0; /* (worker, index): push r12; push r15; mov r12,rcx; mov r15,rdx; jmp stub */
    n = gplay_put(entry, n, "\x41\x54\x41\x57\x49\x89\xcc\x49\x89\xd7", 10);
    unsigned char *second = entry + 0x40;
    memcpy(second, entry, n);
    gplay_jump(entry, n, page);
    gplay_jump(second, n, page + GPLAY_STUB_TURN);
    FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
    uint64_t (*more)(void *, uint64_t) = (void *)entry, (*turn)(void *, uint64_t) = (void *)second;
    uint64_t *log = (uint64_t *)(worker + 0x7000), now;
    assert(more(worker, 0) == 0xcccccccccccccccdULL + 1 && log[0] == 2 && log[1] == 5 &&
           log[2] == 0); /* the two extra sectors, in slot order */
    memcpy(&now, worker + GPLAY_W_ENTRY, 8);
    assert(now == 2 && gplay_state.pos == 2); /* player 1's entry is back */
    for (uint64_t i = 0; i < 6; i++) {
        assert(turn(worker, i) ==
               (i != 0 && i != 2 && i != 5)); /* player 1's and the listed ones left out of the turn */
    }
    own = UINT64_MAX;
    memcpy(worker + GPLAY_W_ENTRY, &own, 8);
    gplay_kick(worker);
    log[0] = 0; /* player 1 in no sector: the others still are */
    assert(gplay_state.count == 3 && more(worker, 0) && log[0] == 3 && log[1] == 2 && log[2] == 5 &&
           log[3] == 0);
    memcpy(&now, worker + GPLAY_W_ENTRY, 8);
    assert(now == UINT64_MAX);
    gplay_done();
    own = 4;
    memcpy(worker + GPLAY_W_ENTRY, &own, 8);
    log[0] = 0; /* nothing listed: X4's pass as it is */
    assert(more(worker, 0) == 0xcccccccccccccccdULL + 1 && !log[0]);
    memcpy(&now, worker + GPLAY_W_ENTRY, 8);
    assert(now == 4);
    for (uint64_t i = 0; i < 6; i++) {
        assert(turn(worker, i) == (i != 4));
    }
    for (unsigned i = 0; i < 4; i++) {
        memcpy(X4P(at[i]), saved[i], sizeof(saved[i]));
    }
    char status[512];
    assert(gplay_status(status, sizeof(status)) && strstr(status, " passes=2 extra=5 last=3 "));
    gplay_installed = installed;
    gplay_sector_test = NULL;
    gplay_passes = gplay_extra = gplay_shared = gplay_nowhere = gplay_list = 0;
    gplay_last = 0;
    VirtualFree(page, 0, MEM_RELEASE);
    free(worker);
    printf("gravidar players: the list, every player's sector scanned once, the turn without them, player 1's entry put back PASS\n");
}
/* native_gate_gravidar_turn (determinism/scripts/radar/gravidar_turn.h): the byte, the divisor of the model, the measurement's periods, the restore. */
static void test_gravidar_turn(void) {
    unsigned char saved[4];
    memcpy(saved, X4P(GTURN_SHIFT), 4);
    tgpl_place(GTURN_SHIFT, gturn_expect, 4);
    const uint64_t issued = stats.issued;
    unsigned char *at = X4P(GTURN_SHIFT) + 3, copy[6];
    assert(gturn_frame() && *at == 3 && ai_sched_step(153) == 15 && gturn_owned()); /* not armed */
    gturn_divisor = 20;
    gturn_every = 100;
    ai_sched_turn = gturn_frame;
    stats.issued = 99;
    assert(gturn_frame() && *at == 4 && gturn_owned() && ai_sched_step(153) == 7 && ai_sched_step(19) == 1 &&
           ai_sched_advance(150, 153) == 4);
    memcpy(copy, at - 4, 6);
    gturn_unpatch_copy(at - 4, copy, 6);
    assert(copy[4] == 3 && gturn_overlaps(at, 1) && !gturn_overlaps(at + 1, 4) && !gturn_overlaps(at - 4, 4));
    stats.issued = 100;
    assert(gturn_frame() && *at == 3 && ai_sched_step(153) == 15 && !gturn_overlaps(at, 1));
    stats.issued = 200;
    assert(gturn_frame() && *at == 4 && gturn_writes == 3);
    {
        const unsigned char foreign = 9;
        tgpl_place(GTURN_SHIFT + 3, &foreign, 1);
        assert(!gturn_owned());
        stats.issued = 300;
        assert(!gturn_frame());
        const unsigned char ours = 4;
        tgpl_place(GTURN_SHIFT + 3, &ours, 1);
    }
    gturn_divisor = 40;
    gturn_every = 0;
    assert(gturn_frame() && *at == 5 && ai_sched_step(153) == 3 && ai_sched_step(1) == 1);
    gturn_restore();
    assert(*at == 3 && ai_sched_step(153) == 15 && !ai_sched_turn && !gturn_divisor && gturn_owned());
    stats.issued = issued;
    gturn_writes = 0;
    tgpl_place(GTURN_SHIFT, saved, 4);
    printf("gravidar turn: the byte, the cursor's model with it, the patch view, the restore PASS\n");
}
static void test_gravidar_players_image(const char *path) {
    unsigned char *prior = image;
    image = test_pmath_map(path);
    assert(hash_ok(X4P(GPLAY_RUN), GPLAY_RUN_SIZE, GPLAY_RUN_SHA));
    unsigned char *page = gplay_page_near();
    assert(page);
    gplay_page = page;
    assert(gplay_prepare());
    for (unsigned s = 0; s < 2; s++) {
        DWORD old;
        assert(VirtualProtect(X4P(gplay_sites[s].rva), gplay_sites[s].size, PAGE_EXECUTE_READWRITE, &old));
        memcpy(X4P(gplay_sites[s].rva), gplay_patched[s], gplay_sites[s].size);
        int32_t rel;
        memcpy(&rel, X4P(gplay_sites[s].rva) + 1, 4);
        assert(X4P(gplay_sites[s].rva) + 5 + rel == page + (s ? GPLAY_STUB_TURN : 0));
    }
    gplay_installed = 1;
    InterlockedExchange(&gplay_any, 1);
    assert(gplay_owned() &&
           hash_ok(X4P(GPLAY_RUN), GPLAY_RUN_SIZE, GPLAY_RUN_SHA)); /* Run's pin through the patch view */
    {
        DWORD old;
        assert(!memcmp(X4P(GTURN_SHIFT), gturn_expect, 4) &&
               VirtualProtect(X4P(GTURN_SHIFT), 4, PAGE_EXECUTE_READWRITE, &old));
        gturn_divisor = 20;
        gturn_every = 0;
        assert(gturn_frame() && X4P(GTURN_SHIFT)[3] == 4 &&
               hash_ok(X4P(GPLAY_RUN), GPLAY_RUN_SIZE, GPLAY_RUN_SHA));
        gturn_restore();
        assert(X4P(GTURN_SHIFT)[3] == 3);
        gturn_writes = 0;
    }
    X4P(GPLAY_TURN)[2] ^= 1;
    assert(!gplay_owned());
    InterlockedExchange(&gplay_any, 0);
    gplay_installed = 0;
    gplay_page = NULL;
    VirtualFree(page, 0, MEM_RELEASE);
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("gravidar players native image tests PASS\n");
}
