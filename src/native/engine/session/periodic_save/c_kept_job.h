/* Periodic save, kept C part: a job's file work (the wide paths, the gzip, the file hash, the older save's
 * delete). It stays C while the core has no such Windows call (CORE-REQUESTS.md "session lane,
 * session/periodic_save"). The C module includes this file at its old spot; with the module in Rust
 * periodic_save/c_kept.h includes it and the code reaches the Rust state by its C names. */

/* A job: the file's hash (the form written first: a stale file of the other form may lie there from an older session),
 * the older save's drop, then its state. */
static void psave_job_run(psave_job *j) {
    WCHAR dir[MAX_PATH], path[MAX_PATH];
    int found = 0;
    if (j->gzip && _snwprintf(dir, MAX_PATH, L"%lsmpsave", j->folder) >=
                           0) { /* the XML X4 wrote -> s<T>.xml.gz, its hash the .gz's */
        WCHAR gz[MAX_PATH];
        LARGE_INTEGER a, b, f;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&a);
        if (_snwprintf(path, MAX_PATH, L"%ls\\%hs.xml", dir, j->name) >= 0 &&
            _snwprintf(gz, MAX_PATH, L"%ls\\%hs.xml.gz", dir, j->name) >= 0 &&
            GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            found = join_save_gzip(path, gz, j->sha, &j->bytes);
            if (found) {
                j->written_raw = 0;
                InterlockedIncrement(&psave_gzip_saves);
                QueryPerformanceCounter(&b);
                j->gzip_us = f.QuadPart ? (uint64_t)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart) : 0;
                InterlockedExchange64(&psave_gzip_us_last, (LONG64)j->gzip_us);
            } else {
                InterlockedIncrement(&psave_gzip_failed); /* the XML stays: hashed below as a raw save */
            }
        }
    }
    if (!found && _snwprintf(dir, MAX_PATH, L"%lsmpsave", j->folder) >= 0) {
        for (int k = 0; k < 2 && !found; k++) {
            const int gz = k ? !j->first_gz : j->first_gz;
            if (_snwprintf(path, MAX_PATH, L"%ls\\%hs.%ls", dir, j->name, gz ? L"xml.gz" : L"xml") < 0) {
                break;
            }
            found = join_file_sha(path, j->sha, &j->bytes);
            if (found) {
                j->written_raw = !gz;
            }
        }
    }
    if (!found) {
        snprintf(j->why, sizeof(j->why), "save_file");
        InterlockedIncrement(&psave_failures);
        InterlockedExchange(&j->state, PSAVE_FAILED);
        return;
    }
    if (j->drop) {
        for (int gz = 1; gz >= 0;
             gz--) { /* the save K saves back (the launcher may have collected it already) */
            if (_snwprintf(path, MAX_PATH, L"%ls\\s%llu.%ls", dir, (unsigned long long)j->drop,
                           gz ? L"xml.gz" : L"xml") > 0) {
                DeleteFileW(path);
            }
        }
    }
    InterlockedIncrement(&psave_saves);
    InterlockedExchange(&j->state, PSAVE_DONE);
}
