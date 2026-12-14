/* Render midstep, part: the main thread side, with the flip, the draw and X4's frame wait. */

/* ---- Main thread side ---- */

/* FrameTick's part 3 for the midstep's lists, with the MoveWorker parked. */
static void rmid_flip(void) {
    const int64_t t0 = rf_qpc();
    unsigned char *frame = rmid_frame_object();
    if (frame) {
        *(uint32_t *)(frame + RMID_FRAME_FLAG) = 0;
    }
    if (rmid_gfx_ok(frame)) {
        rmid_fn.flush();
        int32_t index = *(volatile int32_t *)(X4P(RMID_LIST_INDEX));
        rmid_fn.reset(X4P(RMID_LISTS) + (int64_t)index * RMID_LISTS_STRIDE);
        *(volatile int32_t *)(X4P(RMID_LIST_INDEX)) = index ^ 1;
        rmid_draw_pending = 1;
        ++rmid_flips;
    } else { /* X4 would not draw now: the midstep's lists go (the MoveWorker is parked) */
        int32_t index = *(volatile int32_t *)(X4P(RMID_LIST_INDEX));
        rmid_fn.reset(X4P(RMID_LISTS) + (int64_t)(index ^ 1) * RMID_LISTS_STRIDE);
        ++rmid_cancels;
    }
    unsigned char *video = NULL;
    if (read_local(X4P(RMID_VIDEO), &video, 8) && video) {
        rmid_fn.destroy(*(void **)(video + RMID_VIDEO_QUEUE));
    }
    rmid_flip_us = rf_us(rf_qpc() - t0);
    rmid_flip_sum_us += rmid_flip_us;
}
/* FrameTick's part 6 for the midstep's lists, beside the step. */
static void rmid_draw(void) {
    rmid_draw_pending = 0;
    rmid_deferred = 0;
    unsigned char *frame = rmid_frame_object();
    if (!frame || !rmid_gfx_ok(frame)) {
        ++rmid_cancels;
        return;
    }
    const int64_t t0 = rf_qpc();
    if (t0 > rmid_due) {
        uint64_t late = rf_us(t0 - rmid_due);
        ++rmid_draw_late;
        if (late > rmid_draw_late_us_max) {
            rmid_draw_late_us_max = late;
        }
    }
    if (rf_fps) {
        rf_last_start = t0; /* the planner: the next frame no earlier than one interval after this one */
    }
    rmid_frame_token();
    rmid_fn.begin();
    unsigned char drawn = rmid_fn.draw(frame, 1);
    rmid_fn.present(frame, drawn, 0);
    dclk_main_restore();
    ++*(uint32_t *)(frame + RMID_FRAME_COUNT); /* X4's own frame count (its fps figure) */
    rmid_present_mark(RMID_PRESENT_MID);
    ++rmid_draws;
    rmid_draw_us = rf_us(rf_qpc() - t0);
    rmid_draw_sum_us += rmid_draw_us;
}
/* A picture left by rmid_wait when its step ended first (main thread: the gate's waits, force 0; a FrameTick,
 * 1). */
static void rmid_draw_due(int force) {
    if (!rmid_deferred || GetCurrentThreadId() != main_thread) {
        return;
    }
    const int early = rf_qpc() < rmid_due;
    if (early && !force) {
        return;
    }
    if (early) {
        ++rmid_deferred_forced;
    }
    rmid_draw();
    ++rmid_deferred_draws;
    InterlockedCompareExchange(&rmid_state, RMID_IDLE, RMID_DRAWING);
}
/* The draw's due time on a high-resolution waitable timer (a millisecond wait wakes up to 2 ms late), else 0.
 */
static HANDLE rmid_timer_at(int64_t at) {
    if (!rmid_timer) {
        return NULL;
    }
    int64_t left = at - rf_qpc();
    if (left < 0) {
        left = 0;
    }
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)((left * 10000000 + rf_freq() - 1) / rf_freq());
    if (!due.QuadPart) {
        due.QuadPart = -1; /* rounded up: never before due */
    }
    return SetWaitableTimer(rmid_timer, &due, 0, NULL, NULL, FALSE) ? rmid_timer : NULL;
}
static DWORD rmid_ms_until(int64_t at, DWORD cap) {
    int64_t left = at - rf_qpc();
    if (left <= 0) {
        return 0;
    }
    uint64_t ms = (rf_us(left) + 999) / 1000;
    return ms < cap ? (DWORD)ms : cap;
}
/* The main loop's wait: X4's wait on g_semSimDone with the midstep's lists as a second event. The state is
 * the truth; the ready event only wakes this thread (a wake with nothing to do waits again). */
