/* Draw watch: names the code that draws from a random word that should be keyed (diagnostic).
 * Many of X4's draws are inlined, so there is no call to hook: a write breakpoint on the word catches them.
 * Use it when one client takes a draw the other does not, inside a ship's scope or at frame level.
 * Turn on: native_gate_draw_watch = {saved IDs} or native_gate_draw_watch_frame = true, both off by default.
 * Limits: costs a kernel round trip per store and can change thread timing. Takes debug register 0.
 * History: docs/native/history/draw_watch.md */

/* How it works.
 * While a watched ship's keyed scope is open on the MoveWorker (ship mode), or from the frame's seed to the
 * probe's read (frame mode), debug register 0 holds a write breakpoint on the thread's random word. A raised
 * exception lets this module's vectored handler load the register into the thread's context. Each store then
 * traps after the storing instruction, and the handler keeps a row with six callers. In frame mode a store is
 * a row only when it is a draw at frame level. A single step outside an open scope is a stray, cleared. */

/* Entry points (callers named).
 * The gate.* methods are in diagnostics/watches/lua/draw_watch_lua.h.
 *   dw_add(saved)              lua_draw_watch_add: up to four ships, before arming
 *   dw_arm()                   lua_draw_watch: ship mode, before the first admitted step
 *   dw_frame_arm()             lua_draw_watch_frame: frame mode, before the first admitted step
 *   dw_scope(open, id, word)   determinism/random/actor_all.h ship scope (actor_all_ship_watch), MoveWorker
 *   dw_frame_begin(word)       core/gate.c, where the path release seeds the frame's word (seed_rng)
 *   dw_frame_end()             lua_draw_watch_frame_end: the probe, before it reads the word
 *   dw_check()                 core/gate.c every gate tick: no breakpoint left set, else stop 141
 *   dw_stop()                  core/gate.c finish(), at the stop
 *   dw_row, dw_stray_row       Lua: DRAW_WATCH_ROW and DRAW_WATCH_STRAY rows
 *   dw_status(out, size)       lua_draw_watch_status */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_draw_watch         diagnostic, off: up to four saved IDs; needs native_gate_actor_rng_all
 *   native_gate_draw_watch_frame   diagnostic, off: true; needs native_gate_seed_rng, not with the list above
 *   Stop reason: DW_STOP_REASON, a breakpoint left set or the self test failed.
 *   Status: dw_status, logged as DRAW_WATCH_STOP; dw_row and dw_stray_row, the two row kinds. */

/* ---- Constants, rows and state ---- */

#define DW_SET_CODE 0xE0445753u /* raised to load or clear Dr0/Dr7 */
#define DW_IDS 4u
/* callers kept per row: the player's sound path down to the draw is six frames deep */
#define DW_CHAIN 6u
#define DW_RING 4096u
#define DW_STOP_REASON 141u
#define DW_STRAY_RING 64u
enum {
    DW_STRAY_MINE = 1,
    DW_STRAY_ACTIVE = 2,
    DW_STRAY_ARMED = 4,
    DW_STRAY_ADMITTED = 8
};
typedef struct {
    uint64_t tick, id, word;
    uint32_t ordinal, rip, chain[DW_CHAIN];
    unsigned char kind[1 + DW_CHAIN];
} dw_row_t;
/* The rings: the handler writes, the UI thread reads. A stray row keeps flags in ordinal, Dr6 in word. */
static dw_row_t dw_ring[DW_RING], dw_stray_ring[DW_STRAY_RING];
static volatile LONG64 dw_rows, dw_failures;
/* The watched ships and the open scope: the probe's arming, then the MoveWorker and its handler. */
static uint64_t dw_ids[DW_IDS], dw_current;
static volatile uint64_t *dw_target; /* the watched word (also during the self test) */
static unsigned dw_id_count, dw_ordinal;
static PVOID dw_handle;
static int dw_armed, dw_proven;
static volatile LONG dw_active, dw_selftest;
static volatile DWORD dw_thread; /* the thread that last held the breakpoint */
static uint64_t dw_scopes, dw_stores, dw_selftest_hits;
/* Frame mode: armed, the frame's word as seeded, its last value, the frame-level draws (MoveWorker). */
static int dw_frame_armed;
static uint64_t dw_frame_base, dw_frame_prev, dw_frame_draws;
/* Strays and foreign debug state: the handler, any thread, interlocked. */
static volatile LONG64 dw_foreign_dr, dw_strays, dw_stray_b0, dw_stray_b123, dw_stray_bs, dw_stray_none,
        dw_stray_armed, dw_stray_other, dw_stray_admitted, dw_stray_rows;
