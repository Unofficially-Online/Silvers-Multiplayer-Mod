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
static void test_pilot_foot_transport(void) {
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
