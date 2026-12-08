/* Bank watch: hardware write watches on one ship's two pathing-state banks (diagnostic, Windows gate).
 * It names the code that writes a ship's committed velocity, which no step trace sees.
 * Use it when a ship's velocity differs between PCs although its Steering update wrote equal copies.
 * Turn on: native_gate_bank_watch = {saved ID, first tick, last tick}, off by default, at most 60 ticks.
 * Limits: threads started after arming are not watched. It takes debug registers 0 and 1 of every thread.
 * History: docs/native/history/bank_watch_win.md */

/* How it works.
 * In the first tick of the window the ship is found by its saved ID. Debug registers 0 and 1 of every thread
 * then watch the linear velocity's x word in each of the two banks. A data breakpoint traps after the writing
 * instruction, and a vectored handler keeps one row per write. The UI thread's own registers are set by a
 * helper thread, since a thread cannot set its own debug registers. */

/* Entry points (callers in core/gate.c).
 * The gate.* methods are in diagnostics/watches/lua/bank_watch_win_lua.h.
 *   lua_bank_watch(...)         the probe's arming: saved ID and tick window
 *   bw_tick()                   gate_tick_body, every UI-thread gate tick: arm in the window, disarm after it
 *   bw_handler(exception)       called by Windows on the writing thread: one row per trapped write
 *   bw_restore()                finish(), at the stop: registers cleared, handler removed
 *   bw_text(index, out, size)   lua_bank_watch_row: one BANK_WATCH_ROW
 *   bw_status(out, size)        lua_bank_watch_status: the line the probe logs as BANK_WATCH_CONFIGURED */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_bank_watch   diagnostic, off: {saved ID as 16 hex, first, last}, last - first <= 60
 *   Stop reason: none. A watch that cannot arm says why in the status's stage=.
 *   Status: bw_status, one line; bw_text, one BANK_WATCH_ROW per trapped write. */

#include <tlhelp32.h>

/* ---- Rows and state ---- */

#define BW_ROWS 4096u
typedef struct {
    uint64_t tick;
    uint32_t thread, rva, bank, value;
} bw_row;
/* Written by the trapping thread, which reserves a row by the interlocked count; read by the UI thread. */
static bw_row bw_rows[BW_ROWS];
static volatile LONG64 bw_count;
/* The window and the ship, set by the probe's arming (UI thread). */
static uint64_t bw_saved, bw_first, bw_last;
/* The two watched words and the arming state (UI thread). */
static uintptr_t bw_addr[2];
static int bw_configured, bw_armed;
static unsigned bw_threads;
static void *bw_veh;
static const char *bw_stage = "idle";

/* ---- The trap ---- */

