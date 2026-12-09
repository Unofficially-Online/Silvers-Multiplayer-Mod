/* The Rust core's hard parts, run in the gate's own test build (build_native_gate.py --test --rust).
 * The guarded copy without SEH (a vectored handler and a fixed fault point) answers as the gate's __try read
 * on readable, unreadable, decommitted, freed and guard pages; the costs of both are printed.
 * A naked entry thunk keeps the volatile registers.
 * musl's atan2 in Rust gives the same bits as portable_math's C on 2^27 inputs per MXCSR mode.
 * Rows from x4::Row equal the C status builder's byte for byte; x4::crt sorts and searches as C's qsort and
 * bsearch;
 * x4::lua makes the C methods' Lua calls; x4::math calls the C unit's own math functions.
 * Owned memory only, no X4 image. */
#include "core/gate.c"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <xmmintrin.h>

int x4_guard_copy(unsigned char *dest, const unsigned char *source, size_t n);
uint64_t x4_guard_bench(const unsigned char *source, uint64_t count);
uint64_t x4_mem_bench(const unsigned char *source, uint64_t count);
double x4_rust_atan2(double y, double x);
double x4pm_atan2(double y, double x);
void x4_thunk_demo_entry(void);
int x4_test_row(int kind, char *out, size_t capacity, uint64_t a, double b, int c);
void x4_test_row_ends(char *out, size_t capacity, uint64_t a, int *ends);
void x4_test_sort(uint32_t (*items)[2], size_t count);
int x4_test_search(const uint32_t (*items)[2], size_t count, uint32_t key);
int x4_test_lua(lua_State *L, size_t capacity);
double x4_test_math(int kind, double x, double y);
uint64_t x4_test_cast(int kind, double x);
uint64_t x4_test_catch(int kind, unsigned code, uintptr_t address, unsigned raise_code);
int x4_test_finally(unsigned raise_code, int *cleaned);
uint64_t x4_test_catch_scope(uintptr_t source);
int x4_test_finally_flow(unsigned raise_code, int leave, int *abnormal);
uintptr_t x4_test_occupied(uintptr_t entity);
uint64_t x4_test_words(uint64_t *word);
int x4_test_is_class_live(uintptr_t object, int class_id);
int x4_test_text_is(uintptr_t base, uint32_t rva900, const char *text);
int x4_test_is_class_fn(uintptr_t object, int live, int class_id);
uint64_t x4_test_threads(uint64_t *record);
int64_t x4_test_b3i_const_X4_TEST_S30(void);
int64_t x4_test_b3i_const_X4_TEST_F64(void);
int64_t x4_test_b3i_const_X4_TEST_F32(void);
const x4_function *const (*x4_test_b3i_state_test_needs(void))[2];
uint64_t x4_test_call_at(uintptr_t entry, uint64_t id, const char *first, const char *second, float x,
                         float y, double z);

static double test_rs_seconds(LARGE_INTEGER a, LARGE_INTEGER b) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart;
}

/* The C gate's fast read and the Rust guarded copy give the same answer for the same source. */
static int test_rs_c_read(const void *source, void *dest, size_t n, int fast) {
    const int saved = read_local_fast;
    read_local_fast = fast;
    const int ok = read_local(source, dest, n);
    read_local_fast = saved;
    return ok;
}

/* clang's __try sees faults inside calls: the foreign fault is a call through an opaque pointer. */
static __attribute__((noinline)) void test_rs_fault(void) {
    *(volatile int *)(uintptr_t)8 = 1;
}
static void (*volatile test_rs_fault_fn)(void) = test_rs_fault;

static void test_rs_guard(void) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const size_t page = si.dwPageSize;
    unsigned char *two = VirtualAlloc(NULL, 2 * page, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(two);
    for (size_t i = 0; i < 2 * page; i++) {
        two[i] = (unsigned char)(i * 7u);
    }
    unsigned char a[64], b[64];
    /* Readable. */
    assert(x4_guard_copy(a, two + 5, 64) == 1 && !memcmp(a, two + 5, 64));
    assert(test_rs_c_read(two + 5, b, 64, 1) == 1 && test_rs_c_read(two + 5, b, 64, 0) == 1);
    /* Null and a never-mapped low address. */
    assert(x4_guard_copy(a, NULL, 8) == 0 && x4_guard_copy(a, (const unsigned char *)16, 8) == 0);
    assert(test_rs_c_read((const void *)16, b, 8, 1) == 0 && test_rs_c_read((const void *)16, b, 8, 0) == 0);
    /* The second page made unreadable: a copy across the boundary fails, its first part written (as C's). */
    DWORD old;
    assert(VirtualProtect(two + page, page, PAGE_NOACCESS, &old));
    memset(a, 0, sizeof(a));
    assert(x4_guard_copy(a, two + page - 8, 16) == 0 && !memcmp(a, two + page - 8, 8));
    assert(test_rs_c_read(two + page - 8, b, 16, 1) == 0 && test_rs_c_read(two + page - 8, b, 16, 0) == 0);
    /* Decommitted under us. */
    assert(VirtualFree(two + page, page, MEM_DECOMMIT));
    assert(x4_guard_copy(a, two + page, 8) == 0 && test_rs_c_read(two + page, b, 8, 1) == 0);
    /* A guard page: the first touch faults and clears the guard (as for SEH), the next read succeeds. */
    assert(VirtualProtect(two, page, PAGE_READWRITE | PAGE_GUARD, &old));
    assert(x4_guard_copy(a, two, 8) == 0 && x4_guard_copy(a, two, 8) == 1 && !memcmp(a, two, 8));
    assert(VirtualProtect(two, page, PAGE_READWRITE | PAGE_GUARD, &old));
    assert(test_rs_c_read(two, b, 8, 1) == 0 && test_rs_c_read(two, b, 8, 1) == 1);
    /* Freed: the whole allocation released, then both reads fail. */
    assert(VirtualFree(two, 0, MEM_RELEASE));
    assert(x4_guard_copy(a, two, 8) == 0 && test_rs_c_read(two, b, 8, 1) == 0 &&
           test_rs_c_read(two, b, 8, 0) == 0);
    /* A fault elsewhere is not ours: the handler leaves it to the next one (a __try here sees it). */
    int caught = 0;
    __try {
        test_rs_fault_fn();
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        caught = 1;
    }
    assert(caught);
    printf("rust guarded copy (vectored handler, no SEH): readable, null, unmapped, across a no-access page, "
           "decommitted, guard page, released, a foreign fault passed on: same answers as read_local PASS\n");
}

