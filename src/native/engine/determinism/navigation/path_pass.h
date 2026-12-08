/* Path pass: RunPass's own walks over every agent run on the pathing pass's threads, not on one thread.
 * X4's RunPass walks every agent three times on the pathing thread alone, 1.4 ms of a step in a big battle.
 * Here Run's call of RunPass comes to us and does what RunPass does, in its order, with the per-agent work
 * spread over path_parallel's threads. X4's RunPass runs instead when a step does not fit (counted).
 * The same simulation either way: a client's own choice. 'check' runs X4's and compares what this rests on.
 * On in every session: native_gate_path_pass (Windows gate); needs path_parallel. Stop reason 242.
 * History: docs/native/history/path_pass.md */

/* How it works: ppass_run does RunPass's five steps in its order.
 *   1. the write lock; the new agents dealt into batches by X4's own calls;
 *   2. the batches laid out (path_parallel's walk) and, in its key stage on every thread of the pass, X4's
 *      per-agent sync for each agent with a list of its own, at the pass's game time, and the batch test;
 *   3. the events of 2 into the command queue in the map's order (ascending runtime ID); the lock made
 *      a read lock;
 *   4. the agents' updates (path_parallel: groups, splices, cursors);
 *   5. the write lock; the counts, on every thread of the pass, after every update; the lock left. */

/* Entry points (callers in core/gate.c unless named).
 *   ppass_arm(mode)                       gate.path_parallel's fifth argument: UI thread, before the frame
 *   ppass_run(manager)                    called by X4: Run's call of RunPass, through the page's jump
 *   ppass_agent, ppass_stage_enter, ppass_stage_leave, ppass_keyed   path_parallel.h, on the pass's threads
 *   ppass_owned()                         path_parallel.h's tick check: the site still ours, else stop 242
 *   ppass_overlaps, ppass_unpatch_copy    fp_patch_view: other modules' pins see X4's bytes
 *   ppass_restore()                       at the stop
 *   ppass_status(out, capacity)           gate.path_pass_status: the PATH_PASS row
 * gate.path_pass_status is in determinism/navigation/lua/path_pass_lua.h; gate.path_parallel in
 * determinism/navigation/path_parallel/path_parallel_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_path_pass   true (default) | 'check'; needs native_gate_path_parallel
 * Stop reason 242 (path_parallel's, why pass_site): the call site changed, or a fault in X4's per-agent sync.
 * Status PATH_PASS: own passes, X4's passes and why (moved, sizes, slot, walk, outside), events, the
 * 'check' counts. */

/* ---- X4 facts ---- */

#define PPASS_CALL 0xeac0ddu /* Run: e8 rel32, call RunPass(manager) */
#define PPASS_RUNPASS X4_RVA_PATHING_MANAGER_RUN_PASS
#define PPASS_SYNC_AGENT X4_RVA_NAVIGATION_AGENT_QUEUE_WAYPOINT_EVENTS /* (agent, list) */
#define PPASS_ASSIGN 0xeaf2b0u /* AssignAgentToBatch(manager, agent) */
#define PPASS_LIST_CLEAR 0xf16790u /* (list) */
#define PPASS_TLS_INIT X4_RVA_THREAD_STATE_INIT
#define PPASS_WRITE_BANK X4_RVA_PATHING_MANAGER_STATE_BUFFER_INDEX_WRITE
/* a new tempzone waits: RunPass clears the slot when its zone (the next word) is in its sector */
#define PPASS_SLOT X4_RVA_ZONE_TEMP_PENDING_FLAG
/* 0 with the flag set: determinism/navigation/tempzone_order.h parks the slot so for every pass */
#define PPASS_SLOT_ZONE X4_RVA_ZONE_TEMP_PENDING_ZONE
#define PPASS_M_LOCK 0x40u /* manager: {LONG readers; CRITICAL_SECTION +8; HANDLE event +0x30} */
/* the map's header; the leftmost node +0x20, the size +0x28 */
#define PPASS_M_MAP X4_OFF_PATHING_MANAGER_AGENTS
#define PPASS_M_NEW X4_OFF_PATHING_MANAGER_NEW_AGENTS /* the new agents' list {size, sentinel} */
#define PPASS_MODEL X4_OFF_NAVIGATION_AGENT_FLIGHT_MODEL
#define PPASS_STRIDE X4_PATHING_STATE_BANK_SIZE
#define PPASS_COUNT_AT X4_OFF_NAVIGATION_AGENT_BANK_PATH_POINT_COUNT
/* a path entry's bytes (the two vectors +0x6a8, +0x6c0) */
#define PPASS_ENTRY X4_NAVIGATION_AGENT_PATH_ENTRY_SIZE
#define PPASS_EVENTS 4096u
typedef void (*ppass_fn)(void *manager);
typedef void (*ppass_agent_fn)(void *agent, void *list);

