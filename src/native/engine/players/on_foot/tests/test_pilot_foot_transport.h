/* Synthetic ending effects, placement and travel order for a transporter. */
typedef struct {
    int player, pad[2], connection[2];
    unsigned calls;
} test_pftr_booths;
static test_pftr_booths *test_pftr_fixture(void) {
    static test_pftr_booths booths;
    return &booths;
}
static void test_pftr_effect(pftr_object player, pftr_object component, pftr_object connection,
                             int unlock) {
    test_pftr_booths *const fixture = test_pftr_fixture();
    const unsigned end = fixture->calls % 2;
    assert(player == &fixture->player && component == &fixture->pad[end] &&
           connection == &fixture->connection[end]);
    assert(fixture->calls < 4 && (fixture->calls >= 2) == unlock);
    ++fixture->calls;
}
static void test_pftr_deactivate(pftr_object player, pftr_object component, pftr_object connection) {
    test_pftr_effect(player, component, connection, 0);
}
static void test_pftr_unlock(pftr_object player, pftr_object component, pftr_object connection) {
    test_pftr_effect(player, component, connection, 1);
}
static void test_pftr_end_image(unsigned char *mapped) {
    assert(hash_ok(X4B(mapped, PFTR_END_CALLS), PFTR_END_CALLS_SIZE, PFTR_END_CALLS_SHA));
    assert(hash_ok(X4B(mapped, PFTR_DEACTIVATE), PFTR_DEACTIVATE_SIZE, PFTR_DEACTIVATE_SHA));
    assert(hash_ok(X4B(mapped, PFTR_UNLOCK), PFTR_UNLOCK_SIZE, PFTR_UNLOCK_SHA));
    for (unsigned i = 0; i < 4; i++) {
        const unsigned call = PFTR_END_CALLS + 14u * i;
        int32_t rel = 0;
        memcpy(&rel, X4B(mapped, call) + 1, 4);
        assert(X4B(mapped, call)[0] == 0xe8 &&
               X4REL(call + 5u, rel) == (i < 2 ? PFTR_DEACTIVATE : PFTR_UNLOCK));
    }
}
/* Synthetic components for pftr_room_of: the classes a component answers to (zero-ended) at TPFTR_CLASSES. */
#define TPFTR_CLASSES 512u
#define TPFTR_SIZE (PSLOT_ROOM + 16u)
typedef unsigned char (*test_pftr_class_fn)(unsigned char *, int);
static unsigned char test_pftr_is_class(unsigned char *component, int klass) {
    for (const unsigned char *c = component + TPFTR_CLASSES; *c; ++c) {
        if (*c == (unsigned char)klass) {
            return 1;
        }
    }
    return 0;
}
static void test_pftr_make(unsigned char *c, test_pftr_class_fn *vt, unsigned char *parent,
                           const char *classes) {
    memset(c, 0, TPFTR_SIZE);
    memcpy(c, &vt, 8);
    memcpy(c + X4_OFF_COMPONENT_PARENT, &parent, 8);
    memcpy(c + TPFTR_CLASSES, classes, strlen(classes));
}
/* `parent`'s child table: one block of `n` child pointers at `kids`. */
#define TPFTR_BLOCK X4_COMPONENT_CHILDREN_BLOCK_SIZE
static void test_pftr_kids(unsigned char *parent, unsigned char *table, unsigned char *block,
                           unsigned char **kids, size_t n) {
    unsigned char *b = block, *e = block + TPFTR_BLOCK, **at = kids, **last = kids + n;
    memset(table, 0, TPFTR_BLOCK);
    memset(block, 0, TPFTR_BLOCK);
    memcpy(table + X4_OFF_COMPONENT_CHILDREN_BLOCKS_BEGIN, &b, 8);
    memcpy(table + X4_OFF_COMPONENT_CHILDREN_BLOCKS_END, &e, 8);
    memcpy(block + X4_OFF_COMPONENT_CHILDREN_BLOCK_BEGIN, &at, 8);
    memcpy(block + X4_OFF_COMPONENT_CHILDREN_BLOCK_END, &last, 8);
    memcpy(parent + X4_OFF_COMPONENT_CHILDREN, &table, 8);
}
/* A station with TWO dock areas: the own ship's docking bay sits under the second one's module (no room above
 * it); the station's own room (a control room) is in the first. The bay's arrival room is the walkable
 * room of its own dock area (the lowest runtime ID of two), never that control room; a dock area without a
 * room: none, so the carry refuses. A room's transporter keeps its room; a ship keeps its cockpit. */
