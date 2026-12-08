/* Step watch, part: the crash note's lines. STEP_HANG with both stacks and the figures, STEP_HANG_THREADS and
 * STEP_HANG_THREAD for every sample, STEP_HANG_END, and TEARDOWN_SAMPLE after a world teardown. */

/* The text of one STEP_HANG line (tests call it directly). */
static int swatch_text(uint64_t tick, uint64_t ms, unsigned sample, const swatch_figures *now,
                       const swatch_figures *base, char *out, size_t capacity) {
    char at[40];
    swatch_wall(at, sizeof(at));
    uint32_t flags = 0;
    const int teardown =
            image && read_local(X4P(MT_APP_FLAGS), &flags, sizeof(flags)) && (flags & MT_TEARDOWN);
    const unsigned held = (mt_traffic.held ? 1u : 0u) | (mt_region.held ? 2u : 0u);
    const uint64_t mb = 1024 * 1024;
    int n = snprintf(
            out, capacity,
            "[X4LAN] NATIVE_GATE STEP_HANG tick=%llu ms=%llu sample=%u at=%s where=%s loading=%d teardown=%d held=%u "
            "ws_mb=%llu peak_mb=%llu commit_mb=%llu faults=+%llu avail_mb=%llu load=%llu io_read_kb=+%llu io_write_kb=+%llu io_other_kb=+%llu "
            "io_ops=+%llu/+%llu cpu_ms=+%llu/+%llu main_cpu_ms=+%llu frame_cpu_ms=+%llu base_ms=%llu main=",
            (unsigned long long)tick, (unsigned long long)ms, sample, at,
            swatch_name(InterlockedCompareExchange(&swatch_where, 0, 0)),
            (int)InterlockedCompareExchange(&swatch_loading, 0, 0), teardown, held,
            (unsigned long long)(now->ws / mb), (unsigned long long)(now->peak_ws / mb),
            (unsigned long long)(now->commit / mb),
            (unsigned long long)swatch_plus(now->faults, base->faults),
            (unsigned long long)(now->avail_phys / mb), (unsigned long long)now->load,
            (unsigned long long)(swatch_plus(now->io_read, base->io_read) / 1024),
            (unsigned long long)(swatch_plus(now->io_write, base->io_write) / 1024),
            (unsigned long long)(swatch_plus(now->io_other, base->io_other) / 1024),
            (unsigned long long)swatch_plus(now->io_reads, base->io_reads),
            (unsigned long long)swatch_plus(now->io_writes, base->io_writes),
            (unsigned long long)(swatch_plus(now->kernel, base->kernel) / 10000),
            (unsigned long long)(swatch_plus(now->user, base->user) / 10000),
            (unsigned long long)(swatch_plus(now->main_cpu, base->main_cpu) / 10000),
            (unsigned long long)(swatch_plus(now->frame_cpu, base->frame_cpu) / 10000),
            (unsigned long long)swatch_ms(base->at, now->at));
    if (n < 0 || (size_t)n + 16 >= capacity) {
        return 0;
    }
    n += swatch_stack(&swatch_threads[0], out + n, (capacity - (size_t)n) / 2);
    n += snprintf(out + n, capacity - (size_t)n, " frame=");
    if ((size_t)n + 8 >= capacity) {
        return 0;
    }
    n += swatch_stack(&swatch_threads[1], out + n, capacity - (size_t)n - 4);
    out[n++] = '\r';
    out[n++] = '\n';
    out[n] = 0;
    return n;
}
/* One line into the crash note, counted. */
static void swatch_write(const char *text, int n) {
    if (n <= 0) {
        return;
    }
    crash_note_write(text, n);
    InterlockedIncrement64(&swatch_lines);
}
/* The STEP_HANG_THREADS line and a STEP_HANG_THREAD line per chosen thread for sample `sample`; then this
 * look is the next one's base. */
