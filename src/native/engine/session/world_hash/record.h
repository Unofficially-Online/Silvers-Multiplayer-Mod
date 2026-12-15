/* World census part: the census record files and their writer thread. Included by session/world_hash.h only.
 */

/* Census record (native_gate_world_record = N files, on): after each published capture but the first, the
 * rows of the objects whose hashes changed go to <profile>/x4lan-census-<k>.txt, k the capture's number mod
 * N: a WORLD_RECORD_2 header, then one fixed-width row per object (saved key, type, flags, parent, the first
 * 8 bytes of each domain hash, hull, shield and shield change time). Compare with census_record_diff.py.
 * Read-only, on a writer thread; a failure is counted and logged, never a stop. */
static WCHAR world_record_prefix[MAX_PATH];
static unsigned world_record_keep, world_record_prefix_length;
static uint64_t world_record_writes, world_record_failures, world_record_last_rows, world_record_last_bytes,
        world_record_last_us, world_record_max_us;
static const char *world_record_stage = "off";
/* A full record: the next published capture writes every object into <prefix>f.txt instead of its slot. A
 * join sets it on the saver and the joiner, so both write their T+1 census whole. */
static volatile LONG world_record_full_next;
static uint64_t world_record_full_writes;
static void world_record_hex(char *out, uint64_t value, unsigned digits) {
    static const char h[] = "0123456789abcdef";
    for (unsigned i = 0; i < digits; i++) {
        out[i] = h[(value >> (4 * (digits - 1 - i))) & 15u];
    }
}
/* One object's row (WORLD_RECORD_ROW bytes, newline included). */
static void world_record_row(const world_hash_item *item, char *out) {
    static const char h[] = "0123456789abcdef";
    world_record_hex(out, item->saved, 16);
    out[16] = ' ';
    world_record_hex(out + 17, item->type, 8);
    out[25] = ' ';
    world_record_hex(out + 26, item->flags, 8);
    out[34] = ' ';
    world_record_hex(out + 35, item->parent, 16);
    char *p = out + 51;
    for (unsigned d = 0; d < WORLD_HASH_DOMAINS; d++) {
        *p++ = ' ';
        for (unsigned j = 0; j < 8u; j++) {
            *p++ = h[item->hash[d][j] >> 4];
            *p++ = h[item->hash[d][j] & 15u];
        }
    }
    const uint64_t raw[3] = {item->raw_hull, item->raw_shield, item->raw_shield_changed};
    for (unsigned k = 0; k < 3u; k++) {
        *p++ = ' ';
        if (item->raw & (k ? 2u : 1u)) {
            world_record_hex(p, raw[k], 16);
        } else {
            memset(p, '-', 16);
        }
        p += 16;
    }
    *p = '\n';
}
/* The record of the last published capture into buffer: its length, 0 when it does not fit (rows: the rows
 * written). */
static __attribute__((unused)) size_t
world_record_text(char *buffer, size_t capacity,
                  unsigned *rows) { /* the record as one text (tests; the writer makes the same bytes) */
    const unsigned total = world_hash_count + world_hash_created_count,
                   n = world_hash_changes < WORLD_RECORD_ROWS_MAX ? world_hash_changes
                                                                  : WORLD_RECORD_ROWS_MAX;
    int head = snprintf(buffer, capacity, "WORLD_RECORD_2 tick=%llu objects=%u changed=%u rows=%u state=%s\n",
                        (unsigned long long)world_hash_tick, total, world_hash_changes, n, world_hash_state);
    if (head <= 0 || (size_t)head + (size_t)n * WORLD_RECORD_ROW > capacity) {
        return 0;
    }
    for (unsigned i = 0; i < n; i++) {
        world_record_row(world_hash_item_at(world_hash_changed[i]),
                         buffer + head + (size_t)i * WORLD_RECORD_ROW);
    }
    *rows = n;
    return (size_t)head + (size_t)n * WORLD_RECORD_ROW;
}
/* gate.world_record(prefix, N): the files' path prefix (UTF-8; <prefix><k>.txt) and how many to keep. */
static int world_record_arm(const char *prefix, unsigned keep) {
    if (!prefix || !*prefix || keep < 1 || keep > WORLD_RECORD_KEEP_MAX) {
        return 0;
    }
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, prefix, -1, world_record_prefix, MAX_PATH - 8);
    if (n <= 1) {
        world_record_prefix[0] = 0;
        return 0;
    }
    world_record_prefix_length = (unsigned)n - 1;
    world_record_keep = keep;
    world_record_stage = "armed";
    return 1;
}
/* The rows and the file are made on a writer thread, so the publish tick only hands the record over. The
 * thread reads the published capture, which nothing changes before the next capture opens;
 * world_capture_open, the next record, its status and the gate's stop first wait for an unfinished record
 * (world_record_join). The job's type is in types.h. */
