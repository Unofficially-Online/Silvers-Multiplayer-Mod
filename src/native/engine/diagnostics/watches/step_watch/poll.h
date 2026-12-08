/* Step watch, part: the poll and the busy notice, the watch's thread, arming and the status. */

/* One poll of the watch thread. */
static void swatch_poll(void) {
    InterlockedIncrement64(&swatch_polls);
    swatch_teardown_poll();
    const int active = InterlockedCompareExchange((volatile LONG *)&stats.active, 0, 0) && stats.issued &&
                       !(boot_mode && boot_phase < 3);
    /* a gate start: the loaded game's modules, its loaders */
    if (active && !swatch_was_active) {
        swatch_modules_take();
        swatch_loaders_find();
    }
    swatch_was_active = active;
    const int64_t since = InterlockedCompareExchange64(&swatch_since, 0, 0);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const uint64_t age = since ? swatch_ms(since, now.QuadPart) : 0;
    if (swatch_open) {
        if (!active) {
            swatch_close("stopped");
        } else if (since != swatch_open_since) {
            swatch_close(since ? swatch_name(InterlockedCompareExchange(&swatch_where, 0, 0)) : "wait");
        } else {
            swatch_open_ms = age;
        }
    }
    if (!active) {
        swatch_have_base = 0;
        return;
    }
    /* alive though busy: the relay holds the slot while these come */
    if (since && age >= SWATCH_BUSY_AFTER_MS && age < SWATCH_BUSY_MAX_MS &&
        (!swatch_busy_at || swatch_ms(swatch_busy_at, now.QuadPart) >= SWATCH_BUSY_EVERY_MS)) {
        swatch_busy_at = now.QuadPart;
        if (leave_busy_tell(stats.issued, age)) {
            InterlockedIncrement64(&swatch_busy_sent);
        }
    }
    swatch_follow(&swatch_threads[0], main_thread);
    swatch_follow(&swatch_threads[1], ui_thread);
    if (!swatch_open) {
        /* The base of the + figures: the last poll that saw the gate's own code or a young stretch. */
        if (!since || age < SWATCH_PERIOD_MS || !swatch_have_base) {
            swatch_take(&swatch_base);
            swatch_have_base = 1;
        }
        /* every thread at the stretch's first poll past the period */
        if (since && age >= SWATCH_PERIOD_MS && since != swatch_tbase_since) {
            swatch_tbase_since = since;
            swatch_tlast_set = swatch_threads_take(&swatch_tlast);
            sorder_hang_base();
        }
        if (!since || age < swatch_threshold_ms) {
            return;
        }
        swatch_open = 1;
        swatch_open_since = since;
        swatch_open_tick = stats.issued;
        swatch_open_ms = age;
        swatch_open_samples = 0;
        swatch_open_next = 1;
        InterlockedIncrement64(&swatch_hangs);
        if ((uint64_t)InterlockedCompareExchange64(&swatch_hangs, 0, 0) <= SWATCH_HANGS) {
            InterlockedIncrement64(&swatch_logged);
        } else {
            swatch_open_next = 0; /* counted only */
        }
    }
    if ((int64_t)age > InterlockedCompareExchange64(&swatch_longest_ms, 0, 0)) {
        InterlockedExchange64(&swatch_longest_ms, (LONG64)age);
    }
    if (!swatch_open_next || swatch_open_samples >= SWATCH_SAMPLES ||
        age < (uint64_t)swatch_threshold_ms * swatch_open_next) {
        return;
    }
    swatch_figures figures;
    swatch_take(&figures);
    const int n = swatch_text(swatch_open_tick, age, swatch_open_samples + 1, &figures, &swatch_base,
                              swatch_line, sizeof(swatch_line));
    swatch_write(swatch_line, n);
    if (n > 0) {
        swatch_threads_sample(swatch_open_tick, swatch_open_samples + 1);
    }
    ++swatch_open_samples;
    swatch_open_next *= 2;
}
/* The watch's thread: a poll every SWATCH_PERIOD_MS until the stop event. */
static DWORD WINAPI swatch_main(LPVOID unused) {
    (void)unused;
    swatch_modules_take();
    while (WaitForSingleObject(swatch_stop_event, SWATCH_PERIOD_MS) == WAIT_TIMEOUT) {
        swatch_poll();
    }
    return 0;
}
/* gate.step_watch(ms): process-wide, binds to no thread (armed by the probe at load, like the crash note).
 * Again with another threshold (a reloaded UI): the new threshold. Tests take thresholds from
 * SWATCH_PERIOD_MS. */
static int swatch_arm(unsigned threshold_ms) {
    if (threshold_ms < SWATCH_PERIOD_MS || threshold_ms > 600000u) {
        return 0;
    }
    swatch_threshold_ms = threshold_ms;
    if (swatch_armed) {
        return 1;
    }
    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    swatch_memory = (swatch_memory_fn)(void *)GetProcAddress(kernel, "K32GetProcessMemoryInfo");
    swatch_query = (swatch_query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                           "NtQueryInformationThread");
    swatch_system = (swatch_system_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                             "NtQuerySystemInformation");
    swatch_stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    swatch_handle = swatch_stop_event ? CreateThread(NULL, 0, swatch_main, NULL, 0, NULL) : NULL;
    if (!swatch_handle) {
        if (swatch_stop_event) {
            CloseHandle(swatch_stop_event);
        }
        swatch_stop_event = NULL;
        swatch_stage = "thread";
        return 0;
    }
    SetThreadPriority(swatch_handle, THREAD_PRIORITY_ABOVE_NORMAL);
    swatch_armed = 1;
    swatch_stage = "watching";
    return 1;
}
/* Tests only: the thread ends after its current poll. */
static __attribute__((unused)) void swatch_stop(void) {
    if (!swatch_handle) {
        return;
    }
    SetEvent(swatch_stop_event);
    if (WaitForSingleObject(swatch_handle, 5000) == WAIT_OBJECT_0) {
        CloseHandle(swatch_handle);
        CloseHandle(swatch_stop_event);
        swatch_handle = swatch_stop_event = NULL;
        swatch_armed = 0;
        swatch_stage = "stopped";
    } else {
        swatch_stage = "stop_timeout";
    }
    for (unsigned i = 0; i < 2; i++) {
        if (swatch_threads[i].handle) {
            CloseHandle(swatch_threads[i].handle);
        }
        memset(&swatch_threads[i], 0, sizeof(swatch_threads[i]));
    }
}
static int swatch_status(char *out, size_t capacity) {
    const int n = snprintf(
            out, capacity,
            "armed=%d threshold_ms=%u hangs=%lld logged=%lld lines=%lld longest_ms=%lld open=%d samples=%lld "
            "failed=%lld faults=%lld modules=%u polls=%lld stage=%s thread_lines=%lld thread_takes=%lld loaders=%u busy_sent=%lld",
            swatch_armed, swatch_threshold_ms, (long long)swatch_hangs, (long long)swatch_logged,
            (long long)swatch_lines, (long long)swatch_longest_ms, swatch_open, (long long)swatch_samples,
            (long long)swatch_failed, (long long)swatch_faults, swatch_module_count, (long long)swatch_polls,
            swatch_stage, (long long)swatch_thread_lines, (long long)swatch_thread_takes, swatch_loader_count,
            (long long)swatch_busy_sent);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
