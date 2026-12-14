/* Batch R2 part 2 against C's own answers (x4/src/selftest/calls.rs): a hook entry made by
 * x4::return_address_hook! answers the return address C's __builtin_return_address(0) gives at the same
 * call; patch::swap_entry = script_rng_slot_swap / pnat_swap8; a C call of 13 and 15 arguments;
 * os::export = GetProcAddress; CodePage::near_in finds the page C's own search (pss_alloc_page's loop)
 * finds; core.h's readers of every facts field type. */

uintptr_t x4_test_return_entry(uint32_t x);
uintptr_t x4_test_return_entry3(uint32_t a, uint32_t b, uint32_t c);
int x4_test_swap_entry(void *entry, const void *expected, const void *value, int protect);
uint64_t x4_test_call_wide(const void *function, const void *function15);
const void *x4_test_export(const wchar_t *module, size_t length, const char *name, int lua);
unsigned char *x4_test_near_in(unsigned char *base, uint32_t rva900, size_t span, uint32_t refuse,
                               uint32_t *shown);

typedef uintptr_t (*test_xc_one_fn)(uint32_t);
typedef uintptr_t (*test_xc_three_fn)(uint32_t, uint32_t, uint32_t);
__attribute__((noinline)) static uintptr_t test_xc_c_return(uint32_t x) {
    return (uintptr_t)__builtin_return_address(0) ^ x;
}
__attribute__((noinline)) static uintptr_t test_xc_c_return3(uint32_t a, uint32_t b, uint32_t c) {
    return (uintptr_t)__builtin_return_address(0) ^ a ^ ((uintptr_t)b << 8) ^ ((uintptr_t)c << 16);
}
/* One call instruction for both: the C reference and the Rust entry see the same return address. */
__attribute__((noinline)) static uintptr_t test_xc_call_one(test_xc_one_fn volatile *f, uint32_t x) {
    const uintptr_t answer = (*f)(x);
    __asm__ volatile("" ::: "memory");
    return answer;
}
__attribute__((noinline)) static uintptr_t test_xc_call_three(test_xc_three_fn volatile *f) {
    const uintptr_t answer = (*f)(0x11, 0x22, 0x33);
    __asm__ volatile("" ::: "memory");
    return answer;
}
static void test_xc_return_address(void) {
    test_xc_one_fn volatile one = test_xc_c_return;
    const uintptr_t c = test_xc_call_one(&one, 0x5a5a);
    one = x4_test_return_entry;
    const uintptr_t rust = test_xc_call_one(&one, 0x5a5a);
    assert(c == rust && (c ^ 0x5a5a) != 0);
    test_xc_three_fn volatile three = test_xc_c_return3;
    const uintptr_t c3 = test_xc_call_three(&three);
    three = x4_test_return_entry3;
    assert(test_xc_call_three(&three) == c3 && c3 != c);
}

static DWORD test_xc_protection(const void *at) {
    MEMORY_BASIC_INFORMATION info;
    assert(VirtualQuery(at, &info, sizeof info) == sizeof info);
    return info.Protect;
}
static void test_xc_swap_entry(void) {
    void **const table = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD old = 0;
    assert(table);
    table[0] = (void *)test_xc_c_return;
    table[1] = (void *)test_xc_c_return3;
    assert(VirtualProtect(table, 4096, PAGE_READONLY, &old));
    /* protected: as script_rng_slot_swap (RW for the swap, the old protection back) */
    assert(x4_test_swap_entry(&table[0], (void *)test_xc_c_return, (void *)x4_test_return_entry, 1) == 1);
    assert(table[0] == (void *)x4_test_return_entry && test_xc_protection(table) == PAGE_READONLY);
    assert(x4_test_swap_entry(&table[0], (void *)test_xc_c_return, (void *)test_xc_c_return3, 1) == 0);
    assert(table[0] == (void *)x4_test_return_entry); /* stale: unchanged */
    assert(x4_test_swap_entry(&table[0], (void *)x4_test_return_entry, (void *)test_xc_c_return, 1) == 1);
    assert(table[0] == (void *)test_xc_c_return && table[1] == (void *)test_xc_c_return3);
    assert(x4_test_swap_entry(NULL, NULL, (void *)test_xc_c_return, 1) == 0);
    /* unprotected: pnat_swap8(.., 0) on a writable entry; a misaligned one refused */
    assert(VirtualProtect(table, 4096, PAGE_READWRITE, &old));
    assert(x4_test_swap_entry((unsigned char *)table + 4, NULL, (void *)test_xc_c_return, 0) == 0);
    assert(x4_test_swap_entry(&table[1], (void *)test_xc_c_return3, NULL, 0) == 1 && table[1] == NULL);
    assert(x4_test_swap_entry(&table[1], (void *)test_xc_c_return3, NULL, 0) == 0);
    assert(VirtualFree(table, 0, MEM_RELEASE));
}

