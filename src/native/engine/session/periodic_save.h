/* Periodic save: every client saves the world at the same tick while the session plays on.
 * A split that shows after an hour can then be replayed from a save minutes before it.
 * X4's own save runs at the boundary after the step; its hash and the old save's removal run on a job.
 * Turn on: native_gate_save_every (ticks), set by tools/build_play_overlay.py. native_gate_save_level = 1 is
 * the default; native_gate_save_raw and native_gate_save_gzip are opt-in.
 * Limits: a client that cannot save says why and plays on.
 * History: docs/native/history/periodic_save.md */

/* How it works.
 * The save is the join save's GameClass::Save call (session/join/join.h), on the main thread with the
 * MoveWorker's clock, after the same checks. The file is X4's own, <save folder>/mpsave/s<T>.xml.gz.
 * Every client saves at the same T, so the save's effects on the world are the same everywhere.
 * Raw, level and gzip change X4's compression for that one call only and put it back right after.
 * gate.save_result() says 'saved' on the step's clock; what needs the hash waits for the job's 'done'. */

/* Entry points.
 * The gate.* methods are in session/lua/periodic_save_lua.h.
 *   psave_arm(tick, folder, drop, raw, level)   gate.save_arm(), UI thread, at least 2 ticks
 *                                               ahead
 *   psave_boundary(completed)                   core/gate.c, the frame boundary after every step (main
 *                                               thread)
 *   psave_result(tick, out, size)               gate.save_result([T]):
 *                                               state|T|bytes|sha256|save_ms|why
 *   psave_file(tick, out, size)                 gate.save_file([T]): the file once its hash is
 *                                               done */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua; play sessions:
 * tools/build_play_overlay.py).
 *   native_gate_save_every   ticks between saves; set by the play overlay builder (--save-every)
 *   native_gate_save_keep    how many saves a client keeps (probe: 3)
 *   native_gate_save_level   1 (default): X4's deflate level for these saves
 *   native_gate_save_raw     opt-in: X4 writes the XML uncompressed; the launcher gzips the collected file
 *   native_gate_save_gzip    opt-in: X4 writes the XML, the gate gzips it on a job (SSD with room only)
 *   Status: psave_result, the gate.save_result row; the probe writes PERIODIC_SAVE rows from it. */

/* ---- X4's flag and the state ---- */

#include <winioctl.h> /* the save folder's volume: StorageDeviceSeekPenaltyProperty (WIN32_LEAN_AND_MEAN leaves it out) */
#define PSAVE_FLAG_READ 0x9f0f3au /* in GameClass::Save (JOIN_SAVE): movzx r14d, byte [rip+d32] */
/* free bytes the save folder's volume needs for the raw XML (the largest saves: ~1.6 GB) */
#define PSAVE_GZIP_FREE ((uint64_t)8u << 30)
enum {
    PSAVE_IDLE,
    PSAVE_ARMED,
    PSAVE_DONE,
    PSAVE_FAILED,
    PSAVE_SAVED,
    PSAVE_HASHING
};
static const char *const psave_states[] = {"idle", "armed", "done", "failed", "saved", "hashing"};
typedef struct {
    int state, raw, level, gzip;
    uint64_t tick, drop, save_us;
    uintptr_t mw_tls;
    WCHAR folder[MAX_PATH];
    char name[32], why[64];
} psave_state;
/* A save X4 made: its hash and the older save's drop, on its own thread. The job's thread writes the result first and
 * the state last (interlocked); the step's side reads the state first. */
typedef struct {
    volatile LONG state;
    int first_gz, written_raw, gzip;
    unsigned seq;
    uint64_t tick, drop, bytes, save_us, gzip_us;
    WCHAR folder[MAX_PATH];
    char name[32], why[64];
    unsigned char sha[32];
    HANDLE thread;
} psave_job;
/* with threads; one more (the last) for a save while all eight still hash, on the step */
#define PSAVE_JOBS 8
static psave_state psave;
static psave_job psave_jobs[PSAVE_JOBS + 1];
static unsigned psave_job_seq;
static volatile LONG psave_saves, psave_failures;
static unsigned psave_raw_missing, psave_jobs_inline, psave_level_missing, psave_level_saves;
static volatile LONG psave_gzip_saves, psave_gzip_failed;
static unsigned psave_gzip_level; /* gzip off the step: made, failed, at the level instead */
static volatile LONG64 psave_gzip_us_last;

