/* Gravidar, kept C part (included by frame.h in the C build and by rust.h at its end in the Rust build): the
 * worker's wait (GetTickCount64 is not in x4::os yet) and the radar thread's TLS block found by its X4 thread
 * name (thread enumeration and descriptions are not in x4::os yet). RESHAPE CORE-REQUESTS: gravidar. */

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
