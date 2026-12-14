/* Safe position order (experiment, off by default): GetSafePos's boxes are sorted before X4's solver runs.
 * X4's solver absorbs its boxes in vector order, and the result moves by 1 to 3 ulps with the order; a
 * sector's box cache keeps the order of its history, so a hot joiner's caches differed from the session's.
 * Sorted by the bytes the solver reads, the result depends only on the set of boxes. Every PC arms it.
 * Turn on: native_gate_safe_pos_order (excluded from defaults until a long hot-join soak); stop reason 197.
 * Diagnostic: native_gate_safe_pos_dump = {from, to} writes every solver call in that tick window.
 * History: docs/native/history/safe_pos_order.md */

/* How it works.
 * The solver's first five bytes become a jump to a stub on our page near the image, which calls spo_hook; the
 * trampoline replays the solver's first instructions and jumps back. Installed and restored with every other
 * thread suspended. While installed, reads of the solver through the original-byte view see X4's bytes, so
 * other modules' pins pass; modules that hook the same entry refuse while this one holds it. */

/* Entry points (callers in core/gate.c unless named).
 *   spo_arm(sort)                        gate.safe_pos_order: UI thread, before the first admitted frame
 *   spo_dump_set(from, to)               gate.safe_pos_dump: at configuration time
 *   spo_hook(vec, p, r, dir, ...)        called by X4 at the solver's entry, on any thread that runs it
 *   spo_check()                          every gate tick: flushes the dump; stop 197 if the entry changed
 *   spo_owned()                          the gate's checks of every patched site
 *   spo_overlaps, spo_unpatch_copy       fp_patch_view: other modules' pins see X4's bytes
 *   spo_restore()                        at the stop
 *   spo_status(out, capacity)            gate.safe_pos_order_status: the SAFE_POS_ORDER row
 *   spo_jump_to(at, target)              other modules' stubs: nav_search, path_pass, impulse, watches
 * The gate.* methods are in determinism/flight/lua/safe_pos_order_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_safe_pos_order   experiment, excluded: true sorts the boxes
 *   native_gate_safe_pos_dump    diagnostic: {from, to}, SAFE_POS_DUMP rows; hooks the entry without sorting
 * Stop reason 197 (SPO_STOP_REASON): the entry or the page changed, or the hook failed.
 * Status SAFE_POS_ORDER: installed, sort, stage, calls, sorted, moved, invalid, largest vector, the dump. */

/* ---- The solver ---- */

#define SPO_SOLVER X4_RVA_SAFE_POS_SOLVE
#define SPO_RESUME X4_RVA_SAFE_POS_SOLVE_RESUME
#define SPO_SIZE 0x567u
#define SPO_SHA "20b7ad8293e574399b0f9478be79216349b1981a9c1a4faf7a9e4808153dde07"
/* The page near the image: the stub that calls spo_hook, then the trampoline back into the solver. */
#define SPO_PAGE_ANCHOR 0x14e0000u
#define SPO_STUB 0x00u  /* jmp [rip] -> spo_hook */
#define SPO_TRAMP 0x20u /* mov rax,rsp; mov [rax+0x18],rbx; jmp [rip] -> 0x14e4327 */
#define SPO_CODE 0x40u
/* The solver's first two instructions, replayed by the trampoline. */
static const unsigned char spo_original[7] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x18};
typedef uint64_t (*spo_fn)(void *, float *, float, float *, float, uint64_t, uint64_t, float *, float);

/* ---- Constants and state ---- */

#define SPO_STOP_REASON 197u
/* One box of the vector, and the most boxes a vector may hold to be sorted. */
#define SPO_BOX 0x70u
#define SPO_MAX_BOXES 65536u
/* Set on the UI thread at arm and restore. */
static int spo_installed, spo_restored, spo_sort_on;
static unsigned char *spo_page;
static volatile LONG spo_any;   /* the entry may hold our bytes: the view is on */
/* Interlocked counters of the hook. */
static volatile LONG64 spo_calls, spo_sorted, spo_moved, spo_invalid, spo_max_n, spo_failures;
static const char *spo_stage = "idle";
/* The dump: boxes per row at most, and the buffer's cap. */
#define SPO_DUMP_BOXES 512u
#define SPO_DUMP_CAP ((size_t)96 << 20)
/* The tick window and the sink, set at configuration time. */
static uint64_t spo_dump_from, spo_dump_to;
static void (*spo_dump_sink)(const char *, int);
/* The rows not yet flushed, under spo_dump_lock. */
static SRWLOCK spo_dump_lock = SRWLOCK_INIT;
static char *spo_dump_buffer;
static size_t spo_dump_used, spo_dump_capacity;
/* Interlocked. */
static volatile LONG spo_dump_seq;
static volatile LONG64 spo_dump_rows, spo_dump_dropped;