/* Windows calls it on the writing thread: one row for a hit of register 0 or 1. */
static LONG CALLBACK bw_handler(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    CONTEXT *c = e->ContextRecord;
    const DWORD64 dr6 = c->Dr6;
    if (!(dr6 & 3u)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const unsigned b = (dr6 & 1u) ? 0u : 1u;
    const LONG64 i = InterlockedIncrement64(&bw_count) - 1;
    if (i >= 0 && i < (LONG64)BW_ROWS) {
        bw_row *r = &bw_rows[i];
        uint32_t v = 0;
        read_local((const void *)bw_addr[b], &v, 4);
        const uintptr_t rip = (uintptr_t)c->Rip;
        r->tick = stats.issued;
        r->thread = GetCurrentThreadId();
        r->rva = rip >= (uintptr_t)image && rip < (uintptr_t)X4P(0x6fa9000) ? (uint32_t)(X4R(rip))
                                                                            : 0xffffffffu;
        r->bank = b;
        r->value = v;
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

/* ---- Debug registers on every thread ---- */

/* Sets or clears registers 0 and 1 of one other thread, suspended meanwhile: 1 when done. */
static int bw_set_thread(DWORD tid, int on) {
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
            c.Dr7 &= ~(DWORD64)0xff000fu;
            if (on) {
                c.Dr0 = bw_addr[0];
                c.Dr1 = bw_addr[1];
                /* L0 and L1 on; each breaks on a write of 4 bytes */
                c.Dr7 |= 1u | 4u | (1u << 16) | (3u << 18) | (1u << 20) | (3u << 22);
            } else {
                c.Dr0 = c.Dr1 = 0;
            }
            ok = SetThreadContext(h, &c) != 0;
        }
        ResumeThread(h);
    }
    CloseHandle(h);
    return ok;
}
/* What the helper thread does for the calling thread: set (1) or clear (0). */
static volatile LONG bw_helper_on;
static DWORD WINAPI bw_helper(void *param) {
    return (DWORD)bw_set_thread((DWORD)(uintptr_t)param, (int)bw_helper_on);
}
/* Every thread of the process; the calling thread through a helper. The number of threads set. */
static unsigned bw_set_all(int on) {
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    unsigned n = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        THREADENTRY32 t;
        t.dwSize = sizeof(t);
        if (Thread32First(snap, &t)) {
            do {
                if (t.th32OwnerProcessID == pid && t.th32ThreadID != self) {
                    n += (unsigned)bw_set_thread(t.th32ThreadID, on);
                }
            } while (Thread32Next(snap, &t));
        }
        CloseHandle(snap);
    }
    InterlockedExchange(&bw_helper_on, on);
    HANDLE helper = CreateThread(NULL, 0, bw_helper, (void *)(uintptr_t)self, 0, NULL);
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

/* ---- Arm and disarm ---- */

/* The UI thread, every gate tick (core/gate.c's frame): arm at first, disarm after last. */
static void bw_tick(void) {
    if (!bw_configured || !stats.active || boot_phase != 3) {
        return;
    }
    const uint64_t tick = stats.issued;
    if (!bw_armed && tick >= bw_first && tick <= bw_last) {
        const uint64_t runtime = pilot_reverse(bw_saved);
        unsigned char *object = runtime ? motion_watch_lookup(runtime) : NULL, *controller = NULL,
                      *slots = NULL;
        if (!object || !read_local(object + 0x200, &controller, 8) || !controller ||
            !read_local(controller + 0x30, &slots, 8) || !slots) {
            bw_stage = "unresolved";
            return;
        }
        bw_addr[0] = (uintptr_t)(slots + 0x40);
        bw_addr[1] = (uintptr_t)(slots + 0x1a0 + 0x40);
        if (!bw_veh) {
            bw_veh = AddVectoredExceptionHandler(1, bw_handler);
        }
        if (!bw_veh) {
            bw_stage = "handler";
            bw_configured = 0;
            return;
        }
        bw_threads = bw_set_all(1);
        bw_armed = 1;
        bw_stage = "armed";
    } else if (bw_armed && tick > bw_last) {
        bw_set_all(0);
        bw_armed = 0;
        bw_configured = 0;
        bw_stage = "done";
    }
}
/* At the stop: registers cleared, handler removed. */
static void bw_restore(void) {
    if (bw_armed) {
        bw_set_all(0);
        bw_armed = 0;
    }
    if (bw_veh) {
        RemoveVectoredExceptionHandler(bw_veh);
        bw_veh = NULL;
    }
    bw_configured = 0;
}

/* ---- Rows and status ---- */

/* One BANK_WATCH_ROW: the written value as hex and as a float. */
static int bw_text(uint64_t index, char *out, size_t cap) {
    const LONG64 count = InterlockedCompareExchange64(&bw_count, 0, 0);
    if ((LONG64)index >= count || index >= BW_ROWS) {
        return 0;
    }
    const bw_row *r = &bw_rows[index];
    float f;
    memcpy(&f, &r->value, 4);
    status_row row = status_begin(out, cap);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex(&row, "thread", r->thread);
    status_hex(&row, "rva", r->rva);
    status_uint(&row, "bank", r->bank);
    status_key(&row, "value");
    status_append_hex_digits(&row, r->value, 8);
    status_append_text(&row, "/");
    status_append_general(&row, (double)f, 9);
    return status_end(&row);
}
static int bw_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_int(&row, "configured", bw_configured);
    status_int(&row, "armed", bw_armed);
    status_hex64(&row, "saved", bw_saved);
    status_key(&row, "window");
    status_append_u64(&row, bw_first);
    status_append_text(&row, "-");
    status_append_u64(&row, bw_last);
    status_uint(&row, "threads", bw_threads);
    status_i64(&row, "writes", InterlockedCompareExchange64(&bw_count, 0, 0));
    status_key(&row, "addr");
    status_append_hex_u64(&row, bw_addr[0]);
    status_append_text(&row, "/");
    status_append_hex_u64(&row, bw_addr[1]);
    status_text(&row, "stage", bw_stage);
    return status_end(&row);
}