/* C's read_local over count reads of one source in one mode: ns per read; what it read is added to *sum. */
static double test_rs_c_cost(const void *source, uint64_t count, int fast, volatile uint64_t *sum) {
    LARGE_INTEGER t0, t1;
    uint64_t value = 0;
    read_local_fast = fast;
    QueryPerformanceCounter(&t0);
    for (uint64_t i = 0; i < count; i++) {
        if (read_local(source, &value, 8)) {
            *sum += value;
        }
    }
    QueryPerformanceCounter(&t1);
    read_local_fast = 0;
    return test_rs_seconds(t0, t1) * 1e9 / (double)count;
}

static void test_rs_bench(void) {
    static uint64_t word = 0x0123456789abcdefull;
    const unsigned char *source = (const unsigned char *)&word;
    LARGE_INTEGER t0, t1;
    const uint64_t n = 20000000u, slow = 200000u, faults = 20000u;
    volatile uint64_t sum = 0;
    /* C: read_local's fast path (__try around a copy through a function pointer), then its default path
     * (ReadProcessMemory). */
    const double c_fast = test_rs_c_cost(source, n, 1, &sum);
    const double c_slow = test_rs_c_cost(source, slow, 0, &sum);
    /* Rust: mem::read through the bridge (read_local), fast and default. */
    read_local_fast = 1;
    QueryPerformanceCounter(&t0);
    sum += x4_mem_bench(source, n);
    QueryPerformanceCounter(&t1);
    const double rs_bridge_fast = test_rs_seconds(t0, t1) * 1e9 / (double)n;
    read_local_fast = 0;
    QueryPerformanceCounter(&t0);
    sum += x4_mem_bench(source, slow);
    QueryPerformanceCounter(&t1);
    const double rs_bridge_slow = test_rs_seconds(t0, t1) * 1e9 / (double)slow;
    /* Rust: the guarded copy (no SEH). */
    QueryPerformanceCounter(&t0);
    sum += x4_guard_bench(source, n);
    QueryPerformanceCounter(&t1);
    const double rs_guard = test_rs_seconds(t0, t1) * 1e9 / (double)n;
    /* Faults: C's __except and the Rust handler. */
    const double c_fault = test_rs_c_cost((const void *)16, faults, 1, &sum);
    QueryPerformanceCounter(&t0);
    sum += x4_guard_bench((const unsigned char *)16, faults);
    QueryPerformanceCounter(&t1);
    const double rs_fault = test_rs_seconds(t0, t1) * 1e9 / (double)faults;
    printf("rust read costs (ns per 8-byte read): C read_local fast %.2f, default %.1f; "
           "Rust via bridge fast %.2f, default %.1f; "
           "Rust guarded copy %.2f; per fault: C __except %.0f, Rust handler %.0f (sum %llu)\n",
           c_fast, c_slow, rs_bridge_fast, rs_bridge_slow, rs_guard, c_fault, rs_fault,
           (unsigned long long)sum);
}

static void test_rs_thunk(void) {
    uint64_t (*integer)(uint64_t, uint64_t) = (uint64_t (*)(uint64_t, uint64_t))(void *)x4_thunk_demo_entry;
    double (*floating)(double, double) = (double (*)(double, double))(void *)x4_thunk_demo_entry;
    assert(integer(21, 3) == 45 && integer(UINT64_MAX, 2) == UINT64_MAX * 2 + 2);
    assert(floating(1.5, 2.5) == 2.5);
    printf("rust naked entry thunk: volatile registers saved, the hook's changes returned, "
           "the ABI's alignment kept PASS\n");
}

/* musl's atan2: C (portable_math.c, zig cc -ffp-contract=off) against Rust (x4::float), bit for bit. */
static uint64_t test_rs_rng = 0x9e3779b97f4a7c15ull;
static uint64_t test_rs_next(void) {
    test_rs_rng ^= test_rs_rng << 13;
    test_rs_rng ^= test_rs_rng >> 7;
    test_rs_rng ^= test_rs_rng << 17;
    return test_rs_rng;
}
static double test_rs_bits(uint64_t b) {
    double d;
    memcpy(&d, &b, 8);
    return d;
}
static uint64_t test_rs_float_random(uint64_t count);
static uint64_t test_rs_float_pass(unsigned csr, uint64_t count, uint64_t *mismatch_out) {
    static const uint64_t special[] = {0,
                                       0x8000000000000000ull,
                                       0x7ff0000000000000ull,
                                       0xfff0000000000000ull,
                                       0x7ff8000000000000ull,
                                       0xfff8000000000001ull,
                                       0x7ff0000000000001ull,
                                       0x3ff0000000000000ull,
                                       0xbff0000000000000ull,
                                       1,
                                       0x800fffffffffffffull,
                                       0x0010000000000000ull,
                                       0x7fefffffffffffffull,
                                       0x4410000000000000ull,
                                       0x3e40000000000000ull,
                                       0x3fdc000000000000ull,
                                       0x3ff3000000000000ull,
                                       0x4003800000000000ull,
                                       0x3fe6000000000000ull};
    const unsigned saved = _mm_getcsr();
    uint64_t mismatches = 0, n = 0;
    _mm_setcsr(csr);
    for (unsigned i = 0; i < sizeof(special) / 8; i++) {
        for (unsigned j = 0; j < sizeof(special) / 8; j++) {
            const double y = test_rs_bits(special[i]), x = test_rs_bits(special[j]);
            double c = x4pm_atan2(y, x), r = x4_rust_atan2(y, x);
            mismatches += memcmp(&c, &r, 8) != 0;
            ++n;
        }
    }
    mismatches += test_rs_float_random(count);
    n += count;
    _mm_setcsr(saved);
    *mismatch_out = mismatches;
    return n;
}
/* Random pairs of four kinds: the mismatches. */
static uint64_t test_rs_float_random(uint64_t count) {
    uint64_t mismatches = 0;
    for (uint64_t k = 0; k < count; k++) {
        const uint64_t a = test_rs_next(), b = test_rs_next();
        double y, x;
        switch (k & 3u) {
            case 0: /* any bits */
                y = test_rs_bits(a);
                x = test_rs_bits(b);
                break;
            case 1: /* ordinary magnitudes, both signs */
                y = test_rs_bits((a & 0x800fffffffffffffull) | ((0x3c0ull + (a >> 52) % 0x80ull) << 52));
                x = test_rs_bits((b & 0x800fffffffffffffull) | ((0x3c0ull + (b >> 52) % 0x80ull) << 52));
                break;
            case 2: /* near the reduction thresholds of atan: |y/x| around 7/16, 11/16, 19/16, 39/16 */
                x = 1.0 + (double)(b >> 11) * 0x1p-53;
                y = x * ((double)(a % 4096u) / 1024.0) * ((a >> 63) ? -1.0 : 1.0);
                break;
            default: /* subnormals and huge ratios */
                y = test_rs_bits(a & 0x800fffffffffffffull);
                x = test_rs_bits((b & 0x800fffffffffffffull) | (0x7fdull << 52));
                break;
        }
        double c = x4pm_atan2(y, x), r = x4_rust_atan2(y, x);
        mismatches += memcmp(&c, &r, 8) != 0;
    }
    return mismatches;
}
static void test_rs_float(void) {
    /* The default MXCSR, then round-toward-zero with FTZ and DAZ (what X4 or a driver could leave set).
     * Portable math's entries evaluate under the default in both languages. */
    static const unsigned modes[] = {0x1f80u, 0x7f80u | 0x8040u};
    uint64_t total = 0, bad = 0;
    for (unsigned m = 0; m < 2; m++) {
        uint64_t mismatch = 0;
        total += test_rs_float_pass(modes[m], 1ull << 27, &mismatch);
        bad += mismatch;
    }
    assert(!bad);
    printf("rust float: musl atan2 in Rust equals portable_math's C bit for bit on %llu input pairs "
           "in 2 MXCSR modes "
           "(specials grid, random bits, ordinary range, reduction thresholds, subnormals) PASS\n",
           (unsigned long long)total);
}

