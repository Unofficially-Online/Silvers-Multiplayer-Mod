/* FP env: one MXCSR value for every X4 thread, the one Linux uses: round to nearest, no flush to zero.
 * Windows X4 flushes to zero on its main thread only, so underflowing results differ by thread and platform.
 * Use it in every session; 'observe' only counts the values the threads have.
 * Turn on: native_gate_fp_env = 'default' (on by default) or 'observe'.
 * Limits: other threads are changed while suspended; a changed thread start hook pointer stops the gate.
 * History: docs/native/history/fp_env.md */

/* How it works.
 * At the arm every X4 thread gets the value: the UI thread directly, the others through SetThreadContext
 * while suspended. Threads started later get it from our wrapper of X4's thread start hook. Every gate frame
 * sets it again on the gate hook's thread if anything changed it. The first admitted frame and every 600
 * ticks check all other X4 threads. 'observe' writes nothing and only counts the values found. */

/* Entry points (callers in core/gate.c; the lua_* ones in lua/fp_env_lua.h).
 *   fpenv_arm(mode)          lua_fp_env, from the probe: UI thread, before the first admitted frame
 *   fpenv_tick(tick)         gate_tick_body, every gate tick; 0 stops the gate with FPENV_STOP_REASON
 *   fpenv_thread_start()     called by X4 through g_ThreadStartHook, once on every new X4 thread
 *   fpenv_owned()            gate_sites_owned / gate_sites_unowned: the hook pointer still ours
 *   fpenv_restore()          finish, at the stop: the hook pointer and the threads' values back
 *   fpenv_status(out, size)  lua_fp_env_status: the FP_ENV status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_fp_env  'default' (on in every session) | 'observe'
 * Stop reason FPENV_STOP_REASON: g_ThreadStartHook changed. */

/* ---- X4 facts, modes and limits ---- */

#define FPENV_STOP_REASON 158u
#define FPENV_HOOK_PTR X4_RVA_THREAD_START_HOOK_POINTER
#define FPENV_HOOK_FN 0x96350u
#define FPENV_TARGET 0x1f80u
#define FPENV_CONTROL 0xffc0u
#define FPENV_SAMPLE_TICKS 600u
#define FPENV_MAX_RECORDS 1024u
enum {
    FPENV_OFF,
    FPENV_DEFAULT,
    FPENV_OBSERVE
};

/* ---- State ---- */

typedef void (*fpenv_hook_fn)(void);
typedef struct {
    DWORD id;
    unsigned before;
} fpenv_record;
static int fpenv_mode, fpenv_installed, fpenv_restored;
static unsigned fpenv_ui_before, fpenv_threads, fpenv_set_at_arm, fpenv_mismatch_at_arm, fpenv_record_count;
static fpenv_record fpenv_records[FPENV_MAX_RECORDS];
static uint64_t fpenv_last_sample;
static volatile LONG64 fpenv_repairs_ui, fpenv_repairs_worker, fpenv_started, fpenv_samples, fpenv_failures;
static unsigned fpenv_values[8], fpenv_counts[8], fpenv_value_kinds;
static const char *fpenv_stage = "idle";

/* ---- MXCSR: volatile asm with a memory clobber, never the intrinsics ---- */

static unsigned fpenv_getcsr(void) {
    unsigned c;
    __asm__ __volatile__("stmxcsr %0" : "=m"(c) : : "memory");
    return c;
}
static void fpenv_setcsr(unsigned c) {
    __asm__ __volatile__("ldmxcsr %0" : : "m"(c) : "memory");
}
/* Control bits to the target, sticky flags kept. */
static unsigned fpenv_fixed(unsigned csr) {
    return FPENV_TARGET | (csr & 0x3fu);
}
static void fpenv_count_value(unsigned csr) {
    unsigned v = csr & FPENV_CONTROL;
    for (unsigned i = 0; i < fpenv_value_kinds; i++) {
        if (fpenv_values[i] == v) {
            ++fpenv_counts[i];
            return;
        }
    }
    if (fpenv_value_kinds < 8) {
        fpenv_values[fpenv_value_kinds] = v;
        fpenv_counts[fpenv_value_kinds++] = 1;
    }
}

/* ---- Thread start hook and pins ---- */

/* g_ThreadStartHook replacement: X4's own hook first, then the MXCSR. */
static void fpenv_thread_start(void) {
    ((fpenv_hook_fn)(void *)(X4P(FPENV_HOOK_FN)))();
    fpenv_setcsr(fpenv_fixed(fpenv_getcsr()));
    InterlockedIncrement64(&fpenv_started);
}
static int fpenv_pins(void) {
    return hash_ok(X4P(FPENV_HOOK_FN), 0x51,
                   "751bc3b0baf522294d6d0267de55e00ac2f3a5b86471977f4b9ddf4427ed88f8") &&
           hash_ok(X4P(0x14b7740), 0x7d,
                   "cc0621b1d70386cded5da0181270d6ac97940f66e3c6f068b12fe62fc7093ba9") &&
           hash_ok(X4P(0x14dd0e0), 0x2f, "4e854bc748c147ca62476657c7ffa9208b1ee62cf28b89c8729ef2e5592ad72f");
}

