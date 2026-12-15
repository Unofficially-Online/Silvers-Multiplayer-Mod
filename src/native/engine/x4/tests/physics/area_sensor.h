/* determinism/float/area_range.h: the stub run on entries of this test's (the two engine lengths
 * from AMD's, Intel's and the exact value, an equal value, a far one, NaN, zero, a sweep against
 * the correctly rounded length); this CPU's rcp(rsqrt) of the two squared lengths (the vendor bit
 * check); on X4.exe (a mapped copy): the pins, a changed byte refused, the stub at the site, the
 * pins' view, tamper, restore. */
/* r12 = entry+0x60 (rcx), the stub (rdx); returns xmm6 as the stub leaves it. The stub's way back
 * is test_arng_back. */
__asm__(".text\n.p2align 4\ntest_arng_run:\n"
        "pushq %r12\nsubq $0x20,%rsp\nmovdqu %xmm6,(%rsp)\nmovq %rcx,%r12\npcmpeqd %xmm6,%xmm6\n"
        "callq *%rdx\nmovaps %xmm6,%xmm0\nmovdqu (%rsp),%xmm6\naddq $0x20,%rsp\npopq %r12\nret\n"
        ".p2align 4\ntest_arng_back:\nret\n");
extern char test_arng_back[];
float test_arng_run(const unsigned char *r12, const void *stub);
static uint32_t test_arng_bits(float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}
static float test_arng_float(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}
/* The stub on one entry: max (x,y,z,w) at +0, the stored radius at +0x20; returns the bits of xmm6. */
static uint32_t test_arng_entry(const unsigned char *stub, uint32_t x, uint32_t y, uint32_t z, uint32_t w,
                                uint32_t stored) {
    __attribute__((aligned(16))) uint32_t entry[0x70 / 4];
    memset(entry, 0x5a, sizeof(entry));
    entry[0] = x;
    entry[1] = y;
    entry[2] = z;
    entry[3] = w;
    entry[8] = stored;
    return test_arng_bits(test_arng_run((const unsigned char *)entry + 0x60, stub));
}
/* The correctly rounded length in X4's order: each float operation through double (exact, then one
 * rounding: double holds 2p+2 bits, so +, x and sqrt round as in float). */
