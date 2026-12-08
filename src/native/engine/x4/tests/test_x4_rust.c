/* The Rust core's hard parts, run in the gate's own test build (build_native_gate.py --test --rust).
 * The guarded copy without SEH (a vectored handler and a fixed fault point) answers as the gate's __try read
 * on readable, unreadable, decommitted, freed and guard pages; the costs of both are printed.
 * A naked entry thunk keeps the volatile registers.
 * musl's atan2 in Rust gives the same bits as portable_math's C on 2^27 inputs per MXCSR mode.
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

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    test_rs_guard();
    test_rs_thunk();
    test_rs_float();
    test_rs_bench();
    return 0;
}
