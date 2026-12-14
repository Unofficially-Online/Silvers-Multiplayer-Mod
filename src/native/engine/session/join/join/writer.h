/* Join part: the package's build, write and hash on a worker thread, the raw save's gzip and delete.
 * Included by session/join/join.h only. */

/* ---- The package's writer thread ---- */

/* The package's build, write and SHA-256 off the frame (JOIN_WRITING). The build reads only the captured
 * tables; the worker owns them and the buffer and frees both; the step boundary takes its result
 * (join_writer_poll). */
typedef struct {
    WCHAR path[MAX_PATH], raw[MAX_PATH], gz[MAX_PATH];
    unsigned char *data;
    size_t size;
    unsigned char sha[32];
    volatile LONG done;
    join_tables t;
    int has_tables, has_raw;
    unsigned char portable[16], save_sha[32];
    uint64_t save_bytes;
} join_write_job;
static join_write_job join_writer;
/* Where the saver's stop goes (status cap_ms=): the engine save, the side tables, the identities, the gone
 * rows, the fixture, the world side table, the hand-off to the worker. write_ms= the worker's gzip, build,
 * write and hash (gzip_ms= of it the gzip). */
static uint64_t join_cap_phase_us[7];
#ifndef X4MP_RUST_JOIN /* the writer thread, the raw save's gzip and delete; Rust: src/native/rust/engine */
static HANDLE join_writer_thread;
static uint64_t join_write_us; /* the worker's write and hash, for the status line */
static uint64_t join_gzip_us; /* of it, the save's compression (gzip_ms=) */
/* The raw join save (.xml) gzipped to .xml.gz, the file the joiner fetches, and the raw file removed: the
 * SHA-256 and size of the .xml.gz. Half the processors, 2 to 8 threads (session/join/deflate.h). */
/* The raw save's delete, off the SAVED record's path: a virus scanner can hold a large file's delete for a
 * minute, long enough for the relay to refuse the join. A thread of its own deletes it at the lowest
 * priority; a delete not finished when X4 closes leaves the file in mpjoin\, which the game's save list does
 * not show. */
static volatile LONG join_raw_deletes, join_raw_deletes_done;
static DWORD WINAPI join_raw_delete_main(void *arg) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    if (DeleteFileW((const WCHAR *)arg)) {
        InterlockedIncrement(&join_raw_deletes_done);
    }
    free(arg);
    return 0;
}
static void join_raw_delete_later(const WCHAR *raw) {
    const size_t n = (wcslen(raw) + 1u) * sizeof(WCHAR);
    WCHAR *copy = malloc(n);
    if (!copy) {
        return; /* the file stays: no failure */
    }
    memcpy(copy, raw, n);
    InterlockedIncrement(&join_raw_deletes);
    HANDLE h = CreateThread(NULL, 0, join_raw_delete_main, copy, 0, NULL);
    if (h) {
        CloseHandle(h);
    } else {
        free(copy);
    }
}
static int join_save_gzip(const WCHAR *raw, const WCHAR *gz, unsigned char sha[32], uint64_t *bytes) {
    unsigned char *data = NULL;
    size_t size = 0;
    gzd_out z;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    unsigned threads = si.dwNumberOfProcessors / 2u;
    if (threads < 2u) {
        threads = 2u;
    }
    if (threads > 8u) {
        threads = 8u;
    }
    if (!join_file_read(raw, &data, &size)) {
        return 0;
    }
    const int packed = gzd_gzip(data, size, threads, &z);
    free(data);
    if (!packed) {
        free(z.data);
        return 0;
    }
    lockstep_sha256(z.data, z.size, sha);
    *bytes = z.size;
    const int ok = join_file_write(gz, z.data, z.size);
    free(z.data);
    if (ok) {
        join_raw_delete_later(raw); /* the join needs only the .xml.gz; a raw file that stays is no failure */
    }
    return ok;
}
static DWORD WINAPI join_write_main(void *arg) {
    join_write_job *j = arg;
    LARGE_INTEGER a, b, f;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a);
    int ok = 1;
    if (j->has_raw) { /* the save first: the package's header holds its SHA-256 */
        ok = join_save_gzip(j->raw, j->gz, j->save_sha, &j->save_bytes);
        if (ok && j->has_tables) {
            memcpy(j->t.save_sha, j->save_sha, 32);
            j->t.save_bytes = j->save_bytes;
        }
        QueryPerformanceCounter(&b);
        join_gzip_us = f.QuadPart ? (uint64_t)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart) : 0;
    }
    if (ok && j->has_tables) {
        join_buf out = {0};
        ok = join_package_build(&j->t, &out); /* computes the portable key into t.gate.portable */
        memcpy(j->portable, j->t.gate.portable, 16);
        join_tables_free(&j->t);
        j->has_tables = 0;
        if (ok) {
            j->data = out.data;
            j->size = out.size;
        } else {
            free(out.data);
        }
    }
    ok = ok && join_file_write(j->path, j->data, j->size);
    if (ok) {
        lockstep_sha256(j->data, j->size, j->sha);
    }
    QueryPerformanceCounter(&b);
    join_write_us = f.QuadPart ? (uint64_t)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart) : 0;
    InterlockedExchange(&j->done, ok ? 1 : -1);
    return 0;
}
/* Hand the captured tables to the worker: it compresses the raw save when there is one, then builds, writes
 * and hashes the package. 0 when no thread could start: the caller then does it all in the frame and keeps
 * the tables. */
static int join_writer_start(const WCHAR *path, join_tables *t, const WCHAR *raw, const WCHAR *gz) {
    if (join_writer_thread || wcslen(path) >= MAX_PATH ||
        (raw && (wcslen(raw) >= MAX_PATH || wcslen(gz) >= MAX_PATH))) {
        return 0;
    }
    memset(&join_writer, 0, sizeof(join_writer));
    wcscpy(join_writer.path, path);
    join_writer.t = *t;
    join_writer.has_tables = 1;
    if (raw) {
        wcscpy(join_writer.raw, raw);
        wcscpy(join_writer.gz, gz);
        join_writer.has_raw = 1;
    }
    join_writer_thread = CreateThread(NULL, 0, join_write_main, &join_writer, 0, NULL);
    if (!join_writer_thread) {
        memset(&join_writer, 0, sizeof(join_writer));
        return 0;
    }
    memset(t, 0, sizeof(*t));
    return 1;
}
static void join_writer_poll(void) {
    if (join_cap.state != JOIN_WRITING || !join_writer_thread ||
        !InterlockedCompareExchange(&join_writer.done, 0, 0)) {
        return;
    }
    WaitForSingleObject(join_writer_thread, INFINITE);
    CloseHandle(join_writer_thread);
    join_writer_thread = NULL;
    const int ok = join_writer.done == 1;
    if (ok) {
        memcpy(join_cap.package_sha, join_writer.sha, 32);
        join_cap.package_bytes = join_writer.size;
        memcpy(join_cap.portable, join_writer.portable, 16);
    }
    if (ok && join_writer.has_raw) {
        memcpy(join_cap.save_sha, join_writer.save_sha, 32);
        join_cap.save_bytes = join_writer.save_bytes;
    }
    free(join_writer.data);
    join_writer.data = NULL;
    if (ok) {
        join_cap.state = JOIN_DONE;
    } else {
        join_fail_cap(JOIN_WHY_PACKAGE_WRITE, "write");
    }
}
#endif /* X4MP_RUST_JOIN */
