/* A ship that passes a gate's trigger disc between two steps (determinism/navigation/gate_sweep.h): the sweep
 * notes a crossing of the disc's slab within its radius when no step touched it (players 2, 3 and 8, slot 1
 * too), not one that stayed on one side, missed the disc, touched the slab, came after a gap or belongs to
 * another gate's macro; X4's own trigger takes a noted crossing; the tick hands an untaken one to X4's
 * trigger GSW_DELAY ticks later, once, in gate and ship order, not when the ship has left the sector; the
 * vtable entries by CAS, the check, a foreign entry. */
static uint64_t tgsw_tick_now;
static double tgsw_time = 10.0;
static float tgsw_at[8][3]; /* each view point's ship in the gate's frame */
static unsigned char tgsw_gates[2][0x80], tgsw_ships[9][0x80], tgsw_sector[0x80], tgsw_other_sector[0x80];
static void *tgsw_fired_gate[16], *tgsw_fired_ship[16];
static unsigned tgsw_fired_n, tgsw_update_n;
static uint64_t tgsw_tick(void) {
    return tgsw_tick_now;
}
static double *tgsw_now(void) {
    return &tgsw_time;
}
static int tgsw_is_class(void *component, int cls) {
    if (cls == 0x49) {
        for (unsigned k = 1; k <= 8; k++) {
            if (component == tgsw_ships[k]) {
                return 1;
            }
        }
        return 0;
    }
    if (cls == 0x58) {
        return component == tgsw_sector || component == tgsw_other_sector;
    }
    return 0;
}
static int tgsw_disc(void *gate, float *radius, float *half) {
    if (gate == tgsw_gates[0]) {
        *radius = 1577.0f;
        *half = 25.0f;
        return 1;
    }
    return 0; /* the second gate: another macro, X4's alone */
}
static void tgsw_gtr(void *component, float *inout, double time, void *space, unsigned char flag) {
    (void)space;
    (void)flag;
    assert(time == 10.0);
    for (unsigned i = 0; i < 8; i++) {
        if (component == x4_component_pointer(view_points[i])) {
            memcpy(inout, tgsw_at[i], sizeof(tgsw_at[i]));
            return;
        }
    }
}
static void tgsw_update(void *gate) {
    (void)gate;
    tgsw_update_n++;
}
static void tgsw_trigger(void *gate, void *object) {
    if (tgsw_fired_n < 16) {
        tgsw_fired_gate[tgsw_fired_n] = gate;
        tgsw_fired_ship[tgsw_fired_n] = object;
    }
    tgsw_fired_n++;
}
static void tgsw_place(unsigned i, float x, float y, float z) {
    tgsw_at[i][0] = x;
    tgsw_at[i][1] = y;
    tgsw_at[i][2] = z;
}
static void test_gate_sweep(void) {
    void *saved_points[VIEW_MAX];
    uint64_t saved_ids[VIEW_MAX];
    memcpy(saved_points, view_points, sizeof(saved_points));
    memcpy(saved_ids, view_ids, sizeof(saved_ids));
    const unsigned saved_count = view_count;
    const int saved_mode = view_mode;
    const LONG saved_active = view_active;
    for (unsigned g = 0; g < 2; g++) {
        uint64_t id = 0x7a000u + g;
        void *sector = tgsw_sector;
        memset(tgsw_gates[g], 0, 0x80);
        memcpy(tgsw_gates[g] + 8, &id, 8);
        memcpy(tgsw_gates[g] + 0x70, &sector, 8);
    }
    for (unsigned k = 1; k <= 8; k++) {
        uint64_t id = 0x7b000u + k;
        void *sector = tgsw_sector;
        memset(tgsw_ships[k], 0, 0x80);
        memcpy(tgsw_ships[k] + 8, &id, 8);
        memcpy(tgsw_ships[k] + 0x70, &sector, 8);
    }
    memset(tgsw_sector, 0, sizeof(tgsw_sector));
    memset(tgsw_other_sector, 0, sizeof(tgsw_other_sector));
    gsw_fn.update = tgsw_update;
    gsw_fn.trigger = tgsw_trigger;
    gsw_fn.gtr = tgsw_gtr;
    gsw_fn.now = tgsw_now;
    gsw_fn.tick = tgsw_tick;
    gsw_fn.is_class = tgsw_is_class;
    gsw_fn.disc = tgsw_disc;
    gsw_updates = gsw_crossings = gsw_taken = gsw_fired = gsw_left = 0;
    memset(gsw_entries, 0, sizeof(gsw_entries));
    gsw_installed = 1;
    view_mode = VIEW_PLAYERS;
    InterlockedExchange(&view_active, 1);
    const unsigned slots[4] = {1, 2, 3, 8};
    for (unsigned j = 0; j < 4; j++) {
        const unsigned k = slots[j];
        view_count = 1;
        view_points[0] = x4_component_from_pointer(tgsw_ships[k]);
        memcpy(&view_ids[0], tgsw_ships[k] + 8, 8);
        memset(gsw_entries, 0, sizeof(gsw_entries));
        tgsw_fired_n = 0;
        /* 120 m a step through the disc (travel mode): -60 .. +60, 300 m off its centre: noted */
        tgsw_tick_now = 100;
        tgsw_place(0, 300, 0, -60);
        gsw_update(tgsw_gates[0]);
        tgsw_tick_now = 101;
        tgsw_place(0, 300, 0, 60);
        {
            const LONG64 c = gsw_crossings;
            gsw_update(tgsw_gates[0]);
            assert(gsw_crossings == c + 1);
        }
        /* handed over GSW_DELAY ticks later, once, to X4's own trigger with that ship */
        tgsw_tick_now = 101 + GSW_DELAY - 1;
        gsw_tick();
        assert(!tgsw_fired_n);
        tgsw_tick_now = 101 + GSW_DELAY;
        gsw_tick();
        assert(tgsw_fired_n == 1 && tgsw_fired_gate[0] == tgsw_gates[0] &&
               tgsw_fired_ship[0] == tgsw_ships[k]);
        gsw_tick();
        assert(tgsw_fired_n == 1);
    }
    view_count = 1;
    view_points[0] = x4_component_from_pointer(tgsw_ships[2]);
    memcpy(&view_ids[0], tgsw_ships[2] + 8, 8);
#define TGSW_PAIR(z0, z1, x, gate, gap)              \
    do {                                             \
        memset(gsw_entries, 0, sizeof(gsw_entries)); \
        tgsw_tick_now = 200;                         \
        tgsw_place(0, (x), 0, (z0));                 \
        gsw_update(gate);                            \
        tgsw_tick_now = 200 + (gap);                 \
        tgsw_place(0, (x), 0, (z1));                 \
        gsw_update(gate);                            \
    } while (0)
    {
        const LONG64 c = gsw_crossings;
        TGSW_PAIR(-60, -30, 0, tgsw_gates[0], 1);
        assert(gsw_crossings == c); /* one side */
        TGSW_PAIR(-60, 10, 0, tgsw_gates[0], 1);
        assert(gsw_crossings == c); /* in the slab now: X4's contact */
        TGSW_PAIR(-60, 60, 1700, tgsw_gates[0], 1);
        assert(gsw_crossings == c); /* beside the disc */
        TGSW_PAIR(-60, 60, 0, tgsw_gates[0], GSW_GAP + 1);
        assert(gsw_crossings == c); /* too long between the two */
        TGSW_PAIR(-60, 60, 0, tgsw_gates[1], 1);
        assert(gsw_crossings == c); /* another macro: X4's alone */
        TGSW_PAIR(60, -60, 0, tgsw_gates[0], 1);
        assert(gsw_crossings == c + 1); /* the other way */
    }
    /* X4's own trigger took it: nothing handed over */
    tgsw_fired_n = 0;
    gsw_trigger(tgsw_gates[0], tgsw_ships[2]);
    assert(tgsw_fired_n == 1 && gsw_taken == 1);
    tgsw_tick_now = 201 + GSW_DELAY;
    gsw_tick();
    assert(tgsw_fired_n == 1);
    /* at normal speed (13 m a step), several steps inside the slab: a crossing all
     * the same; untouched, handed over */
    {
        memset(gsw_entries, 0, sizeof(gsw_entries));
        const LONG64 c = gsw_crossings;
        for (int j = 0; j <= 8; j++) {
            tgsw_tick_now = 400 + (uint64_t)j;
            tgsw_place(0, 0, 0, -52.0f + 13.0f * (float)j);
            gsw_update(tgsw_gates[0]);
        }
        assert(gsw_crossings == c + 1);
        tgsw_fired_n = 0;
        tgsw_tick_now = 408 + GSW_DELAY;
        gsw_tick();
        assert(tgsw_fired_n == 1 && tgsw_fired_ship[0] == tgsw_ships[2]);
        /* the same with X4's own contact inside the slab: taken, nothing handed over */
        memset(gsw_entries, 0, sizeof(gsw_entries));
        const LONG64 t = gsw_taken;
        for (int j = 0; j <= 8; j++) {
            tgsw_tick_now = 500 + (uint64_t)j;
            tgsw_place(0, 0, 0, -52.0f + 13.0f * (float)j);
            gsw_update(tgsw_gates[0]);
            if (j == 4) {
                tgsw_fired_n = 0;
                gsw_trigger(tgsw_gates[0], tgsw_ships[2]);
                assert(tgsw_fired_n == 1);
            }
        }
        assert(gsw_crossings == c + 2 && gsw_taken == t + 1);
        tgsw_fired_n = 0;
        tgsw_tick_now = 508 + GSW_DELAY;
        gsw_tick();
        assert(!tgsw_fired_n);
        /* into the slab and back out the same side: nothing */
        memset(gsw_entries, 0, sizeof(gsw_entries));
        for (int j = 0; j <= 6; j++) {
            tgsw_tick_now = 600 + (uint64_t)j;
            tgsw_place(0, 0, 0, j <= 3 ? -52.0f + 13.0f * (float)j : -13.0f - 13.0f * (float)(j - 3));
            gsw_update(tgsw_gates[0]);
        }
        assert(gsw_crossings == c + 2);
    }
    /* the ship has left the gate's sector by then: nothing handed over, counted */
    TGSW_PAIR(-60, 60, 0, tgsw_gates[0], 1);
    {
        void *other = tgsw_other_sector;
        memcpy(tgsw_ships[2] + 0x70, &other, 8);
        tgsw_fired_n = 0;
        tgsw_tick_now = 201 + GSW_DELAY;
        {
            const LONG64 l = gsw_left;
            gsw_tick();
            assert(!tgsw_fired_n && gsw_left == l + 1);
        }
        void *home = tgsw_sector;
        memcpy(tgsw_ships[2] + 0x70, &home, 8);
    }
    /* two ships at once: handed over in ship ID order */
    {
        memset(gsw_entries, 0, sizeof(gsw_entries));
        view_count = 2;
        view_points[0] = x4_component_from_pointer(tgsw_ships[3]);
        memcpy(&view_ids[0], tgsw_ships[3] + 8, 8);
        view_points[1] = x4_component_from_pointer(tgsw_ships[2]);
        memcpy(&view_ids[1], tgsw_ships[2] + 8, 8);
        tgsw_tick_now = 300;
        tgsw_place(0, 0, 0, -60);
        tgsw_place(1, 0, 0, -70);
        gsw_update(tgsw_gates[0]);
        tgsw_tick_now = 301;
        tgsw_place(0, 0, 0, 60);
        tgsw_place(1, 0, 0, 70);
        gsw_update(tgsw_gates[0]);
        tgsw_fired_n = 0;
        tgsw_tick_now = 301 + GSW_DELAY;
        gsw_tick();
        assert(tgsw_fired_n == 2 && tgsw_fired_ship[0] == tgsw_ships[2] &&
               tgsw_fired_ship[1] == tgsw_ships[3]);
    }
    /* off, or the view points not in 'players' mode: X4's update alone */
    {
        const LONG64 u = gsw_updates;
        tgsw_update_n = 0;
        gsw_installed = 0;
        gsw_update(tgsw_gates[0]);
        assert(tgsw_update_n == 1 && gsw_updates == u);
        gsw_installed = 1;
        view_mode = VIEW_OBSERVE;
        gsw_update(tgsw_gates[0]);
        assert(tgsw_update_n == 2 && gsw_updates == u);
        view_mode = VIEW_PLAYERS;
    }
#undef TGSW_PAIR
    {
        char row[200];
        assert(gsw_status(row, sizeof(row)) && !strncmp(row, "installed=1 updates=", 20));
    }
    gsw_installed = 0;
    memset(&gsw_fn, 0, sizeof(gsw_fn));
    memset(gsw_entries, 0, sizeof(gsw_entries));
    gsw_updates = gsw_crossings = gsw_taken = gsw_fired = gsw_left = 0;
    gsw_why = "-";
    gsw_check_why = "-";
    memcpy(view_points, saved_points, sizeof(saved_points));
    memcpy(view_ids, saved_ids, sizeof(saved_ids));
    view_count = saved_count;
    view_mode = saved_mode;
    InterlockedExchange(&view_active, saved_active);
    printf("gate sweep: a crossing of the disc between two steps noted (slots 1, 2, 3, 8), not on one side, in the slab, beside the "
           "disc, after a gap or at another gate; X4's own trigger takes it; handed over once %u ticks later in ID order, not after "
           "the ship left; at normal speed through the slab, X4's contact inside it; off PASS\n",
           GSW_DELAY);
}
static void test_gate_sweep_image(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_SECTION_HEADER sections[32];
    assert(fread(&dos, 1, sizeof(dos), f) == sizeof(dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
           !fseek(f, dos.e_lfanew, SEEK_SET));
    assert(fread(&nt, 1, sizeof(nt), f) == sizeof(nt) && x4_select_timestamp(nt.FileHeader.TimeDateStamp) &&
           nt.FileHeader.NumberOfSections <= 32);
    unsigned count = nt.FileHeader.NumberOfSections;
    assert(fread(sections, sizeof(*sections), count, f) == count);
    static unsigned char bytes[0x100];
    assert(test_pnat_file_bytes(f, sections, count, GSW_UPDATE, 0x40u, bytes) &&
           hash_ok(bytes, 0x40u, GSW_UPDATE_SHA));
    assert(test_pnat_file_bytes(f, sections, count, GSW_TRIGGER, GSW_TRIGGER_SIZE, bytes) &&
           hash_ok(bytes, GSW_TRIGGER_SIZE, GSW_TRIGGER_SHA));
    /* the trigger ends in the gate pass with r8b=1: mov r8b,1; mov rdx,rbx; mov rcx,rdi; call 0x5ce690 (9.00 RVAs; on a
       later build mapped through the build table, the call's target mapped back to 9.00's) */
    {
        int32_t rel;
        const size_t at = x4_rva(0x5cf9f8u) - x4_rva(GSW_TRIGGER),
                     call = x4_rva(0x5cfa01u) - x4_rva(GSW_TRIGGER);
        assert(at + 10u <= GSW_TRIGGER_SIZE && call + 5u <= GSW_TRIGGER_SIZE);
        assert(!memcmp(bytes + at, "\x41\xb0\x01\x48\x8b\xd3\x48\x8b\xcf\xe8", 10));
        memcpy(&rel, bytes + call + 1, 4);
        assert(X4REL(0x5cfa06u, rel) == 0x5ce690u);
    }
    assert(test_pnat_file_bytes(f, sections, count, GSW_GTR, 0x40u, bytes) &&
           hash_ok(bytes, 0x40u, GSW_GTR_SHA));
    fclose(f);
    printf("gate sweep image: Gate slots 674 and 1068 pinned, the trigger's call of the gate pass PASS\n");
}
