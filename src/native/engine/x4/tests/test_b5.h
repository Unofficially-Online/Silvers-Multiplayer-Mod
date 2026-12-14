/* Exercise each selected core boundary with process-owned buffers. Included by test_x4_patch.c. */
#ifdef X4MP_RUST_THUNK_PAGE
static BOOL WINAPI b5_short_read(HANDLE process, LPCVOID at, LPVOID out, SIZE_T size, SIZE_T *got) {
    assert(process == GetCurrentProcess() && size == 2);
    memcpy(out, at, 1);
    *got = 1;
    return TRUE;
}

static void test_b5_page(void) {
    unsigned char bytes[4] = {1, 2, 3, 4}, out[2] = {0};
    SIZE_T got = 0;
    assert(x4b5_copy_slot(b5_short_read, bytes, 2, out, sizeof(out), &got));
    assert(got == 1 && out[0] == 3 && out[1] == 0);
    thunk_page_info info;
    MEMORY_BASIC_INFORMATION m;
    assert(VirtualQuery(bytes, &m, sizeof(m)) && thunk_query_page(bytes, &info));
    assert(info.state == m.State && info.protect == m.Protect && info.allocation == m.AllocationBase);
    assert(info.base == m.BaseAddress && info.size == m.RegionSize);
}
#endif

#ifdef X4MP_RUST_THUNK_UNWIND
static BOOLEAN WINAPI b5_fake_add(PRUNTIME_FUNCTION f, DWORD count, DWORD64 base) {
    assert(f->EndAddress == 1 && count == 1 && base);
    return TRUE;
}

static void test_b5_registration(void) {
    SRWLOCK lock = SRWLOCK_INIT;
    unsigned char byte = 0, *page = &byte;
    RUNTIME_FUNCTION f = {0, 1, 0};
    DWORD64 remembered = 0;
    uint64_t base = x4b5_begin_registration(&lock, &page);
    assert(base == (uintptr_t)page);
    assert(!x4b5_finish_registration(&lock, &f, &remembered, base, b5_fake_add, 0));
    assert(!remembered && TryAcquireSRWLockExclusive(&lock));
    ReleaseSRWLockExclusive(&lock);
    base = x4b5_begin_registration(&lock, &page);
    /* The fake add succeeds but Windows has no entry for this stack byte. */
    assert(!x4b5_finish_registration(&lock, &f, &remembered, base, b5_fake_add, 1));
    assert(remembered == base && TryAcquireSRWLockExclusive(&lock));
    ReleaseSRWLockExclusive(&lock);
}
#endif

#ifdef X4MP_RUST_THUNK_EMIT
static void test_b5_emit(void) {
    unsigned char slot[64], expected[64] = {0};
    const unsigned char jump[] = {0xff, 0x25, 0, 0, 0, 0};
    thunk_recipe r = {0, 64, THUNK_PAIR, 0, 3, 32, slot, {1, 2, 3}};
    unsigned char *resume = slot + 3;
    memcpy(expected, r.prefix, 3);
    memcpy(expected + 3, jump, sizeof(jump));
    memcpy(expected + 9, &resume, 8);
    memcpy(expected + 32, jump, sizeof(jump));
    memcpy(expected + 38, &r.target, 8);
    memset(slot, 0xcc, sizeof(slot));
    assert(thunk_emit_slot_at(slot, &r, slot) && !memcmp(expected, slot, sizeof(slot)));
    r.dispatch = 16;
    assert(!thunk_emit_slot_at(slot, &r, slot) && !memcmp(expected, slot, sizeof(slot)));
    assert(!thunk_emit_slot_at(NULL, NULL, NULL));
    thunk_r11_jump(slot, resume);
    assert(slot[0] == 0x49 && slot[1] == 0xbb && !memcmp(slot + 2, &resume, 8));
    assert(slot[10] == 0x41 && slot[11] == 0xff && slot[12] == 0xe3);
}
#endif

#ifdef X4MP_RUST_CODE_PROTECT
static BOOL WINAPI b5_fake_protect(LPVOID at, SIZE_T size, DWORD protect, PDWORD old) {
    assert(!at && size == 1 && protect == PAGE_READONLY);
    *old = PAGE_READWRITE;
    return 7;
}

