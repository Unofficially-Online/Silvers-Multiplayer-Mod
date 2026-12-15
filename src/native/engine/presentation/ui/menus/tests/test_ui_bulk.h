/* A selection's order as one batch (presentation/ui/menus/ui_bulk.h). The hold keeps a click's Lua-run events
 * in call order (a native op or another family's part sends them as they are first; a hold nobody closed goes
 * out after UIBULK_HOLD_STEPS); the take names each create's predicted index; a record of 1, 2, 50 and 300
 * ships' worth travels as parts and comes out whole and checked on a receiver, two slots at once, a torn or
 * altered one dropped alike, a partial one swept after UIBULK_RX_STALL steps (its sender gone) and holding a
 * hot join's save meanwhile. The Lua half (packing, the session, the apply at one step) is
 * tests/test_native_gate_ui_bulk.py. */
static void test_ui_bulk_part_events(unsigned from, unsigned count, unsigned slot, uint64_t tick,
                                     const unsigned char **record, unsigned *length, int *last) {
    for (unsigned i = 0; i < count; i++) {
        const uirep_event *e = &uirep_queue[(uirep_queue_head + from + i) % UIREP_QUEUE];
        const char *why = NULL;
        assert(e->op == UIBULK_OP_PART);
        *last = uibulk_part(slot, e->data, e->length, tick + i, record, length, &why);
    }
}
/* A record's bytes as the core makes them: what they are does not matter to the transfer. */
static void test_ui_bulk_record(unsigned ships, unsigned char *buf, unsigned *length) {
    unsigned n = 0;
    for (unsigned s = 0; s < ships; s++) {
        for (unsigned b = 0; b < (s ? 17u : 240u); b++) {
            buf[n++] = (unsigned char)(s * 31u + b * 7u + 1u);
        }
    }
    *length = n;
}
static unsigned char test_ui_bulk_ev[40] = {0x10, 3, 0};
static unsigned char test_ui_bulk_buf[300 * 17 + 240];
/* Arming, the hold, its order with other events, the take's text and the stale hold. */
static void test_ui_bulk_hold(void) {
    unsigned char *ev = test_ui_bulk_ev;
    /* arming needs the replay */
    uirep_armed = 0;
    assert(!uibulk_arm() && !strcmp(uibulk.arm_why, "needs_ui_replay"));
    uirep_armed = 1;
    assert(uibulk_arm() && uibulk.armed && uibulk_arm());
    /* not holding: events go to the queue as before */
    assert(uirep_push(UIREP_OP_QUEUE, ev, 15) && uirep_queue_count == 1);
    uirep_queue_count = 0;
    /* the hold keeps Lua-run events in call order, the queue untouched */
    assert(uibulk_hold_set(1) && uibulk.holding);
    for (unsigned i = 0; i < 10; i++) {
        ev[3] = (unsigned char)i;
        assert(uirep_push(i % 2 ? UIREP_OP_QUEUE_PARAM : UIREP_OP_QUEUE, ev, 15));
    }
    assert(uirep_queue_count == 0 && uibulk.held == 10);
    assert(uibulk.hold[3].data[3] == 3 && uibulk.hold[3].op == UIREP_OP_QUEUE_PARAM);
    /* a native op sends the held ones first, as they are, then itself */
    ev[0] = 0;
    assert(uirep_push(UIREP_OP_CALL, ev, 4));
    assert(uirep_queue_count == 11 && !uibulk.held && !uibulk.holding && uibulk.broken == 1);
    assert(uirep_queue[3].data[3] == 3 && uirep_queue[10].op == UIREP_OP_CALL);
    uirep_queue_count = 0;
    ev[0] = 0x10;
    /* so does another family's part (a station plan's) */
    assert(uibulk_hold_set(1) && uirep_push(UIREP_OP_QUEUE, ev, 15) && uibulk.held == 1);
    unsigned char part[8] = {1, 0, 1};
    assert(!uibulk_keeps(UIBUILD_OP_PART) && !uibulk_keeps(UIFAC_OP_PART) && !uibulk_keeps(UIBULK_OP_PART));
    assert(uibulk_hold_push(UIBUILD_OP_PART, part, 8) == 0 && uirep_queue_count == 1 && !uibulk.holding);
    uirep_queue_count = 0;
    /* the take names a create's predicted index */
    unsigned char create[24] = {UIREP_H_CREATE3, 3, 0};
    create[20] = 7;
    assert(uibulk_hold_set(1) && uirep_push(UIREP_OP_QUEUE, create, 24) &&
           uirep_push(UIREP_OP_QUEUE_PARAM, ev, 15));
    char text[1024];
    int n = uibulk_held_text(text, sizeof(text));
    assert(n > 0 && strstr(text, "68:") == text && strstr(text, ":7;69:") && text[n - 1] == ':');
    assert(uibulk_held_text(text, 10) == -1);
    /* a hold nobody closed goes out as it is after UIBULK_HOLD_STEPS steps */
    uibulk_take_check(100 + UIBULK_HOLD_STEPS + 40); /* a section's tick runs ahead: not counted */
    assert(uibulk.held == 2 && !uirep_queue_count);
    stats.issued = 100 + UIBULK_HOLD_STEPS;
    uibulk_take_check(stats.issued);
    assert(uibulk.held == 2 && !uirep_queue_count);
    stats.issued = 101 + UIBULK_HOLD_STEPS;
    uibulk_take_check(stats.issued);
    assert(!uibulk.held && uirep_queue_count == 2 && uibulk.stale == 1);
    stats.issued = 100;
    uirep_queue_count = 0;
}
/* Records of 1, 2, 50 and 300 ships: parts in the queue, whole and checked on the receiver at the last part;
 * no room for every part: nothing goes, the held events stay. */
