/* Gravidar, kept C part (included by overlap.h in the C build, by rust.h at its end in the Rust build): the
 * pass point's publish and the end of its hold. 'after' enters the worker lock here and leaves it in
 * gravidar_hold_end, a later call: x4::sync::X4Lock has no enter and leave apart yet. RESHAPE CORE-REQUESTS:
 * gravidar. */

/* At the pass point (path_release): 'pass' kicks; 'before' kicks and joins; 'after' takes the worker lock
 * once the worker is idle, then kicks (the publish takes the same lock again on this thread). 0 on any
 * refusal (nothing held then). 'shadow' holds the worker lock over the publish only: the woken pass waits at
 * Run's first lock until the window is open. */
static int gravidar_pass_kick(int mode, gravidar_publish_fn original, void *worker, unsigned timeout) {
    if (mode == GRAVIDAR_OVERLAP_SHADOW) {
        if (!gravidar_wait(worker, timeout)) {
            return 0;
        }
        CRITICAL_SECTION *lock = (CRITICAL_SECTION *)((unsigned char *)worker + 0x6960);
        EnterCriticalSection(lock);
        const int ok = gravidar_kick(original, worker, timeout);
        /* The woken pass waits for this lock. */
        if (ok) {
            gplay_kick(worker);
            gshadow_window_open();
        }
        LeaveCriticalSection(lock);
        return ok;
    }
    if (mode == GRAVIDAR_OVERLAP_AFTER) {
        if (!gravidar_wait(worker, timeout)) {
            return 0;
        }
        gravidar_held = (CRITICAL_SECTION *)((unsigned char *)worker + 0x6960);
        EnterCriticalSection(gravidar_held);
    }
    if (!gravidar_kick(original, worker, timeout)) {
        if (gravidar_held) {
            CRITICAL_SECTION *held = gravidar_held;
            gravidar_held = NULL;
            LeaveCriticalSection(held);
        }
        return 0;
    }
    return mode == GRAVIDAR_OVERLAP_BEFORE ? gravidar_join(worker, timeout) : 1;
}
/* 'after': the pathing pass joined (or abandoned), the Gravidar thread may run its pass. 'shadow': the window
 * closes. */
static void gravidar_hold_end(void) {
    if (gravidar_held) {
        CRITICAL_SECTION *held = gravidar_held;
        gravidar_held = NULL;
        LeaveCriticalSection(held);
    }
    gshadow_window_close();
}
