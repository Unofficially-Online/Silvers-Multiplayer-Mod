/* native_gate_ik_diag (diagnostics/traces/ik_diag.h): a planted object, container, skeleton and two groups of joints through the
 * hot join's walk: the joint text (group, index, value, time, rate, target), no skeleton, a joint with a foreign vbtable
 * refused. */
static void test_ik_diag(void) {
    _Alignas(16) static unsigned char object[0x300], container[0x60], skeleton[0x40], joints[3][0x680];
    memset(object, 0, sizeof(object));
    memset(container, 0, sizeof(container));
    memset(skeleton, 0, sizeof(skeleton));
    memset(joints, 0, sizeof(joints));
    uintptr_t groups[2][3];
    groups[0][0] = (uintptr_t)joints[0];
    groups[0][1] = (uintptr_t)joints[2];
    groups[0][2] = groups[0][1]; /* group 0: joints 0 and 1 */
    groups[1][0] = (uintptr_t)joints[2];
    groups[1][1] = (uintptr_t)joints[2] + 0x680;
    groups[1][2] = groups[1][1]; /* group 1: joint 2 */
    void *p = container;
    memcpy(object + 0x208, &p, 8);
    p = skeleton;
    memcpy(container + 0x48, &p, 8);
    uintptr_t vec[2] = {(uintptr_t)groups[0], (uintptr_t)groups[2]};
    memcpy(skeleton + 0x10, vec, 16);
    for (unsigned j = 0; j < 3; j++) {
        const uintptr_t vbt = (uintptr_t)X4P(JOIN_IKV_VBT);
        memcpy(joints[j], &vbt, 8);
        const float value = 0.25f * (float)(j + 1), rate = 1.5f, target = -0.5f;
        const double time = 38.5 + j;
        memcpy(joints[j] + 0x08, &value, 4);
        memcpy(joints[j] + 0x10, &time, 8);
        memcpy(joints[j] + 0x18, &rate, 4);
        memcpy(joints[j] + 0x1c, &target, 4);
    }
    assert(ikd_joints(object) == 1);
    assert(!strcmp(
            ikd_text,
            "0,0,3e800000,4043400000000000,3fc00000,bf000000 0,1,3f000000,4043c00000000000,3fc00000,bf000000 "
            "1,0,3f400000,4044400000000000,3fc00000,bf000000"));
    {
        unsigned char none[0x300];
        memset(none, 0, sizeof(none));
        assert(ikd_joints(none) == 0 && ikd_used == 0);
    } /* no container */
    {
        const uintptr_t other = (uintptr_t)X4P(JOIN_IKV_VBT) + 8;
        memcpy(joints[1], &other, 8);
        assert(ikd_joints(object) == -1 && join_ikv_why == 4 && ikd_used == 0); /* refused before any text */
        const uintptr_t vbt = (uintptr_t)X4P(JOIN_IKV_VBT);
        memcpy(joints[1], &vbt, 8);
    }
    assert(ikd_joints(object) == 1 && ikd_used > 0);
    printf("ik diag: the joints of a planted skeleton (group, index, value, time, rate, target), none, a foreign vbtable refused PASS\n");
}
/* native_gate_object_watch (diagnostics/traces/ik_diag.h owatch_words): a pointer to a component with a portable key reads as its key, a
 * pointer elsewhere as "p", a value or an unreadable address in hex; through +via the pointed-to words; refusals. */