static void test_pftr_room_two_docks(void) {
    static test_pftr_class_fn vt[X4_SLOT_COMPONENT_IS_CLASS + 1];
    static unsigned char station[TPFTR_SIZE], dock1[TPFTR_SIZE], dock2[TPFTR_SIZE], dock1_room[TPFTR_SIZE],
            dock2_room[TPFTR_SIZE], dock2_side[TPFTR_SIZE], control[TPFTR_SIZE], bay[TPFTR_SIZE],
            booth[TPFTR_SIZE], ship[TPFTR_SIZE], cockpit[TPFTR_SIZE], ship_transporter[TPFTR_SIZE],
            docked[TPFTR_SIZE], tables[3][TPFTR_BLOCK], blocks[3][TPFTR_BLOCK];
    static unsigned char *dock1_kids[2], *dock2_kids[3], *bay_kids[1];
    vt[X4_SLOT_COMPONENT_IS_CLASS] = test_pftr_is_class;
    test_pftr_make(station, vt, NULL, "\x6f\x49");
    test_pftr_make(dock1, vt, station, "\x24");
    test_pftr_make(dock2, vt, station, "\x24");
    test_pftr_make(dock1_room, vt, dock1, "\x54");
    test_pftr_make(dock2_room, vt, dock2, "\x54");
    test_pftr_make(dock2_side, vt, dock2, "\x54");
    test_pftr_make(control, vt, dock1, "\x54\x19");
    test_pftr_make(bay, vt, dock2, "\x2d");
    test_pftr_make(booth, vt, dock2_room, "\x2d");
    test_pftr_make(docked, vt, bay, "\x6f\x75\x49");
    const uint64_t id_room = 5, id_side = 9, id_control = 1;
    memcpy(dock2_room + X4_OFF_COMPONENT_RUNTIME_ID, &id_room, 8);
    memcpy(dock2_side + X4_OFF_COMPONENT_RUNTIME_ID, &id_side, 8);
    memcpy(control + X4_OFF_COMPONENT_RUNTIME_ID, &id_control, 8);
    dock1_kids[0] = dock1_room;
    dock1_kids[1] = control;
    dock2_kids[0] = bay;
    dock2_kids[1] = dock2_side;
    dock2_kids[2] = dock2_room;
    bay_kids[0] = docked;
    test_pftr_kids(dock1, tables[0], blocks[0], dock1_kids, 2);
    test_pftr_kids(dock2, tables[1], blocks[1], dock2_kids, 3);
    test_pftr_kids(bay, tables[2], blocks[2], bay_kids, 1);
    unsigned char *room = control;
    memcpy(station + PSLOT_ROOM, &room, 8);
    assert(pftr_room_of(bay) == dock2_room);
    assert(pftr_room_of(booth) == dock2_room && pftr_room_of(dock1_room) == dock1_room);
    /* A dock area without a room of its own: none (never the station's control room). */
    test_pftr_kids(dock2, tables[1], blocks[1], dock2_kids, 1);
    assert(pftr_room_of(bay) == NULL);
    test_pftr_kids(dock2, tables[1], blocks[1], dock2_kids, 0);
    assert(pftr_room_of(bay) == NULL);
    /* The bay under a room of its own dock area: that room. */
    test_pftr_make(bay, vt, dock2_room, "\x2d");
    assert(pftr_room_of(bay) == dock2_room);
    /* A small ship without rooms: its cockpit (X4's own fallback, kept for a ship only). */
    test_pftr_make(ship, vt, NULL, "\x6f\x75\x49");
    test_pftr_make(cockpit, vt, ship, "\x19");
    test_pftr_make(ship_transporter, vt, ship, "\x2d");
    room = cockpit;
    memcpy(ship + PSLOT_ROOM, &room, 8);
    assert(pftr_room_of(ship_transporter) == cockpit);
    room = NULL;
    memcpy(ship + PSLOT_ROOM, &room, 8);
    assert(pftr_room_of(ship_transporter) == NULL);
}
static void test_pilot_foot_transport(void) {
    test_pftr_room_two_docks();
    {
        test_pftr_booths *const fixture = test_pftr_fixture();
        const pftr_effect_fn stop = pftr_deactivate, unlock = pftr_unlock;
        pftr_deactivate = test_pftr_deactivate;
        pftr_unlock = test_pftr_unlock;
        fixture->calls = 0;
        pftr_end_effects(&fixture->player, &fixture->pad[0], &fixture->connection[0], &fixture->pad[1],
                         &fixture->connection[1]);
        assert(fixture->calls == 4);
        pftr_deactivate = stop;
        pftr_unlock = unlock;
    }
    /* A player 1 m in front of (+z) and 0.5 m right of (+x) the source transporter, facing along +z. The target
     * transporter stands at (10, 2, -4) turned a quarter to the right (its x axis along -z, its z axis along +x). */
    float from[16], to[16], entity[16], out[16];
    pftr_identity(from);
    pftr_identity(to);
    pftr_identity(entity);
    from[0] = 3.0f;
    from[1] = 1.0f;
    from[2] = 5.0f;
    entity[0] = 3.5f;
    entity[1] = 1.0f;
    entity[2] = 6.0f;
    entity[3] = 7.0f;
    entity[7] = 9.0f;
    to[0] = 10.0f;
    to[1] = 2.0f;
    to[2] = -4.0f;
    to[4] = 0.0f;
    to[5] = 0.0f;
    to[6] = -1.0f; /* row 1: the transporter's x axis in its room */
    to[12] = 1.0f;
    to[13] = 0.0f;
    to[14] = 0.0f; /* row 3: its z axis */
    pftr_place(entity, from, to, out);
    assert(fabsf(out[0] - 11.0f) < 1e-6f && fabsf(out[1] - 2.0f) < 1e-6f && fabsf(out[2] - (-4.5f)) < 1e-6f &&
           out[3] == 7.0f);
    assert(fabsf(out[4] - 0.0f) < 1e-6f && fabsf(out[6] - (-1.0f)) < 1e-6f &&
           out[7] == 9.0f); /* its x axis turned with the pad */
    assert(fabsf(out[12] - 1.0f) < 1e-6f && fabsf(out[14] - 0.0f) < 1e-6f && fabsf(out[9] - 1.0f) < 1e-6f);
    /* The same transporter twice: the place is the entity's own. */
    pftr_place(entity, from, from, out);
    for (unsigned i = 0; i < 16; i++) {
        assert(fabsf(out[i] - entity[i]) < 1e-6f);
    }
    /* Noted travels: the oldest to a target first, a slot once, an old one forgotten; nothing while not installed. */
    const int was = pftr_installed;
    const uint64_t issued = stats.issued;
    memset(pftr_waits, 0, sizeof(pftr_waits));
    pftr_installed = 0;
    stats.issued = 100;
    pftr_note(2, 0x55);
    assert(!pftr_take(0x55));
    pftr_installed = 1;
    pftr_note(1, 0x55);
    stats.issued = 101;
    pftr_note(2, 0x55);
    pftr_note(3, 0x66);
    assert(pftr_take(0x77) == 0 && pftr_take(0x55) == 1 && pftr_take(0x55) == 2 && pftr_take(0x55) == 0 &&
           pftr_take(0x66) == 3);
    pftr_note(2, 0x88);
    stats.issued = 101 + PFTR_WAIT_TICKS + 1;
    assert(pftr_take(0x88) == 0);
    for (unsigned i = 0; i < PFTR_WAITS + 3; i++) {
        stats.issued = 2000 + i;
        pftr_note(2, 0x1000 + i);
    } /* full: the oldest go */
    assert(pftr_take(0x1000) == 0 && pftr_take(0x1000 + PFTR_WAITS + 2) == 2);
    memset(pftr_waits, 0, sizeof(pftr_waits));
    pftr_installed = was;
    stats.issued = issued;
    pftr_notes = 0;
    puts("pilot foot transport: the place at the target transporter, noted travels PASS");
}
