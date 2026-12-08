/* Interrupt step: one row per script instruction X4 runs inside an observed AI interrupt run.
 * It records the instruction's position, type, action, chance and flags, and the thread's RNG word before
 * and after, to find which instruction drew differently on two PCs. The instruction runs unchanged.
 * On with the interrupt hooks: native_gate_interrupt_diag (on in every session). Rows only inside a fixture
 * actor's recorded run, so none in play mode.
 * Limits: UI thread only; INTERRUPT_STEP_LIMIT rows between drains, then counted as dropped.
 * History: docs/native/history/interrupt_step.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/lua/interrupt_step_lua.h.
 *   interrupt_step_run(exec)              called by X4: the patched step function entry (thunk slot 896)
 *   interrupt_step_install(), _restore()  scripts/interrupt.h, with the interrupt hooks
 *   lua_interrupt_step, _clear            the INTERRUPT_STEP rows, drained every tick */

/* ---- Samples ---- */

#define INTERRUPT_STEP_ENTRY X4_RVA_EXEC_STATE_STEP
#define INTERRUPT_STEP_LIMIT 8192u
typedef void (*interrupt_step_fn)(void *);
typedef struct {
    uint64_t tick, ordinal, parent, pc, next, type, action, rng_before, rng_after;
    uint64_t trigger_visit, trigger_children;
    unsigned actor, chance, flags_before, flags_after;
} interrupt_step_sample;
static interrupt_sample *interrupt_current;
static interrupt_step_sample *interrupt_step_active;
static interrupt_step_sample interrupt_steps[INTERRUPT_STEP_LIMIT];
static unsigned interrupt_step_count;
static uint64_t interrupt_step_calls, interrupt_step_original_word, interrupt_step_patched_word;
static int interrupt_step_installed, interrupt_step_restored;

/* ---- Reading an instruction ---- */

static int interrupt_step_read(void *exec, interrupt_step_sample *s) {
    unsigned char *e = exec;
    uintptr_t program, bounds[2], node, type, action;
    uint16_t flags;
    if (!x4_exec_state_read_program_at(e, &program, 8) ||
        !x4_exec_state_read_program_counter_at(e, &s->pc, 8) || !read_local((void *)program, bounds, 16) ||
        !bounds[0] || bounds[1] < bounds[0] || (bounds[0] & 7) || ((bounds[1] - bounds[0]) & 7) ||
        (bounds[1] - bounds[0]) / 8 > 1048576 || s->pc >= (bounds[1] - bounds[0]) / 8 ||
        !read_local((void *)(bounds[0] + s->pc * 8), &node, 8) || !read_local((void *)node, &type, 8) ||
        type < (uintptr_t)image || type > (uintptr_t)(X4P(X4_RVA_IMAGE_END) - 32) ||
        !read_local((void *)(type + 0x18), &action, 8) || action < (uintptr_t)image ||
        action >= (uintptr_t)(X4P(X4_RVA_IMAGE_END)) || !x4_script_node_read_chance_at(node, &s->chance, 4) ||
        !x4_exec_state_read_flags_at(e, &flags, 2)) {
        return 0;
    }
    s->type = X4R(type);
    s->action = X4R(action);
    s->flags_before = flags;
    return 1;
}

/* ---- Observer ---- */

static void interrupt_step_observe(interrupt_step_fn original, void *exec, uint64_t *rng) {
    if (GetCurrentThreadId() != ui_thread || !interrupt_current) {
        original(exec);
        return;
    }
    if (interrupt_step_count == INTERRUPT_STEP_LIMIT) {
        ++interrupt_step_dropped;
        original(exec);
        return;
    }
    if (!rng) {
        interrupt_fault(IFAULT_STEP_RNG, interrupt_current->actor, 0, 0, interrupt_current->script);
        original(exec);
        return;
    }
    interrupt_step_sample *s = &interrupt_steps[interrupt_step_count++];
    memset(s, 0, sizeof(*s));
    s->tick = stats.issued;
    s->ordinal = ++interrupt_step_calls;
    s->parent = interrupt_current->ordinal;
    s->actor = interrupt_current->actor;
    s->trigger_visit = ++interrupt_current->trigger_steps;
    if (!interrupt_step_read(exec, s)) {
        interrupt_fault(IFAULT_STEP_READ, s->actor, s->pc, 0, interrupt_current->script);
    }
    s->rng_before = *rng;
    interrupt_step_sample *previous = interrupt_step_active;
    interrupt_step_active = s;
    __try {
        original(exec);
        interrupt_step_active = previous;
        s->rng_after = *rng;
        uint16_t flags;
        if (!x4_exec_state_read_program_counter_at((unsigned char *)exec, &s->next, 8) ||
            !x4_exec_state_read_flags_at((unsigned char *)exec, &flags, 2)) {
            interrupt_fault(IFAULT_STEP_AFTER, s->actor, s->pc, 0,
                            interrupt_current ? interrupt_current->script : NULL);
        } else {
            s->flags_after = flags;
        }
    } __finally {
        interrupt_step_active = previous;
        if (AbnormalTermination()) {
            interrupt_fault(IFAULT_STEP_UNWIND, s->actor, s->pc, 0,
                            interrupt_current ? interrupt_current->script : NULL);
        }
    }
}
static void interrupt_step_run(void *exec) {
    interrupt_step_observe((interrupt_step_fn)(thunk + 896), exec, interrupt_rng());
}

/* ---- Patch ---- */

static int interrupt_step_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(INTERRUPT_STEP_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(INTERRUPT_STEP_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(INTERRUPT_STEP_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(INTERRUPT_STEP_ENTRY), 8);
    return actual == expected;
}
static int interrupt_step_restore(void) {
    if (!interrupt_step_installed) {
        return 1;
    }
    interrupt_step_restored = interrupt_step_swap(interrupt_step_patched_word, interrupt_step_original_word);
    if (interrupt_step_restored) {
        interrupt_step_installed = 0;
    }
    return interrupt_step_restored;
}
static int interrupt_step_install(void) {
    if (!hash_ok(X4P(INTERRUPT_STEP_ENTRY), 164,
                 "9e6d5b305b24883bac346b7663422c1e3401a889f54230b3ae37bc4f5da83106")) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 928) - (intptr_t)(X4P(INTERRUPT_STEP_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(896)) {
        return 0;
    }
    memcpy(&interrupt_step_original_word, X4P(INTERRUPT_STEP_ENTRY), 8);
    interrupt_step_patched_word = interrupt_step_original_word;
    unsigned char *patch = (unsigned char *)&interrupt_step_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!interrupt_step_swap(interrupt_step_original_word, interrupt_step_patched_word)) {
        return 0;
    }
    interrupt_step_installed = 1;
    return 1;
}