/* The first foreign context: its path ('s' set, 't' step), 0x100 when it claims debug registers;
 * then Dr1-Dr3 and Dr7. */
static uint64_t dw_foreign_first[5];
static uintptr_t dw_module_base, dw_module_size; /* this module's image, for 'g' places (install) */
static const char *dw_stage = "idle";

/* ---- Where an address is ---- */

/* Image RVA ('i'), offset in this module ('g') or low 32 bits ('x'). */
static uint32_t dw_place(uint64_t address, unsigned char *kind) {
    if (address >= (uint64_t)(uintptr_t)image && address < (uint64_t)(uintptr_t)(X4P(0x6fa9000))) {
        *kind = 'i';
        return (uint32_t)(X4R(address));
    }
    if (dw_module_base && address >= dw_module_base && address < dw_module_base + dw_module_size) {
        *kind = 'g';
        return (uint32_t)(address - dw_module_base);
    }
    *kind = 'x';
    return (uint32_t)address;
}
/* rip and six callers of the context. */
static void dw_unwind(const CONTEXT *context, dw_row_t *r) {
    r->rip = dw_place(context->Rip, &r->kind[0]);
    CONTEXT c = *context;
    for (unsigned i = 0; i < DW_CHAIN; i++) {
        DWORD64 base = 0;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, NULL);
        if (f) {
            PVOID data = NULL;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, NULL);
        } else {
            DWORD64 ret = 0;
            if (!read_local((void *)(uintptr_t)c.Rsp, &ret, 8)) {
                break;
            }
            c.Rip = ret;
            c.Rsp += 8;
        }
        if (!c.Rip) {
            break;
        }
        r->chain[i] = dw_place(c.Rip, &r->kind[1 + i]);
    }
}

/* ---- Rows ---- */

/* A store of the open scope: one row. */
static void dw_record(const CONTEXT *context) {
    dw_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.id = dw_current;
    r.ordinal = ++dw_ordinal;
    r.word = dw_target ? *dw_target : 0; /* the open scope's own word: no system call in the handler */
    dw_unwind(context, &r);
    LONG64 index = InterlockedIncrement64(&dw_rows) - 1;
    dw_ring[(uint64_t)index % DW_RING] = r;
}
/* Classify a stray before its breakpoint is cleared; sample a row. */
static void dw_stray(const CONTEXT *c, int mine) {
    LONG64 n = InterlockedIncrement64(&dw_strays);
    unsigned flags = (mine ? DW_STRAY_MINE : 0) |
                     (InterlockedCompareExchange(&dw_active, 0, 0) ? DW_STRAY_ACTIVE : 0) |
                     ((c->Dr7 & 1) && ((c->Dr7 >> 16) & 0xfu) == 9u ? DW_STRAY_ARMED : 0) |
                     (stats.active && boot_phase == 3 && stats.issued ? DW_STRAY_ADMITTED : 0);
    if (c->Dr6 & 1) {
        InterlockedIncrement64(&dw_stray_b0);
    }
    if (c->Dr6 & 0xe) {
        InterlockedIncrement64(&dw_stray_b123);
    }
    if (c->Dr6 & 0x4000) {
        InterlockedIncrement64(&dw_stray_bs);
    }
    if (!(c->Dr6 & 0x400f)) {
        InterlockedIncrement64(&dw_stray_none);
    }
    if (flags & DW_STRAY_ARMED) {
        InterlockedIncrement64(&dw_stray_armed);
    }
    if (!mine) {
        InterlockedIncrement64(&dw_stray_other);
    }
    if (flags & DW_STRAY_ADMITTED) {
        InterlockedIncrement64(&dw_stray_admitted);
    }
    if (n > 16 && (n - 16) % 1024) {
        return;
    }
    dw_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.id = (uint64_t)n;
    r.ordinal = flags;
    r.word = c->Dr6;
    dw_unwind(c, &r);
    LONG64 index = InterlockedIncrement64(&dw_stray_rows) - 1;
    dw_stray_ring[(uint64_t)index % DW_STRAY_RING] = r;
}