/* ---- x4::Row against the C status builder ---- */

/* The kinds of test_rs_c_row that write several parts (15 to 18). */
static void test_rs_c_row_parts(status_row *row, int kind, uint64_t a, double b, int c) {
    switch (kind) {
        case 15:
            status_key_indexed(row, "slot", (unsigned)a);
            status_append_u64(row, a);
            break;
        case 16:
            status_format(row, "turn", "%+.0f", b);
            break;
        case 17: {
            status_word(row, "row");
            status_u64(row, "a", a);
            status_separator(row, ";");
            status_fixed(row, "b", b, 3);
            status_mark mark = status_mark_here(row);
            status_text(row, "part", "abcdefghij");
            status_keep_whole(row, mark, 4);
            status_int(row, "c", c);
            mark = status_mark_here(row);
            status_text(row, "tail", "0123456789");
            status_keep_whole_or_clear(row, mark, 2);
            break;
        }
        case 18:
            status_key_join(row, "name", "_keyed");
            status_append_uint(row, (unsigned)a);
            status_word(row, "end");
            break;
        default:
            break;
    }
}

/* The C twin of x4_test_row's table (src/native/rust/x4/src/selftest.rs). */
static int test_rs_c_row(int kind, char *out, size_t capacity, uint64_t a, double b, int c) {
    status_row row = status_begin(out, capacity);
    switch (kind) {
        case 0:
            status_uint(&row, "k", (unsigned)a);
            break;
        case 1:
            status_int(&row, "k", (int)a);
            break;
        case 2:
            status_u64(&row, "k", a);
            break;
        case 3:
            status_i64(&row, "k", (int64_t)a);
            break;
        case 4:
            status_hex(&row, "k", (unsigned)a);
            break;
        case 5:
            status_hex_u64(&row, "k", a);
            break;
        case 6:
            status_hex_digits(&row, "k", (unsigned)a, c);
            break;
        case 7:
            status_hex_u64_digits(&row, "k", a, c);
            break;
        case 8:
            status_hex64(&row, "k", a);
            break;
        case 9:
            status_char(&row, "k", (char)(unsigned char)a);
            break;
        case 10:
            status_text(&row, "k", "word");
            break;
        case 11:
            status_fixed(&row, "k", b, c);
            break;
        case 12:
            status_general(&row, "k", b, c);
            break;
        case 13:
            status_flag(&row, "k", a != 0);
            break;
        case 14:
            status_text(&row, "k", NULL);
            break;
        default:
            test_rs_c_row_parts(&row, kind, a, b, c);
            break;
    }
    return status_length(&row);
}

/* The integers and buffer sizes every row kind is written with. */
static const uint64_t test_rs_ints[] = {0,
                                        1,
                                        7,
                                        9,
                                        10,
                                        99,
                                        255,
                                        256,
                                        65535,
                                        0x7fffffffu,
                                        0x80000000u,
                                        0xffffffffu,
                                        0x100000000ull,
                                        0x123456789abcdefull,
                                        0x7fffffffffffffffull,
                                        0x8000000000000000ull,
                                        0xffffffffffffffffull};
static const size_t test_rs_capacities[] = {0, 1, 2, 3, 5, 8, 12, 16, 24, 40, 64, 256};

/* One row kind with one set of values, C against Rust at every capacity; answers the rows compared. */
static uint64_t test_rs_row_capacities(int kind, uint64_t a, double b, int c) {
    char c_out[300], r_out[300];
    uint64_t rows = 0;
    for (size_t ik = 0; ik < sizeof(test_rs_capacities) / sizeof(*test_rs_capacities); ik++) {
        const size_t capacity = test_rs_capacities[ik];
        memset(c_out, 0xa5, sizeof(c_out));
        memset(r_out, 0xa5, sizeof(r_out));
        const int c_n = test_rs_c_row(kind, c_out, capacity, a, b, c);
        const int r_n = x4_test_row(kind, r_out, capacity, a, b, c);
        if (c_n != r_n || memcmp(c_out, r_out, sizeof(c_out))) {
            printf("rust row: kind %d a %llx b %a c %d capacity %zu: "
                   "C %d '%.*s' Rust %d '%.*s'\n",
                   kind, (unsigned long long)a, b, c, capacity, c_n, (int)capacity, c_out, r_n, (int)capacity,
                   r_out);
            assert(0);
        }
        ++rows;
    }
    return rows;
}