/* ---- The volume and X4's flag ---- */

/* The save folder's volume for gzip off the step: 1 when it has no seek penalty (an SSD) and PSAVE_GZIP_FREE free; tests set
 * their own answer (psave_gzip_volume_test: 1 or 0). */
static int psave_gzip_volume_test = -1;
static int psave_gzip_volume(const WCHAR *folder) {
    if (psave_gzip_volume_test >= 0) {
        return psave_gzip_volume_test;
    }
    WCHAR root[MAX_PATH], device[MAX_PATH];
    ULARGE_INTEGER avail;
    if (!GetVolumePathNameW(folder, root, MAX_PATH) || !GetDiskFreeSpaceExW(folder, &avail, NULL, NULL) ||
        avail.QuadPart < PSAVE_GZIP_FREE) {
        return 0;
    }
    size_t n = wcslen(root);
    if (n < 2 || root[1] != L':') {
        return 0; /* a drive letter only (a mounted folder or a share: the level) */
    }
    _snwprintf(device, MAX_PATH, L"\\\\.\\%c:", root[0]);
    HANDLE h = CreateFileW(device, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    STORAGE_PROPERTY_QUERY q;
    memset(&q, 0, sizeof(q));
    q.PropertyId = StorageDeviceSeekPenaltyProperty;
    q.QueryType = PropertyStandardQuery;
    DEVICE_SEEK_PENALTY_DESCRIPTOR d;
    memset(&d, 0, sizeof(d));
    DWORD got = 0;
    const BOOL ok =
            DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), &d, sizeof(d), &got, NULL);
    CloseHandle(h);
    return ok && got >= sizeof(d) && !d.IncursSeekPenalty;
}
static HANDLE psave_hold_test; /* tests: a job's thread waits for this event first (its 'hashing' seen) */
static int psave_job_state(psave_job *j) {
    return (int)InterlockedCompareExchange(&j->state, 0, 0x7fffffff);
}
/* X4's compresssaves byte, found through the save's own read of it (NULL when that instruction is not there); tests set
 * their own. */
static unsigned char *psave_flag_test;
static unsigned char *psave_compress_flag(void) {
    if (psave_flag_test) {
        return psave_flag_test;
    }
    static const unsigned char form[4] = {0x44, 0x0f, 0xb6, 0x35};
    if (!image) {
        return NULL;
    }
    const unsigned char *at = X4P(PSAVE_FLAG_READ);
    if (memcmp(at, form, 4)) {
        return NULL;
    }
    int32_t d;
    memcpy(&d, at + 4, 4);
    return (unsigned char *)(at + 8 + d);
}

/* ---- Engine checks and save ---- */

/* The engine's side of the boundary; tests put their own in. */
static int psave_checks_native(char *why, size_t capacity) {
    if (!join_pins_check(why, capacity)) {
        return 0;
    }
    if (*(volatile int *)(X4P(JOIN_SAVE_COUNTDOWN))) {
        snprintf(why, capacity, "engine_save_pending");
        return 0;
    }
    /* X4's answer is a code (1 = yes); 8 = an animation camera on X4's player (a sit-down or stand-up still playing), 5 no
     * player, 6/7 another save or load running, 9 a cutscene, 10 a conversation: kept in the row as is_saving_possible_<code>. */
    {
        const unsigned possible =
                (unsigned)((join_possible_fn)(X4P(JOIN_SAVE_POSSIBLE)))(X4P(JOIN_SAVE_GAME), 0);
        if (possible != 1u) {
            snprintf(why, capacity, "is_saving_possible_%u", possible);
            return 0;
        }
    }
    if (*(volatile unsigned char *)(X4P(JOIN_SAVE_MODIFIED))) {
        *(volatile unsigned char *)(X4P(JOIN_SAVE_MODIFIED)) = 0; /* as the join save */
    }
    return 1;
}
static int psave_save_native(const char *file, const char *title) {
    return join_save_with_tls(file, title, psave.mw_tls);
}
static int (*psave_checks)(char *, size_t) = psave_checks_native;
static int (*psave_save)(const char *, const char *) = psave_save_native;

