/* Undock screen, part kept in C in both builds: the raise's hook reads its own return address
 * (__builtin_return_address: no core API; CORE-REQUESTS.md, ui-a block undock_screen) and hands it on. */

static __attribute__((noinline)) uint64_t udscr_raise(void *events, void *name) {
    return udscr_raise_impl(udscr_original_test ? udscr_original_test
                                                : (udscr_fn)(void *)(pslot_page + UDSCR_TRAMPOLINE),
                            (uintptr_t)__builtin_return_address(0), events, name);
}
