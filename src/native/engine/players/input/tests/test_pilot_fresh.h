/* players/input/pilot_fresh.h on fake engine memory, as slots 1, 2, 3 and 8's client: the cursor read again goes into the proposal and
 * the own copy and nowhere else; a menu, a window behind, direct mouse steering, a record without a cursor, another step's, a
 * proposal that is not this record's, another controller in its place and a fault leave everything as it was. */
static unsigned char tfresh_vtable_tag[16], tfresh_input[0x9200], tfresh_object[64], *tfresh_flight;
static float tfresh_value[3];
static unsigned tfresh_calls, tfresh_fault, tfresh_flight_seen;
static void tfresh_original(void *controller) {
    assert(controller == (void *)tfresh_object);
    ++tfresh_calls;
    tfresh_flight_seen = *tfresh_flight;
    if (tfresh_fault) {
        *(volatile int *)(uintptr_t)8 = 1;
    }
    memcpy(pnat_base + 0x2f4b738, tfresh_value, sizeof(tfresh_value));
}
static unsigned tfresh_make(uint64_t tick, unsigned flags, char *blob, const char *before,
                            const char *after) {
    pstk_record r;
    memset(&r, 0, sizeof(r));
    r.flags = (unsigned char)flags;
    r.capture16 = (uint16_t)tick;
    r.count = 1;
    r.events[0] = (pstk_event){PSTK_STATE, 0xd, 1};
    if (flags & PSTK_FLAG_CURSOR) {
        r.cursor[0] = 0.1f;
        r.cursor[1] = 0.2f;
    }
    pstk_local *l = &pstk_locals[tick % PSTK_RING];
    memset(l, 0, sizeof(*l));
    l->capture = tick;
    l->apply = tick + pilot_delay;
    l->length = pstk_encode(&r, l->bytes);
    l->used = 1;
    int n = sprintf(blob, "4d01%s53%02x", before, l->length);
    for (unsigned i = 0; i < l->length; i++) {
        n += sprintf(blob + n, "%02x", l->bytes[i]);
    }
    strcpy(blob + n, after);
    return l->length;
}
static void test_pilot_fresh(void) {
    unsigned char *const base_was = pnat_base;
    const pnat_fns fns_was = pnat_fn;
    const uint64_t issued_was = stats.issued;
    const int adaptive_was = wire_adaptive, forced_was = pstk_focus_forced;
    const LONG live_was = pnat_live;
    const int capturing_was = pstk_capturing, active_was = pstk_local_active;
    const unsigned slot_was = pstk_capture_slot, delay_was = pilot_delay;
    unsigned char *region = VirtualAlloc(NULL, TEST_PNAT_REGION, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(region);
    void *p = tfresh_input;
    char blob[GATE_BLOB_HEX_MAX + 1], kept[GATE_BLOB_HEX_MAX + 1];
    pnat_base = region;
    pnat_fn.cursor_original = tfresh_original;
    memcpy(region + PNAT_INPUT, &p, 8);
    tfresh_flight = region + PNAT_FLIGHT;
    wire_adaptive = 1;
    pstk_focus_forced = 1;
    pnat_live = 1;
    pilot_delay = 9;
    static const unsigned slots[] = {1, 2, 3, 8};
    for (unsigned j = 0; j < 4; j++) {
        pstk_capturing = 1;
        pstk_capture_slot = slots[j];
        pstk_local_active = 1;
        pstk_scope_slot = 0;
        pfresh_on = 1;
        pfresh_why = "-";
        pfresh_read = pfresh_changed = pfresh_refused = 0;
        memset(tfresh_input, 0, sizeof(tfresh_input));
        tfresh_input[0x9053] = tfresh_input[0x9056] = tfresh_input[0x9062] = 1;
        p = tfresh_vtable_tag;
        memcpy(tfresh_object, &p, 8);
        float *out = (float *)(region + 0x2f4b738);
        out[0] = 7;
        out[1] = 8;
        out[2] = 9;
        *tfresh_flight = 0;
        tfresh_value[0] = -0.5f;
        tfresh_value[1] = 0.25f;
        tfresh_value[2] = 0.125f;
        tfresh_calls = 0;
        stats.issued = 70;
        pfresh_note(tfresh_object);
        /* Read again: the proposal and the own copy carry it, the sections around it and the engine are as they were. */
        tfresh_make(70, PSTK_FLAG_CURSOR | PSTK_FLAG_ACTIVE, blob, "5503010203", "560101");
        strcpy(kept, blob);
        pfresh_seal(70, blob);
        pstk_record r;
        const pstk_local *l = &pstk_locals[70 % PSTK_RING];
        assert(tfresh_calls == 1 && tfresh_flight_seen == 1 && !*tfresh_flight && out[0] == 7 &&
               out[1] == 8 && out[2] == 9 && pfresh_changed == 1);
        assert(pstk_decode(l->bytes, l->length, &r) && !memcmp(r.cursor, tfresh_value, 12) && r.count == 1 &&
               r.events[0].id == 0xd);
        assert(strlen(blob) == strlen(kept) && !strncmp(blob, kept, 18 + 8) &&
               !strcmp(blob + 18 + 32, kept + 18 + 32) && strcmp(blob, kept));
        {
            unsigned char b[256];
            unsigned n = 0;
            assert(pearly_unhex(blob + 18, 2 * l->length, b, sizeof(b), &n) && n == l->length &&
                   !memcmp(b, l->bytes, n));
        }
        strcpy(kept, blob);
        pfresh_seal(70, blob);
        assert(pfresh_read == 2 && pfresh_changed == 1 && !strcmp(blob, kept)); /* the same again */
/* Left as it was. */
#define TFRESH_SAME(why)                                                                               \
    do {                                                                                               \
        tfresh_make(70, flags, blob, "", "");                                                          \
        strcpy(kept, blob);                                                                            \
        const unsigned calls = tfresh_calls;                                                           \
        const uint64_t changed = pfresh_changed;                                                       \
        pfresh_seal(70, blob);                                                                         \
        assert(!strcmp(blob, kept) && tfresh_calls == calls && pfresh_changed == changed && (why)[0]); \
    } while (0)
        unsigned flags = PSTK_FLAG_CURSOR | PSTK_FLAG_ACTIVE;
        pstk_local_active = 0;
        TFRESH_SAME("a menu");
        pstk_local_active = 1;
        pstk_focus_forced = -1;
        TFRESH_SAME("a window behind");
        pstk_focus_forced = 1;
        tfresh_input[0x9053] = 0;
        TFRESH_SAME("no cursor steering");
        tfresh_input[0x9053] = 1;
        tfresh_input[0x9056] = 0;
        tfresh_input[0x9058] = 1;
        TFRESH_SAME("direct mouse steering");
        tfresh_input[0x9056] = 1;
        tfresh_input[0x9058] = 0;
        tfresh_input[0x9062] = 0;
        TFRESH_SAME("controls off");
        tfresh_input[0x9062] = 1;
        tfresh_input[0x9059] = 1;
        TFRESH_SAME("the cursor shown");
        tfresh_input[0x9059] = 0;
        flags = PSTK_FLAG_ACTIVE;
        TFRESH_SAME("no cursor in the record");
        flags = PSTK_FLAG_CURSOR | PSTK_FLAG_ACTIVE;
        pfresh_on = 0;
        TFRESH_SAME("off");
        pfresh_on = 1;
        wire_adaptive = 0;
        TFRESH_SAME("another protocol");
        wire_adaptive = 1;
        pstk_capturing = 0;
        TFRESH_SAME("not capturing");
        pstk_capturing = 1;
        pnat_live = 0;
        TFRESH_SAME("not live");
        pnat_live = 1;
        pfresh_tick = 69;
        TFRESH_SAME("no update this step");
        pfresh_tick = 70;
        p = tfresh_vtable_tag + 1;
        memcpy(tfresh_object, &p, 8);
        TFRESH_SAME("another object there");
        p = tfresh_vtable_tag;
        memcpy(tfresh_object, &p, 8);
        tfresh_make(70, flags, blob, "", "");
        pfresh_seal(71, blob);
        assert(pfresh_changed == 1);
        /* A proposal without this record, with other bytes in it, or cut short. */
        {
            const uint64_t refused = pfresh_refused;
            char other[GATE_BLOB_HEX_MAX + 1];
            strcpy(other, "");
            pfresh_seal(70, other);
            assert(!other[0]);
            strcpy(other, "4d015503010203");
            pfresh_seal(70, other);
            assert(!strcmp(other, "4d015503010203"));
            strcpy(other, blob);
            other[6 + 8] = other[6 + 8] == '0' ? '1' : '0';
            strcpy(kept, other);
            pfresh_seal(70, other);
            assert(!strcmp(other, kept));
            strcpy(other, blob);
            other[strlen(other) - 2] = 0;
            strcpy(kept, other);
            pfresh_seal(70, other);
            assert(!strcmp(other, kept) && pfresh_refused == refused + 4 && pfresh_changed == 1);
        }
        /* Not a number: not sent. A fault: the end of it, the engine as it was. */
        tfresh_value[0] = NAN;
        strcpy(kept, blob);
        pfresh_seal(70, blob);
        assert(!strcmp(blob, kept) && pfresh_changed == 1 && out[0] == 7);
        tfresh_value[0] = -0.5f;
        tfresh_fault = 1;
        pfresh_seal(70, blob);
        tfresh_fault = 0;
        assert(!strcmp(blob, kept) && !pfresh_on && !strcmp(pfresh_why, "fault") && !*tfresh_flight &&
               out[0] == 7 && out[1] == 8 && out[2] == 9);
        char text[128];
        assert(pfresh_status(text, sizeof(text)) && strstr(text, " fresh=0/") && !pfresh_status(text, 4));
    }
    memset(pstk_locals, 0, sizeof(pstk_locals));
    pfresh_on = 1;
    pfresh_why = "-";
    pfresh_read = pfresh_changed = pfresh_refused = pfresh_tick = 0;
    pfresh_controller = pfresh_vtable = NULL;
    pnat_base = base_was;
    pnat_fn = fns_was;
    stats.issued = issued_was;
    wire_adaptive = adaptive_was;
    pstk_focus_forced = forced_was;
    pnat_live = live_was;
    pstk_capturing = capturing_was;
    pstk_local_active = active_was;
    pstk_capture_slot = slot_was;
    pilot_delay = delay_was;
    VirtualFree(region, 0, MEM_RELEASE);
    printf("pilot fresh: the cursor read again before the report, left alone in menus and the rest, slots 1 2 3 8 tests PASS\n");
}
