/* Sample profile, part: arming, which starts the sampler thread, and the stop. */

/* On the thread to sample (the UI thread), gate active. x4_base is the image; the test gives its own. */
static int sprof_arm_on(unsigned period, const unsigned char *x4_base) {
    if (sprof_armed) {
        return sprof_period_ms == period;
    }
    if (period < 1 || period > 50 || !stats.active || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!sprof_tables(x4_base)) {
        sprof_stage = "tables";
        return 0;
    }
    for (unsigned k = 0; k < SPROF_MARKS; k++) {
        sprof_marks[k].count = sprof_marks[k].step = 0;
    }
    memset(sprof_inner, 0, sizeof(sprof_inner));
    sprof_top_count = 0;
    memset(sprof_gate, 0, sizeof(sprof_gate));
    sprof_gate_top_count = 0;
    memset(sprof_gate_caller, 0, sizeof(sprof_gate_caller));
    sprof_gate_caller_top_count = 0;
    sprof_leaf_count = 0;
    sprof_samples = sprof_step = sprof_walked = sprof_leaf_x4 = sprof_leaf_gate = sprof_leaf_other =
            sprof_leaf_unknown = 0;
    sprof_truncated = sprof_unwalked = sprof_faults = sprof_failed = sprof_dropped = sprof_frames =
            sprof_pause_us = sprof_pause_max_us = 0;
    sprof_teb = (unsigned char *)NtCurrentTeb();
    sprof_target_id = GetCurrentThreadId();
    sprof_retargets = 0;
    sprof_query = (sprof_query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                         "NtQueryInformationThread");
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &sprof_target,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0)) {
        sprof_stage = "handle";
        return 0;
    }
    sprof_stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    sprof_period_ms = period;
    sprof_thread = sprof_stop_event ? CreateThread(NULL, 0, sprof_main, NULL, 0, NULL) : NULL;
    if (!sprof_thread) {
        if (sprof_stop_event) {
            CloseHandle(sprof_stop_event);
        }
        CloseHandle(sprof_target);
        sprof_stop_event = sprof_target = NULL;
        sprof_stage = "thread";
        return 0;
    }
    SetThreadPriority(sprof_thread, THREAD_PRIORITY_HIGHEST);
    sprof_armed = 1;
    sprof_stage = "sampling";
    return 1;
}
static int sprof_arm(unsigned period) {
    return sprof_arm_on(period, image);
}
/* Gate stop: the sampler ends after its current sample (the target is never left suspended). */
static void sprof_restore(void) {
    if (!sprof_thread) {
        return;
    }
    SetEvent(sprof_stop_event);
    if (WaitForSingleObject(sprof_thread, 5000) == WAIT_OBJECT_0) {
        CloseHandle(sprof_thread);
        CloseHandle(sprof_stop_event);
        CloseHandle(sprof_target);
        sprof_thread = sprof_stop_event = sprof_target = NULL;
        sprof_target_id = 0;
        sprof_stage = "stopped";
    } else {
        sprof_stage = "stop_timeout";
    }
}
