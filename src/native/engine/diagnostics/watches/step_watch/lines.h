/* Step watch, part: the crash note's lines. STEP_HANG with both stacks and the figures, STEP_HANG_THREADS and
 * STEP_HANG_THREAD for every sample, STEP_HANG_END, and TEARDOWN_SAMPLE after a world teardown. */

/* A + figure: the growth since the base, 0 when it went down. */
static uint64_t swatch_plus(uint64_t now, uint64_t base) {
    return now >= base ? now - base : 0;
}
/* Milliseconds between two performance counter readings, 0 when not after. */
static uint64_t swatch_ms(int64_t from, int64_t to) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart > 0 && to > from ? (uint64_t)((to - from) * 1000 / f.QuadPart) : 0;
}
/* A thread's entry in a look, NULL when it was not there. */
static const swatch_tinfo *swatch_tfind(const swatch_ttable *table, DWORD id) {
    for (unsigned i = 0; i < table->n; i++) {
        if (table->t[i].id == id) {
            return &table->t[i];
        }
    }
    return NULL;
}
/* key=+N: a count's growth since the base sample. */
static void swatch_plus_field(status_row *row, const char *key, uint64_t value) {
    status_key(row, key);
    status_append_text(row, "+");
    status_append_u64(row, value);
}
/* swatch_text's figures: memory, faults, I/O and CPU, each since the base sample where it is +N. */
static void swatch_text_figures(status_row *row, const swatch_figures *now, const swatch_figures *base) {
    const uint64_t mb = 1024 * 1024;
    const uint64_t kb = 1024;
    const uint64_t ticks_per_ms = 10000; /* the CPU times count 100 ns */
    status_u64(row, "ws_mb", now->ws / mb);
    status_u64(row, "peak_mb", now->peak_ws / mb);
    status_u64(row, "commit_mb", now->commit / mb);
    swatch_plus_field(row, "faults", swatch_plus(now->faults, base->faults));
    status_u64(row, "avail_mb", now->avail_phys / mb);
    status_u64(row, "load", now->load);
    swatch_plus_field(row, "io_read_kb", swatch_plus(now->io_read, base->io_read) / kb);
    swatch_plus_field(row, "io_write_kb", swatch_plus(now->io_write, base->io_write) / kb);
    swatch_plus_field(row, "io_other_kb", swatch_plus(now->io_other, base->io_other) / kb);
    swatch_plus_field(row, "io_ops", swatch_plus(now->io_reads, base->io_reads));
    status_append_text(row, "/+");
    status_append_u64(row, swatch_plus(now->io_writes, base->io_writes));
    swatch_plus_field(row, "cpu_ms", swatch_plus(now->kernel, base->kernel) / ticks_per_ms);
    status_append_text(row, "/+");
    status_append_u64(row, swatch_plus(now->user, base->user) / ticks_per_ms);
    swatch_plus_field(row, "main_cpu_ms", swatch_plus(now->main_cpu, base->main_cpu) / ticks_per_ms);
    swatch_plus_field(row, "frame_cpu_ms", swatch_plus(now->frame_cpu, base->frame_cpu) / ticks_per_ms);
    status_u64(row, "base_ms", swatch_ms(base->at, now->at));
}
/* The text of one STEP_HANG line (tests call it directly). */
static int swatch_text(uint64_t tick, uint64_t ms, unsigned sample, const swatch_figures *now,
                       const swatch_figures *base, char *out, size_t capacity) {
    char at[40];
    swatch_wall(at, sizeof(at));
    uint32_t flags = 0;
    const int teardown =
            image && read_local(X4P(MT_APP_FLAGS), &flags, sizeof(flags)) && (flags & MT_TEARDOWN);
    const unsigned held = (mt_traffic.held ? 1u : 0u) | (mt_region.held ? 2u : 0u);
    status_row row = status_begin(out, capacity);
    status_word(&row, "[X4LAN]");
    status_word(&row, "NATIVE_GATE");
    status_word(&row, "STEP_HANG");
    status_u64(&row, "tick", tick);
    status_u64(&row, "ms", ms);
    status_uint(&row, "sample", sample);
    status_text(&row, "at", at);
    status_text(&row, "where", swatch_name(InterlockedCompareExchange(&swatch_where, 0, 0)));
    status_int(&row, "loading", (int)InterlockedCompareExchange(&swatch_loading, 0, 0));
    status_int(&row, "teardown", teardown);
    status_uint(&row, "held", held);
    swatch_text_figures(&row, now, base);
    status_key(&row, "main");
    if (!status_has_room(&row, 16)) {
        return 0;
    }
    /* the main thread's stack in half the room left, the frame thread's in the rest */
    status_counted(&row, swatch_stack(&swatch_threads[0], status_at(&row), status_room(&row) / 2));
    status_key(&row, "frame");
    if (!status_has_room(&row, 8)) {
        return 0;
    }
    status_counted(&row, swatch_stack(&swatch_threads[1], status_at(&row), status_room(&row) - 4));
    status_append_text(&row, "\r\n");
    return status_length(&row);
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
