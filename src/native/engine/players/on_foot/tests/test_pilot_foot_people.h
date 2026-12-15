/* players/on_foot/pilot_foot_people.h: the stub as X4's code meets it (assembled here: the compare, the five bytes as the call of
 * the stub, the branch) and the cell by who walks (synthetic; the people themselves are checked live). */
static unsigned test_pfppl_walking; /* bit k: slot k walks */
static unsigned char test_pfppl_player[8];
static unsigned char *test_pfppl_walker(unsigned k) {
    return k < 32 && (test_pfppl_walking >> k & 1u) ? test_pfppl_player : NULL;
}
typedef int (*test_pfppl_fn)(uint32_t position, uint32_t none);
static void test_pilot_foot_people(void) {
    const int was = pfppl_installed;
    unsigned char *(*const walker)(unsigned) = pfdoor_walker_of;
    const DWORD thread = ui_thread;
    const int active = stats.active;
    volatile unsigned char cell = 0;
    DWORD old;
    unsigned char *page = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(page);
    const unsigned stub = pfppl_write(page, &cell);
    assert(stub == PFPPL_STUB_SIZE);
    /* cmp ecx,edx; call stub (X4: cmp [rcx+6ab8],eax; the site); je no; mov eax,1; ret; no: xor eax,eax; ret */
    unsigned char *f = page + 0x40;
    unsigned n = 0;
    const int32_t rel = (int32_t)(page - (f + 7));
    f[n++] = 0x39;
    f[n++] = 0xd1;
    f[n++] = 0xe8;
    memcpy(f + n, &rel, 4);
    n += 4;
    f[n++] = 0x74;
    f[n++] = 6;
    f[n++] = 0xb8;
    f[n++] = 1;
    f[n++] = 0;
    f[n++] = 0;
    f[n++] = 0;
    f[n++] = 0xc3;
    f[n++] = 0x31;
    f[n++] = 0xc0;
    f[n++] = 0xc3;
    assert(VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old));
    FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
    const test_pfppl_fn site = (test_pfppl_fn)(void *)f;
    assert(site(0, 0) == 1 && site(7, 0) == 0); /* nobody else walks: X4's own player on foot, seated */
    cell = 1;
    assert(site(0, 0) == 1 && site(7, 0) == 1); /* a slot's player walks: yes whatever X4's player does */
    cell = 0;
    assert(site(7, 0) == 0);
    VirtualFree(page, 0, MEM_RELEASE);
    /* the cell: every slot 2..N, and it goes when the last one sits */
    pfdoor_walker_of = test_pfppl_walker;
    pfppl_installed = 1;
    pfppl_cell = 0;
    pfppl_changes = 0;
    ui_thread = GetCurrentThreadId();
    stats.active = 1;
    for (unsigned k = 2; k <= PILOT_SLOTS && k < 32; k++) {
        test_pfppl_walking = 1u << k;
        pfppl_refresh();
        pfppl_refresh();
        assert(pfppl_cell == 1);
        test_pfppl_walking = 0;
        pfppl_refresh();
        assert(pfppl_cell == 0);
    }
    assert(pfppl_changes == 2 * (LONG64)((PILOT_SLOTS < 32 ? PILOT_SLOTS : 31) - 1));
    test_pfppl_walking = 1u << 1;
    pfppl_refresh();
    assert(pfppl_cell == 0); /* player 1: X4's own test */
    /* another thread, or the module out: left alone; no session: nobody */
    test_pfppl_walking = 1u << 2;
    ui_thread = GetCurrentThreadId() + 1;
    pfppl_refresh();
    assert(pfppl_cell == 0);
    ui_thread = GetCurrentThreadId();
    pfppl_installed = 0;
    pfppl_refresh();
    assert(pfppl_cell == 0);
    pfppl_installed = 1;
    pfppl_refresh();
    assert(pfppl_cell == 1);
    stats.active = 0;
    pfppl_refresh();
    assert(pfppl_cell == 0);
    pfppl_installed = was;
    pfdoor_walker_of = walker;
    ui_thread = thread;
    stats.active = active;
    pfppl_cell = 0;
    pfppl_changes = 0;
    test_pfppl_walking = 0;
    puts("pilot foot people: X4's test with a walking slot, every slot, none PASS");
}
/* The image: the test as studied, the five bytes inside one 16-byte block. */
static void test_pilot_foot_people_native_image(const char *path) {
    unsigned char *mapped = test_pmath_map(path);
    assert(hash_ok(X4B(mapped, PFPPL_TEST), PFPPL_TEST_SIZE, PFPPL_TEST_SHA));
    assert(!memcmp(X4B(mapped, PFPPL_SITE), pfppl_original, 5) &&
           ((uintptr_t)(X4B(mapped, PFPPL_SITE) + 4) & ~(uintptr_t)15) ==
                   ((uintptr_t)X4B(mapped, PFPPL_SITE) & ~(uintptr_t)15));
    VirtualFree(mapped, 0, MEM_RELEASE);
    printf("pinned native image pilot foot people verified (NPC::Move's test for a player on foot 0x6bc494)\n");
}