/* A row's ends (status_end, status_end_or_negative, status_fits), C against Rust at every capacity. */
static void test_rs_row_ends(void) {
    char c_out[300], r_out[300];
    int c_ends[3], r_ends[3];
    for (size_t ik = 0; ik < sizeof(test_rs_capacities) / sizeof(*test_rs_capacities); ik++) {
        status_row row = status_begin(c_out, test_rs_capacities[ik]);
        status_word(&row, "row");
        status_u64(&row, "a", 12345);
        c_ends[0] = status_end(&row);
        c_ends[1] = status_end_or_negative(&row);
        c_ends[2] = status_fits(&row);
        x4_test_row_ends(r_out, test_rs_capacities[ik], 12345, r_ends);
        assert(!memcmp(c_ends, r_ends, sizeof(c_ends)));
    }
}

static void test_rs_rows(void) {
    static const double reals[] = {
            0.0,        1.0,    0.5,  1.5,  2.5,    0.125,        0.1,    1.0 / 3.0, 2.0 / 3.0,
            123456.789, 1e-7,   1e15, 1e16, 1e17,   1e300,        1e-300, 4.9e-324,  2.2250738585072014e-308,
            999.9995,   0.0005, 9.5,  10.5, 1234.5, 6.02214076e23};
    static const int precisions[] = {0, 1, 2, 3, 4, 6, 9, 12, 15, 17, 20, -1};
    static const int digits[] = {-12, -8, -1, 0, 1, 2, 8, 16, 20};
    uint64_t rows = 0;
    for (int kind = 0; kind <= 18; kind++) {
        for (size_t ia = 0; ia < sizeof(test_rs_ints) / sizeof(*test_rs_ints); ia++) {
            for (size_t ib = 0; ib < sizeof(reals) / sizeof(*reals) * 2 + 4; ib++) {
                double b;
                if (ib < 2 * sizeof(reals) / sizeof(*reals)) {
                    b = ib % 2 ? -reals[ib / 2] : reals[ib / 2];
                } else {
                    static const uint64_t specials[] = {0x7ff0000000000000ull, 0xfff0000000000000ull,
                                                        0x7ff8000000000000ull, 0xfff8000000000000ull};
                    memcpy(&b, &specials[ib - 2 * sizeof(reals) / sizeof(*reals)], 8);
                }
                const int uses_b = kind == 11 || kind == 12 || kind == 16 || kind == 17;
                if (!uses_b && ib) {
                    continue;
                }
                const int *cs = kind == 6 || kind == 7 ? digits : precisions;
                const size_t n_cs = kind == 6 || kind == 7 ? sizeof(digits) / sizeof(*digits)
                                                           : sizeof(precisions) / sizeof(*precisions);
                for (size_t ic = 0; ic < n_cs; ic++) {
                    const int uses_c = kind == 6 || kind == 7 || kind == 11 || kind == 12 || kind == 17;
                    if (!uses_c && ic) {
                        continue;
                    }
                    rows += test_rs_row_capacities(kind, test_rs_ints[ia], b, cs[ic]);
                }
            }
        }
    }
    test_rs_row_ends();
    printf("rust row: x4::Row equals the C status builder byte for byte (whole buffer, length, ends) "
           "on %llu rows (integers, hex widths, text, null text, fixed and general incl. halves, "
           "subnormals, inf, nan, marks, cuts) "
           "PASS\n",
           (unsigned long long)rows);
}

/* ---- x4::crt against qsort and bsearch ---- */

static int test_rs_by_key(const void *a, const void *b) {
    return (int)((const uint32_t *)a)[0] - (int)((const uint32_t *)b)[0];
}

static void test_rs_crt(void) {
    uint32_t c_items[400][2], r_items[400][2];
    uint64_t seed = 0x9e3779b97f4a7c15ull, sorts = 0, searches = 0;
    for (size_t n = 2; n <= 400; n += n < 40 ? 1 : 37) {
        for (int round = 0; round < 8; round++) {
            for (size_t i = 0; i < n; i++) {
                seed = seed * 6364136223846793005ull + 1442695040888963407ull;
                c_items[i][0] = (uint32_t)(seed >> 33) % (round < 4 ? 5u : 1000u);
                c_items[i][1] = (uint32_t)i;
            }
            memcpy(r_items, c_items, n * sizeof(*c_items));
            qsort(c_items, n, sizeof(*c_items), test_rs_by_key);
            x4_test_sort(r_items, n);
            assert(!memcmp(c_items, r_items, n * sizeof(*c_items)));
            ++sorts;
            for (uint32_t key = 0; key < 7; key++) {
                uint32_t probe[2] = {key, 0};
                const uint32_t (*found)[2] = bsearch(probe, c_items, n, sizeof(*c_items), test_rs_by_key);
                const int c_index = found ? (int)(found - (const uint32_t (*)[2])c_items) : -1;
                assert(c_index == x4_test_search((const uint32_t (*)[2])r_items, n, key));
                ++searches;
            }
        }
    }
    printf("rust crt: x4::crt sorts as C's qsort (equal keys in the same order) on %llu arrays "
           "and finds what C's bsearch finds on %llu searches PASS\n",
           (unsigned long long)sorts, (unsigned long long)searches);
}

/* ---- x4::lua against the C methods' calls: a fake Lua state records every push ---- */