static char swatch_thread_line[4096];
static void swatch_threads_sample(uint64_t tick, unsigned sample) {
    if (!swatch_threads_take(&swatch_tnow)) {
        return;
    }
    static struct {
        DWORD id;
        uint64_t kernel, user;
        uint32_t switches, state, wait;
    } d[SWATCH_THREADS];
    const int based = swatch_tlast_set;
    unsigned n = 0;
    const uint64_t interval_ms = based ? swatch_ms(swatch_tlast.at, swatch_tnow.at) : 0;
    for (unsigned i = 0; i < swatch_tnow.n; i++) {
        const swatch_tinfo *t = &swatch_tnow.t[i], *b = based ? swatch_tfind(&swatch_tlast, t->id) : NULL;
        d[n].id = t->id;
        d[n].kernel = swatch_plus(t->kernel, b ? b->kernel : 0);
        d[n].user = swatch_plus(t->user, b ? b->user : 0);
        d[n].switches = t->switches - (b ? b->switches : 0);
        d[n].state = t->state;
        d[n].wait = t->wait;
        ++n;
    }
    if (!based) {
        for (unsigned i = 0; i < n; i++) {
            d[i].kernel = d[i].user = d[i].switches = 0; /* no base: no deltas, the loader only */
        }
    }
    /* The summary: the threads with the most CPU, all of them. */
    char cpu[SWATCH_CPU_LIST * 40];
    int used = 0;
    unsigned char listed[SWATCH_THREADS];
    memset(listed, 0, sizeof(listed));
    cpu[0] = 0;
    for (unsigned k = 0; k < SWATCH_CPU_LIST; k++) {
        unsigned best = n;
        for (unsigned i = 0; i < n; i++) {
            if (!listed[i] && d[i].kernel + d[i].user &&
                (best == n || d[i].kernel + d[i].user > d[best].kernel + d[best].user)) {
                best = i;
            }
        }
        if (best == n) {
            break;
        }
        listed[best] = 1;
        const int more = snprintf(cpu + used, sizeof(cpu) - (size_t)used, "%s%lu:%llu+%llu", used ? "," : "",
                                  (unsigned long)d[best].id, (unsigned long long)(d[best].kernel / 10000),
                                  (unsigned long long)(d[best].user / 10000));
        if (more < 0 || (size_t)more >= sizeof(cpu) - (size_t)used) {
            break;
        }
        used += more;
    }
    char loader[512];
    if (!sorder_hang_text(loader, sizeof(loader))) {
        snprintf(loader, sizeof(loader), "queues=-");
    }
    int len = snprintf(
            swatch_thread_line, sizeof(swatch_thread_line),
            "[X4LAN] NATIVE_GATE STEP_HANG_THREADS tick=%llu sample=%u interval_ms=%llu threads=%u hard_faults=+%llu cpu=%s %s\r\n",
            (unsigned long long)tick, sample, (unsigned long long)interval_ms, swatch_tnow.n,
            (unsigned long long)(based ? swatch_plus(swatch_tnow.hard_faults, swatch_tlast.hard_faults) : 0),
            used ? cpu : "-", loader);
    if (len > 0 && (size_t)len < sizeof(swatch_thread_line)) {
        crash_note_write(swatch_thread_line, len);
        InterlockedIncrement64(&swatch_thread_lines);
    }
    /* The chosen: most CPU, then much kernel time, then the loaders; never the main, UI or watch thread. */
    const char *why[SWATCH_TOP + SWATCH_EXTRA + SWATCH_LOADERS];
    unsigned pick[SWATCH_TOP + SWATCH_EXTRA + SWATCH_LOADERS], picked = 0;
    unsigned char chosen[SWATCH_THREADS];
    memset(chosen, 0, sizeof(chosen));
    const DWORD self = GetCurrentThreadId();
    for (unsigned i = 0; i < n; i++) {
        if (d[i].id == main_thread || d[i].id == ui_thread || d[i].id == self) {
            chosen[i] = 1;
        }
    }
    /* a look too soon after the base (a late poll): the loaders only */
    const int picks = interval_ms >= SWATCH_PERIOD_MS;
    for (unsigned k = 0; k < SWATCH_TOP && picks; k++) {
        unsigned best = n;
        for (unsigned i = 0; i < n; i++) {
            if (!chosen[i] && d[i].kernel + d[i].user &&
                (best == n || d[i].kernel + d[i].user > d[best].kernel + d[best].user)) {
                best = i;
            }
        }
        if (best == n) {
            break;
        }
        chosen[best] = 1;
        why[picked] = "cpu";
        pick[picked++] = best;
    }
    const uint64_t kernel_floor = interval_ms * 10000u * SWATCH_KERNEL_PCT / 100u;
    for (unsigned k = 0; k < SWATCH_EXTRA && picks && kernel_floor; k++) {
        unsigned best = n;
        for (unsigned i = 0; i < n; i++) {
            if (!chosen[i] && d[i].kernel >= kernel_floor && (best == n || d[i].kernel > d[best].kernel)) {
                best = i;
            }
        }
        if (best == n) {
            break;
        }
        chosen[best] = 1;
        why[picked] = "kernel";
        pick[picked++] = best;
    }
    for (unsigned l = 0; l < swatch_loader_count; l++) {
        for (unsigned i = 0; i < n; i++) {
            if (!chosen[i] && d[i].id == swatch_loader_ids[l]) {
                chosen[i] = 1;
                why[picked] = "loader";
                pick[picked++] = i;
            }
        }
    }
    for (unsigned k = 0; k < picked; k++) {
        const unsigned i = pick[k];
        swatch_thread t;
        memset(&t, 0, sizeof(t));
        char name[48], start[96];
        static char stack[2048];
        const int open = swatch_follow(&t, d[i].id);
        swatch_thread_name(open ? t.handle : NULL, name, sizeof(name));
        swatch_thread_start(open ? t.handle : NULL, start, sizeof(start));
        if (open) {
            swatch_stack(&t, stack, sizeof(stack));
        } else {
            snprintf(stack, sizeof(stack), "none");
        }
        if (t.handle) {
            CloseHandle(t.handle);
        }
        len = snprintf(
                swatch_thread_line, sizeof(swatch_thread_line),
                "[X4LAN] NATIVE_GATE STEP_HANG_THREAD tick=%llu sample=%u why=%s id=%lu name=%s start=%s kernel_ms=+%llu user_ms=+%llu "
                "switches=+%lu state=%lu wait=%lu stack=%s\r\n",
                (unsigned long long)tick, sample, why[k], (unsigned long)d[i].id, name, start,
                (unsigned long long)(d[i].kernel / 10000), (unsigned long long)(d[i].user / 10000),
                (unsigned long)d[i].switches, (unsigned long)d[i].state, (unsigned long)d[i].wait,
                stack[0] ? stack : "-");
        if (len > 0 && (size_t)len < sizeof(swatch_thread_line)) {
            crash_note_write(swatch_thread_line, len);
            InterlockedIncrement64(&swatch_thread_lines);
        }
    }
    memcpy(&swatch_tlast, &swatch_tnow, sizeof(swatch_tlast));
    swatch_tlast_set = 1;
}
static void swatch_close(const char *ended) {
    if (swatch_open_samples) {
        char at[40];
        swatch_wall(at, sizeof(at));
        const int n =
                snprintf(swatch_line, sizeof(swatch_line),
                         "[X4LAN] NATIVE_GATE STEP_HANG_END tick=%llu ms=%llu samples=%u at=%s ended=%s\r\n",
                         (unsigned long long)swatch_open_tick, (unsigned long long)swatch_open_ms,
                         swatch_open_samples, at, ended);
        if (n > 0 && (size_t)n < sizeof(swatch_line)) {
            swatch_write(swatch_line, n);
        }
    }
    swatch_open = 0;
    swatch_open_samples = 0;
    swatch_have_base = 0;
}
/* After a world teardown (X4's Exit to main menu; the crash note's teardown, seen by this poll as well): one
 * TEARDOWN_SAMPLE line per poll with the main and the UI thread's stacks, whether the gate still runs or not,
 * up to SWATCH_TEARDOWN_SAMPLES (20 s). The last lines say where the threads were when X4 ended. */