/* ---- Sorting the boxes ---- */

/* The order: the bytes the solver reads, as unsigned bytes. */
static int spo_compare(const unsigned char *a, const unsigned char *b) {
    const int head = memcmp(a, b, 0x24);
    return head ? head : memcmp(a + 0x30, b + 0x30, SPO_BOX - 0x30);
}
/* Sort n boxes in place (insertion sort: stable and allocation free; the vectors are a few hundred boxes);
 * returns whether any box moved. */
static int spo_sort_boxes(unsigned char *begin, size_t n) {
    int moved = 0;
    unsigned char held[SPO_BOX];
    for (size_t i = 1; i < n; i++) {
        unsigned char *box = begin + i * SPO_BOX;
        if (spo_compare(box - SPO_BOX, box) <= 0) {
            continue;
        }
        memcpy(held, box, SPO_BOX);
        size_t j = i;
        while (j && spo_compare(begin + (j - 1) * SPO_BOX, held) > 0) {
            memcpy(begin + j * SPO_BOX, begin + (j - 1) * SPO_BOX, SPO_BOX);
            --j;
        }
        memcpy(begin + j * SPO_BOX, held, SPO_BOX);
        moved = 1;
    }
    return moved;
}
/* The vector the solver gets: begin and end (16 bytes), whole boxes; refused
 * vectors go to the solver unsorted. */
static void spo_sort_vector(void *vec) {
    uintptr_t be[2];
    if (!vec || !read_local(vec, be, 16) || be[1] < be[0] || (be[1] - be[0]) % SPO_BOX ||
        (be[1] - be[0]) / SPO_BOX > SPO_MAX_BOXES) {
        InterlockedIncrement64(&spo_invalid);
        return;
    }
    const size_t n = (be[1] - be[0]) / SPO_BOX;
    if (n > 1 && be[0]) {
        InterlockedIncrement64(&spo_sorted);
        if (spo_sort_boxes((unsigned char *)be[0], n)) {
            InterlockedIncrement64(&spo_moved);
        }
    }
    LONG64 now = spo_max_n;
    while ((LONG64)n > now) {
        const LONG64 seen = InterlockedCompareExchange64(&spo_max_n, (LONG64)n, now);
        if (seen == now) {
            break;
        }
        now = seen;
    }
}

/* ---- Dump rows ---- */

