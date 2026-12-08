/* Gravidar, part: the worker's wait, the radar thread's clock and word, and the gated frame. */

/* The ready byte is read under the worker's lock, as the worker writes it; between two such reads the wait
 * looks at it without the lock and pauses briefly, instead of Sleep(1) per look. */
static int gravidar_wait(void *worker, unsigned timeout) {
    unsigned char *w = worker;
    void *vtable;
    uint32_t running, enabled;
    ULONGLONG started = GetTickCount64();
    int waited = 0;
    LARGE_INTEGER since;
    QueryPerformanceCounter(&since);
    for (int first = 1;; first = 0) {
        if (!read_local(w, &vtable, 8) || vtable != X4P(X4_RVA_GRAVIDAR_VTABLE) ||
            !read_local(w + 0x40, &running, 4) || running != 2 ||
            !x4_gravidar_read_enabled_at(w, &enabled, 4) || enabled != 1) {
            return 0;
        }
        if (first || *(volatile unsigned char *)(w + 0x6988)) {
            EnterCriticalSection((CRITICAL_SECTION *)(w + 0x6960));
            unsigned char ready = *(unsigned char *)(w + 0x6988);
            LeaveCriticalSection((CRITICAL_SECTION *)(w + 0x6960));
            if (ready == 1) {
                return 1;
            }
            if (ready != 0) {
                return 0;
            }
        }
        if (!waited) {
            ++gravidar_waits;
            waited = 1;
        }
        if (GetTickCount64() - started >= timeout) {
            ++gravidar_timeouts;
            return 0;
        }
        gate_wait_pause(&since);
    }
}

/* ---- The radar thread's clock and word ---- */

static volatile LONG gravidar_key_all, gravidar_time_sync;
static uint64_t *volatile gravidar_thread_rng;
static unsigned char *gravidar_thread_slot;
static uint64_t gravidar_time_syncs, gravidar_time_stale;
static volatile LONG64 gravidar_time_failures;
#define GRAVIDAR_TIME_LOCK X4_RVA_TIMER_BASE_LOCK
#define GRAVIDAR_TIME_GLOBAL X4_RVA_TIMER_GAME_TIME
/* The Gravidar thread's TLS block, found once by its X4 thread name; its game time is refreshed as X4 does.
 */
typedef struct {
    LONG status;
    void *teb;
    uintptr_t process, thread, affinity;
    LONG priority, base;
} thread_basic_info;
_Static_assert(sizeof(thread_basic_info) == 48, "THREAD_BASIC_INFORMATION layout");
static unsigned char *gravidar_find_slot(void) {
    typedef LONG(WINAPI * query_fn)(HANDLE, int, void *, ULONG, ULONG *);
    typedef LONG(WINAPI * name_fn)(HANDLE, PWSTR *);
    query_fn query =
            (query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread");
    name_fn describe =
            (name_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription");
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (!query || !describe || snap == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    unsigned char *found = NULL;
    unsigned matches = 0;
    THREADENTRY32 entry;
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Thread32First(snap, &entry); ok; ok = Thread32Next(snap, &entry)) {
        if (entry.th32OwnerProcessID != GetCurrentProcessId()) {
            continue;
        }
        HANDLE thread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID);
        if (!thread) {
            continue;
        }
        PWSTR name = NULL;
        thread_basic_info basic; /* THREAD_BASIC_INFORMATION: exactly 48 bytes */
        if (describe(thread, &name) >= 0 && name && !wcscmp(name, L"Gravidar") &&
            query(thread, 0, &basic, sizeof(basic), NULL) >= 0) {
            void **slots = NULL, *slot = NULL;
            if (read_local((unsigned char *)basic.teb + 0x58, &slots, 8) && slots &&
                read_local(slots, &slot, 8) && slot) {
                found = slot;
                ++matches;
            }
        }
        if (name) {
            LocalFree(name);
        }
        CloseHandle(thread);
    }
    CloseHandle(snap);
    return matches == 1 ? found : NULL;
}
/* The idle worker's thread: its RNG word keyed and its game time synced for the pass (gravidar_frame,
 * gravidar_kick). */
static int gravidar_thread_prepare(void) {
    if ((gravidar_key_all || gravidar_time_sync) && !gravidar_thread_slot) {
        gravidar_thread_slot = gravidar_find_slot();
        if (!gravidar_thread_slot) {
            InterlockedIncrement64(&gravidar_time_failures);
            return 0;
        }
        if (!gravidar_thread_rng) {
            gravidar_thread_rng = (uint64_t *)(gravidar_thread_slot + X4_OFF_THREAD_STATE_RNG_STATE);
        }
    }
    /* The worker reported ready: its thread is idle, so its TLS copies can be written. */
    if (gravidar_key_all && gravidar_thread_rng) {
        *gravidar_thread_rng = lockstep_seed(0x4752415646524d45ULL, stats.issued, 0, 0, 0, 0);
    }
    if (gravidar_time_sync) {
        CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(GRAVIDAR_TIME_LOCK));
        double now, before;
        EnterCriticalSection(lock);
        now = *(double *)(X4P(GRAVIDAR_TIME_GLOBAL));
        LeaveCriticalSection(lock);
        memcpy(&before, gravidar_thread_slot + 0x300, 8);
        if (!isfinite(now) || now < before) {
            InterlockedIncrement64(&gravidar_time_failures);
            return 0;
        }
        if (before != now) {
            ++gravidar_time_stale;
        }
        memcpy(gravidar_thread_slot + X4_OFF_THREAD_GAME_TIME_PREVIOUS, &before, 8);
        memcpy(gravidar_thread_slot + 0x300, &now, 8);
        ++gravidar_time_syncs;
    }
    return 1;
}

/* ---- The gated frame ---- */

static int gravidar_frame(gravidar_publish_fn original, void *worker, unsigned timeout) {
    if (!gravidar_wait(worker, timeout) || !gravidar_thread_prepare()) {
        return 0;
    }
    LONG previous = InterlockedExchange(&gravidar_in_frame, 1);
    int ok = 0;
    __try {
        original(worker, 0);
        ++gravidar_frames;
        ok = gravidar_wait(worker, timeout);
    } __finally {
        DWORD error = GetLastError();
        InterlockedExchange(&gravidar_in_frame, previous);
        if (AbnormalTermination()) {
            InterlockedIncrement64(&gravidar_failures);
        }
        SetLastError(error);
    }
    return ok;
}
