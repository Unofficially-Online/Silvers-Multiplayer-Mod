/* Health watch: hardware write watches on one object's hull and shield values (diagnostic, Windows gate).
 * When an object's hull differs between PCs, the rows name the code that computed the damage.
 * An execute mode traps one call site for that object instead and keeps the caller's fields.
 * Turn on: no switch. Lua calls health_watch(i, first, last[, site]), then health_watch_tick each tick.
 * Limits: threads started after arming are not watched. Not together with the body watch: both use DR2, DR3.
 * History: docs/native/history/health_watch_win.md */

/* How it works.
 * The object is entry i of the world hash watch, found again at arming by its runtime ID. Debug registers 2
 * and 3 of every thread watch its stored hull and its shield group's stored value. A vectored handler keeps
 * one row per write with the caller chain. In execute mode register 2 traps before the call at the given
 * site instead, and the row keeps the caller's fields for the watched object's calls only. */

/* Entry points (callers in core/gate.c).
 * The gate.* methods are in diagnostics/watches/lua/health_watch_win_lua.h.
 *   hlw_configure(i, first, last, site)  lua_health_watch: object = world hash watch i (nobody calls it)
 *   hlw_tick(tick)                lua_health_watch_tick, each gate tick from the arming Lua: arm, then disarm
 *   hlw_handler(exception)        called by Windows on the writing or trapping thread: one row
 *   hlw_restore()                 finish(), at the stop: registers cleared, handler removed
 *   hlw_text(index, out, size)    lua_health_watch_row: one row
 *   hlw_status(out, size)         lua_health_watch_status and lua_health_watch_tick: the status line */

/* Switches and status.
 *   none: the object is entry i of native_gate_world_hash_watch; the window is at most 1800 ticks
 *   Stop reason: none. A watch that cannot arm says why in the status's stage=.
 *   Status: hlw_status, one line; hlw_text, one row per write or execute trap. The probe logs neither. */

#include <tlhelp32.h>

/* ---- Rows and state ---- */

#define HLW_ROWS 4096u
#define HLW_FRAMES 14u
#define HLW_FIELDS 44u
typedef struct {
    uint64_t tick, value;
    uint32_t thread, rva, word, frames[HLW_FRAMES];
    unsigned count;
    uint64_t fields[HLW_FIELDS];
} hlw_row;
/* Written by the trapping thread, which reserves a row by the interlocked count; read by the UI thread. */
static hlw_row hlw_rows[HLW_ROWS];
static volatile LONG64 hlw_count;
/* The window, the watch entry, the watched words and the arming state (UI thread). */
static uint64_t hlw_first, hlw_last;
static unsigned hlw_index;
static unsigned char *hlw_hull, *hlw_shield, *hlw_object, *hlw_exec_at;
/* Execute mode: the 9.00 RVA of the call site register 2 traps at, 0 for write watches only. */
static uint32_t hlw_exec;
static int hlw_configured, hlw_armed;
static unsigned hlw_threads;
static void *hlw_veh;
static const char *hlw_stage = "idle";

/* ---- The trap ---- */