/* A full record's k file: one row per object with a movement class, "saved type ctl" (ctl: the controller's
 * vtable RVA, 0 none), for the controllers the census cannot name. */
static int world_record_kinds(const WCHAR *path, unsigned total) {
    unsigned n = 0;
    for (unsigned i = 0; i < total; i++) {
        n += (world_hash_item_at(i)->flags & 4u) != 0;
    }
    char *buffer = malloc((size_t)n * 35u + 1u);
    if (!buffer) {
        return 0;
    }
    size_t at = 0;
    for (unsigned i = 0; i < total; i++) {
        const world_hash_item *item = world_hash_item_at(i);
        if (!(item->flags & 4u)) {
            continue;
        }
        world_record_hex(buffer + at, item->saved, 16);
        buffer[at + 16] = ' ';
        world_record_hex(buffer + at + 17, item->type, 8);
        buffer[at + 25] = ' ';
        world_record_hex(buffer + at + 26, item->ctl, 8);
        buffer[at + 34] = '\n';
        at += 35;
    }
    int ok = 0;
    HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD done = 0;
        ok = WriteFile(file, buffer, (DWORD)at, &done, NULL) && done == (DWORD)at;
        CloseHandle(file);
    }
    free(buffer);
    return ok;
}
static world_record_job_t world_record_job;
static HANDLE world_record_thread;
static DWORD WINAPI world_record_worker(LPVOID unused) {
    (void)unused;
    world_record_job_t *j = &world_record_job;
    for (unsigned i = 0; i < j->rows; i++) {
        world_record_row(world_hash_item_at(j->full ? i : world_hash_changed[i]),
                         j->buffer + j->head + (size_t)i * WORLD_RECORD_ROW);
    }
    int ok = 0;
    HANDLE file = CreateFileW(j->path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD done = 0;
        ok = WriteFile(file, j->buffer, (DWORD)j->length, &done, NULL) && done == (DWORD)j->length;
        CloseHandle(file);
    }
    if (ok && j->full) {
        ok = world_record_kinds(j->kpath, j->rows);
    }
    InterlockedExchange(&j->ok, ok);
    return 0;
}
/* The record handed over before is done: its file's result into the counters, its buffer freed.
 * wait=0: only if it is done. */
static void world_record_settle(int wait) {
    HANDLE t = world_record_thread;
    if (!t || WaitForSingleObject(t, wait ? INFINITE : 0) != WAIT_OBJECT_0) {
        return;
    }
    CloseHandle(t);
    world_record_thread = NULL;
    if (InterlockedCompareExchange(&world_record_job.ok, 0, 0)) {
        world_record_stage = "written";
    } else {
        ++world_record_failures;
        world_record_stage = "file";
    }
    free(world_record_job.buffer);
    world_record_job.buffer = NULL;
}
static void world_record_join(void) {
    world_record_settle(1);
}
/* After the capture published at tick (not the first: its rows are every object): the file of this capture's
 * slot. */