static char test_rs_lua_log[2048];
static size_t test_rs_lua_at;
static double test_rs_lua_number;
static const char *test_rs_lua_text;
static void test_rs_lua_note(const char *text, size_t n) {
    if (test_rs_lua_at + n + 2 < sizeof(test_rs_lua_log)) {
        memcpy(test_rs_lua_log + test_rs_lua_at, text, n);
        test_rs_lua_at += n;
        test_rs_lua_log[test_rs_lua_at++] = '|';
        test_rs_lua_log[test_rs_lua_at] = 0;
    }
}
static double test_rs_lua_tonumber(lua_State *L, int i) {
    (void)L;
    return i == 1 ? test_rs_lua_number : 0;
}
static const char *test_rs_lua_tolstring(lua_State *L, int i, size_t *n) {
    (void)L;
    if (i != 2 || !test_rs_lua_text) {
        return NULL;
    }
    if (n) {
        *n = strlen(test_rs_lua_text);
    }
    return test_rs_lua_text;
}
static void test_rs_lua_pushnumber(lua_State *L, double v) {
    (void)L;
    char text[64];
    test_rs_lua_note(text, (size_t)snprintf(text, sizeof(text), "n%.17g", v));
}
static void test_rs_lua_pushnil(lua_State *L) {
    (void)L;
    test_rs_lua_note("nil", 3);
}
static void test_rs_lua_pushlstring(lua_State *L, const char *s, size_t n) {
    (void)L;
    test_rs_lua_note("s", 1);
    test_rs_lua_note(s, n);
}
/* The C twin of x4_test_lua (selftest.rs). Its (uint64_t) of a negative double is what the optimised C does;
 * the -O0 test build's sanitizer would stop at it. */
__attribute__((no_sanitize("float-cast-overflow"))) static int test_rs_c_lua(lua_State *L, size_t capacity) {
    double number = p_lua_tonumber(L, 1);
    size_t length = 0;
    const char *s = p_lua_tolstring(L, 2, &length);
    char text[32] = {0};
    if (s) {
        length = length < sizeof(text) ? length : sizeof(text);
        memcpy(text, s, length);
    } else {
        length = 0;
    }
    p_lua_pushnumber(L, number * 2.0);
    p_lua_pushnumber(L, number > 1.0);
    p_lua_pushnil(L);
    p_lua_pushlstring(L, text, length);
    char out[256];
    capacity = capacity < sizeof(out) ? capacity : sizeof(out);
    out[0] = 0;
    status_row row = status_begin(out, capacity);
    status_u64(&row, "number", (uint64_t)number);
    status_key(&row, "text");
    status_append_format(&row, "%.*s", (int)length, text);
    int n = srow_done("lua_test_status", out, capacity, status_end(&row));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 5;
}
static void test_rs_lua(void) {
    static const double numbers[] = {0, 1, 2.5, 12345, -3};
    static const char *texts[] = {NULL, "", "abc", "a longer text of thirty-one by"};
    static const size_t capacities[] = {8, 12, 20, 40, 256};
    p_lua_tonumber = test_rs_lua_tonumber;
    p_lua_tolstring = test_rs_lua_tolstring;
    p_lua_pushnumber = test_rs_lua_pushnumber;
    p_lua_pushnil = test_rs_lua_pushnil;
    p_lua_pushlstring = test_rs_lua_pushlstring;
    char c_log[sizeof(test_rs_lua_log)];
    unsigned calls = 0;
    const int64_t cuts_before = srow_cuts;
    for (size_t i = 0; i < sizeof(numbers) / sizeof(*numbers); i++) {
        for (size_t t = 0; t < sizeof(texts) / sizeof(*texts); t++) {
            for (size_t k = 0; k < sizeof(capacities) / sizeof(*capacities); k++) {
                test_rs_lua_number = numbers[i];
                test_rs_lua_text = texts[t];
                test_rs_lua_at = 0;
                test_rs_lua_log[0] = 0;
                assert(test_rs_c_lua(NULL, capacities[k]) == 5);
                memcpy(c_log, test_rs_lua_log, sizeof(c_log));
                test_rs_lua_at = 0;
                test_rs_lua_log[0] = 0;
                assert(x4_test_lua(NULL, capacities[k]) == 5);
                if (strcmp(c_log, test_rs_lua_log)) {
                    printf("rust lua: C %s\nrust lua: Rust %s\n", c_log, test_rs_lua_log);
                    assert(0);
                }
                ++calls;
            }
        }
    }
    assert(srow_cuts > cuts_before); /* the small buffers were cut and counted, by both */
    printf("rust lua: x4::lua makes the C method's Lua calls in the same order with the same values "
           "on %u calls (numbers, strings, nil, flags, status rows cut and whole) PASS\n",
           calls);
}

/* ---- x4::math: the C unit's own functions ---- */

static void test_rs_math(void) {
    uint64_t seed = 12345, checked = 0;
    for (int i = 0; i < 200000; i++) {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        double x, y;
        uint64_t bx = seed, by = seed * 0x9e3779b97f4a7c15ull;
        memcpy(&x, &bx, 8);
        memcpy(&y, &by, 8);
        if (i % 2) {
            x = (double)(int64_t)(seed >> 20) / 1048576.0;
            y = (double)(int64_t)(by >> 24) / 4096.0;
        }
        const double c[] = {sin(x),
                            cos(x),
                            exp(x),
                            log(x),
                            pow(x, y),
                            atan2(x, y),
                            fmod(x, y),
                            floor(x),
                            sqrt(x),
                            acos(x),
                            fabs(x),
                            (double)sinf((float)x),
                            (double)sqrtf((float)x)};
        for (int kind = 0; kind < 13; kind++) {
            const double r = x4_test_math(kind, x, y);
            if (memcmp(&c[kind], &r, 8)) {
                printf("rust math: kind %d x %a y %a: C %a Rust %a\n", kind, x, y, c[kind], r);
                assert(0);
            }
            ++checked;
        }
    }
    printf("rust math: x4::math gives the C unit's bits on %llu calls "
           "(sin cos exp log pow atan2 fmod floor sqrt acos fabs sinf sqrtf) PASS\n",
           (unsigned long long)checked);
}

/* ---- C's float-to-integer casts (x4::float::to_*_c) ---- */

/* The casts of out-of-range doubles are what the optimised C build does (the -O0 sanitizer would stop at
 * them). */