static uint32_t test_arng_exact(uint32_t x, uint32_t y, uint32_t z) {
    const float fx = test_arng_float(x), fy = test_arng_float(y), fz = test_arng_float(z);
    const float xx = (float)((double)fx * fx), yy = (float)((double)fy * fy), zz = (float)((double)fz * fz);
    const float yz = (float)((double)yy + zz), s = (float)((double)xx + yz);
    return test_arng_bits((float)__builtin_sqrt((double)s));
}
/* This CPU's rcpss(rsqrtss(s)): what X4's start-up stores here. */
static uint32_t test_arng_cpu(uint32_t s) {
    float in = test_arng_float(s), out;
    __asm__("rsqrtss %1,%0\n\trcpss %0,%0" : "=&x"(out) : "x"(in));
    return test_arng_bits(out);
}
/* engine_par_xl_*: max (43.25985, 43.25985, 111.5074) */
#define TEST_ARNG_XL 0x422d0a16u, 0x422d0a16u, 0x42df03cau
/* L allround engines: (21.21007, 21.21007, 53.54093) */
#define TEST_ARNG_L 0x41a9ae39u, 0x41a9ae39u, 0x425629eau
static void test_area_range(void) {
    printf("area range: this CPU's rcp(rsqrt) of 0x467cc2ea = 0x%08x (AMD Zen 5 0x42fe6000, Intel "
           "0x42fe5000), of 0x456b65da = 0x%08x (AMD 0x42757000, Intel 0x42758000)\n",
           test_arng_cpu(0x467cc2eau), test_arng_cpu(0x456b65dau));
    unsigned char *code = VirtualAlloc(NULL, 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    assert(code);
    arng_data *d = (arng_data *)(code + 0x1000);
    for (unsigned i = 0; i < 4; i++) {
        d->absmask[i] = 0x7fffffffu;
    }
    d->tolerance = ARNG_TOLERANCE;
    d->back = test_arng_back;
    const uint32_t nan = 0x7fc00000u;
    assert(test_arng_exact(TEST_ARNG_XL) == 0x42fe6023u && test_arng_exact(TEST_ARNG_L) == 0x42757b9fu);
    /* the fix */
    assert(arng_write(code, d) < 0x200);
    assert(test_arng_entry(code, TEST_ARNG_XL, 0, 0x42fe6000u) == 0x42fe6023u &&
           test_arng_entry(code, TEST_ARNG_XL, nan, 0x42fe5000u) == 0x42fe6023u);
    assert(test_arng_entry(code, TEST_ARNG_L, 0x12345678u, 0x42757000u) == 0x42757b9fu &&
           test_arng_entry(code, TEST_ARNG_L, 0, 0x42758000u) == 0x42757b9fu);
    assert(d->calls == 4 && d->applied == 4 && d->changed == 4 && !d->refused);
    assert(test_arng_entry(code, TEST_ARNG_XL, 0, 0x42fe6023u) == 0x42fe6023u && d->applied == 5 &&
           d->changed == 4); /* already exact */
    assert(test_arng_entry(code, TEST_ARNG_XL, 0, 0x42c80000u) == 0x42c80000u &&
           d->refused == 1); /* 100.0: not this length */
    assert(test_arng_entry(code, TEST_ARNG_XL, 0, nan) == nan && d->refused == 2); /* NaN: unordered */
    assert(test_arng_entry(code, TEST_ARNG_XL, 0, 0x42fe6023u + 0x4000u) == 0x42fe6023u + 0x4000u &&
           d->refused == 3); /* 2^-10 and more off */
    assert(test_arng_entry(code, TEST_ARNG_XL, 0, 0x42fe6023u + 0x3f00u) == 0x42fe6023u &&
           d->refused == 3); /* inside the bound */
    assert(test_arng_entry(code, 0, 0, 0, 0, 0) == 0 && d->refused == 3); /* rcp(rsqrt(0)) = 0 */
    /* a sweep: the stored value as this CPU leaves it, the result always the correctly rounded length */
    uint64_t seed = 0x9e3779b97f4a7c15ull;
    unsigned swept = 0, moved = 0;
    for (unsigned i = 0; i < 20000; i++) {
        uint32_t v[3];
        for (unsigned k = 0; k < 3; k++) {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            v[k] = test_arng_bits((float)((seed >> 40) % 2000000u) / 4096.0f);
        }
        /* X4's stored value: this CPU's rcp(rsqrt) of X4's own sum */
        const float fx = test_arng_float(v[0]), fy = test_arng_float(v[1]), fz = test_arng_float(v[2]);
        const float sum = (float)((double)(float)((double)fx * fx) +
                                  (float)((double)(float)((double)fy * fy) + (float)((double)fz * fz)));
        const uint32_t stored = test_arng_cpu(test_arng_bits(sum)), exact = test_arng_exact(v[0], v[1], v[2]);
        const uint64_t refused = d->refused;
        assert(test_arng_entry(code, v[0], v[1], v[2], 0, stored) == exact && d->refused == refused);
        ++swept;
        moved += stored != exact;
    }
    assert(VirtualFree(code, 0, MEM_RELEASE));
    printf("area range: the stub on entries (XL/L from AMD/Intel/exact -> 0x42fe6023/0x42757b9f, "
           "far/NaN refused, zero), %u swept (%u changed) equal the correctly rounded length PASS\n",
           swept, moved);
}
static void test_arng_pin_refusals(void) {
    for (unsigned i = 0; i < ARNG_PINS; i++) {
        unsigned char *spot = X4P(arng_pins[i].rva) + arng_pins[i].size / 2;
        *spot ^= 1;
        assert(!arng_arm() && !strcmp(arng_stage, "pins") && pin_failed_rva == arng_pins[i].rva);
        *spot ^= 1;
    }
    {
        int32_t d;
        memcpy(&d, X4P(ARNG_CALL_END - 4u), 4);
        const int32_t o = d;
        d += 16;
        memcpy(X4P(ARNG_CALL_END - 4u), &d, 4);
        assert(!arng_arm() && !strcmp(arng_stage, "pins"));
        memcpy(X4P(ARNG_CALL_END - 4u), &o, 4);
    }
}
static void test_area_range_native_image(const char *path) {
    unsigned char *prior = image;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    image = test_pmath_map(path);
    unsigned char before[0x80], view[0x80];
    memcpy(before, X4P(ARNG_SITE) - 0x40, sizeof(before));
    stats.active = 0;
    ui_thread = GetCurrentThreadId();
    assert(!arng_arm() && !strcmp(arng_stage, "state"));
    stats.active = 1;
    test_arng_pin_refusals();
    arng_failures = 0;
    assert(arng_arm() && arng_installed && arng_intact && arng_arm() && !strcmp(arng_stage, "armed"));
    {
        const unsigned char *at = X4P(ARNG_SITE);
        int32_t d;
        memcpy(&d, at + 1, 4);
        assert(at[0] == 0xe9 && at + 5 + d == arng_page && at[5] == 0xcc && at[6] == 0xcc);
    }
    assert(arng_live->back == X4P(ARNG_SITE + ARNG_SIZE));
    assert(read_local(X4P(ARNG_SITE) - 0x40, view, sizeof(view)) && !memcmp(view, before, sizeof(view)));
    void *const back = arng_live->back;
    arng_live->back = test_arng_back;
    assert(test_arng_entry(arng_page, TEST_ARNG_XL, 0, 0x42fe6000u) == 0x42fe6023u &&
           test_arng_entry(arng_page, TEST_ARNG_L, 0, 0x42758000u) == 0x42757b9fu);
    assert(test_arng_entry(arng_page, TEST_ARNG_L, 0, 0x42c80000u) == 0x42c80000u);
    arng_live->back = back;
    char out[400];
    assert(arng_status(out, sizeof(out)) > 0 &&
           strstr(out,
                  " area_installed=1 area_stage=armed area_calls=3 area_applied=2 area_changed=2 "
                  "area_refused=1 area_failures=0 "));
    arng_check();
    assert(arng_intact);
    X4P(ARNG_SITE)[6] ^= 1;
    arng_check();
    arng_check();
    assert(!arng_intact && arng_failures == 1);
    arng_restore();
    assert(arng_installed && !strcmp(arng_stage, "restore_foreign"));
    X4P(ARNG_SITE)[6] ^= 1;
    arng_restore();
    assert(!arng_installed && arng_restored && !memcmp(X4P(ARNG_SITE) - 0x40, before, sizeof(before)));
    VirtualFree(arng_page, 0, MEM_RELEASE);
    arng_page = NULL;
    arng_live = NULL;
    arng_restored = 0;
    arng_failures = 0;
    arng_stage = "idle";
    stats.active = saved_active;
    ui_thread = saved_ui;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    printf("area range on X4.exe: %u pins + the two calls, a changed byte refused, the stub at "
           "0x%x, the pins' view, tamper, restore PASS\n",
           ARNG_PINS, (unsigned)(X4P(ARNG_SITE) - image));
}
