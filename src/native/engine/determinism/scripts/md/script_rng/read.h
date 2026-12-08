/* Script RNG, part: the guarded copy for the per-entry hot path. */

#ifndef SCRIPT_RNG_OWN_PLATFORM
/* Guarded direct read for the per-entry hot path: about 4 ns, where read_local's system call costs 250 ns.
 * 0 for NULL or an access violation; the caller then drops the partial copy. The copy is a separate function
 * behind an opaque pointer, because clang's __try covers faults only inside calls. */
static __attribute__((noinline)) void script_rng_copy(void *dest, const void *source, size_t bytes) {
    memcpy(dest, source, bytes);
}
static void (*volatile script_rng_copy_fn)(void *, const void *, size_t) = script_rng_copy;
static int script_rng_read(const void *source, void *dest, size_t bytes) {
    if (!source) {
        return 0;
    }
    __try {
        script_rng_copy_fn(dest, source, bytes);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        return 0;
    }
    return 1;
}
#endif