__attribute__((no_sanitize("float-cast-overflow"))) static void test_rs_casts(void) {
    static const double values[] = {0.0,
                                    -0.0,
                                    0.5,
                                    -0.5,
                                    1.9,
                                    -1.9,
                                    2147483647.0,
                                    2147483648.0,
                                    -2147483648.0,
                                    -2147483649.0,
                                    4294967295.0,
                                    4294967296.0,
                                    9.2233720368547758e18,
                                    9.2233720368547758e18 * 2,
                                    1.8446744073709552e19,
                                    -3.0,
                                    -1e19,
                                    1e300,
                                    -1e300};
    uint64_t checked = 0, seed = 99;
    for (int i = 0; i < 100000 + (int)(sizeof(values) / sizeof(*values)); i++) {
        double x;
        if (i < (int)(sizeof(values) / sizeof(*values))) {
            x = values[i];
        } else {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            uint64_t bits = seed;
            memcpy(&x, &bits, 8);
            if (i % 3) {
                x = (double)(int64_t)seed / (double)(1ull << (i % 40));
            }
        }
        volatile double v = x;
        const uint64_t c[4] = {(uint64_t)(uint32_t)(int)v, (uint64_t)(int64_t)v, (uint64_t)(unsigned)v,
                               (uint64_t)v};
        for (int kind = 0; kind < 4; kind++) {
            const uint64_t r = x4_test_cast(kind, x);
            if (c[kind] != r) {
                printf("rust cast: kind %d x %a: C %llx Rust %llx\n", kind, x, (unsigned long long)c[kind],
                       (unsigned long long)r);
                assert(0);
            }
            ++checked;
        }
    }
    printf("rust cast: x4::float's C casts equal the C build's (int)/(int64_t)/(unsigned)/(uint64_t) "
           "of a double on %llu values (NaN, inf, out of range, negative) PASS\n",
           (unsigned long long)checked);
}

/* ---- x4::guard: C's __try for Rust ---- */

/* An exception the Rust guard did not take reaches the C __try around it, as through C frames. */
static int test_rs_outer(int kind, unsigned code, uintptr_t address, unsigned raise_code, uint64_t *value) {
    __try {
        *value = x4_test_catch(kind, code, address, raise_code);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return (int)GetExceptionCode();
    }
    return 0;
}
static int test_rs_outer_finally(unsigned raise_code, int *cleaned, int *result) {
    __try {
        *result = x4_test_finally(raise_code, cleaned);
    } __except (GetExceptionCode() == raise_code ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return 1;
    }
    return 0;
}
static void test_rs_guards(void) {
    const uint64_t fault_av = 0xdead000000000000ull | 0xc0000005u;
    uint64_t v = 0;
    for (int kind = 0; kind <= 4; kind++) {
        /* no fault: the body's value */
        assert(test_rs_outer(kind, 0xe0424242u, 0, 0, &v) == 0 && v == 7);
    }
    /* an access violation: taken by AV, AV-or-guard, any, and the custom read filter; not by one code */
    assert(test_rs_outer(0, 0, 16, 0, &v) == 0 && v == fault_av);
    assert(test_rs_outer(1, 0, 16, 0, &v) == 0 && v == fault_av);
    assert(test_rs_outer(2, 0, 16, 0, &v) == 0 && v == fault_av);
    assert(test_rs_outer(4, 0, 16, 0, &v) == 0 && v == fault_av);
    v = 1;
    assert(test_rs_outer(3, 0xe0424242u, 16, 0, &v) == (int)0xc0000005u &&
           v == 1); /* passed on to the C __try */
    /* our own raised code: taken by its own filter and by any; passed on by the AV filters */
    assert(test_rs_outer(3, 0xe0424242u, 0, 0xe0424242u, &v) == 0 &&
           v == (0xdead000000000000ull | 0xe0424242u));
    assert(test_rs_outer(2, 0, 0, 0xe0424242u, &v) == 0 && v == (0xdead000000000000ull | 0xe0424242u));
    v = 1;
    assert(test_rs_outer(0, 0, 0, 0xe0424242u, &v) == (int)0xe0424242u && v == 1);
    assert(test_rs_outer(4, 0, 0, 0xe0424242u, &v) == (int)0xe0424242u && v == 1);
    /* finally: the cleanup runs after the body, and on the unwind of an exception it does not take */
    int cleaned = 0, result = 0;
    assert(test_rs_outer_finally(0, &cleaned, &result) == 0 && cleaned == 1 && result == 5);
    cleaned = 0;
    result = -1;
    assert(test_rs_outer_finally(0xe0777777u, &cleaned, &result) == 1 && cleaned == 1 && result == -1);
    printf("rust guard: x4::guard::catch takes what its filter (access violation, guard page, any, one code, "
           "a Rust filter) takes and passes the rest on through its Rust frames; finally's cleanup runs on "
           "return and on an unwind PASS\n");
}

/* ---- x4::guard::{catch_scope, finally_flow}: plain reads inside a guard, AbnormalTermination() ---- */

static void test_rs_guard_forms(void) {
    uint64_t word = 0x1122334455667788ull;
    assert(x4_test_catch_scope((uintptr_t)&word) == word);
    assert(x4_test_catch_scope(16) == (0xdead000000000000ull | 0xc0000005u));
    int abnormal = -1;
    assert(x4_test_finally_flow(0, 0, &abnormal) == 5 && abnormal == 0); /* ran to its end */
    abnormal = -1;
    assert(x4_test_finally_flow(0, 1, &abnormal) == 3 && abnormal == 1); /* C's return out of the __try */
    abnormal = -1;
    int caught = 0;
    __try {
        x4_test_finally_flow(0xe0777777u, 0, &abnormal);
    } __except (GetExceptionCode() == 0xe0777777u ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        caught = 1;
    }
    assert(caught && abnormal == 1); /* an unwind through it */
    printf("rust guard forms: catch_scope's plain copy is taken by its filter; finally_flow's cleanup sees "
           "AbnormalTermination() for a normal end, an early leave and an unwind PASS\n");
}

/* ---- B3e: core methods against the C they stand for ---- */

/* Stand-in objects in our own memory: an entity, three ancestors, a stranger, and its occupied list. */
static unsigned char test_rs_objects[6][0x400];
static unsigned char *test_rs_list[70];