#define SWATCH_TEARDOWN_SAMPLES 80u
static unsigned swatch_teardown_samples;
static int64_t swatch_teardown_since;
static char swatch_teardown_stacks[2][1400];
static void swatch_teardown_poll(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!swatch_teardown_since) {
        if (!crash_note_teardown_seen()) {
            return;
        }
        swatch_teardown_since = now.QuadPart;
    }
    if (swatch_teardown_samples >= SWATCH_TEARDOWN_SAMPLES ||
        !InterlockedCompareExchange(&crash_note_armed, 0, 0)) {
        return;
    }
    swatch_follow(&swatch_threads[0], main_thread);
    swatch_follow(&swatch_threads[1], ui_thread);
    swatch_stack(&swatch_threads[0], swatch_teardown_stacks[0], sizeof(swatch_teardown_stacks[0]));
    swatch_stack(&swatch_threads[1], swatch_teardown_stacks[1], sizeof(swatch_teardown_stacks[1]));
    char at[40];
    swatch_wall(at, sizeof(at));
    const int n = snprintf(
            swatch_line, sizeof(swatch_line),
            "[X4LAN] NATIVE_GATE TEARDOWN_SAMPLE n=%u ms=%llu at=%s flag=%d active=%d main=%s frame=%s\r\n",
            swatch_teardown_samples + 1, (unsigned long long)swatch_ms(swatch_teardown_since, now.QuadPart),
            at, mt_world_going(), (int)InterlockedCompareExchange((volatile LONG *)&stats.active, 0, 0),
            swatch_teardown_stacks[0], swatch_teardown_stacks[1]);
    if (n > 0 && (size_t)n < sizeof(swatch_line)) {
        swatch_write(swatch_line, n);
    }
    ++swatch_teardown_samples;
}
