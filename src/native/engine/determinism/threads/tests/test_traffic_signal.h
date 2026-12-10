/* determinism/threads/traffic_signal.h: the thirteen calls of X4.exe (a mapped copy), each run through its stub, the pins' view, tampering and
 * the restore; and X4's reader lock with the stub in it, readers against writers: every writer that waits is woken. */
#define TEST_TSIG_READERS 4u
#define TEST_TSIG_ROUNDS 60000u
typedef struct {
    volatile LONG readers, pad;
    CRITICAL_SECTION section;
    HANDLE event;
} test_tsig_lock; /* X4's layout */
_Static_assert(offsetof(test_tsig_lock, section) == 8 && offsetof(test_tsig_lock, event) == 0x30,
               "X4's reader lock");
static volatile LONG test_tsig_set, test_tsig_stop, test_tsig_waits, test_tsig_writing, test_tsig_beside;
static int test_tsig_stubbed;
static HANDLE test_tsig_last;
static BOOL WINAPI test_tsig_set_event(HANDLE h) {
    InterlockedIncrement(&test_tsig_set);
    test_tsig_last = h;
    return h ? SetEvent(h) : TRUE;
}
/* The call as X4 makes it: the lock in its register, the event in rcx. */
static void test_tsig_call(unsigned char *stub, unsigned which, void *lock, HANDLE event) {
    register void *a __asm__("rsi") = which == TSIG_RSI ? lock : NULL;
    register void *b __asm__("rax") = which == TSIG_RAX ? lock : NULL;
    register void *c __asm__("r14") = which == TSIG_R14 ? lock : NULL;
    register void *e __asm__("r15") = which == TSIG_R15 ? lock : NULL;
    register HANDLE h __asm__("rcx") = event;
    register void *f __asm__("r11") = stub;
    __asm__ volatile("movq %%rsp,%%rbx; andq $-16,%%rsp; subq $0x20,%%rsp; callq *%%r11; movq %%rbx,%%rsp"
                     : "+r"(b), "+r"(h), "+r"(f)
                     : "r"(a), "r"(c), "r"(e)
                     : "rbx", "rdx", "r8", "r9", "r10", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5",
                       "memory", "cc");
}
static DWORD WINAPI test_tsig_reader(void *p) {
    test_tsig_lock *l = p;
    for (unsigned n = 0; !test_tsig_stop; n++) {
        LONG v = l->readers;
        int in = 0;
        while (v) {
            const LONG was = InterlockedCompareExchange(&l->readers, v + 1, v);
            if (was == v) {
                in = 1;
                break;
            }
            v = l->readers;
        }
        if (!in) {
            EnterCriticalSection(&l->section);
            InterlockedIncrement(&l->readers);
            LeaveCriticalSection(&l->section);
        }
        if (test_tsig_writing) {
            InterlockedIncrement(&test_tsig_beside);
        }
        if (InterlockedDecrement(&l->readers) == 0) {
            test_tsig_call(test_tsig_stubbed ? tsig_page : (unsigned char *)(uintptr_t)SetEvent, TSIG_RSI, l,
                           l->event);
        }
        if (n % 64 == 0) {
            SwitchToThread();
        }
    }
    return 0;
}
/* X4's lock can let a reader in beside a writer: A takes the count to 0; B finds 0 and enters through the section; a writer
 * takes the section, resets the event, reads 1 and waits; A's signal comes now and wakes it, B still inside. The stub makes a
 * subset of X4's signals at the same places, so it adds no such order. Counted for both, not asserted: in 24 runs of each (6 Dec)
 * it was seen once with the stub, which lets the readers through faster, and not with X4's way. Asserted: no lost wake-up. */