/* Shape `shape` of the entity's occupied list and parent chain (see test_rs_occupied). */
static void test_rs_occupied_shape(int shape) {
    memset(test_rs_objects, 0, sizeof(test_rs_objects));
    memset(test_rs_list, 0, sizeof(test_rs_list));
    for (int i = 0; i < 3; i++) {
        *(unsigned char **)(test_rs_objects[i] + X4_OFF_COMPONENT_PARENT) = test_rs_objects[i + 1];
    }
    unsigned char *entity = test_rs_objects[0];
    unsigned char **begin = test_rs_list, **end = test_rs_list + 4;
    switch (shape) {
        case 0: /* an empty list */
            end = begin;
            break;
        case 1: /* the first entry is an ancestor */
            test_rs_list[0] = test_rs_objects[2];
            break;
        case 2: /* the first non-null entry is an ancestor */
            test_rs_list[1] = test_rs_objects[3];
            break;
        case 3: /* the entry is no ancestor */
            test_rs_list[0] = test_rs_objects[5];
            break;
        case 4: /* no list */
            begin = NULL;
            break;
        case 5: /* the end before the start */
            begin = test_rs_list + 4;
            end = test_rs_list;
            break;
        case 6: /* the first non-null entry past the scan */
            end = test_rs_list + 70;
            test_rs_list[65] = test_rs_objects[2];
            break;
        default: /* a parent cycle: the walk stops at its depth */
            *(unsigned char **)(test_rs_objects[3] + X4_OFF_COMPONENT_PARENT) = test_rs_objects[1];
            test_rs_list[0] = test_rs_objects[5];
            break;
    }
    *(unsigned char ***)(entity + X4_OFF_ENTITY_OCCUPIED_BEGIN) = begin;
    *(unsigned char ***)(entity + X4_OFF_ENTITY_OCCUPIED_END) = end;
}

static void test_rs_occupied(void) {
    for (int shape = 0; shape < 8; shape++) {
        test_rs_occupied_shape(shape);
        x4_component entity = x4_component_from_pointer(test_rs_objects[0]);
        const uintptr_t c = x4_player_occupied_container(entity).raw;
        assert(c == x4_test_occupied((uintptr_t)test_rs_objects[0]));
        assert((shape == 1 || shape == 2) == (c != 0));
    }
    assert(x4_test_occupied(0) == 0);
    uint64_t word = 5;
    assert(x4_test_words(&word) == ((5ull << 32) | (7u << 24) | (7u << 16) | (9u << 8) | 9u) && word == 9);
    printf("rust core methods: occupied_container equals x4/player.h's on 8 list and tree shapes; plain and "
           "interlocked words as C's PASS\n");
}

/* ---- B3f: IsClass on a live object, text pins ---- */

static void *test_rs_isa_vtable[X4_SLOT_COMPONENT_IS_CLASS + 1];
static unsigned char test_rs_isa_object[16];
/* A stand-in IsClass: bit 8 always set, the low byte the answer (X4's bool is AL only). */
static int test_rs_isa(void *component, int class_id) {
    return component == test_rs_isa_object && class_id == 7 ? 0x101 : 0x100;
}
/* C's IsClass call as the plain-load modules write it (players/slots/pilot_helm.h phelm_is) inside their
 * guard: 1 or 0 its answer, 2 no object or an unreadable or NULL vtable, 3 the guard took a fault. */
static int test_rs_is_class_c(void *component, int class_id) {
    void **vtable = NULL;
    if (!component || !read_local(component, &vtable, 8) || !vtable) {
        return 2;
    }
    __try {
        return ((unsigned char (*)(void *, int))vtable[X4_SLOT_COMPONENT_IS_CLASS])(component, class_id) != 0;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        return 3;
    }
}

static void test_rs_is_class_live(void) {
    void *const vtable = test_rs_isa_vtable;
    memcpy(test_rs_isa_object, &vtable, sizeof(vtable));
    static const struct {
        int entry, zero_vtable, class_id, want;
    } cases[] = {{1, 0, 7, 1}, {1, 0, 8, 0}, {0, 0, 7, 3}, {1, 1, 7, 2}};
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        test_rs_isa_vtable[X4_SLOT_COMPONENT_IS_CLASS] = cases[i].entry ? (void *)test_rs_isa : NULL;
        void *const v = cases[i].zero_vtable ? NULL : vtable;
        memcpy(test_rs_isa_object, &v, sizeof(v));
        const int c = test_rs_is_class_c(test_rs_isa_object, cases[i].class_id);
        assert(c == cases[i].want &&
               x4_test_is_class_live((uintptr_t)test_rs_isa_object, cases[i].class_id) == c);
    }
    /* no object, an unreadable one */
    assert(test_rs_is_class_c(NULL, 7) == 2 && x4_test_is_class_live(0, 7) == 2);
    assert(test_rs_is_class_c((void *)16, 7) == 2 && x4_test_is_class_live(16, 7) == 2);
    /* x4/component.h's int form reads all of EAX: 0x100 is "of the class" there, not in the byte form */
    memcpy(test_rs_isa_object, &vtable, sizeof(vtable));
    test_rs_isa_vtable[X4_SLOT_COMPONENT_IS_CLASS] = (void *)test_rs_isa;
    assert(x4_component_is_class(x4_component_from_pointer(test_rs_isa_object), 8).value == 0x100);
}

static unsigned char test_rs_text_image[0x2000], test_rs_text_other[0x2000];
#define TEST_RS_TEXT_AT 0x1100u /* a 9.00 RVA of the stand-in (no build selected: X4P/X4B add it unmapped) */

static void test_rs_text_is(void) {
    static const char *const texts[] = {"npcstatemachine", "npcstate", "npcstatemachines", "npcstatemachinE",
                                        ""};
    memcpy(test_rs_text_image + TEST_RS_TEXT_AT, "npcstatemachine", 16);
    memcpy(test_rs_text_other + TEST_RS_TEXT_AT, "npcstate\0", 9);
    unsigned char *const saved = image;
    unsigned n = 0;
    for (int which = 0; which < 2; which++) {
        image = which ? test_rs_text_other : test_rs_text_image;
        for (unsigned i = 0; i < sizeof(texts) / sizeof(*texts); i++) {
            for (uint32_t at = TEST_RS_TEXT_AT; at <= TEST_RS_TEXT_AT + 16u; at += 8u) {
                const size_t size = strlen(texts[i]) + 1;
                const int c_image = !memcmp(X4P(at), texts[i], size);
                const int c_base = !memcmp(X4B(test_rs_text_image, at), texts[i], size);
                assert(x4_test_text_is(0, at, texts[i]) == c_image);
                assert(x4_test_text_is((uintptr_t)test_rs_text_image, at, texts[i]) == c_base);
                n += 2;
            }
        }
    }
    image = saved;
    /* the cases hold both answers */
    assert(x4_test_text_is((uintptr_t)test_rs_text_image, TEST_RS_TEXT_AT, "npcstatemachine") == 1 &&
           x4_test_text_is((uintptr_t)test_rs_text_image, TEST_RS_TEXT_AT, "npcstate") == 0);
    printf("rust core B3f: is_class_live answers as C's plain IsClass call on 6 object shapes, a NULL entry "
           "faulting into the caller's guard; text_is and text_is_in equal C's memcmp on %u cases PASS\n",
           n);
}

