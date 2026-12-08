/* Code protect: every VirtualProtect of the gate goes through here; a page that runs code keeps that right.
 * Writers are counted per page; only the last one to leave puts a protection back, with the right to run.
 * Always on: the macro at the end turns every later VirtualProtect of the unit into code_protect().
 * Status: gate.code_protect_status(), written as the probe's CODE_PROTECT_STOP line at the stop.
 * Limits: traps (PAGE_NOACCESS, PAGE_GUARD) and pages that cannot run code get the call as written.
 * History: docs/native/history/code_protect.md */

/* How it works. One lock for the process. A page can run code when it has an execute right or a writer holds
 * it. There a request without the right to run gets it, counted as raised: PAGE_READWRITE becomes
 * PAGE_EXECUTE_READWRITE, and so on. The first writer records the page's protection and makes it writable;
 * a later writer is told the recorded protection as its old one. A request without a write right is a writer
 * leaving; the last one puts a protection back. If that is refused, the page leaves the count. */

/* Entry points:
 *   code_protect(address, size, protect, &old)  every VirtualProtect after this file (the macro), any
 *                                               thread: installs, restores and repairs
 *   cprot_enter() / cprot_leave()               determinism/float/portable_math.h: pmath_freeze takes the
 *                                               lock before it suspends the other threads; pmath_thaw
 *                                               leaves it
 *   code_protect_status(out, capacity)          x4/lua/code_protect_lua.h: gate.code_protect_status()
 * No switches. */

#ifndef LOCKSTEP_CODE_PROTECT_H
#define LOCKSTEP_CODE_PROTECT_H

/* ---- State ---- */

#define CPROT_PAGES 4096u /* pages held by writers at once (the coverage window keeps up to 2048 open) */
#define CPROT_KEPT 4u /* raised requests remembered */
/* Protections with the right to run, and with a right to write. */
#define CPROT_RUN (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)
#define CPROT_WRITE (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)
/* The pages writers hold now, under cprot_lock. */
typedef struct {
    uintptr_t page;
    DWORD original; /* the protection the first writer found */
    unsigned writers; /* writers that hold it */
} cprot_page;
static cprot_page cprot_pages[CPROT_PAGES];
static unsigned cprot_count, cprot_max_writers;
/* The lock, an SRW lock made re-entrant by its owner's thread and a depth. */
static SRWLOCK cprot_lock = SRWLOCK_INIT;
static volatile DWORD cprot_owner;
static unsigned cprot_depth;
/* The status row's counters (interlocked); the first raised requests' pages and callers (under the lock). */
static volatile LONG64 cprot_calls, cprot_passed, cprot_opened, cprot_joined, cprot_left, cprot_closed,
        cprot_raised, cprot_untracked, cprot_failed;
static uintptr_t cprot_raised_page[CPROT_KEPT], cprot_raised_by[CPROT_KEPT];

/* ---- Lock ---- */

static void cprot_enter(void) {
    const DWORD self = GetCurrentThreadId();
    if (cprot_owner == self) {
        ++cprot_depth;
        return;
    }
    AcquireSRWLockExclusive(&cprot_lock);
    cprot_owner = self;
    cprot_depth = 1;
}
static void cprot_leave(void) {
    if (--cprot_depth) {
        return;
    }
    cprot_owner = 0;
    ReleaseSRWLockExclusive(&cprot_lock);
}

/* ---- Protection classes ---- */

static DWORD cprot_runs(DWORD protect) {
    return protect & CPROT_RUN;
}
static DWORD cprot_writes(DWORD protect) {
    return protect & CPROT_WRITE;
}
/* The same access with the right to run (the modifier bits kept). */
static DWORD cprot_with_run(DWORD protect) {
    const DWORD access = protect & 0xffu, rest = protect & ~0xffu;
    return rest | (access == PAGE_READWRITE   ? PAGE_EXECUTE_READWRITE
                   : access == PAGE_WRITECOPY ? PAGE_EXECUTE_WRITECOPY
                   : access == PAGE_READONLY  ? PAGE_EXECUTE_READ
                                              : access);
}

/* ---- Page table ---- */