static void test_object_watch(void) {
    world_identity_entry *prior = world_identities;
    unsigned prior_count = world_identity_count;
    LONG prior_sealed = world_identity_sealed;
    world_identities = VirtualAlloc(NULL, sizeof(*world_identities) * WORLD_IDENTITY_CAPACITY,
                                    MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(world_identities);
    world_identity_count = 0;
    world_identity_sealed = 0;
    assert(world_identity_record(0x6161, 0xa3153));
    _Alignas(16) static unsigned char object[0x400], component[0x40], other[0x40], helper[0x40];
    memset(object, 0, sizeof(object));
    memset(component, 0, sizeof(component));
    memset(other, 0, sizeof(other));
    memset(helper, 0, sizeof(helper));
    *(uint64_t *)(component + 8) = 0x6161;
    *(uint64_t *)(other + 8) = 0x7777; /* a component with a saved ID; one without */
    unsigned char *noaccess = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_NOACCESS);
    assert(noaccess);
    *(void **)(object + 0x300) = component;
    *(void **)(object + 0x308) = other;
    *(uint64_t *)(object + 0x310) = 0x4040000000000000ull;
    *(void **)(object + 0x318) = helper;
    *(void **)(object + 0x320) = noaccess;
    *(void **)(helper + 0x10) = component;
    *(uint64_t *)(helper + 0x18) = 11;
    char out[OWATCH_TEXT];
    assert(owatch_words(object, 0x300, 4, NULL, 0, 0, out, sizeof(out)) &&
           !strcmp(out, "k00000000000a3153,p,4040000000000000,p"));
    {
        char hex[32];
        snprintf(hex, sizeof(hex), "%llx", (unsigned long long)(uintptr_t)noaccess);
        assert(owatch_words(object, 0x320, 1, NULL, 0, 0, out, sizeof(out)) && !strcmp(out, hex));
    } /* unreadable: its value */
    {
        unsigned via[OWATCH_VIA];
        assert(owatch_via("318", via) == 1 && via[0] == 0x318);
        assert(owatch_words(object, 0x10, 2, via, 1, 0, out, sizeof(out)) &&
               !strcmp(out, "k00000000000a3153,b"));
        *(void **)(helper + 0x20) = object;
        assert(owatch_via("318,20,318", via) == 3 &&
               owatch_words(object, 0x10, 1, via, 3, 0, out, sizeof(out)) &&
               !strcmp(out, "k00000000000a3153"));
        assert(owatch_via("", via) == 0 && owatch_via(NULL, via) == 0 && owatch_via("1,2,3,4,5", via) == -1 &&
               owatch_via("x", via) == -1 && owatch_via("10001", via) == -1 && owatch_via("8,", via) == -1);
        via[0] = 0x328;
        assert(!owatch_words(object, 0x10, 2, via, 1, 0, out, sizeof(out)));
    } /* via a null word */
    assert(!owatch_words(object, 0, 0, NULL, 0, 0, out, sizeof(out)) &&
           !owatch_words(object, 0, 65, NULL, 0, 0, out, sizeof(out)) &&
           !owatch_words(NULL, 0, 1, NULL, 0, 0, out, sizeof(out)));
    assert(!owatch_words(object, 0x300, 40, NULL, 0, 0, out, 64));
    {
        char hex[64];
        snprintf(hex, sizeof(hex), "%llx,%llx", (unsigned long long)(uintptr_t)component,
                 (unsigned long long)(uintptr_t)other);
        assert(owatch_words(object, 0x300, 2, NULL, 0, 1, out, sizeof(out)) && !strcmp(out, hex));
    } /* raw: every word in hex */ /* the text full */
    /* native_gate_weapon_check refusals (no X4 code here): an object that is no weapon or turret; a turret whose slots lie outside
     * the image. */
    {
        float frame[32];
        unsigned char arc = 9;
        *(uintptr_t *)object = (uintptr_t)(X4P(0x4000));
        assert(wchk_call(object, component, frame, &arc) == 0 && arc == 9);
        *(uintptr_t *)object = (uintptr_t)(X4P(WCHK_TURRET_VT));
        *(uintptr_t *)(X4P(WCHK_TURRET_VT) + WCHK_FRAME_SLOT) = (uintptr_t)helper;
        *(uintptr_t *)(X4P(WCHK_TURRET_VT) + WCHK_ARC_SLOT) = (uintptr_t)helper;
        assert(wchk_call(object, component, frame, &arc) == 0 && arc == 9);
        *(uintptr_t *)(X4P(WCHK_TURRET_VT) + WCHK_FRAME_SLOT) = 0;
        *(uintptr_t *)(X4P(WCHK_TURRET_VT) + WCHK_ARC_SLOT) = 0;
        *(uintptr_t *)object = 0;
    }
    VirtualFree(noaccess, 0, MEM_RELEASE);
    VirtualFree(world_identities, 0, MEM_RELEASE);
    world_identities = prior;
    world_identity_count = prior_count;
    world_identity_sealed = prior_sealed;
    printf("object watch: words as portable keys, addresses, values; through a pointer; refusals; weapon check refusals PASS\n");
}