static void test_tsig_lock_run(int stubbed) {
    test_tsig_stubbed = stubbed;
    test_tsig_beside = 0;
    test_tsig_lock l;
    memset(&l, 0, sizeof(l));
    InitializeCriticalSectionAndSpinCount(&l.section, 0x1000);
    l.event = CreateEventW(NULL, TRUE, TRUE, NULL);
    HANDLE t[TEST_TSIG_READERS];
    test_tsig_stop = test_tsig_waits = test_tsig_writing = 0;
    for (unsigned i = 0; i < TEST_TSIG_READERS; i++) {
        assert((t[i] = CreateThread(NULL, 0, test_tsig_reader, &l, 0, NULL)));
    }
    unsigned rounds = 0;
    const ULONGLONG until = GetTickCount64() + 4000, last = GetTickCount64() + 60000;
    /* 60000 writes or 4 s; then, on a loaded PC where no writer met a reader yet (or the stub spared no
     * signal yet), on until that happened, by the clock (60 s): the assertion below needs it once, not
     * within a fixed count. */
    for (; !test_tsig_stop &&
           ((rounds < TEST_TSIG_ROUNDS && GetTickCount64() < until) ||
            (!(test_tsig_waits && (!stubbed || tsig_live->spared)) && GetTickCount64() < last));
         rounds++) {
        EnterCriticalSection(&l.section);
        ResetEvent(l.event);
        if (l.readers) {
            InterlockedIncrement(&test_tsig_waits);
            assert(WaitForSingleObject(l.event, 10000) == WAIT_OBJECT_0);
        } /* X4 waits without a limit: here a lost signal fails */
        InterlockedExchange(&test_tsig_writing, 1);
        InterlockedExchange(&test_tsig_writing, 0);
        LeaveCriticalSection(&l.section);
    }
    InterlockedExchange(&test_tsig_stop, 1);
    assert(WaitForMultipleObjects(TEST_TSIG_READERS, t, TRUE, 10000) == WAIT_OBJECT_0);
    for (unsigned i = 0; i < TEST_TSIG_READERS; i++) {
        CloseHandle(t[i]);
    }
    printf("traffic signal lock run (%s): %u writes, %ld waited, %ld readers seen beside a write, %llu signals spared, %llu made\n",
           stubbed ? "the stub" : "X4's way", rounds, (long)test_tsig_waits, (long)test_tsig_beside,
           (unsigned long long)tsig_live->spared, (unsigned long long)tsig_live->signalled);
    assert(rounds && test_tsig_waits && !l.readers && (!stubbed || tsig_live->spared));
    CloseHandle(l.event);
    DeleteCriticalSection(&l.section);
}
static DWORD WINAPI test_tsig_hold(void *p) { /* another thread owns the section until told */
    void **a = p;
    EnterCriticalSection((CRITICAL_SECTION *)a[0]);
    SetEvent(a[1]);
    WaitForSingleObject(a[2], INFINITE);
    LeaveCriticalSection((CRITICAL_SECTION *)a[0]);
    return 0;
}
static void test_traffic_signal_native_image(const char *path) {
    unsigned char *prior = image;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    image = test_pmath_map(path);
    unsigned char first[TSIG_SITES][32];
    void **import = NULL;
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        unsigned char *at = X4P(tsig_sites[i].rva);
        int32_t d;
        memcpy(&d, at + 2, 4);
        memcpy(first[i], at - 24, 32);
        assert(at[0] == 0xff && at[1] == 0x15 &&
               (tsig_sites[i].lock == TSIG_VIEW
                        ? tsig_view_ok(at, tsig_sites[i].before)
                        : tsig_sites[i].before <= TSIG_BEFORE &&
                                  !memcmp(at - tsig_sites[i].before, tsig_sites[i].bytes,
                                          tsig_sites[i].before)));
        assert(!import || import == (void **)(at + 6 + d));
        import = (void **)(at + 6 + d); /* all through one import */
    }
    void *unbound = *import;
    *import = (void *)test_tsig_set_event;
    tsig_set_event_test = (void *)test_tsig_set_event;
    stats.active = 0;
    ui_thread = GetCurrentThreadId();
    assert(!tsig_arm() && !strcmp(tsig_stage, "state"));
    stats.active = 1;
    *import = (void *)test_tsig_hold;
    assert(!tsig_arm() && !strcmp(tsig_stage, "pins"));
    *import = (void *)test_tsig_set_event; /* not SetEvent */
    X4P(tsig_sites[4].rva)[-3] ^= 1;
    assert(!tsig_arm() && pin_failed_rva == tsig_sites[4].rva);
    X4P(tsig_sites[4].rva)[-3] ^= 1;
    /* a view lock release of another count, register, jump or event is no site */
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        if (tsig_sites[i].lock == TSIG_VIEW) {
            const unsigned b = tsig_sites[i].before, at[4] = {b - 4, b - 9, b - 11, 4};
            for (unsigned k = 0; k < 4; k++) {
                unsigned char *p = X4P(tsig_sites[i].rva) - at[k];
                *p ^= 1;
                assert(!tsig_arm() && pin_failed_rva == tsig_sites[i].rva);
                *p ^= 1;
            }
        }
    }
    assert(tsig_arm() && tsig_installed && tsig_intact && tsig_arm());
    test_tsig_lock l;
    memset(&l, 0, sizeof(l));
    InitializeCriticalSection(&l.section);
    l.event = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE ready = CreateEventW(NULL, FALSE, FALSE, NULL), let = CreateEventW(NULL, FALSE, FALSE, NULL);
    void *hold[3] = {&l.section, ready, let};
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        /* the view caches' section is in the image: a live one there for its sites */
        CRITICAL_SECTION *const section =
                tsig_sites[i].lock == TSIG_VIEW ? (CRITICAL_SECTION *)(X4P(TSIG_VIEW_SECTION)) : &l.section;
        unsigned char kept[sizeof(CRITICAL_SECTION)];
        if (section != &l.section) {
            memcpy(kept, section, sizeof(kept));
            InitializeCriticalSection(section);
        }
        hold[0] = section;
        const unsigned char *at = X4P(tsig_sites[i].rva);
        unsigned char view[32];
        int32_t d;
        void *slot;
        memcpy(&d, at + 2, 4);
        memcpy(&slot, at + 6 + d, 8);
        assert(at[0] == 0xff && at[1] == 0x15 && slot == tsig_page + TSIG_STRIDE * i);
        assert(read_local(at - 24, view, 32) && !memcmp(view, first[i], 32)); /* the pins read X4's bytes */
        assert(tsig_overlaps(at + 5, 1) && !tsig_overlaps(at + 6, 1) && !tsig_overlaps(at - 1, 1));
        /* A free section: nothing. An owned one, by any thread: SetEvent with the event. */
        const LONG set = test_tsig_set;
        const uint64_t spared = tsig_live->spared, made = tsig_live->signalled;
        test_tsig_call(slot, tsig_sites[i].lock, &l, l.event);
        assert(test_tsig_set == set && tsig_live->spared == spared + 1);
        HANDLE t = CreateThread(NULL, 0, test_tsig_hold, hold, 0, NULL);
        assert(t && WaitForSingleObject(ready, 10000) == WAIT_OBJECT_0);
        test_tsig_call(slot, tsig_sites[i].lock, &l, l.event);
        assert(test_tsig_set == set + 1 && test_tsig_last == l.event && tsig_live->signalled == made + 1 &&
               WaitForSingleObject(l.event, 0) == WAIT_OBJECT_0);
        ResetEvent(l.event);
        SetEvent(let);
        assert(WaitForSingleObject(t, 10000) == WAIT_OBJECT_0);
        CloseHandle(t);
        test_tsig_call(slot, tsig_sites[i].lock, &l, l.event);
        assert(test_tsig_set == set + 1);
        if (section != &l.section) {
            DeleteCriticalSection(section);
            memcpy(section, kept, sizeof(kept));
        }
    }
    CloseHandle(ready);
    CloseHandle(let);
    CloseHandle(l.event);
    DeleteCriticalSection(&l.section);
    test_tsig_lock_run(0);
    test_tsig_lock_run(1);
    char out[256];
    assert(tsig_status(out, sizeof(out)) > 0 && strstr(out, "installed=1 intact=1 stage=armed spared=") &&
           strstr(out, " failures=0 "));
    /* A foreign change: counted once, left alone at the restore. */
    tsig_check();
    assert(tsig_intact && !tsig_failures);
    X4P(tsig_sites[2].rva)[3] ^= 1;
    tsig_check();
    tsig_check();
    assert(!tsig_intact && tsig_failures == 1 && !strcmp(tsig_stage, "site_changed"));
    tsig_restore();
    assert(tsig_installed && !strcmp(tsig_stage, "restore_foreign"));
    X4P(tsig_sites[2].rva)[3] ^= 1;
    tsig_restore();
    assert(!tsig_installed && tsig_restored && !tsig_overlaps(X4P(tsig_sites[0].rva), 6));
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        assert(!memcmp(X4P(tsig_sites[i].rva) - 24, first[i], 32));
    }
    *import = unbound;
    VirtualFree(tsig_page, 0, MEM_RELEASE);
    tsig_page = NULL;
    tsig_live = NULL;
    tsig_restored = 0;
    tsig_failures = 0;
    tsig_stage = "idle";
    tsig_set_event_test = NULL;
    stats.active = saved_active;
    ui_thread = saved_ui;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    puts("traffic signal on X4.exe: the thirteen calls, a free and an owned lock, readers against writers, the pins' view, tamper, restore PASS");
}