static uint64_t test_xc_13(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g,
                           uint64_t h, uint64_t i, uint64_t j, uint64_t k, uint64_t l, uint64_t m) {
    return a * 1 + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9 + j * 10 + k * 11 + l * 12 +
           m * 13;
}
static uint64_t test_xc_15(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g,
                           uint64_t h, uint64_t i, uint64_t j, uint64_t k, uint64_t l, uint64_t m, uint64_t n,
                           uint64_t o) {
    return test_xc_13(a, b, c, d, e, f, g, h, i, j, k, l, m) + n * 14 + o * 15 + 1000000;
}
static void test_xc_wide_calls(void) {
    /* sums of k * k: 819 for 1..13, 1240 for 1..15 */
    assert(x4_test_call_wide((const void *)test_xc_13, (const void *)test_xc_15) == 819 + 1240 + 1000000);
    assert(x4_test_call_wide(NULL, (const void *)test_xc_15) == UINT64_MAX);
}

static void test_xc_exports(void) {
    const void *const c = (const void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount64");
    assert(c && x4_test_export(L"kernel32.dll", 12, "GetTickCount64", 0) == c);
    assert(x4_test_export(L"kernel32.dll", 12, "NoSuchExportAnywhere", 0) == NULL);
    assert(x4_test_export(L"no_such_module.dll", 18, "GetTickCount64", 0) == NULL);
    /* the test process has no lua51_64.dll: the runtime's functions are not found */
    assert(!GetModuleHandleW(L"lua51_64.dll") && x4_test_export(NULL, 0, "lua_gettop", 1) == NULL);
}

/* C's own search (pss_alloc_page / othr_alloc_page) with "the first one" taken. */
static unsigned char *test_xc_c_near(unsigned char *base, uint32_t rva900, uintptr_t span) {
    const uintptr_t at = (uintptr_t)(X4B(base, rva900)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < span; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 4096,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (p) {
                return p;
            }
        }
    }
    return NULL;
}
static void test_xc_near_in(void) {
    unsigned char *const stand_in = VirtualAlloc(NULL, 0x800000, MEM_RESERVE, PAGE_NOACCESS);
    uint32_t shown = 0;
    assert(stand_in);
    unsigned char *const rust = x4_test_near_in(stand_in, 0x500000, 0x70000000, 0, &shown);
    assert(rust && shown == 1);
    assert(VirtualFree(rust, 0, MEM_RELEASE));
    unsigned char *const c = test_xc_c_near(stand_in, 0x500000, 0x70000000);
    assert(c == rust); /* the same order: the same first free page */
    assert(VirtualFree(c, 0, MEM_RELEASE));
    /* two refused, the third taken; the refused are released */
    unsigned char *const third = x4_test_near_in(stand_in, 0x500000, 0x70000000, 2, &shown);
    assert(third && shown == 3);
    assert(VirtualFree(third, 0, MEM_RELEASE));
    /* a span of two steps, every candidate refused: none, and the search stopped before the span */
    assert(x4_test_near_in(stand_in, 0x500000, 0x30000, UINT32_MAX, &shown) == NULL && shown <= 4);
    assert(VirtualFree(stand_in, 0, MEM_RELEASE));
}

static void test_xc_readers(void) {
    /* core.h's reader of every facts field type (the generated getters of `type=f64` etc. call these) */
    const double d = -2.5;
    const float f = 0.75f;
    const int8_t i8 = -3;
    const uint16_t u16 = 0xbeef;
    const int16_t i16 = -1234;
    const int64_t i64 = -0x123456789ll;
    const uint8_t flag = 7;
    const x4_f64 rd = x4_read_f64((uintptr_t)&d);
    const x4_f32 rf = x4_read_f32((uintptr_t)&f);
    assert(rd.ok && rd.value == -2.5 && rf.ok && rf.value == 0.75f);
    assert(x4_read_i8((uintptr_t)&i8).value == -3 && x4_read_u16((uintptr_t)&u16).value == 0xbeef);
    assert(x4_read_i16((uintptr_t)&i16).value == -1234 &&
           x4_read_i64((uintptr_t)&i64).value == -0x123456789ll);
    const x4_bool rb = x4_read_bool((uintptr_t)&flag);
    assert(rb.ok && rb.value == 7);
    assert(!x4_read_f64(0).ok && !x4_read_bool(0).ok);
}

static void test_xn_calls(void) {
    test_xc_return_address();
    test_xc_swap_entry();
    test_xc_wide_calls();
    test_xc_exports();
    test_xc_near_in();
    test_xc_readers();
    printf("x4 near: R2 part 2 calls (return-address entries, vtable entry swaps, 13/15-argument calls, "
           "exports, near_in, field readers) PASS\n");
}
