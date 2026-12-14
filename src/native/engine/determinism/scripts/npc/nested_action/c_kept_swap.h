/* Nested action, kept C part (both builds): the 16-byte swap of ExecState_Run's action call word. The tests
 * call it with 16-byte values, which no Rust export takes: nested_action.h includes it in the C build, the
 * Rust shell after its declarations in the Rust build. */

static int nested_action_swap(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(NESTED_ACTION_WORD), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(NESTED_ACTION_WORD)), expected, value);
    VirtualProtect(X4P(NESTED_ACTION_WORD), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(NESTED_ACTION_WORD), 16);
    return actual == expected;
}