static void spo_hex(char *out, const void *data, size_t bytes) {
    static const char digits[] = "0123456789abcdef";
    const unsigned char *b = (const unsigned char *)data;
    for (size_t i = 0; i < bytes; i++) {
        out[2 * i] = digits[b[i] >> 4];
        out[2 * i + 1] = digits[b[i] & 15];
    }
    out[2 * bytes] = 0;
}
/* The row up to the point after (appended by spo_dump_finish); NULL when unreadable or out of memory. */
static char *spo_dump_begin(void *vec, const float *p, float r, const float *dir, float a5, uint64_t a7,
                            const float *move, float a9, uint64_t tick, uintptr_t caller, size_t *used) {
    uintptr_t be[2];
    float pt[4], d[4], mv[4];
    size_t n = 0;
    int over = 0;
    if (!vec || !read_local(vec, be, 16) || be[1] < be[0] || (be[1] - be[0]) % SPO_BOX || !p ||
        !read_local(p, pt, 16) || !dir || !read_local(dir, d, 16) || (move && !read_local(move, mv, 16))) {
        InterlockedIncrement64(&spo_dump_dropped);
        return NULL;
    }
    n = (be[1] - be[0]) / SPO_BOX;
    over = n > SPO_DUMP_BOXES;
    const size_t capacity = 640 + (over ? 0 : n * SPO_BOX * 2);
    char *row = (char *)malloc(capacity);
    if (!row) {
        InterlockedIncrement64(&spo_dump_dropped);
        return NULL;
    }
    uint32_t rb, a5b, a9b;
    memcpy(&rb, &r, 4);
    memcpy(&a5b, &a5, 4);
    memcpy(&a9b, &a9, 4);
    char ph[33], dh[33], mh[33];
    spo_hex(ph, pt, 16);
    spo_hex(dh, d, 16);
    if (move) {
        spo_hex(mh, mv, 16);
    } else {
        strcpy(mh, "-");
    }
    int k = snprintf(
            row, capacity,
            "[X4LAN] NATIVE_GATE SAFE_POS_DUMP tick=%llu seq=%ld thread=%lu caller=%llx n=%llu r=%08x a5=%08x y=%u a9=%08x move=%s p0=%s dir=%s boxes=",
            (unsigned long long)tick, (long)InterlockedIncrement(&spo_dump_seq),
            (unsigned long)GetCurrentThreadId(), (unsigned long long)caller, (unsigned long long)n, rb, a5b,
            (unsigned)(a7 & 0xffu), a9b, mh, ph, dh);
    if (k <= 0 || (size_t)k >= capacity) {
        free(row);
        InterlockedIncrement64(&spo_dump_dropped);
        return NULL;
    }
    size_t at = (size_t)k;
    if (over) {
        memcpy(row + at, "over", 5);
        at += 4;
    } else {
        unsigned char box[SPO_BOX];
        for (size_t i = 0; i < n; i++) {
            if (!read_local((const unsigned char *)be[0] + i * SPO_BOX, box, SPO_BOX)) {
                free(row);
                InterlockedIncrement64(&spo_dump_dropped);
                return NULL;
            }
            memset(box + 0x24, 0, 0x0c);
            spo_hex(row + at, box, SPO_BOX);
            at += SPO_BOX * 2;
        }
    }
    *used = at;
    return row;
}
static void spo_dump_finish(char *row, size_t used, const float *p) {
    float pt[4];
    char ph[33];
    if (!read_local(p, pt, 16)) {
        strcpy(ph, "x");
    } else {
        spo_hex(ph, pt, 16);
    }
    const size_t tail = strlen(ph) + 8;
    AcquireSRWLockExclusive(&spo_dump_lock);
    if (spo_dump_used + used + tail > spo_dump_capacity && spo_dump_capacity < SPO_DUMP_CAP) {
        size_t want = spo_dump_capacity ? spo_dump_capacity : (size_t)1 << 22;
        while (want < spo_dump_used + used + tail && want < SPO_DUMP_CAP) {
            want *= 2;
        }
        char *grown = (char *)realloc(spo_dump_buffer, want);
        if (grown) {
            spo_dump_buffer = grown;
            spo_dump_capacity = want;
        }
    }
    if (spo_dump_used + used + tail <= spo_dump_capacity) {
        memcpy(spo_dump_buffer + spo_dump_used, row, used);
        spo_dump_used += used;
        spo_dump_used += (size_t)sprintf(spo_dump_buffer + spo_dump_used, " p1=%s\r\n", ph);
        InterlockedIncrement64(&spo_dump_rows);
    } else {
        InterlockedIncrement64(&spo_dump_dropped);
    }
    ReleaseSRWLockExclusive(&spo_dump_lock);
    free(row);
}
/* Rows to the sink (UI thread, the gate tick). */
static void spo_dump_flush(void) {
    if (!spo_dump_sink) {
        return;
    }
    AcquireSRWLockExclusive(&spo_dump_lock);
    if (spo_dump_used) {
        spo_dump_sink(spo_dump_buffer, (int)spo_dump_used);
        spo_dump_used = 0;
    }
    ReleaseSRWLockExclusive(&spo_dump_lock);
}
/* gate.safe_pos_dump(from,to): config time (before the UI thread is known), like gate.world_static. */
static int spo_dump_set(double from, double to) {
    if (!isfinite(from) || !isfinite(to) || floor(from) != from || floor(to) != to || from < 1 || to < from ||
        to > 1e9) {
        return 0;
    }
    spo_dump_from = (uint64_t)from;
    spo_dump_to = (uint64_t)to;
    return 1;
}