/* ---- Arming ---- */

static void psave_fail(const char *why) {
    psave.state = PSAVE_FAILED;
    snprintf(psave.why, sizeof(psave.why), "%s", why);
    InterlockedIncrement(&psave_failures);
}
/* The arming itself (folder: the profile's save folder, wide). */
static void psave_arm_at(uint64_t tick, uint64_t drop, const WCHAR *folder, uintptr_t worker_tls) {
    memset(&psave, 0, sizeof(psave));
    psave.tick = tick;
    psave.drop = drop < tick ? drop : 0;
    psave.mw_tls = worker_tls;
    snprintf(psave.name, sizeof(psave.name), "s%llu", (unsigned long long)tick);
    wcsncpy(psave.folder, folder, MAX_PATH - 1);
    size_t n = wcslen(psave.folder);
    if (n && n < MAX_PATH - 1 && psave.folder[n - 1] != L'\\' && psave.folder[n - 1] != L'/') {
        wcscat(psave.folder, L"\\");
    }
    psave.state = PSAVE_ARMED;
}
static int psave_arm(uint64_t tick, const char *folder, uint64_t drop, int raw, int level) {
    if (!stats.active || !accept_ui() || psave.state == PSAVE_ARMED || (boot_mode && boot_phase < 3) ||
        tick <= stats.issued + 1 || tick > 0xffffffffu) {
        return 0;
    }
    WCHAR wide[MAX_PATH];
    if (!folder || !join_wide(folder, wide, MAX_PATH - 48)) {
        return 0;
    }
    psave_arm_at(tick, drop, wide, (uintptr_t)join_tls_block());
    psave.raw = raw != 0;
    psave.level = level >= 1 && level <= 9 ? level : 0;
    if (raw == 2) { /* gzip off the step where the folder's volume suits it, else the level */
        psave.gzip = psave_gzip_volume(wide);
        if (!psave.gzip) {
            psave.raw = 0;
            ++psave_gzip_level;
        }
    }
    (void)join_pins_pristine(); /* the file read here, on the UI thread; the boundary answers from it */
    if (!join_pins_baseline()) {
        psave_fail("memory");
    }
    return 1;
}

/* ---- Jobs ---- */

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
static DWORD WINAPI psave_job_main(LPVOID arg) {
    if (psave_hold_test) {
        WaitForSingleObject(psave_hold_test, INFINITE);
    }
    psave_job_run((psave_job *)arg);
    return 0;
}
/* Save T's job (the newest of that tick; T 0: the newest done one), NULL when there is none. */
static psave_job *psave_job_of(uint64_t tick) {
    psave_job *best = NULL;
    for (int i = 0; i <= PSAVE_JOBS; i++) {
        psave_job *const j = &psave_jobs[i];
        const int state = psave_job_state(j);
        if (state && (tick ? j->tick == tick : state == PSAVE_DONE) && (!best || j->seq > best->seq)) {
            best = j;
        }
    }
    return best;
}

/* ---- The boundary ---- */

