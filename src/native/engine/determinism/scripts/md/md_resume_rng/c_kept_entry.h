/* MD resume RNG, C build only: X4 enters md_resume_delay through thunk slot MD_RESUME_THUNK; the body needs
 * the native return address. The Rust build's entry is c_api.rs's #[return_address] md_resume_delay. */

/* noinline: the return address is the native caller's (the thunk jumps). */
static __attribute__((noinline)) double md_resume_delay(void *cue, uint64_t slot) {
    return md_resume_run((uintptr_t)__builtin_return_address(0), (md_resume_fn)(X4P(MD_RESUME_DELAY)),
                         interrupt_rng(), cue, slot);
}