static void test_b5_protection(void) {
    DWORD old = 0;
    assert(x4b5_passthrough(b5_fake_protect, NULL, 1, PAGE_READONLY, &old) == 7);
    assert(old == PAGE_READWRITE && x4b5_set(b5_fake_protect, 0, PAGE_READONLY) == 7);
    cprot_enter();
    cprot_enter();
    assert(cprot_owner == GetCurrentThreadId() && cprot_depth == 2);
    cprot_leave();
    assert(cprot_owner == GetCurrentThreadId() && cprot_depth == 1);
    cprot_leave();
    assert(!cprot_owner && !cprot_depth);
    char path[MAX_PATH];
    DWORD length = 0;
    assert(cprot_module((uintptr_t)code_protect, path, &length) && length);
}
#endif

#ifdef X4MP_RUST_UNWIND
static void test_b5_headers(void) {
    struct {
        IMAGE_DOS_HEADER dos;
        IMAGE_NT_HEADERS64 nt;
    } pe = {0};
    const unsigned char *bytes = (const unsigned char *)&pe;
    assert(!unwind_has_dos(bytes) && unwind_headers_match(bytes));
    pe.dos.e_magic = IMAGE_DOS_SIGNATURE;
    pe.dos.e_lfanew = (LONG)((const unsigned char *)&pe.nt - bytes);
    assert(unwind_has_dos(bytes) && !unwind_headers_match(bytes));
    pe.nt.Signature = IMAGE_NT_SIGNATURE;
    pe.nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    pe.nt.OptionalHeader.NumberOfRvaAndSizes = IMAGE_DIRECTORY_ENTRY_EXCEPTION + 1;
    IMAGE_DATA_DIRECTORY *d = &pe.nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    d->VirtualAddress = unwind_pdata_rva_now();
    d->Size = unwind_pdata_size_now();
    assert(unwind_headers_match(bytes));
    d->Size++;
    assert(!unwind_headers_match(bytes));
}

static void test_b5_registry(void) {
    unsigned char *page = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(page);
    const LONG epoch = unwind_fast_epoch;
    unwind_entry_t *first = unwind_stub_add("first", page, 32, 0, NULL, 0);
    assert(first && first->added && unwind_fast_epoch == epoch + 1);
    assert(unwind_stub_add("again", page, 32, 0, NULL, 0) == first && unwind_fast_epoch == epoch + 1);
    unwind_entry_t *next = unwind_stub_add("other", page, 24, 0, NULL, 0);
    assert(next == first && next->size == 24 && unwind_fast_epoch == epoch + 3);
    unwind_page_free(page, 4096);
    assert(!next->added && unwind_fast_epoch == epoch + 4);
    assert(VirtualFree(page, 0, MEM_RELEASE));
}

/* A skip of zero must reach this frame, without a C wrapper frame at either optimization level. */
static __attribute__((noinline)) void test_b5_capture(void) {
    void *frame = NULL;
    ULONG hash = 1;
    DWORD64 base = 0;
    const LONG mode = InterlockedExchange(&unwind_fast_mode, 2);
    const LONG64 comparisons = unwind_fast_verified, failures = unwind_fast_failures;
    assert(!unwind_capture(0, 0, NULL, &hash) && !hash);
    assert(unwind_capture(0, 1, &frame, &hash) == 1 && frame && hash == (ULONG)(uintptr_t)frame);
    PRUNTIME_FUNCTION self = RtlLookupFunctionEntry((DWORD64)(uintptr_t)frame, &base, NULL);
    assert(self && base + self->BeginAddress == (DWORD64)(uintptr_t)test_b5_capture);
    assert(unwind_fast_verified == comparisons + 2 && unwind_fast_failures == failures);
    InterlockedExchange(&unwind_fast_mode, mode);
}
#endif

static void test_b5(void) {
#ifdef X4MP_RUST_UNWIND
    test_b5_headers();
    test_b5_registry();
    test_b5_capture();
#endif
#ifdef X4MP_RUST_THUNK_PAGE
    test_b5_page();
#endif
#ifdef X4MP_RUST_THUNK_UNWIND
    test_b5_registration();
#endif
#ifdef X4MP_RUST_THUNK_EMIT
    test_b5_emit();
#endif
#ifdef X4MP_RUST_CODE_PROTECT
    test_b5_protection();
#endif
}
