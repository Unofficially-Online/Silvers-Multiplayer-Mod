/* World wait, part: the hooked call X4 makes through the thunk stub, the entry swap and its restore, the stub
 * built on the unpublished thunk page and checked on the published one. After ai_wait_rng.h (ai_wait_call);
 * included by determinism/scripts/world_wait.h. */

/* ---- The hooked call ---- */

static unsigned char world_wait_restore_call(void *self, void *exec, void *value) {
    return ai_wait_call((world_wait_fn)(thunk + 2752), self, exec, value,
                        (uintptr_t)__builtin_return_address(0));
}

/* ---- Entry patch and thunk ---- */

static int world_wait_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(WORLD_WAIT_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(WORLD_WAIT_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(WORLD_WAIT_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(WORLD_WAIT_ENTRY), 8);
    return actual == expected;
}
static void world_wait_restore(void) {
    AcquireSRWLockExclusive(&world_wait_lock);
    world_wait_restoring = 1;
    if (world_wait_installed && world_wait_swap(world_wait_patched, world_wait_original)) {
        world_wait_installed = 0;
    }
    ReleaseSRWLockExclusive(&world_wait_lock);
}
static void world_wait_build_thunk(unsigned char stub[64], unsigned char *entry, void *target) {
    memset(stub, 0, 64);
    memcpy(stub, "\x48\x89\x5c\x24\x08", 5);
    stub[5] = 0xff;
    stub[6] = 0x25;
    void *next = entry + 5;
    memcpy(stub + 11, &next, 8);
    stub[32] = 0xff;
    stub[33] = 0x25;
    memcpy(stub + 38, &target, 8);
}
/* make_thunk owns an unpublished writable page here: no X4 entry jumps to it yet. An unarmed hook does not
 * depend on its pins. */
static void world_wait_prepare_thunk(unsigned char *page) {
    world_wait_build_thunk(page + 2752, X4P(WORLD_WAIT_ENTRY), (void *)world_wait_restore_call);
}
static int world_wait_thunk_matches(void) {
    unsigned char expected[64], actual[64];
    MEMORY_BASIC_INFORMATION info;
    world_wait_build_thunk(expected, X4P(WORLD_WAIT_ENTRY), (void *)world_wait_restore_call);
    if (!thunk || !VirtualQuery(thunk + 2752, &info, sizeof(info)) || info.State != MEM_COMMIT ||
        info.Protect != PAGE_EXECUTE_READ || (uintptr_t)info.BaseAddress > (uintptr_t)(thunk + 2752) ||
        (uintptr_t)(thunk + 2816) - (uintptr_t)info.BaseAddress > info.RegionSize) {
        return 0;
    }
    return read_local(thunk + 2752, actual, sizeof(actual)) && !memcmp(expected, actual, sizeof(actual));
}