/* An address's RVA in X4's image, or all ones outside it. */
static uint32_t hlw_rva(uintptr_t at) {
    return at >= (uintptr_t)image && at < (uintptr_t)X4P(0x6fa9000) ? (uint32_t)(X4R(at)) : 0xffffffffu;
}
/* Windows calls it on the writing or trapping thread: one row for a hit of register 2 or 3. */
static LONG CALLBACK hlw_handler(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    CONTEXT *c = e->ContextRecord;
    const DWORD64 dr6 = c->Dr6;
    if (!(dr6 & 0xcu)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    /* An execute trap: only the watched object's calls are kept; the resume flag steps past the trap. */
    if (hlw_exec && (dr6 & 4u)) {
        c->EFlags |= 0x10000u;
        c->Dr6 = 0;
        if ((unsigned char *)(uintptr_t)c->Rbx != hlw_object) {
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        const LONG64 k = InterlockedIncrement64(&hlw_count) - 1;
        if (k >= 0 && k < (LONG64)HLW_ROWS) {
            hlw_row *r = &hlw_rows[k];
            uint64_t *f = r->fields;
            unsigned n = 0;
            memset(f, 0, sizeof(r->fields));
            r->tick = stats.issued;
            r->thread = GetCurrentThreadId();
            r->rva = hlw_rva((uintptr_t)c->Rip);
            r->word = 2u;
            r->count = 0;
            r->value = 0;
            unsigned char *s = (unsigned char *)(uintptr_t)c->R15, *rsp = (unsigned char *)(uintptr_t)c->Rsp,
                          *rbp = (unsigned char *)(uintptr_t)c->Rbp,
                          *tls = (unsigned char *)(uintptr_t)c->R13, *o = NULL;
            uintptr_t vt = 0;
            f[n++] = (uint64_t)(uintptr_t)s;
            memcpy(&f[n++], &c->Xmm6, 8);
            memcpy(&f[n++], &c->Xmm7, 8);
            /* the sensor and up to three of its parents: vtable RVA, ID */
            o = s;
            for (unsigned up = 0; up < 4u; up++) {
                vt = 0;
                uint64_t id = 0;
                if (o) {
                    read_local(o, &vt, 8);
                    read_local(o + 8, &id, 8);
                }
                f[n++] = vt ? hlw_rva(vt) : 0;
                f[n++] = id;
                unsigned char *next = NULL;
                if (o) {
                    read_local(o + 0x70, &next, 8);
                }
                o = next;
            }
            /* its owner: vtable RVA, ID */
            o = NULL;
            read_local(s + 0x120, &o, 8);
            vt = 0;
            {
                uint64_t id = 0;
                if (o) {
                    read_local(o, &vt, 8);
                    read_local(o + 8, &id, 8);
                }
                f[n++] = vt ? hlw_rva(vt) : 0;
                f[n++] = id;
            }
            static const unsigned offsets[] = {0xa8,  0xc0,  0x128, 0x138, 0x140, 0x148, 0x150, 0x160,
                                               0x168, 0x170, 0x178, 0x188, 0x190, 0x1b0, 0x1f8, 0x230};
            for (unsigned j = 0; j < sizeof(offsets) / sizeof(offsets[0]); j++) {
                read_local(s + offsets[j], &f[n++], 8);
            }
            static const int frame[] = {0x68, 0x70, 0x78};
            for (unsigned j = 0; j < 3u; j++) {
                read_local(rsp + frame[j], &f[n++], 8);
            }
            read_local(rbp - 0x80, &f[n++], 8);
            read_local(rbp - 0x78, &f[n++], 8);
            read_local(rbp + 0x10, &f[n++], 8);
            read_local(rbp + 0x18, &f[n++], 8);
            read_local(rbp + 0x1e0, &f[n++], 8);
            read_local(rbp + 0x1e8, &f[n++], 8);
            read_local(rbp + 0x20, &f[n++], 8);
            read_local(rbp + 0x28, &f[n++], 8);
            read_local(tls + 0x300, &f[n++], 8);
            read_local(tls + 0x328, &f[n++], 8);
            r->count = n; /* fields used */
        }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    const LONG64 i = InterlockedIncrement64(&hlw_count) - 1;
    if (i >= 0 && i < (LONG64)HLW_ROWS) {
        hlw_row *r = &hlw_rows[i];
        /* DR2 is the hull and DR3 the shield, except in execute mode, where DR3 is the hull */
        r->tick = stats.issued;
        r->thread = GetCurrentThreadId();
        r->rva = hlw_rva((uintptr_t)c->Rip);
        r->word = ((dr6 & 4u) || hlw_exec) ? 0u : 1u;
        r->count = 0;
        r->value = 0;
        read_local(r->word ? hlw_shield : hlw_hull, &r->value, 8);
        CONTEXT walk = *c;
        for (unsigned f = 0; f < HLW_FRAMES && walk.Rip; f++) {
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
            r->frames[r->count++] = hlw_rva((uintptr_t)walk.Rip);
        }
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

/* ---- Debug registers on every thread ---- */

/* Sets or clears registers 2 and 3 of one other thread, suspended meanwhile: 1 when done. */
static int hlw_set_thread(DWORD tid, int on) {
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
            if (on && hlw_exec) { /* register 2 executes at the call, register 3 the hull write */
                c.Dr2 = (DWORD64)(uintptr_t)hlw_exec_at;
                c.Dr7 |= 0x10u;
                c.Dr3 = (DWORD64)(uintptr_t)hlw_hull;
                c.Dr7 |= 0x40u | (1u << 28) | (2u << 30);
            } else if (on) { /* writes of 8 bytes */
                c.Dr2 = (DWORD64)(uintptr_t)hlw_hull;
                c.Dr7 |= 0x10u | (1u << 24) | (2u << 26);
                if (hlw_shield) {
                    c.Dr3 = (DWORD64)(uintptr_t)hlw_shield;
                    c.Dr7 |= 0x40u | (1u << 28) | (2u << 30);
                }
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
static volatile LONG hlw_helper_on;
static DWORD WINAPI hlw_helper(void *param) {
    return (DWORD)hlw_set_thread((DWORD)(uintptr_t)param, (int)hlw_helper_on);
}
/* Every thread of the process; the calling thread through a helper. The number of threads set. */
static unsigned hlw_set_all(int on) {
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    unsigned n = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        THREADENTRY32 t;
        t.dwSize = sizeof(t);
        if (Thread32First(snap, &t)) {
            do {
                if (t.th32OwnerProcessID == pid && t.th32ThreadID != self) {
                    n += (unsigned)hlw_set_thread(t.th32ThreadID, on);
                }
            } while (Thread32Next(snap, &t));
        }
        CloseHandle(snap);
    }
    InterlockedExchange(&hlw_helper_on, on);
    HANDLE helper = CreateThread(NULL, 0, hlw_helper, (void *)(uintptr_t)self, 0, NULL);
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

/* ---- Configure, arm and disarm ---- */

/* gate.health_watch: 1 when taken, or when a second call asks for the same watch. */
static int hlw_configure(unsigned index, uint64_t first, uint64_t last, uint32_t exec) {
    if (hlw_armed || !first || last <= first || last - first > 1800) {
        return 0;
    }
    if (hlw_configured) {
        return index == hlw_index && first == hlw_first && last == hlw_last && exec == hlw_exec;
    }
    hlw_index = index;
    hlw_first = first;
    hlw_last = last;
    hlw_exec = exec;
    hlw_hull = hlw_shield = hlw_object = NULL;
    hlw_count = 0;
    hlw_configured = 1;
    hlw_stage = "configured";
    return 1;
}
/* Each gate tick (UI thread): arm at first, clear at last. The object is found as world_health_row does. */
static void hlw_tick(uint64_t tick) {
    if (!hlw_configured) {
        return;
    }
    if (!hlw_armed && tick >= hlw_first && tick < hlw_last) {
        if (hlw_index >= world_hash_watch_count) {
            hlw_stage = "no_watch";
            hlw_configured = 0;
            return;
        }
        const world_hash_watch *watch = &world_hash_watches[hlw_index];
        void *map = NULL;
        uint64_t id = 0;
        unsigned char *group = NULL;
        if (!read_local(X4P(0x6cf1500), &map, 8) || !map || !watch->runtime) {
            hlw_stage = "unresolved";
            return;
        }
        unsigned char *object = ((world_hash_find_fn)(X4P(0xced70)))(map, watch->runtime, 4);
        if (!object || !read_local(object + 8, &id, 8) || id != watch->runtime) {
            hlw_stage = "gone";
            return;
        }
        hlw_hull = object + 0x280;
        hlw_object = object;
        hlw_exec_at = hlw_exec ? X4P(hlw_exec) : NULL;
        if (read_local(object + 0x290, &group, 8) && group) {
            hlw_shield = group + 0x68;
        }
        if (!hlw_veh) {
            hlw_veh = AddVectoredExceptionHandler(1, hlw_handler);
        }
        if (!hlw_veh) {
            hlw_stage = "handler";
            hlw_configured = 0;
            return;
        }
        hlw_threads = hlw_set_all(1);
        hlw_armed = 1;
        hlw_stage = "armed";
    } else if (hlw_armed && tick >= hlw_last) {
        hlw_set_all(0);
        hlw_armed = 0;
        hlw_configured = 0;
        hlw_stage = "done";
    }
}
/* At the stop: registers cleared, handler removed. */
static void hlw_restore(void) {
    if (hlw_armed) {
        hlw_set_all(0);
        hlw_armed = 0;
    }
    if (hlw_veh) {
        RemoveVectoredExceptionHandler(hlw_veh);
        hlw_veh = NULL;
    }
    hlw_configured = 0;
}

/* ---- Rows and status ---- */

/* One row: an execute trap's fields, or a write's value and caller chain, outermost last. */
static int hlw_text(uint64_t index, char *out, size_t cap) {
    const LONG64 count = InterlockedCompareExchange64(&hlw_count, 0, 0);
    if ((LONG64)index >= count || index >= HLW_ROWS) {
        return 0;
    }
    const hlw_row *r = &hlw_rows[index];
    if (r->word == 2u) {
        status_row row = status_begin(out, cap);
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_hex(&row, "thread", r->thread);
        status_hex(&row, "rva", r->rva);
        status_text(&row, "word", "exec");
        status_key(&row, "fields");
        for (unsigned f = 0; f < r->count && f < HLW_FIELDS && status_fits(&row); f++) {
            status_append_text(&row, f ? "," : "");
            status_append_hex_u64(&row, r->fields[f]);
        }
        return status_end(&row);
    }
    status_row row = status_begin(out, cap);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex(&row, "thread", r->thread);
    status_hex(&row, "rva", r->rva);
    status_text(&row, "word", r->word ? "shield" : "hull");
    status_hex64(&row, "value", r->value);
    status_key(&row, "chain");
    for (unsigned f = 0; f < r->count && status_fits(&row); f++) {
        status_append_text(&row, f ? "," : "");
        status_append_hex(&row, r->frames[f]);
    }
    return status_end(&row);
}
static int hlw_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_int(&row, "configured", hlw_configured);
    status_int(&row, "armed", hlw_armed);
    status_uint(&row, "index", hlw_index);
    status_hex(&row, "exec", hlw_exec);
    status_key(&row, "window");
    status_append_u64(&row, hlw_first);
    status_append_text(&row, "-");
    status_append_u64(&row, hlw_last);
    status_uint(&row, "threads", hlw_threads);
    status_i64(&row, "writes", InterlockedCompareExchange64(&hlw_count, 0, 0));
    status_hex_u64(&row, "hull", (unsigned long long)(uintptr_t)hlw_hull);
    status_hex_u64(&row, "shield", (unsigned long long)(uintptr_t)hlw_shield);
    status_text(&row, "stage", hlw_stage);
    return status_end(&row);
}
