/* Portable math, kept C part: the thread freezer, used by about fifteen C modules (pmath_freeze, pmath_thaw,
 * pmath_frozen*). Included by portable_math.h (C) after its state, or by c_kept.h (Rust). */

static unsigned pmath_frozen_max; /* the most threads one freeze held (the status row's threads=) */

/* ---- Thread freezer: no heap, no loader lock, no BCrypt between freeze and thaw ---- */

static HANDLE pmath_frozen[PMATH_MAX_THREADS];
static DWORD pmath_frozen_ids[PMATH_MAX_THREADS];
static unsigned pmath_frozen_count;
static void pmath_resume(void) {
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        ResumeThread(pmath_frozen[i]);
        CloseHandle(pmath_frozen[i]);
    }
    pmath_frozen_count = 0;
}
/* Every thread running again, and the page-protection lock pmath_freeze took left (x4/code_protect.h). */
static void pmath_thaw(void) {
    pmath_resume();
    cprot_leave();
}
static int pmath_is_frozen(DWORD id) {
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        if (pmath_frozen_ids[i] == id) {
            return 1;
        }
    }
    return 0;
}
/* Suspend every other thread of the process; passes repeat until one finds no thread it had not suspended
 * yet. 0 leaves nothing suspended. 1 holds the page-protection lock (x4/code_protect.h) until pmath_thaw: it
 * is taken before the first suspend, so no suspended thread holds it while this one writes code. */
static int pmath_freeze(void) {
    static pmath_next_thread_fn next;
    if (!next) {
        next = (pmath_next_thread_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                            "NtGetNextThread");
    }
    if (!next) {
        return 0;
    }
    cprot_enter();
    DWORD self = GetCurrentThreadId();
    pmath_frozen_count = 0;
    for (unsigned pass = 0; pass < 16; pass++) {
        HANDLE cursor = NULL, found;
        int kept = 0;
        unsigned added = 0;
        while (next(GetCurrentProcess(), cursor,
                    THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT |
                            THREAD_QUERY_INFORMATION,
                    0, 0, &found) >= 0) {
            if (cursor && !kept) {
                CloseHandle(cursor);
            }
            cursor = found;
            kept = 0;
            DWORD id = GetThreadId(found);
            if (!id || id == self || pmath_is_frozen(id)) {
                continue;
            }
            if (pmath_frozen_count >= PMATH_MAX_THREADS) {
                CloseHandle(cursor);
                /* The thaw leaves the lock too. */
                pmath_thaw();
                return 0;
            }
            if (SuspendThread(found) == (DWORD)-1) {
                continue; /* exiting */
            }
            pmath_frozen[pmath_frozen_count] = found;
            pmath_frozen_ids[pmath_frozen_count++] = id;
            kept = 1;
            ++added;
        }
        if (cursor && !kept) {
            CloseHandle(cursor);
        }
        if (!added) {
            if (pmath_frozen_count > pmath_frozen_max) {
                pmath_frozen_max = pmath_frozen_count;
            }
            return 1;
        }
    }
    pmath_thaw();
    return 0;
}