/* ---- Other threads ---- */

/* A thread of X4.exe: its Win32 start address lies in the image. */
static int fpenv_is_x4_thread(HANDLE thread) {
    typedef LONG(WINAPI * query_fn)(HANDLE, int, void *, ULONG, ULONG *);
    static query_fn query;
    if (!query) {
        query = (query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread");
    }
    void *start = NULL;
    if (!query || query(thread, 9 /* ThreadQuerySetWin32StartAddress */, &start, sizeof(start), NULL) < 0) {
        return 0;
    }
    return (unsigned char *)start >= image && (unsigned char *)start < X4P(0x6fa9000);
}
/* With the other threads suspended (pmath_freeze): read, and in 'default' set, each X4 thread's MXCSR.
 * record: keep the values found (at the arm, for the restore). */
static unsigned fpenv_visit(int write, int record) {
    unsigned changed = 0;
    fpenv_threads = 0;
    for (unsigned t = 0; t < pmath_frozen_count; t++) {
        if (!fpenv_is_x4_thread(pmath_frozen[t])) {
            continue;
        }
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL | CONTEXT_FLOATING_POINT;
        if (!GetThreadContext(pmath_frozen[t], &c)) {
            InterlockedIncrement64(&fpenv_failures);
            continue;
        }
        ++fpenv_threads;
        fpenv_count_value(c.MxCsr);
        if (record && fpenv_record_count < FPENV_MAX_RECORDS) {
            fpenv_records[fpenv_record_count++] = (fpenv_record){pmath_frozen_ids[t], c.MxCsr};
        }
        if (!write || (c.MxCsr & FPENV_CONTROL) == FPENV_TARGET) {
            continue;
        }
        c.MxCsr = fpenv_fixed(c.MxCsr);
        c.FltSave.MxCsr = c.MxCsr;
        c.ContextFlags = CONTEXT_FLOATING_POINT;
        if (SetThreadContext(pmath_frozen[t], &c)) {
            ++changed;
        } else {
            InterlockedIncrement64(&fpenv_failures);
        }
    }
    return changed;
}

/* ---- Hook state, arm and tick ---- */

/* 0 X4's hook, 1 ours, -1 anything else or unreadable. */
static int fpenv_hook_state(void) {
    void *now = NULL;
    if (!read_local(X4P(FPENV_HOOK_PTR), &now, 8)) {
        return -1;
    }
    if (now == (void *)(X4P(FPENV_HOOK_FN))) {
        return 0;
    }
    return now == (void *)fpenv_thread_start ? 1 : -1;
}
/* UI thread, before the first admitted frame. */
static int fpenv_arm(int mode) {
    if (fpenv_installed) {
        return stats.active && fpenv_mode == mode;
    }
    if (mode != FPENV_DEFAULT && mode != FPENV_OBSERVE) {
        return 0;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        fpenv_stage = "state";
        return 0;
    }
    if (!fpenv_pins() || fpenv_hook_state() != 0) {
        fpenv_stage = "pins";
        return 0;
    }
    fpenv_value_kinds = 0;
    fpenv_record_count = 0;
    fpenv_failures = 0;
    fpenv_restored = 0;
    fpenv_ui_before = fpenv_getcsr();
    fpenv_count_value(fpenv_ui_before);
    if (!pmath_freeze()) {
        fpenv_stage = "freeze";
        return 0;
    }
    fpenv_set_at_arm = fpenv_visit(mode == FPENV_DEFAULT, 1);
    int hooked = mode != FPENV_DEFAULT ||
                 InterlockedCompareExchangePointer(
                         (void *volatile *)(X4P(FPENV_HOOK_PTR)), (void *)fpenv_thread_start,
                         (void *)(X4P(FPENV_HOOK_FN))) == (void *)(X4P(FPENV_HOOK_FN));
    pmath_thaw();
    if (!hooked) {
        fpenv_stage = "hook";
        return 0;
    }
    fpenv_mismatch_at_arm = 0;
    for (unsigned i = 0; i < fpenv_value_kinds; i++) {
        if (fpenv_values[i] != FPENV_TARGET) {
            fpenv_mismatch_at_arm += fpenv_counts[i];
        }
    }
    if (mode == FPENV_DEFAULT) {
        fpenv_setcsr(fpenv_fixed(fpenv_ui_before));
    }
    fpenv_mode = mode;
    fpenv_installed = 1;
    fpenv_last_sample = 0;
    fpenv_stage = "armed";
    return 1;
}
/* Before each gate frame, on the gate hook's thread: this thread's value, and every 600 ticks the other X4
 * threads. 0 stops the gate: the hook pointer changed. */
static int fpenv_tick(uint64_t tick) {
    if (!fpenv_installed) {
        return 1;
    }
    if (fpenv_mode == FPENV_DEFAULT) {
        if (fpenv_hook_state() != 1) {
            fpenv_stage = "hook_changed";
            InterlockedIncrement64(&fpenv_failures);
            return 0;
        }
        unsigned csr = fpenv_getcsr();
        if ((csr & FPENV_CONTROL) != FPENV_TARGET) {
            fpenv_setcsr(fpenv_fixed(csr));
            InterlockedIncrement64(&fpenv_repairs_ui);
        }
    }
    /* Not during the load: its asset loader race is timing sensitive (determinism/physics/shape_order.h). */
    if (tick && (!InterlockedCompareExchange64(&fpenv_samples, 0, 0) ||
                 tick >= fpenv_last_sample + FPENV_SAMPLE_TICKS)) {
        fpenv_last_sample = tick;
        if (pmath_freeze()) {
            unsigned changed = fpenv_visit(fpenv_mode == FPENV_DEFAULT, 0);
            pmath_thaw();
            InterlockedAdd64(&fpenv_repairs_worker, changed);
            InterlockedIncrement64(&fpenv_samples);
        }
    }
    return 1;
}
static int fpenv_owned(void) {
    return !fpenv_installed || fpenv_mode != FPENV_DEFAULT || fpenv_hook_state() == 1;
}

/* ---- Restore ---- */

/* The recorded control bits back on the threads that still run (only those the arm changed); the calling
 * thread directly. */
static unsigned fpenv_restore_threads(void) {
    unsigned restored = 0;
    for (unsigned r = 0; r < fpenv_record_count; r++) {
        if (fpenv_records[r].id == GetCurrentThreadId() &&
            (fpenv_records[r].before & FPENV_CONTROL) != FPENV_TARGET) {
            fpenv_setcsr((fpenv_getcsr() & 0x3fu) | (fpenv_records[r].before & FPENV_CONTROL));
            ++restored;
        }
    }
    if (!pmath_freeze()) {
        return restored;
    }
    for (unsigned t = 0; t < pmath_frozen_count; t++) {
        for (unsigned r = 0; r < fpenv_record_count; r++) {
            if (fpenv_records[r].id != pmath_frozen_ids[t] ||
                (fpenv_records[r].before & FPENV_CONTROL) == FPENV_TARGET) {
                continue;
            }
            CONTEXT c;
            memset(&c, 0, sizeof(c));
            c.ContextFlags = CONTEXT_FLOATING_POINT;
            if (GetThreadContext(pmath_frozen[t], &c)) {
                c.MxCsr = (c.MxCsr & 0x3fu) | (fpenv_records[r].before & FPENV_CONTROL);
                c.FltSave.MxCsr = c.MxCsr;
                if (SetThreadContext(pmath_frozen[t], &c)) {
                    ++restored;
                }
            }
        }
    }
    pmath_thaw();
    return restored;
}
static void fpenv_restore(void) {
    if (!fpenv_installed) {
        return;
    }
    if (fpenv_mode == FPENV_DEFAULT) {
        if (InterlockedCompareExchangePointer((void *volatile *)(X4P(FPENV_HOOK_PTR)),
                                              (void *)(X4P(FPENV_HOOK_FN)),
                                              (void *)fpenv_thread_start) != (void *)fpenv_thread_start) {
            fpenv_stage = "restore_foreign";
            return;
        }
        if (GetCurrentThreadId() == ui_thread) {
            fpenv_setcsr((fpenv_getcsr() & 0x3fu) | (fpenv_ui_before & FPENV_CONTROL));
        }
        fpenv_restore_threads();
    }
    fpenv_installed = 0;
    fpenv_restored = 1;
    fpenv_stage = "restored";
}

/* ---- Status row ---- */

static int fpenv_status(char *out, size_t capacity) {
    char values[160];
    int k = 0;
    values[0] = 0;
    for (unsigned i = 0; i < fpenv_value_kinds && k < (int)sizeof(values) - 16; i++) {
        k += snprintf(values + k, sizeof(values) - (size_t)k, "%s%04x:%u", i ? "," : "", fpenv_values[i],
                      fpenv_counts[i]);
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", fpenv_installed);
    status_text(&row, "mode",
                fpenv_mode == FPENV_DEFAULT   ? "default"
                : fpenv_mode == FPENV_OBSERVE ? "observe"
                                              : "off");
    status_hex_digits(&row, "ui_before", fpenv_ui_before, 4);
    status_uint(&row, "threads", fpenv_threads);
    status_text(&row, "values", fpenv_value_kinds ? values : "-");
    status_uint(&row, "set_at_arm", fpenv_set_at_arm);
    status_uint(&row, "mismatch_at_arm", fpenv_mismatch_at_arm);
    status_i64(&row, "started", fpenv_started);
    status_i64(&row, "repairs_ui", fpenv_repairs_ui);
    status_i64(&row, "repairs_worker", fpenv_repairs_worker);
    status_i64(&row, "samples", fpenv_samples);
    status_int(&row, "restored", fpenv_restored);
    status_text(&row, "stage", fpenv_stage);
    status_i64(&row, "failures", fpenv_failures);
    return status_end(&row);
}
