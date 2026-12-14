/* determinism/physics/physics_calls.h: the two calls of X4.exe (a mapped copy), each run through its stub, the pins' view, tampering, the restore. */
static volatile LONG test_phyc_set, test_phyc_slept;
static HANDLE test_phyc_last;
static BOOL WINAPI test_phyc_set_event(HANDLE h) {
    InterlockedIncrement(&test_phyc_set);
    test_phyc_last = h;
    return TRUE;
}
static void WINAPI test_phyc_sleep(DWORD ms) {
    (void)ms;
    InterlockedIncrement(&test_phyc_slept);
}
static void test_phyc_call(void *stub, void *map,
                           HANDLE event) { /* the call as X4 makes it: the map in rdi, the event in rcx */
    register void *a __asm__("rdi") = map;
    register HANDLE h __asm__("rcx") = event;
    register void *f __asm__("r11") = stub;
    __asm__ volatile("movq %%rsp,%%rbx; andq $-16,%%rsp; subq $0x20,%%rsp; callq *%%r11; movq %%rbx,%%rsp"
                     : "+r"(h), "+r"(f)
                     : "r"(a)
                     : "rax", "rbx", "rdx", "r8", "r9", "r10", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5",
                       "cc", "memory");
}
static DWORD WINAPI test_phyc_hold(void *p) {
    void **a = p;
    EnterCriticalSection((CRITICAL_SECTION *)a[0]);
    SetEvent(a[1]);
    WaitForSingleObject(a[2], INFINITE);
    LeaveCriticalSection((CRITICAL_SECTION *)a[0]);
    return 0;
}
static void test_physics_calls_native_image(const char *path) {
    unsigned char *prior = image;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    image = test_pmath_map(path);
    unsigned char first[PHYC_SITES][40];
    void **import[PHYC_SITES], *unbound[PHYC_SITES];
    void *const stand_in[PHYC_SITES] = {(void *)test_phyc_sleep, (void *)test_phyc_set_event};
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        unsigned char *at = X4P(phyc_sites[i].rva);
        int32_t d;
        memcpy(&d, at + 2, 4);
        memcpy(first[i], at - 32, 40);
        import[i] = (void **)(at + 6 + d);
        unbound[i] = *import[i];
        *import[i] = stand_in[i];
        phyc_import_test[i] = stand_in[i];
    }
    stats.active = 0;
    ui_thread = GetCurrentThreadId();
    assert(!phyc_arm() && !strcmp(phyc_stage, "state"));
    stats.active = 1;
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        *import[i] = (void *)test_phyc_hold;
        assert(!phyc_arm() && !strcmp(phyc_stage, "pins") && pin_failed_rva == phyc_sites[i].rva);
        *import[i] = stand_in[i];
        X4P(phyc_sites[i].rva)[-3] ^= 1;
        assert(!phyc_arm() && pin_failed_rva == phyc_sites[i].rva);
        X4P(phyc_sites[i].rva)[-3] ^= 1;
    }
    assert(phyc_arm() && phyc_installed && phyc_intact && phyc_arm());
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        const unsigned char *at = X4P(phyc_sites[i].rva);
        unsigned char view[40];
        assert(memcmp(at, first[i] + 32, 6) && read_local(at - 32, view, 40) &&
               !memcmp(view, first[i], 40)); /* the pins read X4's bytes */
        assert(phyc_overlaps(at + 5, 1) && !phyc_overlaps(at + 6, 1) && !phyc_overlaps(at - 1, 1));
    }
    unsigned char map[0x100];
    memset(map, 0, sizeof(map));
    CRITICAL_SECTION *s = (CRITICAL_SECTION *)(map + 0x98);
    InitializeCriticalSection(s);
    HANDLE ready = CreateEventW(NULL, FALSE, FALSE, NULL), let = CreateEventW(NULL, FALSE, FALSE, NULL);
    void *hold[3] = {s, ready, let};
    test_phyc_call(phyc_live->slot[0], map, NULL);
    assert(phyc_live->yields == 1 && !test_phyc_slept);
    test_phyc_call(phyc_live->slot[1], map, (HANDLE)(uintptr_t)0x44);
    assert(phyc_live->spared == 1 && !test_phyc_set);
    HANDLE t = CreateThread(NULL, 0, test_phyc_hold, hold, 0, NULL);
    assert(t && WaitForSingleObject(ready, 10000) == WAIT_OBJECT_0);
    test_phyc_call(phyc_live->slot[1], map, (HANDLE)(uintptr_t)0x44);
    assert(test_phyc_set == 1 && test_phyc_last == (HANDLE)(uintptr_t)0x44 && phyc_live->signalled == 1);
    SetEvent(let);
    assert(WaitForSingleObject(t, 10000) == WAIT_OBJECT_0);
    CloseHandle(t);
    test_phyc_call(phyc_live->slot[1], map, (HANDLE)(uintptr_t)0x44);
    assert(test_phyc_set == 1 && phyc_live->spared == 2);
    CloseHandle(ready);
    CloseHandle(let);
    DeleteCriticalSection(s);
    char out[256];
    assert(phyc_status(out, sizeof(out)) > 0 &&
           strstr(out, "installed=1 intact=1 stage=armed yields=1 spared=2 signalled=1 failures=0"));
    phyc_check();
    assert(phyc_intact && !phyc_failures);
    X4P(phyc_sites[1].rva)[3] ^= 1;
    phyc_check();
    phyc_check();
    assert(!phyc_intact && phyc_failures == 1);
    phyc_restore();
    assert(phyc_installed && !strcmp(phyc_stage, "restore_foreign"));
    X4P(phyc_sites[1].rva)[3] ^= 1;
    phyc_restore();
    assert(!phyc_installed && phyc_restored && !phyc_overlaps(X4P(phyc_sites[0].rva), 6));
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        assert(!memcmp(X4P(phyc_sites[i].rva) - 32, first[i], 40));
        *import[i] = unbound[i];
        phyc_import_test[i] = NULL;
    }
    VirtualFree(phyc_page, 0, MEM_RELEASE);
    phyc_page = NULL;
    phyc_live = NULL;
    phyc_restored = 0;
    phyc_failures = 0;
    phyc_stage = "idle";
    stats.active = saved_active;
    ui_thread = saved_ui;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    puts("physics calls on X4.exe: the yield and the signal, a free and an owned lock, the pins' view, tamper, restore PASS");
}
