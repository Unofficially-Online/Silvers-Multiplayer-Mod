/* The synthetic call uses the same register layout as the pinned look hook.
 * Check both returned box pointers and the return to the original caller. */
static const float test_tlook_x4_box[8]
        __attribute__((aligned(16))) = {0.1f, 0.85f, 0.1f, 0.0f, 0.02f, 0.93f, -0.01f, 0.0f};
static unsigned test_tlook_slot_calls;
static const float *test_tlook_slot(void *npc) {
    (void)npc;
    ++test_tlook_slot_calls;
    return test_tlook_x4_box;
}
typedef const float *(*test_tlook_thunk_fn)(void *npc, float *at, void *fpc, const float **rdi_out);
static unsigned char *test_tlook_thunk(unsigned char *p, unsigned char **back) {
    static const unsigned char in[24] = {0x53, 0x55, 0x56, 0x57, 0x48, 0x83, 0xec, 0x28,
                                         0x4c, 0x89, 0x4c, 0x24, 0x20, 0x48, 0x8b, 0xd9,
                                         0x48, 0x8d, 0x6a, 0x70, 0x49, 0x8b, 0xf0, 0x48};
    static const unsigned char out[17] = {0x48, 0x8b, 0x4c, 0x24, 0x20, 0x48, 0x89, 0x39, 0x48,
                                          0x83, 0xc4, 0x28, 0x5f, 0x5e, 0x5d, 0x5b, 0xc3};
    memcpy(p, in, 24);
    p[24] = 0xb8;
    p[33] = 0xff;
    p[34] = 0xe0;
    memcpy(p + 35, out, 17);
    *back = p + 35;
    return p;
}
static unsigned char *test_tlook_make_stub(void) {
    unsigned char *code = VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    assert(code);
    unsigned char *back = NULL, *const thunk = test_tlook_thunk(code, &back), *const stub = code + 0x100;
    const unsigned size = tlook_stub_write(stub, back);
    assert(size <= TLOOK_STUB_SIZE);
    {
        const void *s = stub;
        memcpy(code + 25, &s, 8);
    }
    FlushInstructionCache(GetCurrentProcess(), code, 0x1000);
    {
        static const unsigned char head[10] = {0x48, 0x8b, 0xcb, 0x48, 0x8d, 0x55, 0x90, 0x4c, 0x8b, 0xc6};
        assert(!memcmp(stub, head, 10) && stub[10] == 0x48 && stub[11] == 0xb8);
        const void *fn = NULL;
        memcpy(&fn, stub + 12, 8);
        assert(fn == (const void *)tlook_box_for);
        static const unsigned char call[5] = {0xff, 0xd0, 0x48, 0x8b, 0xf8};
        assert(!memcmp(stub + 20, call, 5) && stub[25] == 0xff && stub[26] == 0x25);
    }
    return thunk;
}
/* Run the hook with a synthetic NPC, a controller and a single player in a stand-in universe. */
static void test_tlook_boxes(unsigned char *thunk) {
    static void *vtable[0x14c0 / 8 + 1];
    static unsigned char npc[0x20], fpc[0x80], universe[0x240], player[0x210];
    static const float empty[8] __attribute__((aligned(16)));
    unsigned char *at_universe = universe, *p = player, *f = fpc;
    vtable[0x14c0 / 8] = (void *)test_tlook_slot;
    {
        void **v = vtable;
        memcpy(npc, &v, 8);
    }
    {
        const uint64_t id = 0x8000000000000047ULL;
        memcpy(npc + 8, &id, 8);
    }
    memcpy(universe + 0x230, &p, 8);
    memcpy(player + 0x200, &f, 8);
    {
        const float z[3] = {0.6f, 0.1f, 0.79f};
        memcpy(fpc + 0x50, z, 12);
    }
    tlook_empty = empty;
    tlook_universe = (unsigned char *const volatile *)&at_universe;
    __attribute__((aligned(16))) float place[4] = {-1.5f, 0.02f, -12.6f, 0.0f};
    const float *rdi = NULL, *rax;
    const test_tlook_thunk_fn run = (test_tlook_thunk_fn)(void *)thunk;
    /* on: the standing figure's box, whatever X4's is; X4's asked once a call */
    tlook_mode = TLOOK_ON;
    stats.issued = 4415;
    rax = run(npc, place, fpc, &rdi);
    assert(rax == tlook_box && rdi == tlook_box && ((uintptr_t)rdi & 15u) == 0 &&
           test_tlook_slot_calls == 1 && tlook_calls == 1 && tlook_held == 1 && !tlook_empties);
    assert(tlook_box[1] - 0.3f + tlook_box[5] > 1.49f && tlook_box[1] - 0.3f + tlook_box[5] < 1.51f &&
           tlook_box[4] == 0 && tlook_box[6] == 0 && tlook_box[7] == 0);
    /* observe: X4's box through, counted; an empty box (no body) counted as such */
    tlook_mode = TLOOK_OBSERVE;
    stats.issued = 4420;
    rax = run(npc, place, fpc, &rdi);
    assert(rax == test_tlook_x4_box && rdi == test_tlook_x4_box && tlook_calls == 2 && tlook_held == 1);
    vtable[0x14c0 / 8] = NULL;
    stats.issued = 4425;
    rax = run(npc, place, fpc, &rdi);
    assert(rax == empty && tlook_empties == 1);
    tlook_mode = TLOOK_ON;
    stats.issued = 4426;
    rax = run(npc, place, fpc, &rdi);
    assert(rax == tlook_box && tlook_empties == 2 && tlook_held == 2);
    vtable[0x14c0 / 8] = (void *)test_tlook_slot;
    /* rows: the first call, then every 5th tick; one a tick and controller */
    stats.issued = 4430;
    (void)run(npc, place, fpc, &rdi);
    (void)run(npc, place, fpc, &rdi);
    tlook_universe = NULL;
}
/* Check both mapped builds, including refusal of a changed byte and exact restoration. */
static void test_talk_look_native_image(const char *path) {
    unsigned char *const m = test_pmath_map(path);
    assert(tlook_pins(m));
    {
        unsigned char *const b = X4B(m, TLOOK_PIN) + 0x1d;
        const unsigned char was = *b;
        assert(was == 0xc0);
        *b ^= 1;
        assert(!tlook_pins(m));
        *b = was;
        assert(tlook_pins(m));
    }
    assert(X4B(m, TLOOK_BACK)[0] == 0x0f && X4B(m, TLOOK_BACK)[1] == 0x10 && X4B(m, TLOOK_BACK)[2] == 0x08);
    {
        unsigned char *const saved_base = pnat_base;
        unsigned char *const stub = X4B(m, TLOOK_SITE) + 0x2000;
        pnat_base = m;
        unsigned char before[32], now[32];
        int32_t rel;
        memcpy(before, X4B(m, TLOOK_SITE) - 8, 32);
        assert((TLOOK_SITE & ~15u) == ((TLOOK_SITE + 4u) & ~15u) &&
               (x4_rva(TLOOK_SITE) & ~(size_t)15) == ((x4_rva(TLOOK_SITE) + 4) & ~(size_t)15));
        assert(!tlook_site_set(stub, 0)); /* not ours: back refuses */
        assert(tlook_site_set(stub, 1) && !tlook_pins(m));
        memcpy(&rel, X4B(m, TLOOK_SITE) + 1, 4);
        memcpy(now, X4B(m, TLOOK_SITE) - 8, 32);
        assert(X4B(m, TLOOK_SITE)[0] == 0xe9 && X4B(m, TLOOK_SITE) + 5 + rel == stub &&
               !memcmp(now, before, 8) && !memcmp(now + 13, before + 13, 19));
        assert(!tlook_site_set(stub, 1)); /* already ours: a second patch refuses */
        assert(tlook_site_set(stub, 0) && !memcmp(X4B(m, TLOOK_SITE) - 8, before, 32) && tlook_pins(m));
        pnat_base = saved_base;
    }
    VirtualFree(m, 0, MEM_RELEASE);
    puts("talk look native image: pins, altered byte refusal and restoration PASS");
}
