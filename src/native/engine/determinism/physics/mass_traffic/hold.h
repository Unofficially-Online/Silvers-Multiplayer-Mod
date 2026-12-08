/* Mass traffic, part: held passes. Off the stride the gate holds a pass's ready byte at 0, so X4's kick
 * does nothing. A held byte goes back as the pass's own park would give it, also at a world teardown. */

/* A pass's ready byte, under its lock. */
static void mt_ready_set(mt_pass *p, unsigned char value) {
    unsigned char *task = mt_task(p);
    if (!task) {
        return;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(task + p->lock);
    EnterCriticalSection(lock);
    task[p->ready] = value;
    LeaveCriticalSection(lock);
}
static void mt_hold(mt_pass *p) {
    if (p->mode == MT_SYNC && mt_task(p)) {
        mt_ready_set(p, 0);
        p->held = 1;
    }
}
/* region_pass_start: the region byte is held although the stride would have left it set this frame. */
static int mt_region_own_only;
/* A held byte back as the pass's own park gives it: under the lock the ready byte, and for a waiter the
 * done event. X4's world teardown waits for each task that way, and a held task has no park to come. */
#define MT_WAITER 8u
#define MT_DONE 0x10u
static uint64_t mt_teardown_gives;
static int mt_unhold(mt_pass *p) {
    if (!p->held) {
        return 0;
    }
    p->held = 0;
    if (p == &mt_region) {
        mt_region_own_only = 0;
    }
    unsigned char *task = mt_task(p);
    if (!task) {
        return 1;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(task + p->lock);
    EnterCriticalSection(lock);
    task[p->ready] = 1;
    LONG waiter;
    memcpy(&waiter, task + p->ready + MT_WAITER, sizeof(waiter));
    if (waiter) {
        HANDLE done;
        memcpy(&done, task + p->ready + MT_DONE, sizeof(done));
        if (done) {
            SetEvent(done);
        }
    }
    LeaveCriticalSection(lock);
    return 1;
}
/* The world's teardown inside a held frame. The gate tick that would give the bytes back waits for that
 * frame to end, so the main thread's frame wait gives them back once the teardown's flag is up. */
#define MT_APP_FLAGS X4_RVA_APP_STATE_FLAGS
#define MT_TEARDOWN 8u
/* A world teardown under way (also diagnostics/crash_note.h, determinism/attention/region_camera.h). */
static int mt_world_going(void) {
    uint32_t flags = 0;
    return image && read_local(X4P(MT_APP_FLAGS), &flags, sizeof(flags)) && (flags & MT_TEARDOWN);
}
static void mt_teardown_watch(void) {
    if (!mt_traffic.held && !mt_region.held) {
        return;
    }
    uint32_t flags = 0;
    if (!read_local(X4P(MT_APP_FLAGS), &flags, sizeof(flags)) || !(flags & MT_TEARDOWN)) {
        return;
    }
    if (mt_unhold(&mt_traffic) + mt_unhold(&mt_region)) {
        ++mt_teardown_gives;
    }
}
