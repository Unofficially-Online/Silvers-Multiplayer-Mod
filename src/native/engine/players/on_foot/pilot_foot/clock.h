/* Pilot foot, part: the run's double-tap clock. */

/* ---- The run's double-tap clock ---- */

/* X4's walking state handler reads the process's real time for the run's double tap, and that differs per
 * PC. Every replayed call of it runs under X4's time lock with the real time set to the session's clock,
 * put back before the lock is left; X4 reads the real time only under that lock. */
static CRITICAL_SECTION
        *pfoot_time_lock; /* the image's (pfoot_use_image) or a test's; NULL in fixtures without one */
static volatile LONG64 pfoot_clock_calls;
/* A replayed call that takes the session clock: X4's walking state handler while the module is armed. */
static int pfoot_replay_clock(unsigned kind, const void *handler) {
    return pfoot_armed && kind == PSTK_STATE && handler && handler == pfoot_handler_ptrs[0]; /* d7d3b0 */
}
/* A replayed walking state call, on the session's clock. */
static void pfoot_replay_state(void *handler, int id, unsigned char active) {
    double now = 0, real = 0;
    if (!pnat_fn.time || !pnat_fn.time(&now)) {
        pfoot_fail_async("foot_clock");
        return;
    }
    CRITICAL_SECTION *lock = pfoot_time_lock;
    if (lock) {
        EnterCriticalSection(lock);
    }
    memcpy(&real, X4B(pnat_base, PFOOT_REAL_TIME), 8);
    memcpy(X4B(pnat_base, PFOOT_REAL_TIME), &now, 8);
    __try {
        ((void (*)(int, unsigned char))handler)(id, active);
    } __finally {
        memcpy(X4B(pnat_base, PFOOT_REAL_TIME), &real, 8);
        if (lock) {
            LeaveCriticalSection(lock);
        }
    }
    InterlockedIncrement64(&pfoot_clock_calls);
}
