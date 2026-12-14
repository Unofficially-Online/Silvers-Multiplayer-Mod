static int params_swap(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(PARAMS_ENTRY), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(PARAMS_ENTRY)), expected, value);
    VirtualProtect(X4P(PARAMS_ENTRY), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(PARAMS_ENTRY), 16);
    return actual == expected;
}
