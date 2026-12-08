/* Body watch: hardware write watches on one physics body's position (diagnostic, Windows gate).
 * Logs every write to the body's x and z words between two ticks: the thread, the writing code with its
 * callers, and the new position. Use it when one body ends up in different places on two PCs.
 * Turn on: native_gate_body_watch = {saved ID, record, first, last}, off; needs native_gate_physics_trace.
 * Limits: threads started after arming are not watched. It takes debug registers 2 and 3 of every thread.
 * History: docs/native/history/body_watch_win.md */

/* How it works.
 * The physics trace's step list names each body's owner and record; the watch takes the matching body.
 * From the end of the first tick's physics step, debug registers 2 and 3 of every thread watch its x and z
 * words. A data breakpoint traps after the writing instruction, and a vectored handler keeps one row with
 * the caller chain unwound from the trap. The calling thread's own registers are set by a helper thread. */

/* Entry points (callers named).
 * The gate.* methods are in diagnostics/watches/lua/body_watch_win_lua.h.
 *   bdw_configure(saved, which, first, last)  lua_body_watch: the probe's arming, twice
 *   bdw_note(body, key, which)       diagnostics/traces/physics_trace.h step list: the watched body is found
 *   bdw_step_end(tick)               diagnostics/traces/physics_trace.h after each physics step: arm, disarm
 *   bdw_handler(exception)           called by Windows on the writing thread: one row with its caller chain
 *   bdw_restore()                    core/gate.c finish(), at the stop: registers cleared, handler removed
 *   bdw_text(index, out, size)       lua_body_watch_row: one BODY_WATCH_ROW
 *   bdw_status(out, size)            lua_body_watch_status: logged as BODY_WATCH_CONFIGURED */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_body_watch     diagnostic, off: {saved ID as 16 hex, record 0..2, first, last}, <= 600 ticks
 *   native_gate_physics_trace  diagnostic, off: must be on from the first tick, it supplies the body
 *   Stop reason: none. A watch that cannot arm says why in the status's stage=.
 *   Status: bdw_status, one line; bdw_text, one BODY_WATCH_ROW per trapped write. */

#include <tlhelp32.h>

/* ---- Rows and state ---- */

#define BDW_ROWS 1024u
#define BDW_FRAMES 10u
typedef struct {
    uint64_t tick;
    uint32_t thread, rva, word, frames[BDW_FRAMES];
    unsigned count;
    float pos[3];
} bdw_row;
/* Written by the trapping thread, which reserves a row by the interlocked count; read by the UI thread. */
static bdw_row bdw_rows[BDW_ROWS];
static volatile LONG64 bdw_count;
/* The window, the owner and its record (0, 1 or 2), set by the probe's arming (UI thread). */
static uint64_t bdw_saved, bdw_first, bdw_last;
static unsigned bdw_which;
/* The body and the arming state: the physics step's thread; bdw_restore at the stop. */
static unsigned char *bdw_body;
static int bdw_configured, bdw_armed;
static unsigned bdw_threads;
static void *bdw_veh;
static const char *bdw_stage = "idle";

/* ---- The trap and its caller chain ---- */

