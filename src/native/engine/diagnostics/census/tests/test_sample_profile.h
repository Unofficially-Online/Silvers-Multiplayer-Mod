/* native_gate_sample_profile: module tables and lookups against the OS's own, chained
 * owners, walks of a live suspended thread (marks, inner, leaf classes), bounds and
 * unknown code, the inner table's overflow, rows, status bounds, arm/sample/restore. */
static volatile LONG test_sprof_run;
static unsigned char *volatile test_sprof_worker_teb;
__attribute__((noinline)) static uint64_t test_sprof_leaf(uint64_t x) {
    while (InterlockedCompareExchange(&test_sprof_run, 0, 0)) {
        x = x * 6364136223846793005ULL + 1442695040888963407ULL;
    }
    return x;
}
__attribute__((noinline)) static uint64_t test_sprof_mid(uint64_t x) {
    uint64_t r = test_sprof_leaf(x + 1);
    return r ^ (x * 7);
}
__attribute__((noinline)) static uint64_t test_sprof_top(uint64_t x) {
    uint64_t r = test_sprof_mid(x + 2);
    return r + x * 3;
}
static DWORD WINAPI test_sprof_worker(LPVOID p) {
    test_sprof_worker_teb = (unsigned char *)NtCurrentTeb();
    return (DWORD)test_sprof_top((uint64_t)(uintptr_t)p);
}
static uint32_t test_sprof_start(const void *fn, uintptr_t base) {
    DWORD64 module = 0;
    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry((DWORD64)(uintptr_t)fn, &module, NULL);
    assert(f && module == base);
    return f->BeginAddress;
}
/* The sampling period is two milliseconds. A single sample meets the inclusive threshold. */
static void test_sprof_spike_bounds(void) {
    const LONG64 saved = sprof_spike_head;
    assert(saved == sprof_spike_tail && sprof_period_ms == 2 && !sprof_note_depth);
    sprof_spike_us = 2000;
    char row[256];
    for (unsigned i = 0; i <= SPROF_SPIKE_SAMPLES; i++) {
        sprof_spike_note(1, 1, 1, 0, 1);
    }
    sprof_spike_note(0, 0, 2, 0, 0);
    assert(sprof_spike_row(row, sizeof(row)) > 0 && strstr(row, " dur_us=2000 samples=8192 lost=1 "));
    const LONG64 first = sprof_spike_tail;
    for (unsigned i = 1; i <= SPROF_SPIKE_RING + 1; i++) {
        sprof_spike_note(1, i, i, 0, i);
    }
    sprof_spike_note(0, 0, 0, 0, 0);
    assert(sprof_spike_head == first + (LONG64)SPROF_SPIKE_RING && sprof_spike_tail == first);
    assert(sprof_spike_row(row, sizeof(row)) > 0 && strstr(row, " top=1:1,"));
    char short_row[5];
    assert(!sprof_spike_row(short_row, sizeof(short_row)) && !strcmp(short_row, "tick"));
    assert(sprof_spike_tail == first + 2);
    for (unsigned i = 2; i < SPROF_SPIKE_RING; i++) {
        assert(sprof_spike_row(row, sizeof(row)) > 0);
    }
    assert(strstr(row, " top=80:1,"));
    row[0] = '!';
    assert(!sprof_spike_row(row, sizeof(row)) && row[0] == '!');
    sprof_spike_head = sprof_spike_tail = saved;
}
/* A capture failure must leave the worker's preexisting suspend count intact. */
static void test_sprof_capture_failures(HANDLE worker) {
    sprof_target = NULL;
    sprof_sample(-1);
    assert(sprof_failed == 1 && !sprof_samples && !sprof_faults);
    sprof_failed = 0;

    /* Allow suspension but deny GetThreadContext. Both samplers must still resume and tally. */
    HANDLE limited = NULL;
    assert(DuplicateHandle(GetCurrentProcess(), worker, GetCurrentProcess(), &limited, THREAD_SUSPEND_RESUME,
                           FALSE, 0));
    sprof_target = limited;
    sprof_teb = test_sprof_worker_teb;
    assert(SuspendThread(worker) == 0);
    sprof_sample(-1);
    assert(ResumeThread(worker) == 1);
    assert(sprof_failed == 1 && !sprof_faults && sprof_samples == 1 && sprof_unwalked == 1);
    assert(CloseHandle(limited));
    sprof_failed = sprof_samples = sprof_unwalked = 0;

#ifdef X4MP_RUST_SAMPLE_PROFILE
    /* Exercise the Rust fault guard. The C compiler can leave the bounds loads outside its handler. */
    sprof_target = worker;
    sprof_teb = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
    assert(sprof_teb);
    assert(SuspendThread(worker) == 0);
    sprof_sample(-1);
    assert(ResumeThread(worker) == 1);
    assert(sprof_faults == 1 && !sprof_failed && sprof_samples == 1 && sprof_unwalked == 1);
    assert(VirtualFree(sprof_teb, 0, MEM_RELEASE));
    sprof_faults = sprof_samples = sprof_unwalked = 0;
#endif
    sprof_pause_us = sprof_pause_max_us = 0;
}
static void test_sample_profile(void) {
    const uintptr_t self = (uintptr_t)GetModuleHandleW(NULL);
    /* The test executable stands in for X4 9.00: its RVAs are not mapped (x4_rva900) whatever build the native checks
     * selected; restored at the end. */
    const unsigned saved_build = x4_build;
    x4_build = 0;
    /* Tables: every loaded module, sorted, the test executable standing in for X4. */
    assert(sprof_tables((const unsigned char *)self) && sprof_module_count >= 3 && sprof_x4 != UINT_MAX &&
           sprof_modules[sprof_x4].base == self);
    for (unsigned i = 1; i < sprof_module_count; i++) {
        assert(sprof_modules[i - 1].end <= sprof_modules[i].base);
    }
    assert(sprof_module_of((uintptr_t)(void *)test_sprof_mid) == sprof_x4 &&
           sprof_module_of(0x1000) == UINT_MAX);
    const uintptr_t k32 =
            (uintptr_t)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount");
    const unsigned k32_index = sprof_module_of(k32);
    assert(k32_index != UINT_MAX && k32_index != sprof_x4);
    /* Lookups: the same RUNTIME_FUNCTION the OS finds, in the executable and in kernel32. */
    const uintptr_t probes[] = {(uintptr_t)(void *)test_sprof_mid, (uintptr_t)(void *)test_sprof_top + 3,
                                (uintptr_t)(void *)test_sample_profile + 40, k32};
    for (unsigned i = 0; i < sizeof(probes) / sizeof(*probes); i++) {
        DWORD64 module = 0;
        PRUNTIME_FUNCTION os = RtlLookupFunctionEntry((DWORD64)probes[i], &module, NULL);
        const unsigned index = sprof_module_of(probes[i]);
        assert(index != UINT_MAX && (!os || sprof_modules[index].base == (uintptr_t)module));
        assert(sprof_entry(&sprof_modules[index], probes[i]) == os);
    }
    const uint32_t mid = test_sprof_start(test_sprof_mid, self), top = test_sprof_start(test_sprof_top, self);
    assert(sprof_owner(&sprof_modules[sprof_x4],
                       sprof_entry(&sprof_modules[sprof_x4], (uintptr_t)(void *)test_sprof_mid)) == mid);
    /* A chained fragment answers its parent's start. */
    {
        static __declspec(align(16)) unsigned char fake[0x200];
        memset(fake, 0, sizeof(fake));
        RUNTIME_FUNCTION *table = (RUNTIME_FUNCTION *)(fake + 0x100);
        table[0].BeginAddress = 0x10;
        table[0].EndAddress = 0x40;
        table[0].UnwindData = 0x80;
        table[1].BeginAddress = 0x40;
        table[1].EndAddress = 0x60;
        table[1].UnwindData = 0x90;
        fake[0x80] = 1;                                      /* version 1, no chain */
        fake[0x90] = 1 | (UNW_FLAG_CHAININFO << 3);
        fake[0x92] = 1; /* one code slot, rounded to two */
        memcpy(fake + 0x90 + 4 + 4, &table[0], sizeof(RUNTIME_FUNCTION));
        sprof_module m = {(uintptr_t)fake, (uintptr_t)fake + sizeof(fake), table, 2};
        assert(sprof_entry(&m, (uintptr_t)fake + 0x50) == &table[1] && sprof_owner(&m, &table[1]) == 0x10 &&
               sprof_owner(&m, &table[0]) == 0x10);
        assert(!sprof_entry(&m, (uintptr_t)fake + 0x60) && !sprof_entry(&m, (uintptr_t)fake + 0x08));
        RUNTIME_FUNCTION parent;
        memcpy(&parent, fake + 0x98, sizeof(parent));
        parent.UnwindData = 0x7f00; /* outside the image: stop there */
        memcpy(fake + 0x98, &parent, sizeof(parent));
        assert(sprof_owner(&m, &table[1]) == 0x10);
    }
    /* A live thread, suspended and walked: top -> mid -> leaf on its stack. */
    uint64_t saved_issued = stats.issued;
    uint32_t saved_active = stats.active;
    const LONGLONG saved_sim = gate_sim_started.QuadPart;
    gate_sim_started.QuadPart = 0;
    uint32_t saved_rva[3];
    for (unsigned k = 0; k < 3; k++) {
        saved_rva[k] = sprof_marks[k].rva;
    }
    sprof_marks[0].rva = top;
    sprof_marks[1].rva = mid;
    sprof_marks[2].rva = 0xffffffu;
    for (unsigned k = 0; k < SPROF_MARKS; k++) {
        sprof_marks[k].count = sprof_marks[k].step = 0;
    }
    memset(sprof_inner, 0, sizeof(sprof_inner));
    sprof_samples = sprof_step = sprof_walked = sprof_leaf_x4 = sprof_leaf_gate = sprof_leaf_other =
            sprof_leaf_unknown = 0;
    sprof_truncated = sprof_unwalked = sprof_faults = sprof_failed = sprof_dropped = sprof_frames =
            sprof_pause_us = sprof_pause_max_us = 0;
    test_sprof_run = 1;
    test_sprof_worker_teb = NULL;
    HANDLE worker = CreateThread(NULL, 0, test_sprof_worker, (LPVOID)(uintptr_t)5, 0, NULL);
    assert(worker);
    while (!test_sprof_worker_teb) {
        Sleep(1);
    }
    Sleep(20);
    test_sprof_capture_failures(worker);
    sprof_target = worker;
    sprof_teb = test_sprof_worker_teb;
    for (unsigned i = 0; i < 40; i++) {
        sprof_sample(-1);
        Sleep(1);
    }
    assert(sprof_samples == 40 && !sprof_step);
    /* Another thread's samples (native_gate_sample_profile_thread): step= counts those taken while its pass ran. */
    for (unsigned i = 0; i < 4; i++) {
        sprof_sample(i < 3);
        Sleep(1);
    }
    InterlockedExchange(&test_sprof_run, 0);
    WaitForSingleObject(worker, 5000);
    CloseHandle(worker);
    sprof_target = NULL;
    sprof_teb = NULL;
    assert(sprof_samples == 44 && sprof_walked == 44 && !sprof_faults && !sprof_failed && !sprof_unwalked &&
           sprof_step == 3);
    assert(sprof_leaf_x4 >= 36 && sprof_pause_us > 0 && sprof_pause_max_us > 0 && sprof_frames >= 40 * 3);
    assert(sprof_marks[0].count >= 36 && sprof_marks[1].count >= 36 && !sprof_marks[2].count);
    {
        const uint32_t leaf_rva = (uint32_t)((uintptr_t)(void *)test_sprof_leaf - self);
        DWORD64 module = 0;
        PRUNTIME_FUNCTION f =
                RtlLookupFunctionEntry((DWORD64)(uintptr_t)(void *)test_sprof_leaf, &module, NULL);
        uint64_t leaf_samples = 0;
        for (unsigned i = 0; i < SPROF_INNER; i++) {
            if (sprof_inner[i].count) {
                const uint32_t key = sprof_inner[i].key;
                if (f ? key == f->BeginAddress : (key >= leaf_rva && key < leaf_rva + 0x40)) {
                    leaf_samples += sprof_inner[i].count;
                }
            }
        }
        assert(leaf_samples >= 36); /* the spin loop's function (or, without unwind data, its pc) */
    }
    for (unsigned k = 0; k < 3; k++) {
        sprof_marks[k].rva = saved_rva[k];
    }
    for (unsigned k = 0; k < SPROF_MARKS; k++) {
        sprof_marks[k].count = sprof_marks[k].step = 0;
    }
    /* Bounds: end of stack, code in no module, a stack pointer outside the thread's stack. */
    {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        int why = -1;
        uintptr_t pcs[4];
        assert(sprof_walk(&c, 0, ~(uintptr_t)0, pcs, 4, &why) == 0 && why == 0);
        c.Rip = 0x1000;
        assert(sprof_walk(&c, 0, ~(uintptr_t)0, pcs, 4, &why) == 1 && why == 2 && pcs[0] == 0x1000);
        c.Rip = (DWORD64)(uintptr_t)(void *)test_sprof_mid;
        c.Rsp = 0x5000;
        assert(sprof_walk(&c, 0x10000, 0x20000, pcs, 4, &why) == 1 && why == 3);
    }
    /* Tally: a leaf in kernel32 under an X4 return address is a site; unknown and empty samples. */
    {
        uint64_t before = sprof_leaf_other, site_count = 0;
        const uint32_t site = (uint32_t)((uintptr_t)(void *)test_sprof_mid + 5 - self);
        uintptr_t pcs[2] = {k32, (uintptr_t)(void *)test_sprof_mid + 5};
        uint64_t seen;
        uint32_t inner;
        sprof_tally(pcs, 2, 0, 1, &seen, &inner);
        assert(sprof_leaf_other == before + 1 && sprof_step == 4 && sprof_marks[0].count == 0 && !seen);
        for (unsigned i = 0; i < SPROF_INNER; i++) {
            if (sprof_inner[i].key == (SPROF_SITE | site)) {
                site_count = sprof_inner[i].count;
            }
        }
        assert(site_count == 1);
        uintptr_t lost[1] = {0x1000};
        before = sprof_leaf_unknown;
        sprof_tally(lost, 1, 2, 0, &seen, &inner);
        assert(sprof_leaf_unknown == before + 1);
        before = sprof_unwalked;
        sprof_tally(NULL, 0, 0, 0, &seen, &inner);
        assert(sprof_unwalked == before + 1 && !seen && !inner);
    }
    /* Spikes: a window of 3 samples over 10 ms gives one row (its marks, its top inner keys), a short one none. */
    {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        const uint64_t ms = (uint64_t)f.QuadPart / 1000u;
        sprof_spike_us = 10000;
        sprof_period_ms = 2;
        sprof_spike_head = sprof_spike_tail = 0;
        sprof_win_start = 0;
        const uint64_t a = 1000000;
        sprof_spike_note(1, a, a, 1ULL << 1, 0x5000u);
        sprof_spike_note(1, a, a + 5 * ms, (1ULL << 1) | 1u, 0x5000u);
        sprof_spike_note(1, a, a + 12 * ms, 1u, SPROF_SITE | 0x6000u);
        sprof_spike_note(0, 0, a + 14 * ms, 0, 0); /* the window ends: 12 + 2 ms */
        const uint64_t b = a + 100 * ms;
        sprof_spike_note(1, b, b, 1u, 0x7000u);
        sprof_spike_note(1, b + ms, b + ms, 1u, 0x7000u); /* a new start closes b */
        sprof_spike_note(0, 0, b + 3 * ms, 0, 0);
        char row[1024];
        int n = sprof_spike_row(row, sizeof(row));
        assert(n > 0 && strstr(row, "dur_us=14000 ") && strstr(row, "samples=3 ") &&
               strstr(row, " top=5000:2,6000s:1,"));
        char want[64];
        snprintf(want, sizeof(want), "marks=%s:2,%s:2,", sprof_marks[0].label, sprof_marks[1].label);
        assert(strstr(row, want));
        assert(sprof_spike_row(row, sizeof(row)) == 0); /* the 2 ms windows: no row */
        /* Stacks: each top key keeps the stack of its first sample (X4 9.00 RVAs, unknown code as ?). */
        const uint64_t c = b + 200 * ms;
        sprof_note_stack[0] = ((uint64_t)SPROF_STK_X4 << 32) | 0x5010u;
        sprof_note_stack[1] = ((uint64_t)SPROF_STK_X4 << 32) | 0x77e9u;
        sprof_note_stack[2] = (uint64_t)SPROF_STK_NONE << 32;
        sprof_note_depth = 3;
        sprof_spike_note(1, c, c, 1u, 0x5000u);
        sprof_note_stack[1] = ((uint64_t)SPROF_STK_X4 << 32) | 0x88aau;
        sprof_note_depth = 2;
        sprof_spike_note(1, c, c + 6 * ms, 1u, 0x5000u);
        sprof_note_stack[0] = ((uint64_t)SPROF_STK_X4 << 32) | 0x6001u;
        sprof_note_depth = 1;
        sprof_spike_note(1, c, c + 12 * ms, 1u, SPROF_SITE | 0x6000u);
        sprof_note_depth = 0;
        sprof_spike_note(0, 0, c + 14 * ms, 0, 0);
        n = sprof_spike_row(row, sizeof(row));
        assert(n > 0 && strstr(row, " top=5000:2,6000s:1, stack0=5010,77e9,?, stack1=6001,") &&
               !strstr(row, "88aa"));
        test_sprof_spike_bounds();
        sprof_spike_us = 0;
        sprof_win_start = 0;
        sprof_win_n = 0;
    }
    /* PATH_JOIN rows: the last join's parts from the threshold on. */
    {
        const uint64_t keep[3] = {travel_rel_pre_us, travel_rel_wait_us, travel_rel_post_us};
        travel_rel_pre_us = 1000;
        travel_rel_wait_us = 20000;
        travel_rel_post_us = 5000;
        travel_last_post_part_us[5] = 4000;
        char row[512];
        assert(travel_join_row(26001, row, sizeof(row)) == 0);
        assert(travel_join_row(26000, row, sizeof(row)) > 0 &&
               strstr(row, "pre=1000 wait=20000 post=5000 ") && strstr(row, " post_routes=4000"));
        travel_rel_pre_us = keep[0];
        travel_rel_wait_us = keep[1];
        travel_rel_post_us = keep[2];
        travel_last_post_part_us[5] = 0;
    }
    /* Rows: marks first, then the inner entries by count, ties by key; nothing past the end. */
    {
        char row[192];
        memset(sprof_inner, 0, sizeof(sprof_inner));
        for (unsigned i = 0; i < 5; i++) {
            for (unsigned j = 0; j <= i; j++) {
                sprof_inner_add(0x1000u + i * 0x10u, j & 1);
            }
        }
        sprof_inner_add(SPROF_SITE | 0x2000u, 0);
        sprof_marks[0].count = 7;
        sprof_marks[0].step = 3;
        assert(sprof_row(0, row, sizeof(row)) > 0 &&
               !strcmp(row, "index=0 kind=mark label=moveworker_run rva=ef4400 count=7 step=3"));
        assert(sprof_row((unsigned)SPROF_MARKS, row, sizeof(row)) > 0 &&
               strstr(row, "kind=inner rva=1040 site=0 count=5 step=2"));
        assert(sprof_row((unsigned)SPROF_MARKS + 4, row, sizeof(row)) > 0 &&
               strstr(row, "rva=1000 site=0 count=1 step=0"));
        assert(sprof_row((unsigned)SPROF_MARKS + 5, row, sizeof(row)) > 0 &&
               strstr(row, "rva=2000 site=1 count=1 step=0"));
        assert(!sprof_row((unsigned)SPROF_MARKS + 6, row, sizeof(row)));
        /* Then the gate's own functions (kind=gate), after the inner rows. */
        sprof_count_add(sprof_gate, SPROF_GATE, SPROF_GATE_CALLS | 0x3000u, 1);
        sprof_count_add(sprof_gate, SPROF_GATE, 0x3100u, 0);
        sprof_count_add(sprof_gate, SPROF_GATE, 0x3100u, 0);
        assert(sprof_row((unsigned)SPROF_MARKS, row, sizeof(row)) > 0 && sprof_gate_top_count == 2);
        assert(sprof_row((unsigned)SPROF_MARKS + 6, row, sizeof(row)) > 0 &&
               strstr(row, "kind=gate rva=3100 calls=0 count=2 step=0"));
        assert(sprof_row((unsigned)SPROF_MARKS + 7, row, sizeof(row)) > 0 &&
               strstr(row, "kind=gate rva=3000 calls=1 count=1 step=1"));
        const int prior_wide = test_wide;
        test_wide = 1;
        assert(sprof_row((unsigned)SPROF_MARKS, row, sizeof(row)) > 0 && strstr(row, " site=-2147483648 "));
        assert(sprof_row((unsigned)SPROF_MARKS + 6, row, sizeof(row)) > 0 &&
               strstr(row, " calls=-2147483648 "));
        test_wide = prior_wide;
        assert(!sprof_row((unsigned)SPROF_MARKS + 8, row, sizeof(row)));
        memset(sprof_gate, 0, sizeof(sprof_gate));
        sprof_gate_top_count = 0;
        /* Overflow: a full table counts what it cannot hold. */
        memset(sprof_inner, 0, sizeof(sprof_inner));
        sprof_dropped = 0;
        for (uint32_t key = 1; key <= SPROF_INNER + 3; key++) {
            sprof_inner_add(key, 0);
        }
        assert(sprof_dropped == 3);
        unsigned full = 0;
        for (unsigned i = 0; i < SPROF_INNER; i++) {
            full += sprof_inner[i].count != 0;
        }
        assert(full == SPROF_INNER);
        assert(sprof_row((unsigned)SPROF_MARKS, row, sizeof(row)) > 0 && sprof_top_count == SPROF_TOP);
    }
    /* Status at the widest values fits the Lua buffer. */
    {
        char out[768];
        sprof_armed = 1;
        sprof_period_ms = 50;
        sprof_module_count = SPROF_MODULES;
        sprof_stage = "stop_timeout";
        sprof_retargets = UINT64_MAX;
        sprof_samples = sprof_step = sprof_walked = sprof_leaf_x4 = sprof_leaf_gate = sprof_leaf_other =
                sprof_leaf_unknown = UINT64_MAX;
        sprof_truncated = sprof_unwalked = sprof_faults = sprof_failed = sprof_dropped = sprof_frames =
                sprof_pause_us = sprof_pause_max_us = UINT64_MAX;
        int n = sprof_status(out, sizeof(out));
        assert(n > 0 && n + strlen("[X4LAN] NATIVE_GATE SAMPLE_PROFILE tick=18446744073709551615 \n") < 768);
        sprof_armed = 0;
        sprof_stage = "idle";
        sprof_retargets = 0;
    }
    /* Arm on this thread (it stands in for the MoveWorker), sample while active, restore. */
    DWORD saved_ui = ui_thread;
    ui_thread = GetCurrentThreadId();
    stats.active = 0;
    stats.issued = 1;
    assert(!sprof_arm_on(2, (const unsigned char *)self)); /* inactive */
    stats.active = 1;
    assert(!sprof_arm_on(0, (const unsigned char *)self) && !sprof_arm_on(51, (const unsigned char *)self));
    ui_thread = GetCurrentThreadId() + 1;
    assert(!sprof_arm_on(2, (const unsigned char *)self));
    ui_thread = GetCurrentThreadId();
    assert(!sprof_arm_on(2, (const unsigned char *)0x10000) &&
           !strcmp(sprof_stage, "tables")); /* no module there */
    assert(sprof_arm_on(2, (const unsigned char *)self) && sprof_armed && sprof_thread &&
           !strcmp(sprof_stage, "sampling"));
    assert(sprof_arm_on(2, (const unsigned char *)self) &&
           !sprof_arm_on(3, (const unsigned char *)self)); /* identical rerun only */
    for (unsigned i = 0; i < 200 && sprof_samples < 5; i++) {
        Sleep(5);
    }
    assert(sprof_samples >= 5 && sprof_target_id == GetCurrentThreadId() && !sprof_retargets);
    /* The gate adopts another MoveWorker (snapshot boot): the sampler follows ui_thread to it. */
    sprof_marks[1].rva = mid;
    sprof_marks[1].count = 0;
    test_sprof_run = 1;
    test_sprof_worker_teb = NULL;
    DWORD worker_id = 0;
    worker = CreateThread(NULL, 0, test_sprof_worker, (LPVOID)(uintptr_t)9, 0, &worker_id);
    assert(worker);
    while (!test_sprof_worker_teb) {
        Sleep(1);
    }
    ui_thread = worker_id;
    for (unsigned i = 0; i < 400 && sprof_marks[1].count < 5; i++) {
        Sleep(5);
    }
    assert(sprof_marks[1].count >= 5 && sprof_retargets == 1 && sprof_target_id == worker_id &&
           sprof_teb == test_sprof_worker_teb);
    sprof_restore();
    InterlockedExchange(&test_sprof_run, 0);
    WaitForSingleObject(worker, 5000);
    CloseHandle(worker);
    sprof_marks[1].rva = saved_rva[1];
    ui_thread = GetCurrentThreadId();
    assert(sprof_samples >= 10 && sprof_walked == sprof_samples && !sprof_faults && !sprof_failed &&
           !strcmp(sprof_stage, "stopped"));
    assert(!sprof_thread && !sprof_target && !sprof_stop_event && !sprof_target_id);
    const uint64_t frozen = sprof_samples;
    Sleep(20);
    assert(sprof_samples == frozen); /* the sampler has ended */
    sprof_restore(); /* idempotent */
    sprof_armed = 0;
    sprof_stage = "idle";
    sprof_period_ms = 0;
    for (unsigned k = 0; k < SPROF_MARKS; k++) {
        sprof_marks[k].count = sprof_marks[k].step = 0;
    }
    ui_thread = saved_ui;
    stats.issued = saved_issued;
    stats.active = saved_active;
    gate_sim_started.QuadPart = saved_sim;
    printf("sample profile tables/lookups/chains/live walk/bounds/tally/rows/overflow/status/arm/follow/restore tests PASS\n");
    x4_build = saved_build;
}
