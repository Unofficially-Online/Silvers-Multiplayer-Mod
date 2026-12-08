/* UI lazy, part: who asks, and the decision.
 * A call with the Lua runtime or one of X4's display sites on its stack is a UI query. Every UI query
 * is a row, and so is every call in the row window. The simulation's own calls are counted by call
 * site. */

/* ---- Who asks: the Lua runtime on the stack ---- */

/* An address's RVA in the image, ffffffff outside it. */
static uint32_t ul_rva(const void *p) {
    const unsigned char *q = p;
    return q >= image && q < X4P(0x6fa9000) ? (uint32_t)(X4R(q)) : 0xffffffffu;
}
/* The Lua runtime somewhere above us; the image frames go to chain. */
static int ul_lua_in(void *const *frames, USHORT n) {
    for (USHORT j = 0; j < n; j++) {
        if ((uintptr_t)frames[j] >= ul_lua_base && (uintptr_t)frames[j] < ul_lua_end) {
            return 1;
        }
    }
    return 0;
}
/* 1 when the Lua runtime is on the stack; the image frames below it go to chain. */
static int ul_stack_from_lua(uint32_t *chain) {
    void *frames[48];
    USHORT n = unwind_capture(1, 48, frames, NULL);
    int lua = 0;
    unsigned k = 0;
    for (unsigned i = 0; i < UL_CHAIN; i++) {
        chain[i] = 0xffffffffu;
    }
    for (USHORT j = 0; j < n; j++) {
        uintptr_t a = (uintptr_t)frames[j];
        if (a >= ul_lua_base && a < ul_lua_end) {
            lua = 1;
            break;
        }
        uint32_t rva = ul_rva(frames[j]);
        if (rva != 0xffffffffu && k < UL_CHAIN) {
            chain[k++] = rva;
        }
    }
    if (InterlockedCompareExchange(&unwind_compare_on, 0, 0)) {   /* native_gate_unwind_compare */
        void *old[48];
        const USHORT m = RtlCaptureStackBackTrace(0, 48, old, NULL);
        unwind_compare_note(UNWIND_TEST_UI_LUA, n + 1 > m, (uint32_t)ul_lua_in(old, m), (uint32_t)lua,
                            stats.issued);
    }
    return lua;
}

/* ---- Rows ---- */

/* One UI_LAZY_ROW: tick, target, the container's portable key, the chain, the arguments and the state. */
static void ul_record(unsigned target, const void *container, const uint32_t *chain, int blocked, int lua,
                      uint64_t a1, uint64_t a2, uint64_t state) {
    uint64_t runtime = 0, key = 0;
    unsigned klass = WORLD_KEY_NONE;
    if (container && read_local((const unsigned char *)container + 8, &runtime, 8) && runtime) {
        key = world_identity_key(runtime, &klass);
    }
    if (!key && lua) {
        ++ul_unmapped;
    }
    if (!ul_ring) {
        return;
    }
    LONG64 index = InterlockedIncrement64(&ul_rows) - 1;
    ul_row_t *r = &ul_ring[(uint64_t)index % UL_RING];
    InterlockedExchange64(&r->ready, -1);
    r->tick = stats.issued;
    r->key = key;
    memcpy(r->chain, chain, sizeof(r->chain));
    r->target = (uint8_t)target;
    r->klass = (uint8_t)klass;
    r->blocked = (uint8_t)blocked;
    r->lua = (uint8_t)lua;
    r->a1 = a1;
    r->a2 = a2;
    r->state = state;
    r->other = GetCurrentThreadId() != ui_thread;
    InterlockedExchange64(&r->ready, index);
}
/* The container's state that decides the call's work, for the rows: the time it was last brought to, the next
 * trade update, or the cached unit total and its pending flag. */
static uint64_t ul_state_of(unsigned target, const void *container) {
    const unsigned char *c = container;
    uint64_t v = 0;
    uint32_t total = 0;
    uint8_t pending = 0;
    if (!c) {
        return 0;
    }
    if (target == UL_CARGO) {
        read_local(c + 0xa18, &v, 8);
    } else if (target == UL_TRADE) {
        read_local(c + 0x928, &v, 8);
    } else if (target == UL_BUILD) {
        read_local(c + 0xa58, &v, 8);
    } else if (target == UL_MAP) {
        v = 0;
    } else {
        read_local(c + 0x680, &total, 4);
        read_local(c + 0x684, &pending, 1);
        v = total | ((uint64_t)pending << 32);
    }
    return v;
}
/* The row window; a configuration rerun with the same window is accepted. Before arming. */
static int ul_window(uint64_t from, uint64_t to) {
    if (ul_installed) {
        return from == ul_window_from && to == ul_window_to;
    }
    if (to && (from < 1 || to < from || to - from > 600)) {
        return 0;
    }
    ul_window_from = from;
    ul_window_to = to;
    return 1;
}

/* ---- Simulation calls by caller ---- */

/* (target, the image return address of the call, the one above it) -> count, always on while armed: a run
 * whose clients part on a lazy update names the call site without a row window. MoveWorker only: no lock. */