/* ---- State ---- */

/* Set on the UI thread at arm and restore. */
static int ppass_mode, ppass_installed, ppass_restored; /* 1 on, 2 check */
/* Test: 'check' until this step, then on if nothing differed (native_gate_path_pass_from_test; 0: never). */
static uint64_t ppass_from;
static unsigned char *ppass_page, ppass_original[5], ppass_patched[5];
static volatile LONG ppass_any;
static const char *ppass_stage = "idle";
/* The pathing thread's pass counters. */
static volatile LONG ppass_wrong; /* this pass: agents in the wrong sort of batch */
static double ppass_time;
static uint64_t ppass_own, ppass_moved, ppass_sizes, ppass_slot, ppass_walk, ppass_outside, ppass_events_sum,
        ppass_new, ppass_tls;
static uint64_t ppass_sum_head_us;
static uint64_t ppass_checks, ppass_check_set, ppass_check_key, ppass_check_tail;
/* tests only: stand-ins for X4's functions */
static ppass_agent_fn ppass_agent_override;
static ppass_fn ppass_runpass_override;
static void (*ppass_assign_override)(void *, void *);
static void (*ppass_clear_override)(void *);
static uint32_t *ppass_bank_override;
/* ---- the manager's lock as RunPass takes it ---- */
static void ppass_lock(unsigned char *l) { /* to the write lock, holding nothing */
    EnterCriticalSection((CRITICAL_SECTION *)(l + 8));
    ResetEvent(*(HANDLE *)(l + X4_OFF_RW_LOCK_EVENT));
    if (*(volatile LONG *)l) {
        WaitForSingleObject(*(HANDLE *)(l + X4_OFF_RW_LOCK_EVENT), INFINITE);
    }
}
static void ppass_read_leave(unsigned char *l) {
    if (InterlockedExchangeAdd((volatile LONG *)l, -1) == 1) {
        SetEvent(*(HANDLE *)(l + X4_OFF_RW_LOCK_EVENT));
    }
}
static void ppass_downgrade(unsigned char *l) {
    InterlockedIncrement((volatile LONG *)l);
    LeaveCriticalSection((CRITICAL_SECTION *)(l + 8));
}
static void ppass_upgrade(unsigned char *l) {
    ppass_read_leave(l);
    ppass_lock(l);
} /* RunPass leaves its read lock first, too */
static void ppass_unlock(unsigned char *l) {
    ppass_downgrade(l);
    ppass_read_leave(l);
}
/* ---- 2. one agent, any thread of the pass (its TLS time is the pass's: ppass_stage_enter) ---- */
static int ppass_kind3(const unsigned char *agent) {
    unsigned char *model = *(unsigned char *const *)(agent + PPASS_MODEL);
    return model && (*(int (**)(void *))(*(unsigned char **)model + 0x78))(model) == 3;
}
static void ppass_agent(ppar_task *k) {
    if (ppass_kind3(k->agent) != (int)ppar_jobs[k->batch].third) {
        InterlockedIncrement(&ppass_wrong);
    }
    (ppass_agent_override ? ppass_agent_override : (ppass_agent_fn)(void *)(X4P(PPASS_SYNC_AGENT)))(k->agent,
                                                                                                    &k->list);
}
/* The calling thread's game time for 2: the events' time. X4's TLS of the thread set up first (a thread X4 never did that for
 * would set it up inside 0xe8f020 and lose the time). 0: no TLS block. */