/* An address's RVA in X4's image, or all ones outside it. */
static uint32_t bdw_rva(uintptr_t at) {
    return at >= (uintptr_t)image && at < (uintptr_t)X4P(0x6fa9000) ? (uint32_t)(X4R(at)) : 0xffffffffu;
}
/* Windows calls it on the writing thread: one row for a hit of register 2 or 3, with its callers. */
static LONG CALLBACK bdw_handler(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    CONTEXT *c = e->ContextRecord;
    const DWORD64 dr6 = c->Dr6;
    if (!(dr6 & 0xcu)) {
        return EXCEPTION_CONTINUE_SEARCH; /* registers 0 and 1 are the bank watch's */
    }
    const LONG64 i = InterlockedIncrement64(&bdw_count) - 1;
    if (i >= 0 && i < (LONG64)BDW_ROWS) {
        bdw_row *r = &bdw_rows[i];
        r->tick = stats.issued;
        r->thread = GetCurrentThreadId();
        r->rva = bdw_rva((uintptr_t)c->Rip);
        r->word = (dr6 & 4u) ? 0u : 2u;
        r->count = 0;
        if (bdw_body) {
            read_local(bdw_body, r->pos, 12);
        }
        CONTEXT walk = *c;
        for (unsigned f = 0; f < BDW_FRAMES && walk.Rip; f++) {
            DWORD64 module = 0;
            PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(walk.Rip, &module, NULL);
            if (fn) {
                PVOID handler = NULL;
                DWORD64 frame = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, module, walk.Rip, fn, &walk, &handler, &frame, NULL);
            } else {
                DWORD64 back = 0;
                if (!read_local((const void *)(uintptr_t)walk.Rsp, &back, 8)) {
                    break;
                }
                walk.Rip = back;
                walk.Rsp += 8;
            }
            if (!walk.Rip) {
                break;
            }
            r->frames[r->count++] = bdw_rva((uintptr_t)walk.Rip);
        }
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

/* ---- Debug registers on every thread ---- */

/* Sets or clears registers 2 and 3 of one other thread, suspended meanwhile: 1 when done. */
static int bdw_set_thread(DWORD tid, int on) {
    HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, tid);
    int ok = 0;
    if (!h) {
        return 0;
    }
    if (SuspendThread(h) != (DWORD)-1) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        if (GetThreadContext(h, &c)) {
            c.Dr7 &= ~(DWORD64)0xff0000f0u; /* only registers 2 and 3's enable, type and length bits */
            if (on) {
                c.Dr2 = (DWORD64)(uintptr_t)bdw_body;
                c.Dr3 = (DWORD64)(uintptr_t)(bdw_body + 8);
                /* L2 and L3 on; each breaks on a write of 4 bytes */
                c.Dr7 |= 0x10u | 0x40u | (1u << 24) | (3u << 26) | (1u << 28) | (3u << 30);
            } else {
                c.Dr2 = c.Dr3 = 0;
            }
            ok = SetThreadContext(h, &c) != 0;
        }
        ResumeThread(h);
    }
    CloseHandle(h);
    return ok;
}
/* What the helper thread does for the calling thread: set (1) or clear (0). */
static volatile LONG bdw_helper_on;
static DWORD WINAPI bdw_helper(void *param) {
    return (DWORD)bdw_set_thread((DWORD)(uintptr_t)param, (int)bdw_helper_on);
}
/* Every thread of the process; the calling thread through a helper. The number of threads set. */
static unsigned bdw_set_all(int on) {
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    unsigned n = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        THREADENTRY32 t;
        t.dwSize = sizeof(t);
        if (Thread32First(snap, &t)) {
            do {
                if (t.th32OwnerProcessID == pid && t.th32ThreadID != self) {
                    n += (unsigned)bdw_set_thread(t.th32ThreadID, on);
                }
            } while (Thread32Next(snap, &t));
        }
        CloseHandle(snap);
    }
    InterlockedExchange(&bdw_helper_on, on);
    HANDLE helper = CreateThread(NULL, 0, bdw_helper, (void *)(uintptr_t)self, 0, NULL);
    if (helper) {
        DWORD code = 0;
        WaitForSingleObject(helper, 5000);
        if (GetExitCodeThread(helper, &code) && code) {
            ++n;
        }
        CloseHandle(helper);
    }
    return n;
}

/* ---- Find the body, arm and disarm ---- */