/* At the frame boundary after every step (beside join_boundary); the save after step T. */
static void psave_boundary(uint64_t completed) {
    if (psave.state != PSAVE_ARMED) {
        return;
    }
    if (completed != psave.tick) {
        if (completed > psave.tick) {
            psave_fail("tick_passed");
        }
        return;
    }
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    char why[64];
    WCHAR dir[MAX_PATH];
    if (!psave_checks(why, sizeof(why))) {
        psave_fail(why);
        return;
    }
    if (_snwprintf(dir, MAX_PATH, L"%lsmpsave", psave.folder) < 0 ||
        (!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)) {
        psave_fail("mpsave_folder");
        return;
    }
    char file[48], title[48];
    snprintf(file, sizeof(file), "mpsave\\%s", psave.name);
    snprintf(title, sizeof(title), "MP save %llu", (unsigned long long)completed);
    /* Raw: X4's compression off for this one call; nothing else saves meanwhile. */
    unsigned char *const flag = psave.raw ? psave_compress_flag() : NULL;
    if (psave.raw && !flag) {
        ++psave_raw_missing;
    }
    const unsigned char was = flag ? *(volatile unsigned char *)flag : 0;
    if (flag) {
        *(volatile unsigned char *)flag = 0;
    }
    /* Level: X4's deflate level for this one call; raw needs none. */
    unsigned char *const site =
            save_level_begin(flag ? 0 : psave.level, &psave_level_saves, &psave_level_missing);
    const int saved = psave_save(file, title);
    save_level_end(site);
    if (flag) {
        *(volatile unsigned char *)flag = was;
    }
    QueryPerformanceCounter(&t1);
    psave.save_us = (uint64_t)((t1.QuadPart - t0.QuadPart) * 1000000 / f.QuadPart);
    if (!saved) {
        psave_fail("engine_save");
        return;
    }
    /* The job: a free one (the oldest), its thread at below normal; eight still hashing (the last slot) or no thread: the
     * hash here, as before. */
    psave_job *j = &psave_jobs[PSAVE_JOBS];
    for (int i = 0; i < PSAVE_JOBS; i++) {
        if (psave_job_state(&psave_jobs[i]) != PSAVE_HASHING &&
            (j == &psave_jobs[PSAVE_JOBS] || psave_jobs[i].seq < j->seq)) {
            j = &psave_jobs[i];
        }
    }
    psave.state = PSAVE_SAVED;
    if (j->thread) {
        CloseHandle(j->thread);
        j->thread = NULL;
    } /* its thread is past its last write */
    memset((void *)j, 0, sizeof(*j));
    j->first_gz = !flag || !was;
    j->seq = ++psave_job_seq;
    j->tick = psave.tick;
    j->drop = psave.drop;
    j->save_us = psave.save_us;
    j->gzip =
            psave.gzip && flag &&
            was; /* X4 wrote the XML because of this save's switch (a profile without compression: as raw) */
    memcpy(j->folder, psave.folder, sizeof(j->folder));
    memcpy(j->name, psave.name, sizeof(j->name));
    InterlockedExchange(&j->state, PSAVE_HASHING);
    if (j != &psave_jobs[PSAVE_JOBS]) {
        j->thread = CreateThread(NULL, 0, psave_job_main, j, 0, NULL);
        if (j->thread) {
            SetThreadPriority(j->thread, THREAD_PRIORITY_BELOW_NORMAL);
            return;
        }
    }
    ++psave_jobs_inline;
    psave_job_run(j);
}

/* ---- Results ---- */

/* Save T's file once its hash is done (T 0: the newest such): mpsave/s<T>.xml or .xml.gz; 0 before. */
static size_t psave_file(uint64_t tick, char *out, size_t capacity) {
    psave_job *const j = psave_job_of(tick);
    if (!j || psave_job_state(j) != PSAVE_DONE) {
        return 0;
    }
    const int n = snprintf(out, capacity, "mpsave/%s.%s", j->name, j->written_raw ? "xml" : "xml.gz");
    return n > 0 && (size_t)n < capacity ? (size_t)n : 0;
}
/* T 0: the last arming ('saved' once X4's save is made: the same tick on every client); T: save T's job, or the arming
 * when it is T and has no job (armed, failed before X4 saved), or idle. */
static size_t psave_result(uint64_t tick, char *out, size_t capacity) {
    char sha[65] = "-";
    int n;
    psave_job *const j = tick ? psave_job_of(tick) : NULL;
    if (j) {
        const int state = psave_job_state(j);
        if (state == PSAVE_DONE) {
            hex32(j->sha, sha);
        }
        n = snprintf(out, capacity, "%s|%llu|%llu|%s|%llu|%s", psave_states[state],
                     (unsigned long long)j->tick, (unsigned long long)(state == PSAVE_DONE ? j->bytes : 0),
                     sha, (unsigned long long)(j->save_us / 1000u),
                     state == PSAVE_FAILED && j->why[0] ? j->why : "-");
    } else if (!tick || tick == psave.tick) {
        n = snprintf(out, capacity, "%s|%llu|0|-|%llu|%s", psave_states[psave.state],
                     (unsigned long long)psave.tick, (unsigned long long)(psave.save_us / 1000u),
                     psave.why[0] ? psave.why : "-");
    } else {
        n = snprintf(out, capacity, "idle|%llu|0|-|0|-", (unsigned long long)tick);
    }
    return n > 0 && (size_t)n < capacity ? (size_t)n : 0;
}
