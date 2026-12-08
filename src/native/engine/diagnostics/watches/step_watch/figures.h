/* Step watch, part: the process's memory, I/O and CPU, each watched thread's CPU, and the wall clock. */

/* A FILETIME as a count of 100 ns. */
static uint64_t swatch_100ns(FILETIME f) {
    return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime;
}
static uint64_t swatch_thread_cpu(const swatch_thread *t) {
    FILETIME c, e, k, u;
    return t->handle && GetThreadTimes(t->handle, &c, &e, &k, &u) ? swatch_100ns(k) + swatch_100ns(u) : 0;
}
static void swatch_take(swatch_figures *f) {
    memset(f, 0, sizeof(*f));
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    f->at = now.QuadPart;
    PROCESS_MEMORY_COUNTERS m;
    memset(&m, 0, sizeof(m));
    m.cb = sizeof(m);
    if (swatch_memory && swatch_memory(GetCurrentProcess(), &m, sizeof(m))) {
        f->ws = m.WorkingSetSize;
        f->peak_ws = m.PeakWorkingSetSize;
        f->commit = m.PagefileUsage;
        f->faults = m.PageFaultCount;
    }
    MEMORYSTATUSEX s;
    memset(&s, 0, sizeof(s));
    s.dwLength = sizeof(s);
    if (GlobalMemoryStatusEx(&s)) {
        f->avail_phys = s.ullAvailPhys;
        f->load = s.dwMemoryLoad;
    }
    IO_COUNTERS io;
    memset(&io, 0, sizeof(io));
    if (GetProcessIoCounters(GetCurrentProcess(), &io)) {
        f->io_read = io.ReadTransferCount;
        f->io_write = io.WriteTransferCount;
        f->io_other = io.OtherTransferCount;
        f->io_reads = io.ReadOperationCount;
        f->io_writes = io.WriteOperationCount;
    }
    FILETIME c, e, k, u;
    if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) {
        f->kernel = swatch_100ns(k);
        f->user = swatch_100ns(u);
    }
    f->main_cpu = swatch_thread_cpu(&swatch_threads[0]);
    f->frame_cpu = swatch_thread_cpu(&swatch_threads[1]);
}
/* A + figure: the growth since the base, 0 when it went down. */
static uint64_t swatch_plus(uint64_t now, uint64_t base) {
    return now >= base ? now - base : 0;
}
/* UTC as 2026-12-04T11:32:05.123Z. */
static void swatch_wall(char *out, size_t capacity) {
    FILETIME f;
    SYSTEMTIME s;
    GetSystemTimeAsFileTime(&f);
    if (!FileTimeToSystemTime(&f, &s)) {
        snprintf(out, capacity, "unknown");
        return;
    }
    snprintf(out, capacity, "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", s.wYear, s.wMonth, s.wDay, s.wHour,
             s.wMinute, s.wSecond, s.wMilliseconds);
}
static uint64_t swatch_ms(int64_t from, int64_t to) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart > 0 && to > from ? (uint64_t)((to - from) * 1000 / f.QuadPart) : 0;
}
