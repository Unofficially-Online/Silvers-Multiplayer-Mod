/* Thread RNG census: every X4 thread's random word in one row (diagnostic, read only).
 * Each X4 thread keeps its own random word; keying the simulation thread's word does not cover the others.
 * The row lists every thread of the process by start address (an X4 RVA when inside X4), name and creation
 * order, with its word, so two clients can be compared thread by thread.
 * Turn on: native_gate_thread_rng_census (diagnostic, off by default).
 * Limits: a sample, not a snapshot (the threads run); 512 threads.
 * History: docs/native/history/thread_rng.md */

/* Entry points.
 *   thread_rng_census(out, capacity)   Lua gate.thread_rng, UI thread: the row
 * The row: threads= skipped= ui= main= rows= then start.name:id:word per thread, sorted.
 * The Lua methods are in determinism/random/lua/thread_rng_lua.h. */

/* ---- Records and order ---- */

#include <tlhelp32.h>
typedef LONG(WINAPI *thread_rng_query_fn)(HANDLE, int, void *, ULONG, ULONG *);
typedef LONG(WINAPI *thread_rng_name_fn)(HANDLE, PWSTR *);
typedef struct {
    uint64_t start, created, word;
    DWORD id;
    char name[40];
} thread_rng_row;
typedef struct {
    LONG status;
    void *teb;
    uintptr_t process, thread;
    uintptr_t affinity;
    LONG priority, base;
} thread_rng_basic;
static int thread_rng_compare(const void *a, const void *b) {
    const thread_rng_row *x = a, *y = b;
    if (x->start != y->start) {
        return x->start < y->start ? -1 : 1;
    }
    int named = strcmp(x->name, y->name);
    if (named) {
        return named;
    }
    if (x->created != y->created) {
        return x->created < y->created ? -1 : 1;
    }
    return x->id < y->id ? -1 : x->id > y->id;
}

/* ---- The census ---- */

/* Threads are labelled by start address and creation time, because thread IDs differ per process. */
static int thread_rng_census(char *out, size_t capacity) {
    static thread_rng_query_fn query;
    if (!query) {
        query = (thread_rng_query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                            "NtQueryInformationThread");
    }
    static thread_rng_name_fn describe;
    if (!describe) {
        describe = (thread_rng_name_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),
                                                              "GetThreadDescription");
    }
    if (!query || !image) {
        return 0;
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return 0;
    }
    static thread_rng_row rows[512];
    unsigned count = 0, skipped = 0;
    DWORD self = GetCurrentProcessId();
    THREADENTRY32 entry;
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Thread32First(snap, &entry); ok; ok = Thread32Next(snap, &entry)) {
        if (entry.th32OwnerProcessID != self) {
            continue;
        }
        HANDLE thread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID);
        if (!thread) {
            ++skipped;
            continue;
        }
        thread_rng_basic basic;
        void *start = NULL;
        FILETIME created, exited, kernel, user;
        int got = query(thread, 0, &basic, sizeof(basic), NULL) >= 0 &&
                  query(thread, 9, &start, sizeof(start), NULL) >= 0 &&
                  GetThreadTimes(thread, &created, &exited, &kernel, &user);
        CloseHandle(thread);
        void **slots = NULL, *slot = NULL;
        uint64_t word = 0;
        if (!got || !read_local((unsigned char *)basic.teb + 0x58, &slots, 8) || !slots ||
            !read_local(slots, &slot, 8) || !slot ||
            !x4_thread_state_read_rng_state_at((unsigned char *)slot, &word, 8)) {
            ++skipped;
            continue;
        }
        /* X4 names its threads (SetThreadDescription); the name pairs roles across processes. */
        char name[40] = "-";
        HANDLE named = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ThreadID);
        PWSTR wide = NULL;
        if (named && describe && describe(named, &wide) >= 0 && wide) {
            unsigned k = 0;
            for (; wide[k] && k < sizeof(name) - 1; k++) {
                WCHAR c = wide[k];
                name[k] = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? (char)c
                                                                                                     : '_';
            }
            name[k] = 0;
            if (!k) {
                strcpy(name, "-");
            }
        }
        if (wide) {
            LocalFree(wide);
        }
        if (named) {
            CloseHandle(named);
        }
        if (count == 512) {
            ++skipped;
            continue;
        }
        uintptr_t s = (uintptr_t)start, base = (uintptr_t)image;
        rows[count].start =
                s >= base && s < X4B(base, 0x6fa9000) ? X4RB(base, s) : (1ULL << 63) | (s & 0xffff);
        rows[count].created = ((uint64_t)created.dwHighDateTime << 32) | created.dwLowDateTime;
        rows[count].word = word;
        strcpy(rows[count].name, name);
        rows[count].id = entry.th32ThreadID;
        ++count;
    }
    CloseHandle(snap);
    qsort(rows, count, sizeof(rows[0]), thread_rng_compare);
    status_row row = status_begin(out, capacity);
    status_uint(&row, "threads", count);
    status_uint(&row, "skipped", skipped);
    status_uint(&row, "ui", ui_thread);
    status_uint(&row, "main", main_thread);
    status_key(&row, "rows");
    for (unsigned i = 0; i < count && status_fits(&row); i++) {
        status_append_text(&row, i ? "," : "");
        status_append_hex_u64(&row, rows[i].start);
        status_append_text(&row, ".");
        status_append_text(&row, rows[i].name);
        status_append_text(&row, ":");
        status_append_uint(&row, rows[i].id);
        status_append_text(&row, ":");
        status_append_hex64(&row, rows[i].word);
    }
    return status_end(&row);
}