static cprot_page *cprot_find(uintptr_t page) {
    for (unsigned i = 0; i < cprot_count; i++) {
        if (cprot_pages[i].page == page) {
            return &cprot_pages[i];
        }
    }
    return NULL;
}
static void cprot_drop(cprot_page *e) {
    *e = cprot_pages[--cprot_count];
}
/* 1 when a page of [first, last] can run code or is held by a writer; 0 none; -1 a page is not committed. */
static int cprot_any_runs(uintptr_t first, uintptr_t last) {
    for (uintptr_t page = first;;) {
        MEMORY_BASIC_INFORMATION m;
        if (VirtualQuery((const void *)page, &m, sizeof(m)) != sizeof(m) || m.State != MEM_COMMIT) {
            return -1;
        }
        if (cprot_runs(m.Protect)) {
            return 1;
        }
        const uintptr_t end = (uintptr_t)m.BaseAddress + m.RegionSize;
        for (uintptr_t p = page; p < end && p <= last; p += 0x1000) {
            if (cprot_find(p)) {
                return 1;
            }
        }
        if (end > last || end <= page) {
            return 0;
        }
        page = end;
    }
}
static BOOL cprot_set(uintptr_t page, DWORD protect) {
    DWORD ignored;
    return (VirtualProtect)((void *)page, 1, protect, &ignored);
}

/* ---- The wrapper ---- */

static BOOL WINAPI code_protect(LPVOID address, SIZE_T size, DWORD protect, PDWORD old) {
    InterlockedIncrement64(&cprot_calls);
    if (!address || !size || !old || (protect & 0xffu) == PAGE_NOACCESS || (protect & PAGE_GUARD) ||
        (uintptr_t)address + size < (uintptr_t)address) {
        InterlockedIncrement64(&cprot_passed);
        return (VirtualProtect)(address, size, protect, old);
    }
    const uintptr_t first = (uintptr_t)address & ~(uintptr_t)0xfff,
                    last = ((uintptr_t)address + size - 1) & ~(uintptr_t)0xfff;
    cprot_enter();
    if (cprot_any_runs(first, last) != 1) { /* nothing here runs code (or the call fails as written) */
        InterlockedIncrement64(&cprot_passed);
        const BOOL ok = (VirtualProtect)(address, size, protect, old);
        cprot_leave();
        return ok;
    }
    const int writing = cprot_writes(protect) != 0;
    DWORD told = 0;
    BOOL ok = TRUE;
    for (uintptr_t page = first;; page += 0x1000) {
        MEMORY_BASIC_INFORMATION m;
        if (VirtualQuery((const void *)page, &m, sizeof(m)) != sizeof(m) || m.State != MEM_COMMIT) {
            SetLastError(ERROR_INVALID_ADDRESS);
            ok = FALSE;
            break;
        }
        const DWORD was = m.Protect;
        DWORD this_old = was;
        cprot_page *e = cprot_find(page);
        const int runs = e || cprot_runs(was);
        if (runs && !cprot_runs(protect) && (protect & 0xffu) != PAGE_EXECUTE) {
            const LONG64 n = InterlockedIncrement64(&cprot_raised);
            if (n <= CPROT_KEPT) {
                cprot_raised_page[n - 1] = page;
                cprot_raised_by[n - 1] = (uintptr_t)__builtin_return_address(0);
            }
        }
        if (!runs) {
            if (!cprot_set(page, protect)) {
                ok = FALSE;
                break;
            }
        } else if (writing) {
            if (e) { /* another writer holds the page: it stays writable */
                if ((!cprot_writes(was) || !cprot_runs(was)) && !cprot_set(page, cprot_with_run(protect))) {
                    ok = FALSE;
                    break;
                }
                this_old = e->original;
                ++e->writers;
                InterlockedIncrement64(&cprot_joined);
                if (e->writers > cprot_max_writers) {
                    cprot_max_writers = e->writers;
                }
            } else if (cprot_writes(was) ||
                       cprot_count >= CPROT_PAGES) { /* writable already, or no room: not counted */
                if (!cprot_set(page, cprot_with_run(protect))) {
                    ok = FALSE;
                    break;
                }
                InterlockedIncrement64(&cprot_untracked);
            } else { /* the first writer */
                if (!cprot_set(page, cprot_with_run(protect))) {
                    ok = FALSE;
                    break;
                }
                e = &cprot_pages[cprot_count++];
                e->page = page;
                e->original = was;
                e->writers = 1;
                InterlockedIncrement64(&cprot_opened);
                if (!cprot_max_writers) {
                    cprot_max_writers = 1;
                }
            }
        } else if (e && e->writers > 1) { /* a writer leaves, another still writes */
            --e->writers;
            InterlockedIncrement64(&cprot_left);
        } else { /* the last writer leaves (or none held it) */
            const BOOL set = cprot_set(page, cprot_with_run(protect));
            if (e) {
                cprot_drop(e);
                InterlockedIncrement64(&cprot_closed);
            } /* refused too: its retry finds the page writable */
            if (!set) {
                ok = FALSE;
                break;
            }
        }
        if (page == first) {
            told = this_old;
        }
        if (page == last) {
            break;
        }
    }
    if (ok) {
        *old = told;
    } else {
        InterlockedIncrement64(&cprot_failed);
    }
    cprot_leave();
    return ok;
}

