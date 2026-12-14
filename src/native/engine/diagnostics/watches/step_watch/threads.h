/* Step watch part, kept C: every thread of the process, from one system call into a buffer of the watch's own
 * (VirtualAlloc: no heap lock), taken only for stretches past the poll period; a thread's description and
 * start; X4's asset loaders. Included by diagnostics/watches/step_watch.h and (Rust build) its c_kept.h. */

static int swatch_threads_take(swatch_ttable *table) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    table->n = 0;
    table->hard_faults = 0;
    table->at = now.QuadPart;
    if (!swatch_system) {
        return 0;
    }
    for (unsigned tries = 0; tries < 4; tries++) {
        if (!swatch_sysbuf) {
            if (!swatch_sysbuf_size) {
                swatch_sysbuf_size = SWATCH_SYS_FIRST;
            }
            swatch_sysbuf = VirtualAlloc(NULL, swatch_sysbuf_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!swatch_sysbuf) {
                InterlockedIncrement64(&swatch_failed);
                return 0;
            }
        }
        ULONG need = 0;
        const LONG status = swatch_system(5, swatch_sysbuf, swatch_sysbuf_size, &need);
        if (status == (LONG)0xC0000004L) { /* STATUS_INFO_LENGTH_MISMATCH: room for more */
            VirtualFree(swatch_sysbuf, 0, MEM_RELEASE);
            swatch_sysbuf = NULL;
            const ULONG grow = (need > swatch_sysbuf_size ? need : swatch_sysbuf_size) * 2u;
            if (grow > SWATCH_SYS_MAX) {
                InterlockedIncrement64(&swatch_failed);
                return 0;
            }
            swatch_sysbuf_size = grow;
            continue;
        }
        if (status < 0) {
            InterlockedIncrement64(&swatch_failed);
            return 0;
        }
        const uint64_t pid = GetCurrentProcessId();
        for (size_t at = 0; at + 0x100 <= swatch_sysbuf_size;) {
            const unsigned char *p = swatch_sysbuf + at;
            uint32_t next = 0, count = 0, hard = 0;
            uint64_t id = 0;
            memcpy(&next, p, 4);
            memcpy(&count, p + 4, 4);
            memcpy(&hard, p + 0x10, 4);
            memcpy(&id, p + 0x50, 8);
            if (id == pid) {
                table->hard_faults = hard;
                for (uint32_t i = 0; i < count && table->n < SWATCH_THREADS; i++) {
                    const size_t entry = at + 0x100 + (size_t)i * 0x50;
                    if (entry + 0x50 > swatch_sysbuf_size) {
                        break;
                    }
                    const unsigned char *t = swatch_sysbuf + entry;
                    swatch_tinfo *o = &table->t[table->n++];
                    uint64_t tid = 0;
                    memcpy(&o->kernel, t, 8);
                    memcpy(&o->user, t + 8, 8);
                    memcpy(&tid, t + 0x30, 8);
                    o->id = (DWORD)tid;
                    memcpy(&o->switches, t + 0x40, 4);
                    memcpy(&o->state, t + 0x44, 4);
                    memcpy(&o->wait, t + 0x48, 4);
                }
                InterlockedIncrement64(&swatch_thread_takes);
                return 1;
            }
            if (!next) {
                break;
            }
            at += next;
        }
        return 0;
    }
    return 0;
}
/* A thread's description (ThreadNameInformation, 38, into the watch's own buffer) as one word; '-' none. */
static void swatch_thread_name(HANDLE h, char *out, size_t capacity) {
    static unsigned char buffer[600];
    ULONG got = 0;
    size_t n = 0;
    if (capacity < 2) {
        return;
    }
    out[0] = 0;
    if (h && swatch_query && swatch_query(h, 38, buffer, sizeof(buffer), &got) >= 0) {
        USHORT bytes = 0;
        const WCHAR *text = NULL;
        memcpy(&bytes, buffer, 2);
        memcpy(&text, buffer + 8, 8);
        const unsigned char *from = (const unsigned char *)text;
        if (text && from >= buffer && from + bytes <= buffer + sizeof(buffer)) {
            for (size_t i = 0; i < bytes / 2u && n + 1 < capacity && n < 40; i++) {
                WCHAR c = text[i];
                out[n++] = c > 32 && c < 127 && c != '=' ? (char)c : '_';
            }
        }
    }
    if (!n) {
        out[n++] = '-';
    }
    out[n] = 0;
}
/* Its start address (ThreadQuerySetWin32StartAddress, 9) as swatch_where_text names it. */
static void swatch_thread_start(HANDLE h, char *out, size_t capacity) {
    void *start = NULL;
    if (!h || !swatch_query || swatch_query(h, 9, &start, sizeof(start), NULL) < 0 || !start) {
        snprintf(out, capacity, "-");
        return;
    }
    swatch_where_text((uintptr_t)start, out, capacity);
}
/* X4's asset loader threads, by their description ('Asset...'), at each gate start. */
static void swatch_loaders_find(void) {
    swatch_loader_count = 0;
    if (!swatch_threads_take(&swatch_tnow)) {
        return;
    }
    for (unsigned i = 0; i < swatch_tnow.n && swatch_loader_count < SWATCH_LOADERS; i++) {
        HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, swatch_tnow.t[i].id);
        char name[48];
        if (!h) {
            continue;
        }
        swatch_thread_name(h, name, sizeof(name));
        CloseHandle(h);
        if (!strncmp(name, "Asset", 5)) {
            swatch_loader_ids[swatch_loader_count++] = swatch_tnow.t[i].id;
        }
    }
}
