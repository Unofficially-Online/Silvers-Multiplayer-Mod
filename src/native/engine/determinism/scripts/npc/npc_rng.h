/* NPC RNG: the hook on X4's script interpreter entry, plus an excluded experiment that keyed MD draws.
 * ExecState_Run's entry jumps here: the keyed script RNG opens its scope, the NPC trigger, pilot and
 * provenance observers run when asked, then X4's interpreter runs.
 * Installed by the script RNG (native_gate_script_rng, 'key' in every session) or the NPC options.
 * The experiment, native_gate_npc_rng (excluded), keyed each named MD execution by cue, program, position
 * and call.
 * Limits: that key is no identity for duplicate cue instances and cannot repair different scheduling.
 * History: docs/native/history/npc_rng.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/npc/lua/npc_rng_lua.h.
 *   npc_exec_run(exec)               called by X4: the patched entry of ExecState_Run (thunk slot 1088)
 *   npc_exec_install(), _restore()   md/script_rng_hooks.h when no NPC option did; else interrupt.h
 *   npc_exec_entry(...)              the routing; tests call it with their own interpreter
 *   npc_exec_current                 npc_speak.h, npc_enqueue.h: the execution that asked
 *   lua_npc_exec, _clear             the experiment's NPC_EXEC rows */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_script_rng   'key' (default): installs this entry and keys every run
 *   native_gate_npc_diag     diagnostic: the trigger, pilot and provenance observers (boot option bit 48)
 *   native_gate_npc_rng      excluded: the keyed execution experiment (boot option bit 47) */

/* ---- The keyed execution experiment ---- */

#define NPC_EXEC_ENTRY X4_RVA_EXEC_STATE_RUN
#define NPC_EXEC_LIMIT 4096u
#define NPC_EXEC_KEYS 512u
typedef void (*npc_exec_fn)(void *);
typedef struct {
    uint64_t tick, ordinal, parent, key, call, program, pc, before, scoped, after, restored;
    unsigned depth;
    char cue[256];
} npc_exec_sample;
typedef struct {
    uint64_t key, program, pc, tick, calls;
    char cue[256];
} npc_exec_key;
static npc_exec_sample npc_exec_samples[NPC_EXEC_LIMIT], *npc_exec_current;
static npc_exec_key npc_exec_keys[NPC_EXEC_KEYS];
static unsigned npc_exec_count;
static uint64_t npc_exec_calls, npc_exec_original_word, npc_exec_patched_word;
static int npc_exec_installed, npc_exec_restored;

static npc_exec_key *npc_exec_key_for(const char *cue, uint64_t program, uint64_t pc) {
    uint64_t key = 14695981039346656037ULL;
    for (size_t i = 0; cue[i]; i++) {
        key = (key ^ (unsigned char)cue[i]) * 1099511628211ULL;
    }
    key = lockstep_mix(key ^ program);
    key = lockstep_mix(key ^ pc);
    if (!key) {
        return NULL;
    }
    unsigned first = (unsigned)(key % NPC_EXEC_KEYS);
    for (unsigned n = 0; n < NPC_EXEC_KEYS; n++) {
        npc_exec_key *entry = &npc_exec_keys[(first + n) % NPC_EXEC_KEYS];
        if (!entry->key) {
            entry->key = key;
            entry->program = program;
            entry->pc = pc;
            strcpy(entry->cue, cue);
            return entry;
        }
        if (entry->key == key) {
            return entry->program == program && entry->pc == pc && !strcmp(entry->cue, cue) ? entry : NULL;
        }
    }
    return NULL;
}
static void npc_exec_observe(npc_exec_fn original, void *exec, uint64_t *rng) {
    if (!stats.active || boot_phase != 3 || GetCurrentThreadId() != ui_thread) {
        original(exec);
        return;
    }
    char cue[256];
    int named = npc_cue_name(exec, cue);
    if (named == 2) {
        original(exec);
        return;
    }
    uint64_t program, pc;
    if (!named || !rng || npc_exec_count == NPC_EXEC_LIMIT || !nested_program_hash(exec, &program) ||
        !x4_exec_state_read_program_counter_at((unsigned char *)exec, &pc, 8) || pc >= 1048576) {
        InterlockedIncrement64(&interrupt_failures);
        original(exec);
        return;
    }
    npc_exec_key *key = npc_exec_key_for(cue, program, pc);
    if (!key) {
        InterlockedIncrement64(&interrupt_failures);
        original(exec);
        return;
    }
    if (key->tick != stats.issued) {
        key->tick = stats.issued;
        key->calls = 0;
    }
    npc_exec_sample *s = &npc_exec_samples[npc_exec_count++];
    memset(s, 0, sizeof(*s));
    s->tick = stats.issued;
    s->ordinal = ++npc_exec_calls;
    s->key = key->key;
    s->call = ++key->calls;
    s->program = program;
    s->pc = pc;
    strcpy(s->cue, cue);
    s->parent = npc_exec_current ? npc_exec_current->ordinal : 0;
    s->depth = npc_exec_current ? npc_exec_current->depth + 1 : 1;
    if (s->depth > 64) {
        InterlockedIncrement64(&interrupt_failures);
    }
    s->before = *rng;
    s->scoped = lockstep_seed(0x4e50435f45584543ULL, s->tick, s->key, s->program, s->call, s->pc);
    npc_exec_sample *previous = npc_exec_current;
    npc_exec_current = s;
    *rng = s->scoped;
    original(exec);
    s->after = *rng;
    *rng = s->before;
    s->restored = *rng;
    npc_exec_current = previous;
}
static void npc_exec_selected(void *exec) {
    if (boot_options & 140737488355328ULL) {
        npc_exec_observe((npc_exec_fn)(thunk + 1088), exec, interrupt_rng());
    } else {
        ((npc_exec_fn)(thunk + 1088))(exec);
    }
}