static int ppass_stage_enter(uint64_t *saved) {
    unsigned char *tls = ppar_tls_here();
    if (!tls) {
        return 0;
    }
    if (!ppar_tls_override && !tls[X4_OFF_THREAD_STATE_INITIALIZED]) {
        ((void (*)(void))(void *)(X4P(PPASS_TLS_INIT)))();
    }
    memcpy(saved, tls + X4_OFF_THREAD_STATE_GAME_TIME, 8);
    memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &ppass_time, 8);
    return 1;
}
static void ppass_stage_leave(uint64_t saved) {
    unsigned char *tls = ppar_tls_here();
    if (tls) {
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &saved, 8);
    }
}
/* ---- 3. after the key stage ---- */
typedef struct {
    uint64_t key;
    uint32_t task;
} ppass_event;
static int ppass_event_order(const void *a, const void *b) {
    const ppass_event *p = a, *q = b;
    return p->key != q->key ? (p->key < q->key ? -1 : 1) : p->task < q->task ? -1 : p->task > q->task;
}
/* The events of 2 into the command queue, ascending runtime ID (the map's order), under X4's lock;
 * the tasks' lists empty again. More of them than the table holds: task order (counted as a
 * failure; a step has a handful). */
static void ppass_splice(void) {
    static ppass_event events[PPASS_EVENTS];
    unsigned n = 0;
    for (uint32_t i = 0; i < ppar_ntasks; i++) {
        if (!ppar_tasks[i].list.size) {
            continue;
        }
        if (n == PPASS_EVENTS) {
            ppar_fail("pass_events");
            break;
        }
        uint64_t key = 0;
        unsigned char *object = *(unsigned char **)(ppar_tasks[i].agent + PPAR_OBJECT);
        if (object) {
            memcpy(&key, object + 8, 8);
        }
        events[n].key = key;
        events[n++].task = i;
    }
    if (n > 1) {
        qsort(events, n, sizeof(*events), ppass_event_order);
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(PPAR_CMDQ_LOCK));
    ppar_list *queue = (ppar_list *)(X4P(PPAR_CMDQ));
    EnterCriticalSection(lock);
    InterlockedExchange((volatile LONG *)(X4P(PPAR_CMDQ_DIRTY)), 1);
    for (unsigned e = 0; e < n; e++) {
        ppar_list *list = &ppar_tasks[events[e].task].list;
        ppass_events_sum += list->size;
        ppar_node *mine = list->head, *first = mine->next, *last = mine->prev, *end = queue->head,
                  *tail = end->prev;
        tail->next = first;
        first->prev = tail;
        last->next = end;
        end->prev = last;
        mine->next = mine->prev = mine;
        queue->size += list->size;
        list->size = 0;
    }
    LeaveCriticalSection(lock);
}
/* ppar_pass, every key piece done (fault: one of them faulted), the write lock held.
 * 1: go on (the read lock held). */
