/* Mass traffic, part: the view points' poses for the pass threads.
 * X4's pose-at-a-time takes no lock, and the traffic and region threads both ask for view points. So the
 * MoveWorker's release at its frame's end, its last call before the kicks, first copies every latched view
 * point's pose, while no pass runs; the pass threads answer from the copy (region_camera.h). */

#define MT_POSE_SITE 0xef4771u
#define MT_SEM_DONE X4_RVA_MOVE_WORKER_SEM_SIM_DONE /* g_semSimDone */
#define MT_RELEASE_IAT X4_RVA_IMPORT_RELEASE_SEMAPHORE /* ReleaseSemaphore */
#define MT_POSE_SLOT (MT_SITES + 1u) /* MT_SITES: the quit site's */
static int mt_pose_done;
static volatile LONG64 mt_pose_latches, mt_pose_skips, mt_pose_hits, mt_pose_composed, mt_pose_native,
        mt_pose_other_time, mt_pose_stale;
static int rc_pose_latch(int worker, int running); /* determinism/attention/region_camera.h */
/* 0 the original call, 1 ours, -1 anything else (the call and its arguments checked byte by byte). */
static int mt_pose_state(void) {
    unsigned char now[20];
    int32_t sem, d;
    if (!read_local(X4P(MT_POSE_SITE - 14u), now, sizeof(now)) ||
        memcmp(now, "\x45\x33\xc0\x41\x8d\x50\x01\x48\x8b\x0d", 10) || now[14] != 0xff || now[15] != 0x15) {
        return -1;
    }
    memcpy(&sem, now + 10, 4);
    memcpy(&d, now + 16, 4);
    if (X4REL(MT_POSE_SITE, sem) != MT_SEM_DONE) {
        return -1;
    }
    if (d == mt_disp_to(MT_POSE_SITE, X4P(MT_RELEASE_IAT))) {
        return 0;
    }
    if (mt_page && d == mt_disp_to(MT_POSE_SITE, mt_page + 8 * MT_POSE_SLOT)) {
        return 1;
    }
    return -1;
}
/* A pass that runs now: its ready byte clear and not held by the stride. */
static int mt_pass_running(const mt_pass *p) {
    unsigned char *task = mt_task(p);
    return task && !p->held && !mt_ready(p, task);
}
static BOOL WINAPI mt_pose_release(HANDLE handle, LONG count, LONG *previous) {
    if (handle && handle == *(HANDLE volatile *)(X4P(MT_SEM_DONE)) &&
        InterlockedCompareExchange(&mt_active, 0, 0)) {
        rc_pose_latch(1, mt_pass_running(&mt_traffic) || mt_pass_running(&mt_region));
    }
    return ReleaseSemaphore(handle, count, previous);
}
static int mt_pose_install(void) {
    if (mt_pose_done) {
        return 1;
    }
    if (!mt_page || !mt_disp_fits(MT_POSE_SITE, mt_page + 8 * MT_POSE_SLOT) || mt_pose_state() != 0) {
        return 0;
    }
    void *entry = (void *)mt_pose_release;
    memcpy(mt_page + 8 * MT_POSE_SLOT, &entry, sizeof(entry));
    if (!mt_cas_disp(MT_POSE_SITE, mt_disp_to(MT_POSE_SITE, X4P(MT_RELEASE_IAT)),
                     mt_disp_to(MT_POSE_SITE, mt_page + 8 * MT_POSE_SLOT))) {
        return 0;
    }
    mt_pose_done = 1;
    return 1;
}
/* Back to X4's call by CAS (a foreign value stays). */
static void mt_pose_remove(void) {
    if (!mt_pose_done) {
        return;
    }
    const int state = mt_pose_state();
    if (state == 0 ||
        (state == 1 && mt_cas_disp(MT_POSE_SITE, mt_disp_to(MT_POSE_SITE, mt_page + 8 * MT_POSE_SLOT),
                                   mt_disp_to(MT_POSE_SITE, X4P(MT_RELEASE_IAT))))) {
        mt_pose_done = 0;
    }
}