/* The physics trace's step list (ptrace_begin, MoveWorker): the watched owner's body. */
static void bdw_note(unsigned char *body, uint64_t key, unsigned which) {
    if (bdw_configured && !bdw_armed && !bdw_body && key == bdw_saved && which == bdw_which) {
        bdw_body = body;
    }
}
/* After a physics step (ptrace_end, MoveWorker): arm after tick first's, disarm after tick last's. */
static void bdw_step_end(uint64_t tick) {
    if (!bdw_configured) {
        return;
    }
    if (!bdw_armed && tick >= bdw_first && tick <= bdw_last) {
        if (!bdw_body) {
            bdw_stage = "unresolved";
            return;
        }
        if (!bdw_veh) {
            bdw_veh = AddVectoredExceptionHandler(1, bdw_handler);
        }
        if (!bdw_veh) {
            bdw_stage = "handler";
            bdw_configured = 0;
            return;
        }
        bdw_threads = bdw_set_all(1);
        bdw_armed = 1;
        bdw_stage = "armed";
    } else if (bdw_armed && tick >= bdw_last) {
        bdw_set_all(0);
        bdw_armed = 0;
        bdw_configured = 0;
        bdw_stage = "done";
    }
}
/* At the stop: registers cleared, handler removed. */
static void bdw_restore(void) {
    if (bdw_armed) {
        bdw_set_all(0);
        bdw_armed = 0;
    }
    if (bdw_veh) {
        RemoveVectoredExceptionHandler(bdw_veh);
        bdw_veh = NULL;
    }
    bdw_configured = 0;
}
/* The probe's arming: 1 when taken, or when a second pass asks for the same watch. */
static int bdw_configure(uint64_t saved, unsigned which, uint64_t first, uint64_t last) {
    if (bdw_armed || !saved || which > 2 || !first || last <= first || last - first > 600) {
        return 0;
    }
    if (bdw_configured) {
        return saved == bdw_saved && which == bdw_which && first == bdw_first &&
               last == bdw_last; /* the probe's second pass */
    }
    bdw_saved = saved;
    bdw_which = which;
    bdw_first = first;
    bdw_last = last;
    bdw_body = NULL;
    bdw_count = 0;
    bdw_configured = 1;
    bdw_stage = "configured";
    return 1;
}

/* ---- Rows and status ---- */

/* One BODY_WATCH_ROW: the position after the write and the caller chain, outermost last. */
static int bdw_text(uint64_t index, char *out, size_t cap) {
    const LONG64 count = InterlockedCompareExchange64(&bdw_count, 0, 0);
    if ((LONG64)index >= count || index >= BDW_ROWS) {
        return 0;
    }
    const bdw_row *r = &bdw_rows[index];
    status_row row = status_begin(out, cap);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex(&row, "thread", r->thread);
    status_hex(&row, "rva", r->rva);
    status_uint(&row, "word", r->word);
    status_key(&row, "pos");
    status_append_fixed(&row, r->pos[0], 3);
    status_append_text(&row, "/");
    status_append_fixed(&row, r->pos[1], 3);
    status_append_text(&row, "/");
    status_append_fixed(&row, r->pos[2], 3);
    status_key(&row, "chain");
    for (unsigned f = 0; f < r->count && status_fits(&row); f++) {
        status_append_text(&row, f ? "," : "");
        status_append_hex(&row, r->frames[f]);
    }
    return status_end(&row);
}
static int bdw_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_int(&row, "configured", bdw_configured);
    status_int(&row, "armed", bdw_armed);
    status_hex64(&row, "saved", bdw_saved);
    status_uint(&row, "which", bdw_which);
    status_key(&row, "window");
    status_append_u64(&row, bdw_first);
    status_append_text(&row, "-");
    status_append_u64(&row, bdw_last);
    status_uint(&row, "threads", bdw_threads);
    status_i64(&row, "writes", InterlockedCompareExchange64(&bdw_count, 0, 0));
    status_hex_u64(&row, "body", (unsigned long long)(uintptr_t)bdw_body);
    status_text(&row, "stage", bdw_stage);
    return status_end(&row);
}