static int ppass_keyed(int fault) {
    ppass_splice();
    if (fault) {
        ppar_fail("pass_agent");
        return 0;
    }
    if (InterlockedCompareExchange(&ppass_wrong, 0, 0)) {
        ++ppass_moved;
        return 0;
    }
    ppass_downgrade(ppass_manager + PPASS_M_LOCK);
    return 1;
}
/* ---- 5. the counts ---- */
static uint64_t ppass_count_of(const unsigned char *agent) {
    int64_t b0, e0, b1, e1;
    memcpy(&b0, agent + X4_OFF_NAVIGATION_AGENT_PATH_FIRST, 8);
    memcpy(&e0, agent + 0x6b0, 8);
    memcpy(&b1, agent + 0x6c0, 8);
    memcpy(&e1, agent + 0x6c8, 8);
    return (uint64_t)((e0 - b0) / PPASS_ENTRY + (e1 - b1) / PPASS_ENTRY);
}
static uint32_t ppass_bank(void) {
    return ppass_bank_override ? *ppass_bank_override : *(volatile uint32_t *)(X4P(PPASS_WRITE_BANK));
}
static int ppass_tail_range(uint32_t lo, uint32_t hi) {
    int ok = 1;
    __try {
        const size_t at = (size_t)ppass_bank() * PPASS_STRIDE + PPASS_COUNT_AT;
        for (uint32_t i = lo; i < hi; i++) {
            if (i + 8 < hi) {
                __builtin_prefetch(ppar_tasks[i + 8].agent + X4_OFF_NAVIGATION_AGENT_PATH_FIRST);
                __builtin_prefetch(ppar_tasks[i + 8].agent + at, 1);
            }
            const uint64_t count = ppass_count_of(ppar_tasks[i].agent);
            memcpy(ppar_tasks[i].agent + at, &count, 8);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    return ok;
}
/* ---- the pass ---- */
static void ppass_x4(unsigned char *manager) {
    (ppass_runpass_override ? ppass_runpass_override : (ppass_fn)(void *)(X4P(PPASS_RUNPASS)))(manager);
}
static int ppass_record(
        unsigned char *manager) { /* RunPass's order: the batches of +0x180, then those of +0x198 (kind 3) */
    unsigned n = 0;
    for (unsigned v = 0; v < 2; v++) {
        unsigned char *batch = *(unsigned char **)(manager + X4_OFF_PATHING_MANAGER_BATCHES + v * 0x18),
                      *end = *(unsigned char **)(manager + X4_OFF_PATHING_MANAGER_BATCHES_END + v * 0x18);
        for (; batch < end; batch += 0x20) {
            if (n >= PPAR_MAX_BATCHES) {
                return 0;
            }
            ppar_job *j = &ppar_jobs[n];
            memset(j, 0, sizeof(*j));
            j->batch = batch;
            memcpy(&j->members, batch + 8, 8);
            j->third = (unsigned char)v;
            j->ordinal = ++n;
        }
    }
    ppar_pass_batches = n;
    return n != 0;
}
/* The map of all agents against the pass's tasks ('check', after RunPass). */
static void ppass_check(unsigned char *manager) {
    unsigned char *header = manager + PPASS_M_MAP;
    const uint32_t bank = ppass_bank();
    __try {
        for (unsigned char *node = *(unsigned char **)(header + 0x20); node != header;) {
            unsigned char *agent = *(unsigned char **)(node + 0x28);
            uint32_t task;
            uint64_t count, runtime = 0;
            ++ppass_checks;
            if (!agent || !ppar_map_get(agent, &task)) {
                ++ppass_check_set;
            } else {
                unsigned char *object = *(unsigned char **)(agent + PPAR_OBJECT);
                if (object) {
                    memcpy(&runtime, object + 8, 8);
                }
                if (runtime != *(uint64_t *)(node + 0x20)) {
                    ++ppass_check_key;
                }
                memcpy(&count, agent + (size_t)bank * PPASS_STRIDE + PPASS_COUNT_AT, 8);
                if (count != ppass_count_of(agent)) {
                    ++ppass_check_tail;
                }
            }
            unsigned char *next =
                    *(unsigned char **)(node + 0x10); /* in order: right, then left all the way; else up */
            if (next) {
                for (unsigned char *l = *(unsigned char **)(next + 8); l; l = *(unsigned char **)(next + 8)) {
                    next = l;
                }
            } else {
                next = *(unsigned char **)node;
                for (unsigned char *from = node; next != header && *(unsigned char **)(next + 8) != from;
                     from = next, next = *(unsigned char **)next) {
                }
            }
            node = next;
        }
        if (*(uint64_t *)(header + 0x28) != ppar_ntasks) {
            ++ppass_check_set;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ++ppass_check_set;
    }
}
static void ppass_run(unsigned char *manager) {
    if (!ppar_on() || !stats.active || (boot_mode && boot_phase != 3) || !ppar_tables()) {
        ++ppass_outside;
        ppass_x4(manager);
        return;
    }
    if (ppass_mode == 2 &&
        (!ppass_from || stats.issued < ppass_from || ppass_check_set + ppass_check_key + ppass_check_tail)) {
        ppass_x4(manager);
        ppass_check(manager);
        return;
    }
    if (*(volatile LONG *)(X4P(PPASS_SLOT)) && *(volatile int64_t *)(X4P(PPASS_SLOT_ZONE))) {
        ++ppass_slot;
        ppass_x4(manager);
        return;
    }
    unsigned char *lock = manager + PPASS_M_LOCK;
    ppass_lock(lock);
    unsigned char *list = manager + PPASS_M_NEW, *sentinel = *(unsigned char **)(list + 8);
    if (*(unsigned char **)(sentinel + 8) != sentinel) {
        for (unsigned char *node = *(unsigned char **)(sentinel + 8); node != sentinel;
             node = *(unsigned char **)(node + 8), ++ppass_new) {
            unsigned char *agent = *(unsigned char **)(node + X4_OFF_PATHING_LIST_NODE_AGENT);
            if (ppass_assign_override) {
                ppass_assign_override(manager, agent);
            } else {
                ((void (*)(void *, void *))(void *)(X4P(PPASS_ASSIGN)))(manager, agent);
            }
        }
        if (ppass_clear_override) {
            ppass_clear_override(list);
        } else {
            ((void (*)(void *))(void *)(X4P(PPASS_LIST_CLEAR)))(list);
        }
    }
    memcpy(&ppass_time, manager + PPAR_M_TIME, 8);
    InterlockedExchange(&ppass_wrong, 0);
    const int recorded = ppass_record(manager);
    uint64_t members = 0;
    for (unsigned b = 0; recorded && b < ppar_pass_batches; b++) {
        members += ppar_jobs[b].members;
    }
    int run = 0;
    if (!recorded) {
        ++ppass_walk;
    } else if (members != *(uint64_t *)(manager + PPASS_M_MAP + 0x28)) {
        ++ppass_sizes;
    } else {
        const uint64_t moved = ppass_moved;
        ppass_manager = manager;
        run = ppar_pass(manager);
        ppass_manager = NULL;
        if (!run && ppass_moved == moved) {
            ++ppass_walk;
        }
    }
    if (!run) {
        ppass_unlock(lock);
        ppass_x4(manager);
        return;
    } /* the write lock still held; nothing updated */
    ppass_unlock(lock); /* ppar_pass came back from 5 with the write lock */
    ++ppass_own;
    ppass_sum_head_us += ppar_last_walk_us;
    ppass_stage = "done";
}
/* ---- the call site ---- */
static int ppass_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&ppass_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source, *at = X4P(PPASS_CALL);
    return p < at + 5 && p + bytes > at;
}
static void ppass_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!ppass_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source, *at = X4P(PPASS_CALL);
    const size_t lo = at < p ? (size_t)(p - at) : 0, hi = at + 5 > p + bytes ? (size_t)(p + bytes - at) : 5;
    unsigned char *c = (unsigned char *)copy + (at + lo - p);
    if (!memcmp(c, ppass_patched + lo, hi - lo)) {
        memcpy(c, ppass_original + lo, hi - lo);
    }
}
/* The call from one state to the other, every other thread suspended and none on its bytes (it lies across two cache lines
 * on one of the builds, so no single locked write covers it). */
static int ppass_switch(const unsigned char *from, const unsigned char *to) {
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            return 0;
        }
        unsigned char *at = X4P(PPASS_CALL);
        int clear = 1;
        for (unsigned t = 0; t < pmath_frozen_count && clear; t++) {
            CONTEXT c;
            memset(&c, 0, sizeof(c));
            c.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(pmath_frozen[t], &c) ||
                (c.Rip > (uintptr_t)at && c.Rip < (uintptr_t)at + 5)) {
                clear = 0;
            }
        }
        if (!clear) {
            pmath_thaw();
            Sleep(1);
            continue;
        }
        DWORD old, ignored;
        int ok = 0;
        if (!memcmp(at, from, 5) && VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(at, to, 5);
            ok = VirtualProtect(at, 5, old, &ignored) && FlushInstructionCache(GetCurrentProcess(), at, 5);
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}
static int ppass_pins(void) {
    return hash_ok(X4P(X4_RVA_PATHING_MANAGER_RUN), 610,
                   "ab33c0bdd8e30609ba6f21c60741387dcec42558efd38d3e7749185ef2d937ce") && /* Run */
           hash_ok(X4P(PPASS_RUNPASS), 1939,
                   "bf0257fcb5e544638c7b2ce0d85e1a6b3c5abeaf1aa6839ebbf2ee50ccddb13b") &&
           hash_ok(X4P(PPASS_SYNC_AGENT), 557,
                   "9e011538ae051f6bd3e6d97a6f9ca4d6c5134114eeba5e209c9d34dbafbaa7f9") &&
           hash_ok(X4P(PPASS_ASSIGN), 216,
                   "c44bc6f94a518ef5613a518587617c01250558926488dac7a80f14a970039e11");
}
static unsigned char *ppass_page_near(void) {
    const uintptr_t at = (uintptr_t)(X4P(PPASS_CALL)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 0x1000,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(PPASS_CALL) + 5);
            DWORD old;
            if (d > INT32_MIN && d < INT32_MAX) {
                memset(p, 0xcc, 0x1000);
                spo_jump_to(p, (const void *)ppass_run);
                if (VirtualProtect(p, 0x1000, PAGE_EXECUTE_READ, &old) &&
                    FlushInstructionCache(GetCurrentProcess(), p, 0x1000)) {
                    return p;
                }
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* The call's original bytes and ours (a call of the page's jump). 0: not the pinned build's call of RunPass. */
static int ppass_prepare(void) {
    memcpy(ppass_original, X4P(PPASS_CALL), 5);
    int32_t rel;
    memcpy(&rel, ppass_original + 1, 4);
    if (ppass_original[0] != 0xe8 || X4P(PPASS_CALL) + 5 + rel != X4P(PPASS_RUNPASS)) {
        return 0;
    }
    const int32_t ours = (int32_t)((intptr_t)ppass_page - (intptr_t)(X4P(PPASS_CALL) + 5));
    ppass_patched[0] = 0xe8;
    memcpy(ppass_patched + 1, &ours, 4);
    return 1;
}
static int ppass_owned(void) {
    return !ppass_installed || !memcmp(X4P(PPASS_CALL), ppass_patched, 5);
}
static void ppass_restore(void) {
    if (!ppass_installed) {
        return;
    }
    if (!ppass_owned()) {
        ppass_stage = "restore_foreign";
        return;
    }
    if (!ppass_switch(ppass_patched, ppass_original)) {
        ppass_stage = "stuck";
        return;
    }
    InterlockedExchange(&ppass_any, 0);
    ppass_installed = 0;
    ppass_restored = 1;
    ppass_stage = "restored";
}
/* With gate.path_parallel (its fifth argument 'own' or 'check'): the UI thread
 * before the first admitted frame. */
static int ppass_arm(int mode) {
    if (mode != 1 && mode != 2) {
        return 0;
    }
    if (ppass_installed) {
        return ppass_mode == mode;
    }
    if (!ppar_installed || !stats.active || stats.issued || GetCurrentThreadId() != ui_thread) {
        ppass_stage = "state";
        return 0;
    }
    if (!ppass_pins()) {
        ppass_stage = "pins";
        return 0;
    }
    if (!ppass_page) {
        ppass_page = ppass_page_near();
    }
    if (!ppass_page || !ppass_prepare()) {
        ppass_stage = "call";
        return 0;
    }
    ppass_mode = mode;
    InterlockedExchange(&ppass_any, 1);
    if (!ppass_switch(ppass_original, ppass_patched)) {
        InterlockedExchange(&ppass_any, 0);
        ppass_stage = "busy";
        return 0;
    }
    ppass_installed = 1;
    ppass_restored = 0;
    ppass_stage = "armed";
    return 1;
}
static int ppass_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", ppass_mode == 2 ? "check" : ppass_mode ? "own" : "off");
    status_int(&row, "installed", ppass_installed);
    status_u64(&row, "own", ppass_own);
    status_u64(&row, "moved", ppass_moved);
    status_u64(&row, "sizes", ppass_sizes);
    status_u64(&row, "slot", ppass_slot);
    status_u64(&row, "walk", ppass_walk);
    status_u64(&row, "outside", ppass_outside);
    status_u64(&row, "new", ppass_new);
    status_u64(&row, "events", ppass_events_sum);
    status_u64(&row, "tail_us", ppass_tail_us);
    status_u64(&row, "sum_head_us", ppass_sum_head_us);
    status_u64(&row, "sum_tail_us", ppass_sum_tail_us);
    status_u64(&row, "checks", ppass_checks);
    status_u64(&row, "check_set", ppass_check_set);
    status_u64(&row, "check_key", ppass_check_key);
    status_u64(&row, "check_tail", ppass_check_tail);
    status_int(&row, "restored", ppass_restored);
    status_text(&row, "stage", ppass_stage);
    status_u64(&row, "failures", ppass_check_set + ppass_check_key + ppass_check_tail);
    return status_end(&row);
}