/* ---- Interpreter entry ---- */

/* The routing, testable without X4's thread data and thunk. The script RNG's scope encloses it all; the
 * experiment's bit alone never enters the trigger observer. */
static void npc_exec_entry(npc_exec_fn selected, void *exec, uint64_t *rng, uint64_t caller) {
    script_rng_frame scope;
    int scoped = script_rng_enter(&scope, SR_EXEC, exec, NULL, 0, 0, 0, rng);
    __try {
        if (boot_options & 281474976710656ULL) {
            npc_pilot_scope pilot;
            int pilot_entered = npc_pilot_begin(&pilot, exec, NULL, 1, rng, 0, 0, 0);
            npc_provenance_frame frame;
            int entered = npc_provenance_enter(&frame, exec, caller);
            npc_trigger_observe(selected, exec, rng, caller);
            npc_provenance_leave(&frame, entered);
            npc_pilot_end(&pilot, pilot_entered, rng);
        } else {
            selected(exec);
        }
    } __finally {
        script_rng_leave(&scope, scoped, rng, AbnormalTermination());
    }
}
static void npc_exec_run(void *exec) {
    uintptr_t ret = (uintptr_t)__builtin_return_address(0), base = (uintptr_t)image;
    npc_exec_entry(npc_exec_selected, exec, interrupt_rng(),
                   ret >= base && ret < X4B(base, X4_RVA_IMAGE_END) ? X4RB(base, ret) : 0);
}

/* ---- Patch ---- */

static int npc_exec_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(NPC_EXEC_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(NPC_EXEC_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(NPC_EXEC_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(NPC_EXEC_ENTRY), 8);
    return actual == expected;
}
static int npc_exec_restore(void) {
    if (!npc_exec_installed) {
        return 1;
    }
    npc_exec_restored = npc_exec_swap(npc_exec_patched_word, npc_exec_original_word);
    if (npc_exec_restored) {
        npc_exec_installed = 0;
        npc_provenance_enabled = 0;
    }
    return npc_exec_restored;
}
static int npc_exec_install(void) {
    if ((boot_options & 281474976710656ULL) && !npc_provenance_pinned()) {
        return 0;
    }
    /* The whole function as X4 shipped it, with nested_action's word put back: no foreign patch. */
    unsigned char original[303];
    if (!nested_action_installed ||
        *(unsigned __int128 *)(X4P(NESTED_ACTION_WORD)) != nested_action_patched ||
        !read_local(X4P(NPC_EXEC_ENTRY), original, sizeof(original))) {
        return 0;
    }
    memcpy(original + (NESTED_ACTION_WORD - NPC_EXEC_ENTRY), &nested_action_original, 16);
    if (!hash_ok(original, sizeof(original),
                 "7509510d2582f326fb87c58a23b715d1f7499577bf681c67377347314e3aa759")) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 1120) - (intptr_t)(X4P(NPC_EXEC_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(1088)) {
        return 0;
    }
    memcpy(&npc_exec_original_word, X4P(NPC_EXEC_ENTRY), 8);
    npc_exec_patched_word = npc_exec_original_word;
    unsigned char *patch = (unsigned char *)&npc_exec_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!npc_exec_swap(npc_exec_original_word, npc_exec_patched_word)) {
        return 0;
    }
    npc_exec_installed = 1;
    npc_provenance_enabled = (boot_options & 281474976710656ULL) != 0;
    return 1;
}