/* A stand-in for an X4 entry the UI guard calls at a runtime address: every argument reaches it, so the
 * answer shows each one (the two floats after the fourth argument travel on the stack). */
static uint64_t test_rs_entry(uint64_t id, const char *first, const char *second, float x, float y,
                              double z) {
    return id * 1000003u + strlen(first) * 1009u + strlen(second) * 101u + (uint64_t)(x * 4.0f) +
           ((uint64_t)(y * 8.0f) << 20) + ((uint64_t)(z * 16.0) << 40);
}

static void test_rs_call_at(void) {
    const uintptr_t entry = (uintptr_t)test_rs_entry;
    static const struct {
        uint64_t id;
        const char *first, *second;
        float x, y;
        double z;
    } cases[] = {{1, "a", "", 0.25f, 0.5f, 1.0},
                 {77, "npcstatemachine", "pilot", 3.5f, -0.0f, 2.25},
                 {0xffffffffffull, "", "x", 1e3f, 7.75f, 1e3}};
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        const uint64_t c = test_rs_entry(cases[i].id, cases[i].first, cases[i].second, cases[i].x, cases[i].y,
                                         cases[i].z);
        assert(x4_test_call_at(entry, cases[i].id, cases[i].first, cases[i].second, cases[i].x, cases[i].y,
                               cases[i].z) == c);
    }
    assert(x4_test_call_at(0, 1, "a", "b", 1.0f, 1.0f, 1.0) == UINT64_MAX);
    printf("rust core B3g: Address::as_c_fn calls a runtime entry with C's arguments (integer, strings, f32, "
           "f64 on the stack) on 3 cases; NULL answers None PASS\n");
}

/* C's two IsClass forms that check the entry for NULL (determinism/attention/region_camera): both reads
 * guarded (live 0, rc_is_class) or a plain entry load (live 1, policy.h); 1 or 0 the byte answer, 2 none. */
static int test_rs_is_class_fn_c(void *object, int live, int class_id) {
    void **vtable = NULL;
    unsigned char (*is_class)(void *, int) = NULL;
    if (!object || !read_local(object, &vtable, 8) || !vtable) {
        return 2;
    }
    if (live) {
        is_class = (unsigned char (*)(void *, int))vtable[X4_SLOT_COMPONENT_IS_CLASS];
    } else if (!read_local((unsigned char *)vtable + 8u * X4_SLOT_COMPONENT_IS_CLASS, &is_class, 8)) {
        return 2;
    }
    return is_class ? is_class(object, class_id) != 0 : 2;
}

static void test_rs_b3h(void) {
    void *const vtable = test_rs_isa_vtable;
    unsigned n = 0;
    for (int entry = 0; entry < 2; entry++) {
        test_rs_isa_vtable[X4_SLOT_COMPONENT_IS_CLASS] = entry ? (void *)test_rs_isa : NULL;
        for (int shape = 0; shape < 3; shape++) {
            void *const v = shape == 1 ? NULL : vtable;
            memcpy(test_rs_isa_object, &v, sizeof(v));
            void *const object = shape == 2 ? (void *)16 : (void *)test_rs_isa_object;
            for (int live = 0; live < 2; live++) {
                for (int class_id = 7; class_id <= 8; class_id++, n++) {
                    assert(x4_test_is_class_fn((uintptr_t)object, live, class_id) ==
                           test_rs_is_class_fn_c(object, live, class_id));
                }
            }
        }
    }
    memcpy(test_rs_isa_object, &vtable, sizeof(vtable));
    assert(x4_test_is_class_fn((uintptr_t)test_rs_isa_object, 1, 7) == 1);
    uint64_t record[3] = {0, 0, 0};
    assert(x4_test_threads(record) == 0x3ffu && record[0] == 41);
    printf("rust core B3h: is_class_fn / is_class_fn_live answer as C's guarded and plain-entry forms on %u "
           "cases; x4::thread starts, suspends, resumes, waits, signals and closes as Windows does PASS\n",
           n);
}

/* Core B3i: a c_api constant whose Rust const carries the C name answers the value (FAQ S30); floats
 * answer their bits; a needs list in c_api `state` is C's `const x4_function *const [N]` (view_points). */
static void test_rs_b3i(void) {
    assert(x4_test_b3i_const_X4_TEST_S30() == 0x5330);
    const double f64 = 0.004;
    const float f32 = -1.5f;
    uint64_t f64_bits = 0;
    uint32_t f32_bits = 0;
    memcpy(&f64_bits, &f64, 8);
    memcpy(&f32_bits, &f32, 4);
    assert(x4_test_b3i_const_X4_TEST_F64() == (int64_t)f64_bits);
    assert(x4_test_b3i_const_X4_TEST_F32() == (int64_t)f32_bits);
    const x4_function *const *needs = *x4_test_b3i_state_test_needs();
    assert(needs[0]->rva == 0x1000 && needs[0]->size == 8 && needs[1]->rva == 0x2000 && needs[1]->size == 16);
    assert(x4_test_b3i_state_test_needs() == x4_test_b3i_state_test_needs());
    printf("rust core B3i: a c_api constant named like its C constant answers its value; double and float "
           "constants answer their bits; a needs list reads as C's const x4_function *const [2] PASS\n");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    test_rs_guard();
    test_rs_thunk();
    test_rs_float();
    test_rs_rows();
    test_rs_crt();
    test_rs_lua();
    test_rs_math();
    test_rs_casts();
    test_rs_guards();
    test_rs_guard_forms();
    test_rs_occupied();
    test_rs_is_class_live();
    test_rs_text_is();
    test_rs_call_at();
    test_rs_b3h();
    test_rs_b3i();
    test_rs_bench();
    return 0;
}