/* ---- Debug registers in a context ---- */

/* Breakpoint 0 on address (write, 8 bytes), or none for 0. Every debug register is written: the record's own
 * debug fields may be garbage. */
static void dw_load(CONTEXT *c, DWORD64 address) {
    c->Dr0 = address;
    c->Dr1 = c->Dr2 = c->Dr3 = 0;
    c->Dr6 = 0;
    c->Dr7 = address ? 1u | (1u << 16) | (2u << 18) : 0; /* L0, RW0 = write, LEN0 = 8 bytes */
    c->ContextFlags |= CONTEXT_DEBUG_REGISTERS;
}
/* Breakpoint 0 in this module's pattern: hit (Dr6 B0) or enabled as L0, write, 8 bytes. */
static int dw_ours(const CONTEXT *c) {
    return (c->Dr6 & 1) || ((c->Dr7 & 1) && ((c->Dr7 >> 16) & 0xfu) == 9u);
}
/* Debug state this module never loads: Dr1-Dr3 or Dr7 bits beside breakpoint 0's (0x400 reads as set). */
static int dw_foreign(const CONTEXT *c) {
    return c->Dr1 || c->Dr2 || c->Dr3 || (c->Dr7 & ~(DWORD64)(3u | (0xfu << 16) | 0x400u));
}
/* Counts a foreign context and keeps the first one. */
static void dw_note_foreign(const CONTEXT *c, unsigned path) {
    if (InterlockedIncrement64(&dw_foreign_dr) != 1) {
        return;
    }
    dw_foreign_first[0] =
            path | ((c->ContextFlags & CONTEXT_DEBUG_REGISTERS) == CONTEXT_DEBUG_REGISTERS ? 0x100u : 0);
    dw_foreign_first[1] = c->Dr1;
    dw_foreign_first[2] = c->Dr2;
    dw_foreign_first[3] = c->Dr3;
    dw_foreign_first[4] = c->Dr7;
}

/* ---- Frame mode's draw test ---- */

/* A store in frame mode: a draw at frame level (one PCG step from the frame's word), or a keyed scope's. */
static int dw_frame_keep(uint64_t now) {
    uint64_t next = dw_frame_base * 0x5851f42d4c957f2dULL + 0x14057b7ef767814fULL;
    next = (next >> 30) | (next << 34);
    const int draw = dw_frame_prev == dw_frame_base && now == next;
    dw_frame_prev = now;
    if (draw) {
        dw_frame_base = now;
        ++dw_frame_draws;
    }
    return draw;
}

/* ---- The handler ---- */

