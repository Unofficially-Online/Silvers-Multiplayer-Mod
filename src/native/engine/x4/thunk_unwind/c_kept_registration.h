/* Rust checks the slot while this lock is held. The finish path always releases it. */
static uint64_t thunk_begin_registration(void) {
    AcquireSRWLockExclusive(&thunk_unwind_lock);
    return (uint64_t)(uintptr_t)thunk;
}

static int thunk_finish_registration(unsigned i, uint64_t base, thunk_unwind_add_fn add, int valid) {
    RUNTIME_FUNCTION *f = &thunk_unwind_functions[i];
    int ok = 0;
    if (!valid) {
        goto done;
    }
    if (!thunk_unwind_bases[i]) {
        if (!add(f, 1, base)) {
            goto done;
        }
        thunk_unwind_bases[i] = base; /* Never revoke a successful registration. */
    }
    DWORD64 first_base = 0, last_base = 0;
    ok = RtlLookupFunctionEntry(base + f->BeginAddress, &first_base, NULL) == f && first_base == base &&
         RtlLookupFunctionEntry(base + f->EndAddress - 1, &last_base, NULL) == f && last_base == base;
done:
    ReleaseSRWLockExclusive(&thunk_unwind_lock);
    return ok;
}