/* pfppl_look (gate.person_look): a person against the own player, synthetic memory. */
static void test_pfppl_rooms(unsigned char *room, unsigned char *other, unsigned char *station) {
    unsigned char *p;
    uint64_t id;
    id = 0x22b677;
    memcpy(room + PFPPL_ID, &id, 8);
    id = 0x22b676;
    memcpy(other + PFPPL_ID, &id, 8);
    id = 0x40000;
    memcpy(station + PFPPL_ID, &id, 8);
    p = station;
    memcpy(room + PFPPL_PARENT, &p, 8);
    memcpy(other + PFPPL_PARENT, &p, 8);
}
static void test_pilot_foot_people_look(void) {
    static unsigned char npc[PFPPL_BODY + 8], room[PFPPL_PARENT + 8], other[sizeof(room)],
            station[sizeof(room)], player[PFPPL_POSITION + 4], vtable[8];
    static const int32_t none = -7;
    char row[320];
    const uintptr_t vt = (uintptr_t)vtable;
    unsigned char *p;
    int32_t v;
    uint32_t flags;
    memset(npc, 0, sizeof(npc));
    memset(room, 0, sizeof(room));
    memset(other, 0, sizeof(other));
    memset(station, 0, sizeof(station));
    memset(player, 0, sizeof(player));
    assert(PFPPL_NPC_VTABLE == FFIG_NPC_VTABLE &&
           PFPPL_POSITION_NONE == PEYE_POSITION_NONE); /* the same X4 facts as the figure's and the eye's */
    memcpy(npc, &vt, 8);
    test_pfppl_rooms(room, other, station);
    p = room;
    memcpy(npc + PFPPL_PARENT, &p, 8);
    memcpy(player + PFPPL_PARENT, &p, 8);
    v = 11;
    memcpy(npc + PFPPL_ATTENTION, &v, 4);
    p = npc + 0x10;
    memcpy(npc + PFPPL_BODY, &p, 8);
    memcpy(npc + PFPPL_ANIM, &p, 8);
    v = none;
    memcpy(player + PFPPL_POSITION, &v, 4);
    /* the talkable case: a body, attention 11, the player standing in the person's room */
    assert(pfppl_look(npc, player, vt, &none, row, sizeof(row)) &&
           strstr(row, "npc=1 attention=11 body=1 flags=0x0 nobody_flag=0 anim=1 parent=0x22b677 "
                       "player_parent=0x22b677 same_parent=1 in_player_tree=1 foot=1"));
    /* The player is seated next door. The NPC has no click body. */
    p = NULL;
    memcpy(npc + PFPPL_BODY, &p, 8);
    v = 9;
    memcpy(npc + PFPPL_ATTENTION, &v, 4);
    flags = PFPPL_FLAG_NO_BODY | 0x8;
    memcpy(npc + PFPPL_FLAGS, &flags, 4);
    p = other;
    memcpy(player + PFPPL_PARENT, &p, 8);
    v = 3;
    memcpy(player + PFPPL_POSITION, &v, 4);
    assert(pfppl_look(npc, player, vt, &none, row, sizeof(row)) &&
           strstr(row, "attention=9 body=0 flags=0x208 nobody_flag=1 ") &&
           strstr(row, "player_parent=0x22b676 same_parent=0 in_player_tree=0 foot=0"));
    /* the person's parent above the player (a person on the station's root, the player in a room of it) */
    p = station;
    memcpy(npc + PFPPL_PARENT, &p, 8);
    assert(pfppl_look(npc, player, vt, &none, row, sizeof(row)) && strstr(row, " parent=0x40000 ") &&
           strstr(row, " in_player_tree=1 "));
    /* not an NPC, no own player, nothing at all */
    assert(pfppl_look(npc, NULL, vt + 8, NULL, row, sizeof(row)) && strstr(row, "npc=0 ") &&
           strstr(row, "player_parent=0x0 same_parent=0 in_player_tree=0 foot=-1"));
    assert(!pfppl_look(NULL, player, vt, &none, row, sizeof(row)) &&
           !pfppl_look(npc, player, vt, &none, row, 8));
    puts("pilot foot people look: body, attention, flags, room and stance PASS");
}
