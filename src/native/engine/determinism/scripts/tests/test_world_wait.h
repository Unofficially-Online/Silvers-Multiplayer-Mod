/* The image arguments' path and build (core/tests/test_gate.c main sets them): the image tests read that file with
 * that image's build; the synthetic tests around them keep 9.00's layout (main sets x4_build back to 0 after the
 * native block). Also used by test_ai_wait_rng.h. */
static const char *test_wq_image_path;
static unsigned test_wq_image_build;
static unsigned test_wq_build_enter(void) {
    const unsigned was = x4_build;
    x4_build = test_wq_image_build;
    return was;
}
static unsigned test_ww_calls, test_ww_mode;
static void *test_ww_self, *test_ww_exec, *test_ww_value, *test_ww_tls;
static HANDLE test_ww_entered;
static unsigned char test_ww_original(void *self, void *exec, void *value) {
    assert(self == test_ww_self && exec == test_ww_exec && value == test_ww_value);
    ++test_ww_calls;
    uintptr_t context = *(uintptr_t *)((unsigned char *)value + 8) - 0xa8;
    *(uint64_t *)((unsigned char *)test_ww_tls + 0x318) += 7;
    *(double *)(context + 0x190) = 7.1;
    *(unsigned *)(context + 0x18c) = 2;
    if (test_ww_mode == 2) {
        world_wait_restore();
    }
    return test_ww_mode == 4 ? 0xa5 : 1;
}
static void test_ww_copy_rva(unsigned char *bytes, size_t size, unsigned rva, void *out, size_t count) {
    IMAGE_DOS_HEADER *dos = (void *)bytes;
    assert(dos->e_magic == IMAGE_DOS_SIGNATURE && dos->e_lfanew > 0);
    assert((size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) < size);
    IMAGE_NT_HEADERS64 *nt = (void *)(bytes + dos->e_lfanew);
    assert(nt->Signature == IMAGE_NT_SIGNATURE);
    IMAGE_SECTION_HEADER *sections = IMAGE_FIRST_SECTION(nt);
    assert((unsigned char *)(sections + nt->FileHeader.NumberOfSections) <= bytes + size);
    for (unsigned j = 0; j < nt->FileHeader.NumberOfSections; j++) {
        IMAGE_SECTION_HEADER *s = &sections[j];
        if (x4_rva(rva) < s->VirtualAddress || x4_rva(rva) - s->VirtualAddress + count > s->SizeOfRawData) {
            continue;
        }
        size_t offset = s->PointerToRawData + x4_rva(rva) - s->VirtualAddress;
        assert(offset + count <= size);
        memcpy(out, bytes + offset, count);
        return;
    }
    assert(!"missing actual-image RVA");
}
static void test_ww_image(unsigned char prefix[8]) {
    if (!test_wq_image_path) {
        return;
    }
    const unsigned wq_was = test_wq_build_enter();
    FILE *file = fopen(test_wq_image_path, "rb");
    assert(file && !fseek(file, 0, SEEK_END));
    long size = ftell(file);
    assert(size > 0 && size < 512 * 1024 * 1024 && !fseek(file, 0, SEEK_SET));
    unsigned char *bytes = malloc((size_t)size);
    assert(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
    fclose(file);
    assert(hash_ok(bytes, (ULONG)size, EXE_SHA));
    unsigned char *saved_image = image;
    int saved_dt = dt_installed;
    image = VirtualAlloc(NULL, 0x6fa9000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(image);
    dt_installed = 0;
    const unsigned phase_rvas[] = {TICK_RVA, 0xac2a50, 0xac2c70, 0x9ee7a0, 0x14b8dc0, 0x14b8e20};
    const unsigned phase_sizes[] = {2127, 522, 446, 9772, 89, 101};
    for (unsigned i = 0; i < 6; i++) {
        test_ww_copy_rva(bytes, (size_t)size, phase_rvas[i], X4P(phase_rvas[i]), phase_sizes[i]);
    }
    for (unsigned i = 0; i < sizeof(world_wait_pin_list) / sizeof(world_wait_pin_list[0]); i++) {
        const world_wait_pin *p = &world_wait_pin_list[i];
        test_ww_copy_rva(bytes, (size_t)size, p->rva, X4P(p->rva), p->size);
    }
    uint64_t vtable[6];
    test_ww_copy_rva(bytes, (size_t)size, WORLD_WAIT_VTABLE, vtable, sizeof(vtable));
    assert(vtable[1] == 0x140000000ULL + x4_rva(0x1062a50) &&
           vtable[5] == 0x140000000ULL + x4_rva(WORLD_WAIT_ENTRY));
    *(void **)(X4P(WORLD_WAIT_VTABLE) + 8) = X4P(0x1062a50);
    *(void **)(X4P(WORLD_WAIT_VTABLE) + 0x28) = X4P(WORLD_WAIT_ENTRY);
    assert(world_wait_pins());
    memcpy(prefix, X4P(WORLD_WAIT_ENTRY), 8);
    for (unsigned i = 0; i < sizeof(world_wait_pin_list) / sizeof(world_wait_pin_list[0]); i++) {
        const world_wait_pin *p = &world_wait_pin_list[i];
        X4P(p->rva + p->size - 1)[0] ^= 1;
        assert(!world_wait_pins());
        X4P(p->rva + p->size - 1)[0] ^= 1;
    }
    VirtualFree(image, 0, MEM_RELEASE);
    image = saved_image;
    dt_installed = saved_dt;
    free(bytes);
    puts("world Wait full image pins and exact import/vtable/entry verified");
    x4_build = wq_was;
}
static void test_ww_prepare_nonvolatiles(unsigned char *code) {
    /* Fourth ABI argument supplies callee; first three remain unmodified.
     * Preserve caller's RBX/RSI/RDI, install sentinels, verify them after CALL,
     * then restore them. AL is captured before comparisons. */
    const unsigned char head[] = {
            0x53, 0x56, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0xbb, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22,
            0x11, 0x48, 0xbe, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x48, 0xbf, 0x88, 0x77, 0x66,
            0x55, 0x44, 0x33, 0x22, 0x11, 0x41, 0xff, 0xd1, 0x0f, 0xb6, 0xc0, 0x49, 0xba, 0x88, 0x77, 0x66,
            0x55, 0x44, 0x33, 0x22, 0x11, 0x4c, 0x39, 0xd3, 0x75, 0x0a, 0x4c, 0x39, 0xd6, 0x75, 0x05, 0x4c,
            0x39, 0xd7, 0x74, 0x02, 0x31, 0xc0, 0x48, 0x83, 0xc4, 0x20, 0x5f, 0x5e, 0x5b, 0xc3};
    memcpy(code, head, sizeof(head));
    FlushInstructionCache(GetCurrentProcess(), code, sizeof(head));
}
static unsigned test_ww_nonvolatiles(unsigned char *code, world_wait_fn target) {
    typedef unsigned (*check_fn)(void *, void *, void *, world_wait_fn);
    return ((check_fn)code)(test_ww_self, test_ww_exec, test_ww_value, target);
}
static volatile LONG test_ww_frozen_done;
static DWORD WINAPI test_ww_frozen_worker(void *unused) {
    (void)unused;
    world_wait_fn original = (world_wait_fn)(thunk + 2752);
    assert(original(test_ww_self, test_ww_exec, test_ww_value) == 1);
    assert(SetEvent(test_ww_entered));
    while (!InterlockedCompareExchange(&test_ww_frozen_done, 0, 0)) {
        assert(original(test_ww_self, test_ww_exec, test_ww_value) == 1);
    }
    return 0;
}
static void test_world_wait(void) {
    assert(!world_wait_installed && !world_wait_restoring);
    unsigned char self[0xe0] = {0}, exec[0xc0] = {0}, context[0x210] = {0}, tls[0x320] = {0};
    *(void **)(exec + 0x40) = context + 0xa8;
    test_ww_self = self;
    test_ww_exec = exec;
    test_ww_value = exec + 0x38;
    test_ww_tls = tls;
    test_ww_calls = 0;
    test_ww_mode = 0;
    unsigned calls;
    HANDLE worker;
    /* Actual-image prefix replay, three arguments, AL return and resident
     * original continuation remain valid while restoration runs inside it. */
    unsigned char prefix[8] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74};
    test_ww_image(prefix);
    unsigned char *saved_thunk = thunk;
    DWORD old;
    thunk = make_thunk();
    assert(thunk && world_wait_thunk_matches());
    unsigned char *prepared = thunk;
    thunk = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(thunk);
    /* Own private unpublished test page: no other observer bytes are placed in the production thunk
     * allocation. */
    memset(thunk, 0xa5, 4096);
    world_wait_prepare_thunk(thunk);
    for (unsigned i = 0; i < 4096; i++) {
        if (i < 2752 || i >= 2816) {
            assert(thunk[i] == 0xa5);
        }
    }
    assert(!world_wait_thunk_matches()); /* RW is never an installable page */
    assert(VirtualProtect(thunk, 4096, PAGE_EXECUTE_READ, &old) && world_wait_thunk_matches());
    VirtualFree(thunk, 0, MEM_RELEASE);
    thunk = prepared;
    unsigned char *abi = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(abi);
    test_ww_prepare_nonvolatiles(abi);
    const unsigned char bad_callee[] = {0x31, 0xdb, 0xb0, 0xa5, 0xc3};
    memcpy(abi + 128, bad_callee, sizeof(bad_callee));
    assert(VirtualProtect(abi, 4096, PAGE_EXECUTE_READ, &old));
    FlushInstructionCache(GetCurrentProcess(), abi, 4096);
    assert(VirtualProtect(X4P(WORLD_WAIT_ENTRY), 4096, PAGE_EXECUTE_READWRITE, &old));
    unsigned char *entry = X4P(WORLD_WAIT_ENTRY);
    memcpy(entry, prefix, 5);
    entry[5] = 0xff;
    entry[6] = 0x25;
    memset(entry + 7, 0, 4);
    void *continuation = (void *)test_ww_original;
    memcpy(entry + 11, &continuation, 8);
    assert(!memcmp(thunk + 2752, prefix, 5) && world_wait_thunk_matches());
    /* Byte corruption is tested on another unpublished page, never by
     * changing protection on the executable page used by the worker below. */
    unsigned char *corrupt = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(corrupt);
    world_wait_prepare_thunk(corrupt);
    corrupt[2780] ^= 1;
    assert(VirtualProtect(corrupt, 4096, PAGE_EXECUTE_READ, &old));
    unsigned char *good = thunk;
    thunk = corrupt;
    assert(!world_wait_thunk_matches());
    thunk = good;
    VirtualFree(corrupt, 0, MEM_RELEASE);
    test_ww_frozen_done = 0;
    test_ww_entered = CreateEventW(NULL, TRUE, FALSE, NULL);
    test_ww_mode = 0;
    worker = CreateThread(NULL, 0, test_ww_frozen_worker, NULL, 0, NULL);
    assert(worker && WaitForSingleObject(test_ww_entered, 2000) == WAIT_OBJECT_0);
    for (unsigned i = 0; i < 1000; i++) {
        assert(world_wait_thunk_matches());
    }
    InterlockedExchange(&test_ww_frozen_done, 1);
    assert(WaitForSingleObject(worker, 2000) == WAIT_OBJECT_0);
    CloseHandle(worker);
    CloseHandle(test_ww_entered);
    memcpy(&world_wait_original, entry, 8);
    world_wait_patched = world_wait_original;
    ((unsigned char *)&world_wait_patched)[0] = 0xe9;
    intptr_t reach = (intptr_t)(thunk + 2784) - (intptr_t)(entry + 5);
    assert(reach >= INT32_MIN && reach <= INT32_MAX);
    int32_t distance = (int32_t)reach;
    memcpy((unsigned char *)&world_wait_patched + 1, &distance, 4);
    assert((world_wait_original >> 40) == (world_wait_patched >> 40));
    assert(world_wait_swap(world_wait_original, world_wait_patched));
    world_wait_installed = 1;
    test_ww_mode = 4;
    calls = test_ww_calls;
    assert(((world_wait_fn)entry)(self, exec, exec + 0x38) == 0xa5 && test_ww_calls == calls + 1);
    assert(test_ww_nonvolatiles(abi, (world_wait_fn)entry) == 0xa5);
    assert(!test_ww_nonvolatiles(abi, (world_wait_fn)(abi + 128)));
    test_ww_mode = 2;
    calls = test_ww_calls;
    assert(((world_wait_fn)entry)(self, exec, exec + 0x38) == 1 && test_ww_calls == calls + 1 &&
           !world_wait_installed);
    test_ww_mode = 0;
    calls = test_ww_calls;
    assert(((world_wait_fn)(thunk + 2752))(self, exec, exec + 0x38) == 1 &&
           test_ww_calls == calls + 1); /* late resident original */
    uint64_t foreign = world_wait_patched ^ 0x100;
    memcpy(entry, &foreign, 8);
    world_wait_installed = 1;
    world_wait_restore();
    assert(world_wait_installed && *(uint64_t *)entry == foreign);
    memcpy(entry, &world_wait_patched, 8);
    world_wait_restore();
    assert(!world_wait_installed);
    memcpy(entry, &world_wait_original, 8);
    VirtualFree(thunk, 0, MEM_RELEASE);
    VirtualFree(abi, 0, MEM_RELEASE);
    thunk = saved_thunk;
    world_wait_restoring = 0;
    puts("world Wait hook: image pins, thunk, entry patch, original-once and restoration tests passed");
}