static void test_ui_bulk_records(void) {
    unsigned char *record = test_ui_bulk_buf;
    const unsigned sizes[4] = {1, 2, 50, 300};
    for (unsigned c = 0; c < 4; c++) {
        unsigned length = 0;
        test_ui_bulk_record(sizes[c], record, &length);
        assert(uibulk_hold_set(1) && uirep_push(UIREP_OP_QUEUE, test_ui_bulk_ev, 15));
        const char *why = NULL;
        const unsigned parts = uibulk_commit(record, length, &why);
        assert(parts == (length + UIBULK_CHECK + UIBULK_PART_DATA - 1u) / UIBULK_PART_DATA);
        assert(uirep_queue_count == parts && !uibulk.held && !uibulk.holding);
        for (unsigned i = 0; i < parts; i++) {
            assert(uirep_queue[i].length <= UIREP_EVENT_FIT);
        }
        const unsigned char *got = NULL;
        unsigned size = 0;
        int last = -9;
        test_ui_bulk_part_events(0, parts - 1, 2, 500, &got, &size, &last);
        assert(parts == 1 ||
               (last == 0 && uibulk_in_flight() == 2)); /* a hot join waits while it is partial */
        test_ui_bulk_part_events(parts - 1, 1, 2, 500 + parts, &got, &size, &last);
        assert(last == 1 && size == length && !memcmp(got, record, length) && !uibulk_in_flight());
        uirep_queue_count = 0;
    }
    assert(uibulk.batches_in == 4);
    unsigned length = 0;
    test_ui_bulk_record(300, record, &length);
    const char *why = NULL;
    assert(uibulk_hold_set(1) && uirep_push(UIREP_OP_QUEUE, test_ui_bulk_ev, 15));
    uirep_queue_count = UIREP_QUEUE - 3;
    assert(!uibulk_commit(record, length, &why) && !strcmp(why, "room") && uibulk.held == 1);
    uirep_queue_count = 0;
    assert(!uibulk_commit(record, 0, &why) && !strcmp(why, "too_long"));
    assert(!uibulk_commit(record, UIBULK_RECORD_MAX + 1, &why) && !strcmp(why, "too_long"));
    uibulk_release_held();
    assert(uirep_queue_count == 1);
    uirep_queue_count = 0;
}
/* Two players' records at once (each slot its own), a torn one, an altered one, a sender gone mid-record. */
static void test_ui_bulk_receivers(void) {
    unsigned char *record = test_ui_bulk_buf;
    unsigned length = 0;
    test_ui_bulk_record(50, record, &length);
    const char *why = NULL;
    assert(uibulk_hold_set(1) && uirep_push(UIREP_OP_QUEUE, test_ui_bulk_ev, 15));
    const unsigned parts = uibulk_commit(record, length, &why);
    const unsigned char *got = NULL;
    unsigned size = 0;
    int last = -9;
    test_ui_bulk_part_events(0, 2, 2, 600, &got, &size, &last);
    test_ui_bulk_part_events(0, 2, 3, 600, &got, &size, &last);
    assert(last == 0 && uibulk_in_flight() == 2);
    test_ui_bulk_part_events(2, parts - 2, 3, 602, &got, &size, &last);
    assert(last == 1 && size == length && !memcmp(got, record, length) && uibulk_in_flight() == 2);
    test_ui_bulk_part_events(2, parts - 2, 2, 602, &got, &size, &last);
    assert(last == 1 && size == length && !memcmp(got, record, length) && !uibulk_in_flight());
    /* torn: a part missing drops the record, the same everywhere; the next record comes whole */
    const LONG64 dropped = uibulk.dropped;
    test_ui_bulk_part_events(0, 1, 2, 700, &got, &size, &last);
    test_ui_bulk_part_events(2, 1, 2, 701, &got, &size, &last);
    assert(last == -1 && uibulk.dropped == dropped + 1 && !uibulk_in_flight());
    test_ui_bulk_part_events(0, parts, 2, 710, &got, &size, &last);
    assert(last == 1);
    /* altered on the way: the check drops it */
    uirep_queue[1].data[20] ^= 1;
    test_ui_bulk_part_events(0, parts, 2, 720, &got, &size, &last);
    assert(last == -1 && uibulk.dropped == dropped + 2);
    uirep_queue[1].data[20] ^= 1;
    /* the sender gone mid-record: swept after UIBULK_RX_STALL steps, at the same step on every client */
    test_ui_bulk_part_events(0, parts - 1, 4, 800, &got, &size, &last);
    const uint64_t at = 800 + parts - 2;
    assert(uibulk_in_flight() == 4 && !uibulk_sweep(at + UIBULK_RX_STALL - 1) && uibulk_in_flight() == 4);
    assert(uibulk_sweep(at + UIBULK_RX_STALL) == 1u << 3 && !uibulk_in_flight() &&
           uibulk.dropped == dropped + 3);
    uirep_queue_count = 0;
}
/* The section rule of a part, and the hold's own limit: an event past it is refused, nothing else lost. */
static void test_ui_bulk_rules(void) {
    const char *why = NULL;
    unsigned char p[UIREP_EVENT_FIT + 1] = {1, 0, 0, 1, 0};
    assert(!uibulk_event_ok(2, p, UIBULK_PART_HEAD + 3, &why) && !strcmp(why, "ui_bulk")); /* no check */
    assert(uibulk_event_ok(2, p, UIBULK_PART_HEAD + UIBULK_CHECK, &why));
    p[3] = 0; /* no parts */
    why = NULL;
    assert(!uibulk_event_ok(2, p, UIBULK_PART_HEAD + UIBULK_CHECK, &why));
    p[3] = 1;
    p[1] = 1; /* index past count */
    why = NULL;
    assert(!uibulk_event_ok(2, p, UIBULK_PART_HEAD + UIBULK_CHECK, &why));
    p[1] = 0;
    why = NULL;
    assert(!uibulk_event_ok(2, p, UIREP_EVENT_FIT + 1, &why));
    uibulk.armed = 0;
    why = NULL;
    assert(!uibulk_event_ok(2, p, UIBULK_PART_HEAD + UIBULK_CHECK, &why));
    uibulk.armed = 1;
    uint16_t c = 0;
    unsigned char s[UIREP_HEAD + 2 + UIBULK_PART_HEAD + UIBULK_CHECK] = {
            UIREP_VERSION, 1, 0, 1, UIBULK_OP_PART, UIBULK_PART_HEAD + UIBULK_CHECK, 1, 0, 0, 1, 0};
    why = NULL;
    assert(uirep_section_ok(2, s, sizeof(s), &c, &why));
    assert(uibulk_hold_set(1));
    for (unsigned i = 0; i < UIBULK_HOLD_MAX; i++) {
        assert(uirep_push(UIREP_OP_QUEUE, test_ui_bulk_ev, 15));
    }
    const LONG64 refused = uirep_refused;
    assert(!uirep_push(UIREP_OP_QUEUE, test_ui_bulk_ev, 15));
    assert(uirep_refused == refused + 1 && uibulk.held == UIBULK_HOLD_MAX);
    uibulk.held = 0;
    uibulk.holding = 0;
    char status[640];
    assert(uibulk_status(status, sizeof(status)) > 0 && strstr(status, "ui_bulk=armed"));
}
static void test_ui_bulk(void) {
    const int saved_armed = uirep_armed, saved_capturing = pstk_capturing;
    const uint64_t saved_issued = stats.issued, saved_start = pstk_capture_start, saved_stop = pilot_stop;
    const unsigned saved_head = uirep_queue_head, saved_count = uirep_queue_count;
    uirep_armed = 1;
    pstk_capturing = 1;
    pstk_capture_start = 1;
    stats.issued = 100;
    pilot_stop = 1000000;
    uirep_queue_head = 0;
    uirep_queue_count = 0;
    uibulk.armed = 0;
    test_ui_bulk_hold();
    test_ui_bulk_records();
    test_ui_bulk_receivers();
    test_ui_bulk_rules();
    uibulk_reset();
    uibulk.armed = 0;
    while (uirep_refusal_tail != uirep_refusal_head) {
        ++uirep_refusal_tail;
    }
    uirep_armed = saved_armed;
    pstk_capturing = saved_capturing;
    stats.issued = saved_issued;
    pstk_capture_start = saved_start;
    pilot_stop = saved_stop;
    uirep_queue_head = saved_head;
    uirep_queue_count = saved_count;
}