/* ---- Status ---- */

/* A module-relative address: "X4.exe+rva", "<dll>+offset" or the raw value. */
static int cprot_where(char *out, size_t capacity, uintptr_t address) {
    HMODULE module = NULL;
    char path[MAX_PATH];
    if (address &&
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)(void *)address, &module) &&
        module) {
        const DWORD n = GetModuleFileNameA(module, path, MAX_PATH);
        const char *name = n && n < MAX_PATH ? path : "?";
        for (DWORD i = 0; i < n && i < MAX_PATH; i++) {
            if (path[i] == (char)0x5c || path[i] == '/') {
                name = path + i + 1; /* 0x5c: backslash */
            }
        }
        return snprintf(out, capacity, "%s+%llx", name, (unsigned long long)(address - (uintptr_t)module));
    }
    return snprintf(out, capacity, "%llx", (unsigned long long)address);
}
static int code_protect_status(char *out, size_t capacity) {
    cprot_enter();
    const unsigned open = cprot_count, max_writers = cprot_max_writers;
    unsigned held = 0;
    for (unsigned i = 0; i < cprot_count; i++) {
        held += cprot_pages[i].writers;
    }
    uintptr_t pages[CPROT_KEPT], by[CPROT_KEPT];
    memcpy(pages, cprot_raised_page, sizeof(pages));
    memcpy(by, cprot_raised_by, sizeof(by));
    cprot_leave();
    const LONG64 raised = cprot_raised;
    int n = snprintf(
            out, capacity,
            "calls=%lld passed=%lld opened=%lld joined=%lld left=%lld closed=%lld open=%u held=%u max_writers=%u raised=%lld untracked=%lld failed=%lld first_raised=",
            (long long)cprot_calls, (long long)cprot_passed, (long long)cprot_opened, (long long)cprot_joined,
            (long long)cprot_left, (long long)cprot_closed, open, held, max_writers, (long long)raised,
            (long long)cprot_untracked, (long long)cprot_failed);
    if (n < 0 || (size_t)n >= capacity) {
        return 0;
    }
    if (!raised) {
        int m = snprintf(out + n, capacity - (size_t)n, "-");
        return m > 0 && (size_t)(n + m) < capacity ? n + m : 0;
    }
    for (unsigned i = 0; i < CPROT_KEPT && (LONG64)i < raised; i++) {
        char page[96], caller[96];
        cprot_where(page, sizeof(page), pages[i]);
        cprot_where(caller, sizeof(caller), by[i]);
        int m = snprintf(out + n, capacity - (size_t)n, "%s%s@%s", i ? "," : "", page, caller);
        if (m < 0 || (size_t)(n + m) >= capacity) {
            return 0;
        }
        n += m;
    }
    return n;
}

/* ---- The macro ---- */

/* Every later VirtualProtect is the wrapper. A test's own hook, a macro defined before the gate's source,
 * stays under it: the calls above reach that hook. */
#undef VirtualProtect
#define VirtualProtect code_protect
#endif
