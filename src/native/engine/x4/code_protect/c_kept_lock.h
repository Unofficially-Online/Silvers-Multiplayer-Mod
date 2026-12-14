/* ---- Lock ---- */

static void cprot_enter(void) {
    const DWORD self = GetCurrentThreadId();
    if (cprot_owner == self) {
        ++cprot_depth;
        return;
    }
    AcquireSRWLockExclusive(&cprot_lock);
    cprot_owner = self;
    cprot_depth = 1;
}
static void cprot_leave(void) {
    if (--cprot_depth) {
        return;
    }
    cprot_owner = 0;
    ReleaseSRWLockExclusive(&cprot_lock);
}
