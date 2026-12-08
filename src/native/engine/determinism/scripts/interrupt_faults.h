/* Interrupt faults: what the AI observers could not record, counted and never fatal.
 * The observers only watch, so a failed read, a full table or an exception passing through must not end a
 * session. A full table counts as dropped until drained. Any other failure is counted per site, and the
 * first rows of each site name it (INTERRUPT_FAULT_ROW).
 * On with the interrupt hooks: native_gate_interrupt_diag (on in every session).
 * Limits: with native_gate_interrupt_rng (excluded) a fault stops the gate, reason 68, alike on every client.
 * History: docs/native/history/interrupt_faults.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/lua/interrupt_faults_lua.h.
 *   interrupt_fault(site, ...)   interrupt.h, interrupt_step.h, npc/nested_action.h, npc/npc_action.h
 *   ifault_status(out, cap)      lua_interrupt_faults: the INTERRUPT_FAULTS row (also at the stop)
 *   ifault_row(index, out, cap)  lua_interrupt_fault_row: drained every tick with the probe's own cursor
 *   ifault_reset()               tests only */

/* ---- Fault sites ---- */

enum {
    IFAULT_THREAD,
    IFAULT_READ,
    IFAULT_END,
    IFAULT_UNWIND,
    IFAULT_EVENT_UNWIND,
    IFAULT_STEP_RNG,
    IFAULT_STEP_READ,
    IFAULT_STEP_AFTER,
    IFAULT_STEP_UNWIND,
    IFAULT_ACTION_RNG,
    IFAULT_ACTION_DEPTH,
    IFAULT_ACTION_FRAME,
    IFAULT_ACTION_READ,
    IFAULT_ACTION_AFTER,
    IFAULT_ACTION_UNWIND,
    IFAULT_NPC_RNG,
    IFAULT_NPC_NAME,
    IFAULT_NPC_DEPTH,
    IFAULT_NPC_FRAME,
    IFAULT_NPC_READ,
    IFAULT_NPC_AFTER,
    IFAULT_NPC_UNWIND,
    IFAULT_SITES
};
static const char *const ifault_names[IFAULT_SITES] = {
        "thread",      "read",         "end",           "unwind",     "event_unwind", "step_rng",
        "step_read",   "step_after",   "step_unwind",   "action_rng", "action_depth", "action_frame",
        "action_read", "action_after", "action_unwind", "npc_rng",    "npc_name",     "npc_depth",
        "npc_frame",   "npc_read",     "npc_after",     "npc_unwind",
};
#define IFAULT_ROWS_PER_SITE 4u
#define IFAULT_RING (IFAULT_SITES * IFAULT_ROWS_PER_SITE)
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, pc;
    unsigned site, actor, depth;
    char script[96];
} ifault_row_t;
static ifault_row_t ifault_ring[IFAULT_RING];
static volatile LONG64 ifault_counts[IFAULT_SITES], ifault_rows, ifault_total;
static uint64_t interrupt_dropped, interrupt_step_dropped, nested_action_dropped, npc_action_dropped;

/* ---- Recording ---- */

static void interrupt_fault(unsigned site, unsigned actor, uint64_t pc, unsigned depth, const char *script) {
    LONG64 seen = InterlockedIncrement64(&ifault_counts[site]);
    InterlockedIncrement64(&ifault_total);
    if (interrupt_seeded) {
        InterlockedIncrement64(&interrupt_failures);
    }
    if (seen > (LONG64)IFAULT_ROWS_PER_SITE) {
        return;
    }
    LONG64 index = InterlockedIncrement64(&ifault_rows) - 1;
    if (index >= (LONG64)IFAULT_RING) {
        return;
    }
    ifault_row_t *r = &ifault_ring[index];
    r->tick = stats.issued;
    r->pc = pc;
    r->site = site;
    r->actor = actor;
    r->depth = depth;
    size_t n = 0;
    if (script) {
        while (n < sizeof(r->script) - 1 && script[n]) {
            r->script[n] = script[n];
            ++n;
        }
    }
    r->script[n] = 0;
    InterlockedExchange64(&r->ready, index + 1);
}

/* ---- Tests and rows ---- */

static __attribute__((unused)) void ifault_reset(void) { /* tests */
    memset((void *)ifault_counts, 0, sizeof(ifault_counts));
    memset(ifault_ring, 0, sizeof(ifault_ring));
    ifault_rows = 0;
    ifault_total = 0;
    interrupt_dropped = interrupt_step_dropped = nested_action_dropped = npc_action_dropped = 0;
}
static int ifault_row(uint64_t index, char *out, size_t cap) {
    if (index >= IFAULT_RING) {
        return 0;
    }
    const ifault_row_t *r = &ifault_ring[index];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index + 1) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_text(&row, "site", ifault_names[r->site < IFAULT_SITES ? r->site : 0]);
    status_uint(&row, "actor", r->actor);
    status_u64(&row, "pc", r->pc);
    status_uint(&row, "depth", r->depth);
    status_text(&row, "script", r->script[0] ? r->script : "-");
    return status_end(&row);
}
static int ifault_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_i64(&row, "faults", InterlockedCompareExchange64(&ifault_total, 0, 0));
    status_key(&row, "dropped");
    status_append_u64(&row, interrupt_dropped);
    status_append_text(&row, "/");
    status_append_u64(&row, interrupt_step_dropped);
    status_append_text(&row, "/");
    status_append_u64(&row, nested_action_dropped);
    status_append_text(&row, "/");
    status_append_u64(&row, npc_action_dropped);
    status_i64(&row, "rows", ifault_rows);
    status_int(&row, "play_mode", gate_play_mode);
    status_key(&row, "sites");
    int any = 0;
    for (unsigned i = 0; i < IFAULT_SITES; i++) {
        LONG64 count = InterlockedCompareExchange64(&ifault_counts[i], 0, 0);
        if (!count) {
            continue;
        }
        status_append_text(&row, any ? "," : "");
        status_append_text(&row, ifault_names[i]);
        status_append_text(&row, ":");
        status_append_i64(&row, count);
        any = 1;
    }
    if (!any) {
        status_append_text(&row, "-");
    }
    return status_end(&row);
}