static DWORD WINAPI rmid_wait(HANDLE handle, DWORD ms) {
    HANDLE done = *(HANDLE *)(X4P(RMID_SEM_DONE));
    if (GetCurrentThreadId() == main_thread) {
        mt_teardown_watch(); /* a world teardown inside a frame with held passes (mass_traffic.h) */
        rc_teardown_watch(); /* and the region camera's stand-ins off before X4 frees the world */
        leave_watch(); /* and the gate's next frame stops it (session/leave.h) */
    }
    if (handle != done || GetCurrentThreadId() != main_thread || !rmid_ready_event) {
        ++rmid_wait_foreign;
        return WaitForSingleObject(handle, ms);
    }
    ++rmid_waits;
    const ULONGLONG entered = GetTickCount64();
    InterlockedCompareExchange(&rmid_state, RMID_PARKED, RMID_IDLE);
    for (;;) {
        LONG state = InterlockedCompareExchange(&rmid_state, 0, 0);
        if (state == RMID_RENDER) { /* the MoveWorker is drawing: its lists come next (g_semSimDone cannot) */
            if (WaitForSingleObject(rmid_ready_event, RMID_FLIP_MS) != WAIT_OBJECT_0 &&
                InterlockedCompareExchange(&rmid_state, 0, 0) == RMID_RENDER) {
                rmid_fail("ready_timeout");
                return WAIT_TIMEOUT; /* the MoveWorker's flip wait ends in stop 241 */
            }
            continue;
        }
        if (state == RMID_READY) {
            ++rmid_wait_ready;
            rmid_flip();
            InterlockedExchange(&rmid_state, rmid_draw_pending ? RMID_DRAWING : RMID_IDLE);
            SetEvent(rmid_flipped_event);
            continue;
        }
        if (state == RMID_DRAWING) {
            DWORD wait = rmid_ms_until(rmid_due, ms);
            HANDLE timer = wait && wait < ms ? rmid_timer_at(rmid_due) : NULL,
                   with_timer[2] = {handle, timer};
            DWORD got = !wait   ? WAIT_TIMEOUT
                        : timer ? WaitForMultipleObjects(2, with_timer, FALSE, wait + 1)
                                : WaitForSingleObject(handle, wait);
            if (got == WAIT_OBJECT_0 + 1) {
                got = WAIT_TIMEOUT; /* the timer: due */
            }
            if (got ==
                WAIT_OBJECT_0) { /* the step ended first: the gate's waits draw the picture at its due time */
                if (rf_qpc() >= rmid_due) {
                    rmid_draw();
                    InterlockedExchange(&rmid_state, RMID_IDLE);
                } else {
                    rmid_deferred = 1; /* the state stays DRAWING until then */
                }
                ++rmid_early_done;
                ++rmid_wait_done;
                return WAIT_OBJECT_0;
            }
            if (got != WAIT_TIMEOUT) {
                rmid_draw_pending = 0;
                InterlockedExchange(&rmid_state, RMID_IDLE);
                return got;
            }
            if (rf_qpc() < rmid_due) {
                ++rmid_wait_timeout;
                return WAIT_TIMEOUT;
            } /* pump the messages, come back */
            rmid_draw();
            InterlockedExchange(&rmid_state, RMID_IDLE);
            return WAIT_TIMEOUT;
        }
        /* PARKED (IDLE once the module stopped): X4's wait, the lists as a second event. */
        if (state == RMID_IDLE) {
            if (!InterlockedCompareExchange(&rmid_active, 0, 0)) {
                return WaitForSingleObject(handle, ms);
            }
            InterlockedCompareExchange(&rmid_state, RMID_PARKED, RMID_IDLE);
            continue;
        }
        ULONGLONG spent = GetTickCount64() - entered;
        DWORD wait = ms == INFINITE ? INFINITE : spent >= ms ? 0 : ms - (DWORD)spent;
        HANDLE both[2] = {handle, rmid_ready_event};
        DWORD got = WaitForMultipleObjects(2, both, FALSE, wait);
        if (got == WAIT_OBJECT_0) {
            if (InterlockedCompareExchange(&rmid_state, RMID_IDLE, RMID_PARKED) != RMID_PARKED) {
                rmid_fail("done_while_drawing");
            }
            ++rmid_wait_done;
            return WAIT_OBJECT_0;
        }
        if (got == WAIT_OBJECT_0 + 1) {
            continue; /* look at the state */
        }
        if (got == WAIT_TIMEOUT) {
            if (InterlockedCompareExchange(&rmid_state, RMID_IDLE, RMID_PARKED) == RMID_PARKED) {
                ++rmid_wait_timeout;
                return WAIT_TIMEOUT;
            }
            continue; /* taken by the MoveWorker meanwhile: its lists come next */
        }
        InterlockedCompareExchange(&rmid_state, RMID_IDLE, RMID_PARKED);
        return got; /* WAIT_FAILED or abandoned: as X4's own wait would */
    }
}
