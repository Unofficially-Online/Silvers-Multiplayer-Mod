/* Mass traffic, part: the shutdown's wait for the MoveWorker. X4's quit tears the world down, which waits
 * for every pass to park; a held pass has no park to come. So this wait gives held passes back between
 * 16 ms waits. Optional: where the call is not the expected one, it stays X4's (quit_site=0). */

/* 0 the original call (the IAT entry), 1 ours (the page's slot after the shared sites'), -1 anything else. */
static int mt_quit_state(void) {
    unsigned char now[sizeof(mt_quit_shape) + 4];
    if (!read_local(X4P(MT_QUIT_SHAPE), now, sizeof(now)) ||
        memcmp(now, mt_quit_shape, sizeof(mt_quit_shape))) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + sizeof(mt_quit_shape), 4);
    if (d == mt_disp_to(MT_QUIT_SITE, X4P(MT_WAIT_IAT))) {
        return 0;
    }
    if (mt_page && d == mt_disp_to(MT_QUIT_SITE, mt_page + 8 * MT_SITES)) {
        return 1;
    }
    return -1;
}
static void leave_tell(unsigned reason); /* session/leave.h */
/* The shutdown's endless wait for the MoveWorker's thread. Another thread's call passes through. */
static DWORD WINAPI mt_quit_wait(HANDLE handle, DWORD milliseconds) {
    if (GetCurrentThreadId() != main_thread) {
        return WaitForSingleObject(handle, milliseconds);
    }
    /* the window went: no frame of the gate's follows, the others need not wait for this player */
    leave_tell(6u);
    ++mt_quit_waits;
    const uint64_t gave = mt_teardown_gives;
    const ULONGLONG start = GetTickCount64();
    DWORD result;
    for (;;) {
        mt_teardown_watch();
        const ULONGLONG spent = GetTickCount64() - start;
        DWORD slice = MT_QUIT_SLICE_MS;
        if (milliseconds != INFINITE) {
            slice = spent >= milliseconds          ? 0u
                    : milliseconds - spent < slice ? (DWORD)(milliseconds - spent)
                                                   : slice;
        }
        result = WaitForSingleObject(handle, slice);
        if (result != WAIT_TIMEOUT || !slice) {
            break;
        }
    }
    if (mt_teardown_gives != gave) {
        mt_quit_gives += mt_teardown_gives - gave;
        char line[256];
        const int n = snprintf(
                line, sizeof(line),
                "[X4LAN] NATIVE_GATE EXIT_NOTE what=pass_given tick=%llu gives=%llu waited_ms=%llu stride=%u "
                "result=%lu\r\n",
                (unsigned long long)stats.issued, (unsigned long long)(mt_teardown_gives - gave),
                (unsigned long long)(GetTickCount64() - start), mt_stride, (unsigned long)result);
        if (n > 0 && (size_t)n < sizeof(line)) {
            crash_note_write(line, n);
        }
    }
    return result;
}
