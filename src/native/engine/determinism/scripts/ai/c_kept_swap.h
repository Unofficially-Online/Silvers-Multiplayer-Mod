/* The tests pass two unsigned 128-bit words by value. Keep the C signature in both builds. */
static int ai_swap(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(AI_WORD), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(AI_WORD)), expected, value);
    VirtualProtect(X4P(AI_WORD), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(AI_WORD), 16);
    return actual == expected;
}
