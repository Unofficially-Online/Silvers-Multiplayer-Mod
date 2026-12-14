/* Nav local hold, C build only (Rust since part 2): the passengers' functions the hook
 * calls (diagnostics/watches/nav_refresh_watch.h defines them) and the calling thread's game time. */

/* The passengers' functions, in diagnostics/watches/nav_refresh_watch.h. */
static void nrw_append(const char *row, int n);
static void nrw_flush(void);
static void nst_note(DWORD me, uintptr_t caller, uintptr_t controller, int held, uint64_t tick);
static int nst_walk_call(DWORD me);
static int nst_holds(DWORD me);

/* The calling thread's game time (the X4 TLS block +0x300 once its +0x10 flag is set); 0 when not yet. */
static int nrw_thread_now(double *now) {
    /* direct reads: the original reads the same words next */
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (!slots || !slots[0] || !((volatile unsigned char *)slots[0])[0x10]) {
        return 0;
    }
    memcpy(now, (const unsigned char *)slots[0] + 0x300, 8);
    return 1;
}
