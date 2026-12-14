/* gate.body_look (determinism/physics/body_look.h), on owned memory: the record chain to the Jolt body for +0x260 and a trigger's
 * +0x410, the scene named from the image's A, no anchor (no wanted position), a broken chain read as none, the trigger's
 * part left out when it has none. */
static void test_body_look(void) {
    static unsigned char object[0x420], record[0x80], trecord[0x80], xbody[0x10], txbody[0x10], scene[0x48],
            system_[0x1c0], iface[0x10], manager[0x18], body[0x80], tbody[0x80];
    static unsigned char *bodies[4];
    memset(object, 0, sizeof(object));
    memset(record, 0, sizeof(record));
    memset(trecord, 0, sizeof(trecord));
    memset(scene, 0, sizeof(scene));
    memset(body, 0, sizeof(body));
    memset(tbody, 0, sizeof(tbody));
    unsigned char *p;
    uint32_t id = 2, tid = 3;
    uint64_t count = 4;
    p = record;
    memcpy(object + 0x260, &p, 8);
    p = object;
    memcpy(record, &p, 8);
    p = xbody;
    memcpy(record + 0x10, &p, 8);
    memcpy(xbody + 8, &id, 4);
    p = scene;
    memcpy(record + 0x18, &p, 8);
    p = system_;
    memcpy(scene + 0x20, &p, 8);
    p = iface;
    memcpy(system_ + 0x1b8, &p, 8);
    p = manager;
    memcpy(iface + 8, &p, 8);
    memcpy(manager, &count, 8);
    p = (unsigned char *)bodies;
    memcpy(manager + 0x10, &p, 8);
    bodies[2] = body;
    memcpy(body + 0x70, &id, 4);
    p = record;
    memcpy(body + 0x50, &p, 8);
    body[0x78] = 2;
    {
        const float at[3] = {1.5f, -2.0f, 300.5f};
        memcpy(body, at, 12);
    }
    void *saved_a = NULL;
    memcpy(&saved_a, X4P(0x38f0748u), 8);
    {
        void *a = scene;
        memcpy(X4P(0x38f0748u), &a, 8);
    }
    char out[BLOOK_TEXT];
    assert(blook_text(object, out, sizeof(out)));
    assert(!strcmp(out, "0:A@none m=2 pos=1.5,-2.0,300.5 want=none 1:none"));
    /* the trigger's record: a static body in the same scene */
    p = trecord;
    memcpy(object + BLOOK_TRIGGER, &p, 8);
    p = object;
    memcpy(trecord, &p, 8);
    p = txbody;
    memcpy(trecord + 0x10, &p, 8);
    memcpy(txbody + 8, &tid, 4);
    p = scene;
    memcpy(trecord + 0x18, &p, 8);
    bodies[3] = tbody;
    memcpy(tbody + 0x70, &tid, 4);
    p = trecord;
    memcpy(tbody + 0x50, &p, 8);
    tbody[0x78] = 0;
    {
        const float at[3] = {-4000.0f, 0.0f, 12.5f};
        memcpy(tbody, at, 12);
    }
    assert(blook_text(object, out, sizeof(out)));
    assert(!strcmp(
            out,
            "0:A@none m=2 pos=1.5,-2.0,300.5 want=none 1:none t:A@none m=0 pos=-4000.0,0.0,12.5 want=none"));
    /* a body whose user data is another record's is none; so is a trigger record of another owner */
    p = trecord;
    memcpy(body + 0x50, &p, 8);
    p = record;
    memcpy(trecord, &p, 8);
    assert(blook_text(object, out, sizeof(out)) && !strcmp(out, "0:none 1:none"));
    memcpy(X4P(0x38f0748u), &saved_a, 8);
    printf("body look: a ship's record and a trigger's to their Jolt bodies (scene, motion, position), broken chains none PASS\n");
}
