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
    /* The controller's last floor and its current ground state are distinct during a fall. */
    {
        static unsigned char fpc[0x400], wrapper[0x30];
        const uint64_t floor_id = 123;
        const float vy = -3.5f;
        assert(blook_floor(NULL, out, sizeof(out)) > 0 && !strcmp(out, "floor=unknown"));
        p = wrapper;
        memcpy(fpc + VSC_FPC_CHARACTER, &p, 8);
        p = scene;
        memcpy(wrapper + 8, &p, 8);
        p = object;
        memcpy(fpc + X4_OFF_FIRST_PERSON_CONTROLLER_FLOOR, &p, 8);
        memcpy(object + 8, &floor_id, 8);
        fpc[RFOOT_FPC_GROUND] = 1;
        assert(blook_floor(fpc, out, sizeof(out)) > 0 &&
               strstr(out, "floor=r123:- grounded=1 vy=0.00 fpc=A:"));
        fpc[RFOOT_FPC_GROUND] = 0;
        memcpy(fpc + RFOOT_FPC_VSPEED, &vy, 4);
        assert(blook_floor(fpc, out, sizeof(out)) > 0 && strstr(out, "floor=r123:- grounded=0 vy=-3.50"));
        memset(object + 8, 0, 8);
    }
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
    /* gate.body_tree's entry: the located body as scene and motion, the empty record '-' */
    {
        char tree[BTREE_TEXT];
        size_t used = 0;
        unsigned entries = 0;
        tree[0] = 0;
        btree_one(object, 0, 2, tree, sizeof(tree), &used, &entries);
        assert(entries == 1 && !strcmp(tree, "0r0:?:a0:A2/-_"));
    }
    /* a body whose user data is another record's is none; so is a trigger record of another owner */
    p = trecord;
    memcpy(body + 0x50, &p, 8);
    p = record;
    memcpy(trecord, &p, 8);
    assert(blook_text(object, out, sizeof(out)) && !strcmp(out, "0:none 1:none"));
    /* body_tree names the refusing check and the record's scene: the body slot's user data (b), in A */
    {
        char tree[BTREE_TEXT];
        size_t used = 0;
        unsigned entries = 0;
        tree[0] = 0;
        btree_one(object, 0, 2, tree, sizeof(tree), &used, &entries);
        assert(!strcmp(tree, "0r0:?:a0:bA/-_"));
        id = 0xffffffffu;
        memcpy(xbody + 8, &id, 4);
        used = 0;
        entries = 0;
        btree_one(object, 0, 2, tree, sizeof(tree), &used, &entries);
        assert(!strcmp(tree, "0r0:?:a0:iA/-_"));
    }
    memcpy(X4P(0x38f0748u), &saved_a, 8);
    printf("body look: a ship's record and a trigger's to their Jolt bodies (scene, motion, position), broken chains none PASS\n");
}