/* ---- The hook ---- */

static __attribute__((noinline)) uint64_t spo_hook(void *vec, float *p, float r, float *dir, float a5,
                                                   uint64_t a6, uint64_t a7, float *move, float a9) {
    InterlockedIncrement64(&spo_calls);
    const uint64_t tick = stats.issued;
    char *row = NULL;
    size_t used = 0;
    if (spo_dump_to && tick >= spo_dump_from && tick <= spo_dump_to) {
        row = spo_dump_begin(vec, p, r, dir, a5, a7, move, a9, tick,
                             X4R((uintptr_t)__builtin_return_address(0)), &used);
    }
    if (stats.active && spo_sort_on) {
        spo_sort_vector(vec);
    }
    const uint64_t result = ((spo_fn)(void *)(spo_page + SPO_TRAMP))(vec, p, r, dir, a5, a6, a7, move, a9);
    if (row) {
        spo_dump_finish(row, used, p);
    }
    return result;
}

/* ---- The page ---- */

static void spo_jump_to(unsigned char *at, const void *target) {
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    memcpy(at, jump, 6);
    memcpy(at + 6, &target, 8);
}
static void spo_code(unsigned char out[SPO_CODE]) {
    memset(out, 0xcc, SPO_CODE);
    spo_jump_to(out + SPO_STUB, (const void *)spo_hook);
    memcpy(out + SPO_TRAMP, spo_original, 7);
    spo_jump_to(out + SPO_TRAMP + 7, (const void *)(X4P(SPO_RESUME)));
}
static int spo_reach(const unsigned char *page) {
    const intptr_t d = (intptr_t)(page + SPO_STUB) - (intptr_t)(X4P(SPO_SOLVER) + 5);
    return d > INT32_MIN + 0x2000 && d < INT32_MAX - 0x2000;
}
static unsigned char *spo_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(SPO_PAGE_ANCHOR)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            if (spo_reach(p)) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int spo_write_page(void) {
    DWORD old, ignored;
    if (!VirtualProtect(spo_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(spo_page, 0xcc, 0x1000);
    spo_code(spo_page);
    if (!VirtualProtect(spo_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), spo_page, 0x1000);
    return 1;
}
static int spo_page_ok(void) {
    unsigned char want[SPO_CODE];
    if (!spo_page) {
        return 0;
    }
    spo_code(want);
    return !memcmp(spo_page, want, SPO_CODE);
}
static void spo_patch_bytes(unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)(spo_page + SPO_STUB) - (intptr_t)(X4P(SPO_SOLVER) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
}
/* The entry, raw: 0 original, 1 our jump, -1 anything else. */
static int spo_state(void) {
    unsigned char now[5], ours[5];
    memcpy(now, (const void *)(X4P(SPO_SOLVER)), 5);
    if (!memcmp(now, spo_original, 5)) {
        return 0;
    }
    if (spo_page && spo_reach(spo_page)) {
        spo_patch_bytes(ours);
        if (!memcmp(now, ours, 5)) {
            return 1;
        }
    }
    return -1;
}

/* ---- Pins and the original-byte view (core/gate.c fp_patch_view) ---- */

static int spo_pins(void) {
    static unsigned char body[SPO_SIZE];
    return read_local(X4P(SPO_SOLVER), body, SPO_SIZE) && hash_ok(body, SPO_SIZE, SPO_SHA) &&
           !memcmp(body, spo_original, 7);
}
static int spo_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&spo_any || !image || !source || !bytes) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source, lo = (uintptr_t)(X4P(SPO_SOLVER)), hi = lo + 5;
    return a < hi && a + bytes > lo;
}
static void spo_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!spo_overlaps(source, bytes)) {
        return;
    }
    const uintptr_t a = (uintptr_t)source, lo = (uintptr_t)(X4P(SPO_SOLVER));
    for (unsigned i = 0; i < 5; i++) {
        if (lo + i >= a && lo + i < a + bytes) {
            ((unsigned char *)copy)[lo + i - a] = spo_original[i];
        }
    }
}

