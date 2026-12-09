/* Batch R2's thread calls against Windows' own answers (x4/src/selftest/threads.rs): the thread freezer
 * (patch::freeze), a thread found by its name (thread::tls_slot_by_name), a sample of a suspended thread
 * (thread::sample), an X4 lock entered and left in separate calls (X4Lock::enter / leave / try_enter). */

uint64_t x4_test_freeze(uint32_t spinner, const void *counter);
void x4_test_thread_find(const wchar_t *name, size_t length, uint64_t *slot, uint32_t *id);
uint32_t x4_test_thread_sample(uint32_t id, uint64_t *out);
uint32_t x4_test_x4lock(CRITICAL_SECTION *section, uint32_t step);

static volatile uint64_t test_rs_spin_count;
static volatile LONG test_rs_spin_stop;
static DWORD WINAPI test_rs_spinner(void *unused) {
    (void)unused;
    while (!test_rs_spin_stop) {
        ++test_rs_spin_count;
    }
    return 0;
}

/* A named thread: its TLS slot 0 (gs:[0x58][0]) published, then it waits for the event. */
typedef struct {
    HANDLE go, done;
    const wchar_t *name;
    uint64_t slot;
} test_rs_named;
static DWORD WINAPI test_rs_named_thread(void *record) {
    test_rs_named *const t = record;
    typedef HRESULT(WINAPI * describe_fn)(HANDLE, PCWSTR);
    describe_fn describe =
            (describe_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription");
    assert(describe && describe(GetCurrentThread(), t->name) >= 0);
    void **const slots = (void **)__readgsqword(0x58);
    t->slot = (uint64_t)(uintptr_t)slots[0];
    SetEvent(t->done);
    WaitForSingleObject(t->go, INFINITE);
    return 0;
}
static HANDLE test_rs_named_start(test_rs_named *t, const wchar_t *name, DWORD *id) {
    t->go = CreateEventW(NULL, TRUE, FALSE, NULL);
    t->done = CreateEventW(NULL, TRUE, FALSE, NULL);
    t->name = name;
    t->slot = 0;
    HANDLE h = CreateThread(NULL, 0, test_rs_named_thread, t, 0, id);
    assert(h && WaitForSingleObject(t->done, INFINITE) == WAIT_OBJECT_0 && t->slot);
    return h;
}
static void test_rs_named_end(test_rs_named *t, HANDLE h) {
    SetEvent(t->go);
    assert(WaitForSingleObject(h, INFINITE) == WAIT_OBJECT_0);
    CloseHandle(h);
    CloseHandle(t->go);
    CloseHandle(t->done);
}

static DWORD WINAPI test_rs_try_other(void *section) {
    if (!TryEnterCriticalSection(section)) {
        return 0;
    }
    LeaveCriticalSection(section);
    return 1;
}
static DWORD test_rs_try_from_other(CRITICAL_SECTION *section) {
    DWORD code = 7;
    HANDLE h = CreateThread(NULL, 0, test_rs_try_other, section, 0, NULL);
    assert(h && WaitForSingleObject(h, INFINITE) == WAIT_OBJECT_0 && GetExitCodeThread(h, &code));
    CloseHandle(h);
    return code;
}

/* The freezer: a spinning thread stands still while frozen, runs again after the thaw; the number frozen. */
static uint64_t test_rs_threads_freeze(void) {
    DWORD spin_id = 0;
    HANDLE spin = CreateThread(NULL, 0, test_rs_spinner, NULL, 0, &spin_id);
    assert(spin);
    while (!test_rs_spin_count) {
        SwitchToThread();
    }
    const uint64_t frozen = x4_test_freeze(spin_id, (const void *)&test_rs_spin_count);
    assert(frozen >= 1);
    const uint64_t after = test_rs_spin_count;
    Sleep(20);
    assert(test_rs_spin_count != after); /* resumed */
    test_rs_spin_stop = 1;
    assert(WaitForSingleObject(spin, INFINITE) == WAIT_OBJECT_0 && CloseHandle(spin));
    return frozen;
}

/* A thread found by its name: the one match's slot 0 and id; two of a name: no slot, the last id. */
static void test_rs_threads_found(void) {
    test_rs_named a, b;
    DWORD id_a = 0, id_b = 0;
    HANDLE ha = test_rs_named_start(&a, L"x4test-find-a", &id_a);
    uint64_t slot = 1;
    uint32_t id = 1;
    x4_test_thread_find(L"x4test-find-a", 13, &slot, &id);
    assert(slot == a.slot && id == id_a);
    x4_test_thread_find(L"x4test-find-", 12, &slot, &id); /* a prefix is not the name */
    assert(slot == 0 && id == 0);
    HANDLE hb = test_rs_named_start(&b, L"x4test-find-a", &id_b);
    x4_test_thread_find(L"x4test-find-a", 13, &slot, &id);
    assert(slot == 0 && (id == id_a || id == id_b));
    /* A sample of a waiting thread: its registers while suspended. */
    uint64_t regs[2] = {0, 0};
    assert(x4_test_thread_sample(id_a, regs) == 1 && regs[0] && regs[1]);
    assert(x4_test_thread_sample(0, regs) == 0);
    test_rs_named_end(&a, ha);
    test_rs_named_end(&b, hb);
}

/* An X4 lock entered in one call and left in another; tried from this thread and from another. */
static void test_rs_threads_lock(void) {
    CRITICAL_SECTION section;
    InitializeCriticalSection(&section);
    assert(x4_test_x4lock(&section, 0) == 1);
    assert(test_rs_try_from_other(&section) == 0); /* held by this thread */
    assert(x4_test_x4lock(&section, 1) == 1);
    assert(test_rs_try_from_other(&section) == 1);
    assert(x4_test_x4lock(&section, 2) == 1);
    assert(test_rs_try_from_other(&section) == 0);
    assert(x4_test_x4lock(&section, 1) == 1);
    DeleteCriticalSection(&section);
}

static void test_rs_threads(void) {
    const uint64_t frozen = test_rs_threads_freeze();
    test_rs_threads_found();
    test_rs_threads_lock();
    printf("x4 rust threads: freezer (%llu threads), thread by name, sample, X4 lock apart PASS\n",
           (unsigned long long)frozen);
}
