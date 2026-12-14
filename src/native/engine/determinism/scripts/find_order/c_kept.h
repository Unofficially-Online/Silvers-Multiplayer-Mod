/* Find order, kept C part (included by find_order.h in the C build and by rust.h in the Rust build): the
 * two hooks X4 calls through the thunks need their caller's return address and a tail jump that keeps it
 * (__builtin_return_address, musttail: not in the Rust core; RESHAPE CORE-REQUESTS: find_order). They call
 * the Rust bodies by their C names. */

/* noinline: the return address is the native caller's (the thunk jumps); the tail jump keeps it for the
 * native store and any observer behind it. */
static __attribute__((noinline)) uintptr_t find_order_assign(void *declaration, void *vector, void *exec,
                                                             void *component) {
    find_order_process((uintptr_t)__builtin_return_address(0), vector, read_local, world_identity_key);
    __attribute__((musttail)) return ((find_assign_fn)(X4P(FIND_ORDER_ASSIGN)))(declaration, vector, exec,
                                                                                component);
}
/* The range finds' store takes (declaration, tree, exec); the fourth register
 * passes through untouched, as with the first site. */
static __attribute__((noinline)) uintptr_t find_order_space_assign(void *declaration, void *tree, void *exec,
                                                                   void *spare) {
    find_order_space_process((uintptr_t)__builtin_return_address(0), tree, read_local, world_identity_key);
    __attribute__((musttail)) return ((find_assign_fn)(X4P(FIND_ORDER_SPACE_ASSIGN)))(declaration, tree, exec,
                                                                                      spare);
}