/* ---- Install with every other thread suspended, none inside the five patched bytes ---- */

static int spo_window_clear(void) {
    const uintptr_t entry = (uintptr_t)(X4P(SPO_SOLVER));
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[i], &c)) {
            return 0;
        }
        if (c.Rip > entry && c.Rip < entry + 5) {
            return 0;
        }
    }
    return 1;
}
/* 1 done, 0 refused or busy (nothing changed). */
static int spo_switch(int install) {
    unsigned char ours[5];
    spo_patch_bytes(ours);
    if (install) {
        InterlockedExchange(&spo_any, 1);
    }
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            break;
        }
        if (!spo_window_clear()) {
            pmath_thaw();
            Sleep(1);
            continue;
        }
        const int ok =
                view_cas_bytes(SPO_SOLVER, install ? spo_original : ours, install ? ours : spo_original, 5);
        pmath_thaw();
        if (ok && !install) {
            InterlockedExchange(&spo_any, 0);
        }
        if (!ok && install) {
            InterlockedExchange(&spo_any, 0);
        }
        return ok;
    }
    if (install) {
        InterlockedExchange(&spo_any, 0);
    }
    return 0;
}

/* ---- Arm, check, restore ---- */

/* gate.safe_pos_order(sort): UI thread, before the first admitted frame; sort 1 sorts the boxes, 0 only
 * hooks the entry (for the dump). */
static int spo_arm(int sort) {
    if (spo_installed) {
        return stats.active != 0 && spo_sort_on == sort;
    }
    spo_sort_on = sort;
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        spo_stage = "state";
        return 0;
    }
    if (!spo_pins()) {
        spo_stage = "pins";
        return 0;
    }
    if (spo_state() != 0) {
        spo_stage = "entry";
        return 0;
    } /* another module's patch (FR27, the step chain) */
    if (!spo_page) {
        spo_page = spo_alloc_page();
    }
    if (!spo_page || !spo_write_page() || !spo_page_ok()) {
        spo_stage = "page";
        return 0;
    }
    spo_calls = spo_sorted = spo_moved = spo_invalid = spo_max_n = spo_failures = 0;
    spo_restored = 0;
    if (!spo_switch(1)) {
        spo_stage = "busy";
        return 0;
    }
    spo_installed = 1;
    spo_stage = "armed";
    return 1;
}
static int spo_owned(void) {
    return !spo_installed || (spo_state() == 1 && spo_page_ok());
}
/* Gate tick: any change stops the gate with reason 197. */
static int spo_check(void) {
    spo_dump_flush();
    if (InterlockedCompareExchange64(&spo_failures, 0, 0)) {
        return 0;
    }
    if (!spo_owned()) {
        spo_stage = "site_changed";
        InterlockedIncrement64(&spo_failures);
        return 0;
    }
    return 1;
}
static void spo_restore(void) {
    if (!spo_installed) {
        return;
    }
    if (spo_state() != 1) {
        spo_stage = "restore_foreign";
        return;
    }
    if (spo_switch(0)) {
        spo_installed = 0;
        spo_restored = 1;
        spo_stage = "restored";
    } else {
        spo_stage = "restore_busy";
    }
}

/* ---- Status ---- */

static int spo_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", spo_installed);
    status_int(&row, "sort", spo_sort_on);
    status_int(&row, "restored", spo_restored);
    status_text(&row, "stage", spo_stage);
    status_i64(&row, "calls", spo_calls);
    status_i64(&row, "sorted", spo_sorted);
    status_i64(&row, "moved", spo_moved);
    status_i64(&row, "invalid", spo_invalid);
    status_i64(&row, "max_n", spo_max_n);
    status_i64(&row, "failures", spo_failures);
    status_key(&row, "dump");
    status_append_u64(&row, spo_dump_from);
    status_append_text(&row, ":");
    status_append_u64(&row, spo_dump_to);
    status_i64(&row, "dump_rows", spo_dump_rows);
    status_i64(&row, "dump_dropped", spo_dump_dropped);
    return status_end(&row);
}
