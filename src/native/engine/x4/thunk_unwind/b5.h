/* Pass the same addresses that the tests and the active Windows function table see. */
uint64_t x4b5_begin_registration(SRWLOCK *lock, unsigned char **page);
int x4b5_finish_registration(SRWLOCK *lock, RUNTIME_FUNCTION *function, DWORD64 *registered, DWORD64 base,
                             thunk_unwind_add_fn add, int valid);
int thunk_unwind_prepare(unsigned offset);

static uint64_t thunk_begin_registration(void) {
    return x4b5_begin_registration(&thunk_unwind_lock, &thunk);
}

static int thunk_finish_registration(unsigned i, uint64_t base, thunk_unwind_add_fn add, int valid) {
    return x4b5_finish_registration(&thunk_unwind_lock, &thunk_unwind_functions[i], &thunk_unwind_bases[i],
                                    base, add, valid);
}