static int world_record_write(uint64_t tick) {
    if (!world_record_keep || !world_record_prefix[0]) {
        world_record_stage = "not_armed";
        return 0;
    }
    const int full = InterlockedCompareExchange(&world_record_full_next, 0, 0) != 0;
    if (!world_hash_scans || world_hash_failures || world_capture_is_open || world_hash_tick != tick ||
        (world_hash_scans < 2 && !full)) {
        world_record_stage = "no_capture";
        return 0;
    }
    world_record_join();
    if (full) {
        InterlockedExchange(&world_record_full_next, 0);
    }
    LARGE_INTEGER start, stop, frequency;
    QueryPerformanceCounter(&start);
    const unsigned total = world_hash_count + world_hash_created_count,
                   n = full                                         ? total
                       : world_hash_changes < WORLD_RECORD_ROWS_MAX ? world_hash_changes
                                                                    : WORLD_RECORD_ROWS_MAX;
    const size_t capacity = 1024 + (size_t)n * WORLD_RECORD_ROW;
    world_record_job_t *j = &world_record_job;
    char *buffer = malloc(capacity);
    const int head = buffer ? snprintf(buffer, 1024,
                                       "WORLD_RECORD_2 tick=%llu objects=%u changed=%u rows=%u state=%s\n",
                                       (unsigned long long)world_hash_tick, total, world_hash_changes, n,
                                       world_hash_state)
                            : 0;
    if (!buffer || head <= 0 || head >= 1024) {
        free(buffer);
        world_record_stage = "memory";
        ++world_record_failures;
        return 0;
    }
    const unsigned slot = (unsigned)((world_hash_scans - 2) % world_record_keep);
    unsigned at = world_record_prefix_length;
    memcpy(j->path, world_record_prefix,
           sizeof(WCHAR) * at); /* arm keeps 8 characters free: two digits and ".txt" */
    if (full) {
        j->path[at++] = L'f';
    } else {
        if (slot >= 10) {
            j->path[at++] = L'1';
        }
        j->path[at++] = (WCHAR)(L'0' + slot % 10);
    }
    j->path[at++] = L'.';
    j->path[at++] = L't';
    j->path[at++] = L'x';
    j->path[at++] = L't';
    j->path[at] = 0;
    if (full) {
        memcpy(j->kpath, j->path, sizeof(j->path));
        j->kpath[at - 5] = L'k';
    } /* <prefix>k.txt beside <prefix>f.txt */
    j->buffer = buffer;
    j->head = (size_t)head;
    j->rows = n;
    j->full = full;
    j->length = (size_t)head + (size_t)n * WORLD_RECORD_ROW;
    j->ok = 0;
    if (full) {
        ++world_record_full_writes;
    }
    world_record_thread = CreateThread(NULL, 0, world_record_worker, NULL, 0, NULL);
    if (!world_record_thread) {
        world_record_worker(NULL);
        world_record_thread = NULL;
    } /* no thread: here, as before */
    ++world_record_writes;
    world_record_last_rows = n;
    world_record_last_bytes = j->length;
    world_record_stage = "queued";
    if (!world_record_thread) {
        if (j->ok) {
            world_record_stage = "written";
        } else {
            --world_record_writes;
            ++world_record_failures;
            world_record_stage = "file";
        }
        free(j->buffer);
        j->buffer = NULL;
    }
    QueryPerformanceCounter(&stop);
    QueryPerformanceFrequency(&frequency);
    world_record_last_us =
            frequency.QuadPart ? (uint64_t)((stop.QuadPart - start.QuadPart) * 1000000 / frequency.QuadPart)
                               : 0;
    if (world_record_last_us > world_record_max_us) {
        world_record_max_us = world_record_last_us;
    }
    return world_record_thread || world_record_stage[0] == 'w';
}
/* An early split can still identify load-only differences while the first census is published. */
static __attribute__((unused)) int world_record_first_whole(void) {
    if (world_hash_scans != 1 || world_capture_is_open) {
        world_record_stage = "not_first";
        return 0;
    }
    InterlockedExchange(&world_record_full_next, 1);
    const int ok = world_record_write(world_hash_tick);
    if (!ok) {
        InterlockedExchange(&world_record_full_next, 0);
    }
    return ok;
}
static int world_record_status(char *out, size_t capacity) {
    world_record_settle(0);
    return snprintf(
            out, capacity,
            "keep=%u writes=%llu failures=%llu rows=%llu bytes=%llu us=%llu max_us=%llu stage=%s full=%llu:%ld",
            world_record_keep, (unsigned long long)world_record_writes,
            (unsigned long long)world_record_failures, (unsigned long long)world_record_last_rows,
            (unsigned long long)world_record_last_bytes, (unsigned long long)world_record_last_us,
            (unsigned long long)world_record_max_us, world_record_stage,
            (unsigned long long)world_record_full_writes,
            (long)InterlockedCompareExchange(&world_record_full_next, 0, 0));
}