/* A raised set or clear loads the registers; a single step is a store, or a stray to clear. */
static LONG dw_exception(EXCEPTION_POINTERS *ep) {
    EXCEPTION_RECORD *e = ep->ExceptionRecord;
    CONTEXT *c = ep->ContextRecord;
    if (e->ExceptionCode == DW_SET_CODE && e->NumberParameters == 1) {
        if (dw_foreign(c)) {
            dw_note_foreign(c, 's');
        }
        dw_load(c, (DWORD64)e->ExceptionInformation[0]);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (e->ExceptionCode != EXCEPTION_SINGLE_STEP) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    int mine = GetCurrentThreadId() == dw_thread;
    if (mine && dw_foreign(c)) {
        dw_note_foreign(c, 't');
    }
    if (mine && dw_target &&
        (InterlockedCompareExchange(&dw_active, 0, 0) || InterlockedCompareExchange(&dw_selftest, 0, 0))) {
        /* Only a breakpoint 0 hit is a store; any other single step is a stray and the watch goes on. */
        if (!(c->Dr6 & 1)) {
            dw_stray(c, mine);
            dw_load(c, (DWORD64)(uintptr_t)dw_target);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        if (dw_selftest) {
            ++dw_selftest_hits;
        } else {
            ++dw_stores;
            if (!dw_frame_armed || dw_frame_keep(*dw_target)) {
                dw_record(c);
            }
        }
        /* re-armed explicitly: the record need not carry the debug registers */
        dw_load(c, (DWORD64)(uintptr_t)dw_target);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    /* a stray: cleared, and the watch goes on */
    if (mine || dw_ours(c)) {
        dw_stray(c, mine);
        dw_load(c, 0);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
/* The interrupted code sees its own last-error value again. */
static LONG CALLBACK dw_handler(EXCEPTION_POINTERS *ep) {
    DWORD error = GetLastError();
    LONG result = dw_exception(ep);
    SetLastError(error);
    return result;
}
/* Loads breakpoint 0 on address, or clears it for NULL, through the handler. */
static void dw_set(volatile void *address) {
    ULONG_PTR p = (ULONG_PTR)address;
    RaiseException(DW_SET_CODE, 0, 1, &p);
}
/* A real store for the self test, never inlined. */
static __attribute__((noinline)) void dw_store(volatile uint64_t *word, uint64_t value) {
    *word = value;
}
/* Prove the mechanism on this thread: one store caught, none after the clear. */
static int dw_self_test(void) {
    volatile uint64_t probe = 0;
    dw_thread = GetCurrentThreadId();
    dw_selftest_hits = 0;
    dw_target = &probe;
    InterlockedExchange(&dw_selftest, 1);
    dw_set(&probe);
    dw_store(&probe, 1);
    dw_set(NULL);
    dw_store(&probe, 2);
    InterlockedExchange(&dw_selftest, 0);
    dw_target = NULL;
    return dw_selftest_hits == 1 && probe == 2;
}

/* ---- Ship mode ---- */

/* The scope observer: set on open, clear before the caller's word is restored.
 * Only in admitted frames on the MoveWorker. */
static void dw_scope(int open, uint64_t id, uint64_t *rng) {
    if (open > 0) {
        if (!dw_armed || !stats.active || (boot_mode && boot_phase != 3) || !stats.issued ||
            GetCurrentThreadId() != ui_thread) {
            return;
        }
        unsigned i = 0;
        while (i < dw_id_count && dw_ids[i] != id) {
            ++i;
        }
        if (i == dw_id_count || !rng || InterlockedCompareExchange(&dw_active, 0, 0) ||
            InterlockedCompareExchange64(&dw_failures, 0, 0)) {
            return;
        }
        if (!dw_proven) {
            if (!dw_self_test()) {
                dw_stage = "self_test";
                InterlockedIncrement64(&dw_failures);
                return;
            }
            dw_proven = 1;
        }
        dw_thread = GetCurrentThreadId();
        dw_current = id;
        dw_ordinal = 0;
        ++dw_scopes;
        dw_target = rng;
        InterlockedExchange(&dw_active, 1);
        dw_set(rng);
    } else if (InterlockedCompareExchange(&dw_active, 0, 0) && id == dw_current &&
               GetCurrentThreadId() == dw_thread) {
        /* While an exception unwinds no exception is raised: the next store is a stray and clears it. */
        if (!open) {
            dw_set(NULL);
        }
        InterlockedExchange(&dw_active, 0);
        dw_target = NULL;
    }
}
/* One more watched ship, before arming: 1 when taken. */
static int dw_add(uint64_t saved) {
    if (!saved || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    /* The probe arms again after the loading UI reload: an ID already watched is accepted. */
    for (unsigned i = 0; i < dw_id_count; i++) {
        if (dw_ids[i] == saved) {
            return 1;
        }
    }
    if (dw_armed || dw_id_count >= DW_IDS) {
        return 0;
    }
    dw_ids[dw_id_count++] = saved;
    return 1;
}

/* ---- Install and arm ---- */

/* This module's image for the rows, the handler (once, never removed), and fresh counters. */
static int dw_install(void) {
    HMODULE self = NULL;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)(void *)dw_handler, &self) &&
        self) {
        const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)self;
        const IMAGE_NT_HEADERS64 *nt =
                (const IMAGE_NT_HEADERS64 *)((const unsigned char *)self + dos->e_lfanew);
        dw_module_base = (uintptr_t)self;
        dw_module_size = nt->OptionalHeader.SizeOfImage;
    }
    if (!dw_handle) {
        dw_handle = AddVectoredExceptionHandler(1, dw_handler);
    }
    if (!dw_handle) {
        dw_stage = "handler";
        return 0;
    }
    dw_rows = dw_failures = dw_strays = dw_foreign_dr = 0;
    dw_scopes = dw_stores = 0;
    memset(dw_foreign_first, 0, sizeof(dw_foreign_first));
    dw_stray_b0 = dw_stray_b123 = dw_stray_bs = dw_stray_none = dw_stray_armed = dw_stray_other =
            dw_stray_admitted = dw_stray_rows = 0;
    dw_active = 0;
    dw_proven = 0;
    dw_thread = 0;
    return 1;
}
/* After native_gate_actor_rng_all, before the first admitted frame: no debug
 * register is touched here; the first admitted watched scope proves the mechanism. */
static int dw_arm(void) {
    if (dw_armed) {
        return 1;
    }
    if (dw_frame_armed || !dw_id_count || !actor_all_on() || !stats.active || (boot_mode && boot_phase) ||
        stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!dw_install()) {
        return 0;
    }
    actor_all_ship_watch = dw_scope;
    dw_armed = 1;
    dw_stage = "armed";
    return 1;
}
/* Frame mode: the same promises; the first frame proves the mechanism. */
static int dw_frame_arm(void) {
    if (dw_frame_armed) {
        return 1;
    }
    if (dw_armed || dw_id_count || !stats.active || (boot_mode && boot_phase) || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!dw_install()) {
        return 0;
    }
    dw_frame_draws = 0;
    dw_frame_armed = 1;
    dw_stage = "armed_frame";
    return 1;
}

/* ---- Frame mode ---- */

/* The probe's update starts: the frame's breakpoint is cleared. */
static void dw_frame_end(void) {
    if (!dw_frame_armed || !InterlockedCompareExchange(&dw_active, 0, 0) ||
        GetCurrentThreadId() != dw_thread) {
        return;
    }
    dw_set(NULL);
    InterlockedExchange(&dw_active, 0);
    dw_target = NULL;
}
/* Where path_release has just written the frame's seed: admitted frames on the MoveWorker.
 * A frame without a probe update ends here. */
static void dw_frame_begin(uint64_t *word) {
    if (!dw_frame_armed || !stats.active || (boot_mode && boot_phase != 3) || !stats.issued ||
        GetCurrentThreadId() != ui_thread || InterlockedCompareExchange64(&dw_failures, 0, 0)) {
        return;
    }
    dw_frame_end();
    if (!dw_proven) {
        if (!dw_self_test()) {
            dw_stage = "self_test";
            InterlockedIncrement64(&dw_failures);
            return;
        }
        dw_proven = 1;
    }
    dw_thread = GetCurrentThreadId();
    dw_current = 0;
    dw_ordinal = 0;
    ++dw_scopes;
    dw_target = word;
    dw_frame_base = dw_frame_prev = *word;
    InterlockedExchange(&dw_active, 1);
    dw_set(word);
}

/* ---- Tick check and stop ---- */

/* Main-thread tick check: no breakpoint may outlive its scope (a frame's stays open across this check). */
static int dw_check(void) {
    if (!dw_frame_armed && InterlockedCompareExchange(&dw_active, 0, 0)) {
        dw_stage = "left_set";
        InterlockedIncrement64(&dw_failures);
    }
    return !InterlockedCompareExchange64(&dw_failures, 0, 0);
}
/* At the stop: the observer off, an open breakpoint cleared. */
static void dw_stop(void) {
    if (!dw_armed && !dw_frame_armed) {
        return;
    }
    if (dw_armed) {
        actor_all_ship_watch = NULL;
    }
    if (InterlockedCompareExchange(&dw_active, 0, 0) && GetCurrentThreadId() == dw_thread) {
        dw_set(NULL);
        InterlockedExchange(&dw_active, 0);
        dw_target = NULL;
    } else if (dw_frame_armed) {
        InterlockedExchange(&dw_active, 0); /* nobody else closes a frame's */
    }
    /* The handler stays registered: a breakpoint still set on another thread is cleared as a stray. */
    dw_armed = 0;
    dw_frame_armed = 0;
    dw_stage = "stopped";
}

/* ---- Rows and status text ---- */

/* One DRAW_WATCH_ROW: the store's ordinal in its scope, rip and chain as places, the word stored. */
static int dw_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&dw_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)DW_RING && index < (uint64_t)(count - (LONG64)DW_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const dw_row_t *r = &dw_ring[index % DW_RING];
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "id", r->id);
    status_uint(&row, "store", r->ordinal);
    status_key(&row, "rip");
    status_append_char(&row, r->kind[0] ? r->kind[0] : '-');
    status_append_hex_digits(&row, r->rip, 8);
    status_key(&row, "chain");
    for (unsigned i = 0; status_fits(&row) && i < DW_CHAIN; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_char(&row, r->kind[1 + i] ? r->kind[1 + i] : '-');
        status_append_hex_digits(&row, r->chain[i], 8);
    }
    status_hex64(&row, "word", r->word);
    return status_end(&row);
}
/* index= the stray's number, flags (DW_STRAY_*), Dr6, rip and chain. */
static int dw_stray_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&dw_stray_rows, 0, 0);
    status_row status = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)DW_STRAY_RING && index < (uint64_t)(count - (LONG64)DW_STRAY_RING)) {
        status_u64(&status, "row", index);
        status_text(&status, "evicted", "1");
        return status_end(&status);
    }
    const dw_row_t *r = &dw_stray_ring[index % DW_STRAY_RING];
    status_u64(&status, "row", index);
    status_u64(&status, "stray", r->id);
    status_u64(&status, "tick", r->tick);
    status_uint(&status, "mine", !!(r->ordinal & DW_STRAY_MINE));
    status_uint(&status, "active", !!(r->ordinal & DW_STRAY_ACTIVE));
    status_uint(&status, "armed", !!(r->ordinal & DW_STRAY_ARMED));
    status_uint(&status, "admitted", !!(r->ordinal & DW_STRAY_ADMITTED));
    status_hex_u64(&status, "dr6", r->word);
    status_key(&status, "rip");
    status_append_char(&status, r->kind[0] ? r->kind[0] : '-');
    status_append_hex_digits(&status, r->rip, 8);
    status_key(&status, "chain");
    for (unsigned i = 0; status_fits(&status) && i < DW_CHAIN; i++) {
        status_append_text(&status, i ? "," : "");
        status_append_char(&status, r->kind[1 + i] ? r->kind[1 + i] : '-');
        status_append_hex_digits(&status, r->chain[i], 8);
    }
    return status_end(&status);
}
static int dw_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", dw_armed);
    status_uint(&row, "ids", dw_id_count);
    status_int(&row, "proven", dw_proven);
    status_u64(&row, "scopes", dw_scopes);
    status_u64(&row, "stores", dw_stores);
    status_i64(&row, "rows", dw_rows);
    status_int(&row, "active", dw_active);
    status_i64(&row, "strays", dw_strays);
    status_text(&row, "stage", dw_stage);
    status_i64(&row, "failures", dw_failures);
    status_i64(&row, "stray_b0", dw_stray_b0);
    status_i64(&row, "stray_b123", dw_stray_b123);
    status_i64(&row, "stray_bs", dw_stray_bs);
    status_i64(&row, "stray_none", dw_stray_none);
    status_i64(&row, "stray_armed", dw_stray_armed);
    status_i64(&row, "stray_other", dw_stray_other);
    status_i64(&row, "stray_admitted", dw_stray_admitted);
    status_i64(&row, "stray_rows", dw_stray_rows);
    status_i64(&row, "foreign_dr", dw_foreign_dr);
    status_key(&row, "foreign_first");
    status_append_char(&row, dw_foreign_first[0] & 0xff ? (char)(dw_foreign_first[0] & 0xff) : '-');
    status_append_uint(&row, dw_foreign_first[0] >> 8 & 1);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, dw_foreign_first[1]);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, dw_foreign_first[2]);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, dw_foreign_first[3]);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, dw_foreign_first[4]);
    status_int(&row, "frame", dw_frame_armed);
    status_u64(&row, "frame_draws", dw_frame_draws);
    return status_end(&row);
}