#define UL_CALLERS 1024u
typedef struct {
    uint32_t c0, c1, count;
    uint8_t target, used;
} ul_caller_t;
static ul_caller_t ul_callers[UL_CALLERS];
static uint64_t ul_callers_full;
static void ul_caller_count(unsigned target, const uint32_t *chain) {
    uint32_t h = (chain[0] * 0x9e3779b1u) ^ (chain[1] * 0x85ebca6bu) ^ target;
    for (unsigned i = 0; i < UL_CALLERS; i++) {
        ul_caller_t *e = &ul_callers[(h + i) & (UL_CALLERS - 1)];
        if (!e->used) {
            e->used = 1;
            e->target = (uint8_t)target;
            e->c0 = chain[0];
            e->c1 = chain[1];
            e->count = 1;
            return;
        }
        if (e->target == target && e->c0 == chain[0] && e->c1 == chain[1]) {
            ++e->count;
            return;
        }
    }
    ++ul_callers_full;
}
static int ul_caller_order(const void *a, const void *b) {
    const ul_caller_t *p = a, *q = b;
    if (p->target != q->target) {
        return p->target < q->target ? -1 : 1;
    }
    if (p->c0 != q->c0) {
        return p->c0 < q->c0 ? -1 : 1;
    }
    return p->c1 < q->c1 ? -1 : p->c1 > q->c1;
}
/* UI_LAZY_CALLERS: one token per call site in a fixed order, 'c|t|u:caller/above=count'. */
static int ul_callers_text(char *out, size_t cap) {
    static ul_caller_t sorted[UL_CALLERS];
    unsigned n = 0;
    for (unsigned i = 0; i < UL_CALLERS; i++) {
        if (ul_callers[i].used) {
            sorted[n++] = ul_callers[i];
        }
    }
    qsort(sorted, n, sizeof(sorted[0]), ul_caller_order);
    status_row row = status_begin(out, cap);
    status_uint(&row, "sites", n);
    status_u64(&row, "full", ul_callers_full);
    for (unsigned i = 0; i < n && status_fits(&row); i++) {
        status_separate(&row);
        status_append_char(&row, "ctubm"[sorted[i].target < 5 ? sorted[i].target : 0]);
        status_append_text(&row, ":");
        status_append_hex(&row, sorted[i].c0);
        status_append_text(&row, "/");
        status_append_hex(&row, sorted[i].c1);
        status_append_text(&row, "=");
        status_append_uint(&row, sorted[i].count);
    }
    return status_end(&row);
}

/* ---- X4's own display code that asks like the UI ---- */

/* The open map's draw routine asks for the storage of the stations it shows, with no Lua on the stack.
 * A call with one of these return addresses in its chain is a UI query (display=<skipped>/<run>). */
static const uint32_t ul_display_sites[] = {0xdd081fu, 0xdd1322u};
static uint64_t ul_display_blocked, ul_display_passed;
static int ul_from_display(const uint32_t *chain) {
    for (unsigned i = 0; i < UL_CHAIN; i++) {
        for (unsigned s = 0; s < sizeof(ul_display_sites) / sizeof(*ul_display_sites); s++) {
            if (chain[i] == ul_display_sites[s]) {
                return 1;
            }
        }
    }
    return 0;
}

/* ---- The decision ---- */

/* 1: a UI query in an admitted frame that 'block' skips; 0: run natively. */
static int ul_ui_query(unsigned target, const void *container, uint64_t a1, uint64_t a2) {
    if (!ul_mode || !(stats.active && boot_phase == 3)) {
        return 0;
    }
    int window = ul_window_to && stats.issued >= ul_window_from && stats.issued <= ul_window_to;
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&ul_other[target]);
        if (window) {
            uint32_t off[UL_CHAIN];
            (ul_from_lua_fn ? ul_from_lua_fn : ul_stack_from_lua)(off);
            ul_record(target, container, off, 0, 0, a1, a2, ul_state_of(target, container));
        }
        return 0;
    }
    uint32_t chain[UL_CHAIN];
    int lua = (ul_from_lua_fn ? ul_from_lua_fn : ul_stack_from_lua)(chain);
    if (!lua && ul_from_display(chain)) {
        int skip = ul_mode >= UL_BLOCK;
        if (skip) {
            ++ul_display_blocked;
        } else {
            ++ul_display_passed;
        }
        if (window) {
            ul_record(target, container, chain, skip, 0, a1, a2, ul_state_of(target, container));
        }
        return skip;
    }
    if (!lua) {
        ++ul_sim[target];
        ul_caller_count(target, chain);
        if (window) {
            ul_record(target, container, chain, 0, 0, a1, a2, ul_state_of(target, container));
        }
        return 0;
    }
    /* A replayed call that forces the update, or reaches a container's builds, is a simulation step. */
    if (((target == UL_CARGO && (a2 & 0xff)) || target == UL_BUILD) &&
        InterlockedCompareExchange(&uirep_replaying, 0, 0)) {
        ++ul_replayed;
        if (window) {
            ul_record(target, container, chain, 0, 1, a1, a2, ul_state_of(target, container));
        }
        return 0;
    }
    ++ul_lua[target];
    int block = ul_mode >= UL_BLOCK;
    if (block) {
        ++ul_blocked;
    }
    ul_record(target, container, chain, block, 1, a1, a2, ul_state_of(target, container));
    return block;
}
