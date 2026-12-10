/* Conversation cancel, part kept in C in both builds: the stub's target, which reads its own return address
 * (CORE-REQUESTS.md, ui-a block "return_address_hook! entries are always live"). It calls cvc_dispatch:
 * C's in the C build, the Rust export in the Rust build. */

/* The stub's target: the caller's return address tells a menu open from X4's other callers. */
__attribute__((noinline)) static unsigned char cvc_cancel(void *manager, unsigned char force) {
    return cvc_dispatch(X4RB(image, (uintptr_t)__builtin_return_address(0)), manager, force);
}
