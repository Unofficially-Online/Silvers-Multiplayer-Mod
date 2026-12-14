/* Gravidar, part: install and restore. */

static int gravidar_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(GRAVIDAR_WORD), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(GRAVIDAR_WORD)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(GRAVIDAR_WORD), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(GRAVIDAR_WORD), 8);
    return actual == expected;
}
static int gravidar_unit_swap(void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(GRAVIDAR_UNIT_ENTRY), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual =
            InterlockedCompareExchangePointer((PVOID volatile *)(X4P(GRAVIDAR_UNIT_ENTRY)), value, expected);
    VirtualProtect(X4P(GRAVIDAR_UNIT_ENTRY), 8, old, &ignored);
    return actual == expected;
}
static void gravidar_restore(void) {
    gplay_restore();
    gshadow_restore(); /* its sites first: its copies are made in the unit hook */
    int owned = gravidar_installed || gravidar_unit_installed;
    if (gravidar_installed && gravidar_swap(gravidar_patched_word, gravidar_original_word)) {
        gravidar_installed = 0;
    }
    if (gravidar_unit_installed && gravidar_unit_swap((void *)gravidar_unit, X4P(GRAVIDAR_UNIT_APPLY))) {
        gravidar_unit_installed = 0;
    }
    if (owned) {
        gravidar_restored = !gravidar_installed && !gravidar_unit_installed;
    }
}
static int gravidar_install(int seed, int initial) {
    if (!boot_mode || !(path_options & 1) || !radar_installed || (initial && !seed) ||
        (initial &&
         !hash_ok(X4P(0x10b2dc0), 181, "43ced4fa9f55c0b96d47b6f3252a10fe3fcf3c7d6b9d95042f242ff9d9671840")) ||
        !hash_ok(X4P(0xef45d0), 32, "4aa7f759764741aba58f7f43083af1205437074ae9821d0793d99e20c735e1f8") ||
        !hash_ok(X4P(GRAVIDAR_PUBLISH), 317,
                 "89362a2325ff0149e2e41e08628ad92eb2405e592c3dfc6f3e3e148667399daa") ||
        !hash_ok(X4P(0x10ae0e0), 4686, "7fdbcc2998badaec41dea9b363938be23b24be94c881eb74c203cfd899be342c") ||
        !hash_ok(X4P(GRAVIDAR_UNIT_APPLY), 2262,
                 "a1f8ae33a9b8c9494c231878651d7a146767b3a44b5fd94f651afcafc04ab6df")) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 704) - (intptr_t)(X4P(0xef45de));
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(704)) {
        return 0;
    }
    memcpy(&gravidar_original_word, X4P(GRAVIDAR_WORD), 8);
    gravidar_patched_word = gravidar_original_word;
    int32_t relative = (int32_t)distance;
    memcpy((unsigned char *)&gravidar_patched_word + 2, &relative, 4);
    if (!gravidar_swap(gravidar_original_word, gravidar_patched_word)) {
        return 0;
    }
    gravidar_installed = 1;
    if (!gravidar_unit_swap(X4P(GRAVIDAR_UNIT_APPLY), (void *)gravidar_unit)) {
        gravidar_restore();
        return 0;
    }
    gravidar_seeded = seed;
    gravidar_initial = initial;
    gravidar_unit_installed = 1;
    return 1;
}
