/* AI wait RNG: every saved AI Wait restored at load draws its duration from a key, the same on every PC.
 * X4 re-evaluates a saved Wait's random duration while it loads, from the loading thread's own RNG word, so
 * clients got different deadlines and the same pilot moved at different ticks.
 * On in every session: native_gate_ai_wait_rng = true (needs native_gate_world_identities).
 * Limits: owners without a saved ID keep the natural word; any failure stops the session (stop 88).
 * History: docs/native/history/ai_wait_rng.md */

/* How it works.
 * It rides on the world wait trace's hook on WaitAction::Reattach (installed here when the trace is not).
 * Each call from the load importer runs with the thread's word set to
 *   lockstep_seed(AI_WAIT_DOMAIN, tick, owner, stream, ordinal, start)
 *   owner    the saved ID of the context's entity
 *   stream   the script name's hash, saved script version, program slot and PC
 *   start    the saved action start time's bits
 *   ordinal  the count of (owner, stream, start) in this tick, in save order
 * and the caller's word is restored afterwards, also when unwinding. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/lua/ai_wait_rng_lua.h.
 *   ai_wait_arm()               lua_ai_wait_rng, from the probe before the load
 *   ai_wait_call(...)           scripts/world_wait.h: around X4's Reattach call
 *   ai_wait_run(...)            the keyed call; linux/gate_ai_wait.h calls it too
 *   ai_wait_owned()             every gate tick: the shared entry is still ours
 *   ai_wait_restore()           at the stop, after world_wait_restore()
 *   ai_wait_status(), _row()    the AI_WAIT_RNG status row and rows; stop 88 when ai_wait_failures */

/* ---- Records and state ---- */

#define AI_WAIT_DOMAIN 0x58344c4149574149ULL /* "X4LAIWAI" */
/* A busy save restores about 28,000 Waits in its load tick. A new tick clears only the last one's slots. */
#define AI_WAIT_TABLE 262144u
#define AI_WAIT_PROBES 256u
#define AI_WAIT_RING 32768u
#define AI_WAIT_NAMES 1024u
typedef struct {
    uint64_t tick, owner, stream, start;
    uint32_t count, used;
} ai_wait_slot_t;
typedef struct {
    uint64_t hash;
    char name[64];
} ai_wait_name_t;
typedef struct {
    uint64_t tick, owner, script, slot, pc, start, ordinal, key, natural, exit, due;
    uint32_t version, draws, pre;
    uint8_t thread;
} ai_wait_row_t;
static volatile LONG ai_wait_active;
static int ai_wait_armed, ai_wait_restored, ai_wait_shared;
static ai_wait_slot_t ai_wait_slots[AI_WAIT_TABLE];
static uint32_t ai_wait_used_index[AI_WAIT_TABLE],
        ai_wait_used_count; /* the slots claimed in ai_wait_slots_tick */
static ai_wait_name_t ai_wait_names[AI_WAIT_NAMES];
static ai_wait_row_t ai_wait_ring[AI_WAIT_RING];
static uint64_t ai_wait_slots_tick = UINT64_MAX, ai_wait_last_tick = UINT64_MAX, ai_wait_last, ai_wait_draws,
                ai_wait_keyset, ai_wait_drawset, ai_wait_dueset, ai_wait_gap_draws;
static DWORD ai_wait_last_thread;
static volatile LONG64 ai_wait_calls, ai_wait_keyed, ai_wait_passed, ai_wait_foreign, ai_wait_unmapped,
        ai_wait_threads, ai_wait_table_full, ai_wait_nodraw, ai_wait_draws_unknown, ai_wait_gaps,
        ai_wait_gap_unknown, ai_wait_cursor, ai_wait_failures;
/* The loading thread's TLS word; a seam for the offline tests. */
static uint64_t *(*ai_wait_word)(void) = interrupt_rng;

/* ---- Keys ---- */

/* Per-tick (owner, stream, start) ordinal; 0 when the bounded table is exhausted. */
static uint64_t ai_wait_ordinal(uint64_t tick, uint64_t owner, uint64_t stream, uint64_t start) {
    if (ai_wait_slots_tick != tick) {
        for (uint32_t i = 0; i < ai_wait_used_count && i < AI_WAIT_TABLE; i++) {
            memset(&ai_wait_slots[ai_wait_used_index[i]], 0, sizeof(ai_wait_slot_t));
        }
        ai_wait_used_count = 0;
        ai_wait_slots_tick = tick;
    }
    unsigned first = (unsigned)(lockstep_mix(owner ^ lockstep_mix(stream ^ lockstep_mix(start))) &
                                (AI_WAIT_TABLE - 1));
    for (unsigned n = 0; n < AI_WAIT_PROBES; n++) {
        ai_wait_slot_t *s = &ai_wait_slots[(first + n) & (AI_WAIT_TABLE - 1)];
        if (!s->used) {
            s->used = 1;
            s->tick = tick;
            s->owner = owner;
            s->stream = stream;
            s->start = start;
            s->count = 1;
            if (ai_wait_used_count < AI_WAIT_TABLE) {
                ai_wait_used_index[ai_wait_used_count++] = (first + n) & (AI_WAIT_TABLE - 1);
            }
            return 1;
        }
        if (s->owner == owner && s->stream == stream && s->start == start) {
            return ++s->count;
        }
    }
    return 0;
}
static uint64_t ai_wait_stream(uint64_t script, unsigned version, uint64_t slot, uint64_t pc) {
    return lockstep_mix(script ^ lockstep_mix((uint64_t)version ^ lockstep_mix(slot ^ lockstep_mix(pc))));
}

/* ---- Rows: the evidence kept per restore ---- */

/* Generator steps the thread made since its previous Wait restore in this tick (0 for the first). */
static uint32_t ai_wait_gap(uint64_t tick, uint64_t natural) {
    DWORD thread = GetCurrentThreadId();
    uint32_t steps = 0;
    if (ai_wait_last_tick == tick && ai_wait_last_thread == thread && ai_wait_last != natural) {
        steps = script_rng_steps(ai_wait_last, natural);
        InterlockedIncrement64(&ai_wait_gaps);
        if (steps == UINT32_MAX) {
            InterlockedIncrement64(&ai_wait_gap_unknown);
        } else {
            ai_wait_gap_draws += steps;
        }
    }
    ai_wait_last_tick = tick;
    ai_wait_last_thread = thread;
    ai_wait_last = natural;
    return steps;
}
/* Script names by hash for the rows (first writer wins; rows keep the hash). */
static void ai_wait_name_put(uint64_t hash, const char *name) {
    unsigned first = (unsigned)(lockstep_mix(hash) & (AI_WAIT_NAMES - 1));
    for (unsigned n = 0; n < AI_WAIT_NAMES; n++) {
        ai_wait_name_t *e = &ai_wait_names[(first + n) & (AI_WAIT_NAMES - 1)];
        if (e->hash == hash) {
            return;
        }
        if (!e->hash) {
            size_t len = strlen(name);
            if (len >= sizeof(e->name)) {
                len = sizeof(e->name) - 1;
            }
            memcpy(e->name, name, len);
            e->name[len] = 0;
            e->hash = hash;
            return;
        }
    }
}
static const char *ai_wait_name_get(uint64_t hash) {
    unsigned first = (unsigned)(lockstep_mix(hash) & (AI_WAIT_NAMES - 1));
    for (unsigned n = 0; n < AI_WAIT_NAMES && hash; n++) {
        const ai_wait_name_t *e = &ai_wait_names[(first + n) & (AI_WAIT_NAMES - 1)];
        if (e->hash == hash) {
            return e->name;
        }
        if (!e->hash) {
            break;
        }
    }
    return NULL;
}
static void ai_wait_record(const world_wait_guard *g, uint64_t script, uint64_t tick, uint64_t ordinal,
                           uint64_t key, uint64_t natural, uint64_t exit, uint32_t pre, int thread) {
    uint32_t draws = script_rng_steps(key, exit);
    uint64_t due = 0;
    if (!read_local((void *)(g->context + X4_OFF_AI_SCRIPT_CONTEXT_WAKE_TIME), &due, 8)) {
        InterlockedIncrement64(&ai_wait_failures);
    }
    if (draws == UINT32_MAX) {
        InterlockedIncrement64(&ai_wait_draws_unknown);
    } else {
        ai_wait_draws += draws;
        if (!draws) {
            InterlockedIncrement64(&ai_wait_nodraw);
        }
    }
    ai_wait_keyset += lockstep_mix(key);
    ai_wait_drawset += lockstep_mix(key ^ ((uint64_t)draws * 0x9e3779b97f4a7c15ULL));
    ai_wait_dueset += lockstep_mix(key ^ lockstep_mix(due));
    ai_wait_name_put(script, g->name);
    LONG64 index = InterlockedIncrement64(&ai_wait_cursor) - 1;
    ai_wait_row_t *r = &ai_wait_ring[(uint64_t)index % AI_WAIT_RING];
    r->tick = tick;
    r->owner = g->saved;
    r->script = script;
    r->slot = g->slot;
    r->pc = g->pc;
    r->start = g->time;
    r->ordinal = ordinal;
    r->key = key;
    r->natural = natural;
    r->exit = exit;
    r->due = due;
    r->version = g->version;
    r->draws = draws;
    r->pre = pre;
    r->thread = (uint8_t)thread;
}

/* ---- The keyed call ---- */

/* caller = the native return address; rng = the executing thread's TLS word. */
static unsigned char ai_wait_run(uintptr_t caller, world_wait_fn original, uint64_t *rng, void *self,
                                 void *exec, void *value) {
    InterlockedIncrement64(&ai_wait_calls);
    if (!InterlockedCompareExchange(&ai_wait_active, 0, 0) || !stats.active) {
        InterlockedIncrement64(&ai_wait_passed);
        return original(self, exec, value);
    }
    if (caller != (uintptr_t)(X4P(WORLD_WAIT_CALLER))) {
        InterlockedIncrement64(&ai_wait_foreign);
        return original(self, exec, value);
    }
    world_wait_guard g;
    if (!rng || !world_wait_guard_read(self, exec, value, &g)) {
        InterlockedIncrement64(&ai_wait_failures);
        return original(self, exec, value);
    }
    uint64_t tick = stats.issued;
    if (!g.saved) {
        /* Never a fabricated key; the gap trace continues behind its natural draws. */
        InterlockedIncrement64(&ai_wait_unmapped);
        ai_wait_gap(tick, *rng);
        unsigned char result = original(self, exec, value);
        ai_wait_last = *rng;
        return result;
    }
    int thread = GetCurrentThreadId() != ui_thread;
    if (thread) {
        InterlockedIncrement64(&ai_wait_threads);
    }
    uint64_t script = world_wait_rng_hash(g.name), stream = ai_wait_stream(script, g.version, g.slot, g.pc),
             ordinal = ai_wait_ordinal(tick, g.saved, stream, g.time);
    if (!ordinal) {
        InterlockedIncrement64(&ai_wait_table_full);
        InterlockedIncrement64(&ai_wait_failures);
        return original(self, exec, value);
    }
    uint64_t natural = *rng, exit = natural,
             key = lockstep_seed(AI_WAIT_DOMAIN, tick, g.saved, stream, ordinal, g.time);
    uint32_t pre = ai_wait_gap(tick, natural);
    unsigned char result = 0;
    DWORD error = GetLastError();
    *rng = key;
    InterlockedIncrement64(&ai_wait_keyed);
    SetLastError(error);
    __try {
        result = original(self, exec, value);
    } __finally {
        error = GetLastError();
        exit = *rng;
        *rng = natural;
        if (AbnormalTermination()) {
            InterlockedIncrement64(&ai_wait_failures);
        } else {
            ai_wait_record(&g, script, tick, ordinal, key, natural, exit, pre, thread);
        }
        SetLastError(error);
    }
    return result;
}
#ifndef AI_WAIT_OWN_PLATFORM /* Linux swaps the vtable slot instead (linux/gate_ai_wait.h). */
/* Inside the Wait observer, around its one original call. */
static unsigned char ai_wait_call(world_wait_fn original, void *self, void *exec, void *value,
                                  uintptr_t caller) {
    if (!InterlockedCompareExchange(&ai_wait_active, 0, 0)) {
        return original(self, exec, value);
    }
    return ai_wait_run(caller, original, ai_wait_word(), self, exec, value);
}

/* ---- Arming and restore ---- */

/* The entry patch helpers follow in determinism/scripts/world_wait.h. */
static int world_wait_swap(uint64_t expected, uint64_t value);
static int world_wait_thunk_matches(void);
static int world_wait_pins(void);
static int ai_wait_entry_owned(void) {
    uint64_t entry = 0;
    return world_wait_installed && read_local(X4P(WORLD_WAIT_ENTRY), &entry, 8) &&
           entry == world_wait_patched;
}
static int ai_wait_owned(void) {
    return !ai_wait_armed || !world_wait_installed || ai_wait_entry_owned();
}
/* The observer's own entry patch (aligned 8-byte CAS, E9 to thunk+2784), under its lock. */
static int ai_wait_install(void) {
    intptr_t distance = (intptr_t)(thunk + 2784) - (intptr_t)(X4P(WORLD_WAIT_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    uint64_t original, patched;
    memcpy(&original, X4P(WORLD_WAIT_ENTRY), 8);
    patched = original;
    int32_t relative = (int32_t)distance;
    ((unsigned char *)&patched)[0] = 0xe9;
    memcpy((unsigned char *)&patched + 1, &relative, 4);
    AcquireSRWLockExclusive(&world_wait_lock);
    int ok = stats.active && !world_wait_restoring && !world_wait_installed &&
             world_wait_swap(original, patched);
    if (ok) {
        world_wait_original = original;
        world_wait_patched = patched;
        world_wait_installed = 1;
    }
    ReleaseSRWLockExclusive(&world_wait_lock);
    return ok;
}
/* Once at boot, before the load (a reload arms again). A trace configured first keeps its own installation;
 * else the importer, Wait, range and RNG pins are checked here first. */
static int ai_wait_arm(void) {
    if (ai_wait_armed) {
        return stats.active && InterlockedCompareExchange(&ai_wait_active, 0, 0) && ai_wait_entry_owned();
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || !world_identity_installed || InterlockedCompareExchange(&world_wait_rng_started, 0, 0) ||
        world_wait_restoring || !world_wait_thunk_matches()) {
        return 0;
    }
    if (world_wait_installed) {
        if (!ai_wait_entry_owned()) {
            return 0;
        }
        ai_wait_shared = 1;
    } else if (!world_wait_pins() || !ai_wait_install()) {
        return 0;
    }
    ai_wait_armed = 1;
    InterlockedExchange(&ai_wait_active, 1);
    return 1;
}
/* After world_wait_restore: open scopes restore their own words. */
static void ai_wait_restore(void) {
    if (!ai_wait_armed) {
        return;
    }
    InterlockedExchange(&ai_wait_active, 0);
    ai_wait_restored = !world_wait_installed;
}
#endif

/* ---- Status and rows ---- */

static int ai_wait_status(char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&ai_wait_cursor, 0, 0);
    LONG64 dropped = cursor > (LONG64)AI_WAIT_RING ? cursor - (LONG64)AI_WAIT_RING : 0;
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", ai_wait_armed);
    status_int(&row, "installed", ai_wait_armed && world_wait_installed);
    status_int(&row, "shared", ai_wait_shared);
    status_int(&row, "active", ai_wait_active);
    status_int(&row, "restored", ai_wait_restored);
    status_i64(&row, "calls", ai_wait_calls);
    status_i64(&row, "keyed", ai_wait_keyed);
    status_i64(&row, "passed", ai_wait_passed);
    status_i64(&row, "foreign", ai_wait_foreign);
    status_i64(&row, "unmapped", ai_wait_unmapped);
    status_i64(&row, "threads", ai_wait_threads);
    status_i64(&row, "table_full", ai_wait_table_full);
    status_i64(&row, "nodraw", ai_wait_nodraw);
    status_u64(&row, "draws", ai_wait_draws);
    status_i64(&row, "draws_unknown", ai_wait_draws_unknown);
    status_hex64(&row, "keyset", ai_wait_keyset);
    status_hex64(&row, "drawset", ai_wait_drawset);
    status_hex64(&row, "dueset", ai_wait_dueset);
    status_i64(&row, "gaps", ai_wait_gaps);
    status_u64(&row, "gap_draws", ai_wait_gap_draws);
    status_i64(&row, "gap_unknown", ai_wait_gap_unknown);
    status_i64(&row, "records", cursor);
    status_i64(&row, "dropped", dropped);
    status_uint(&row, "ring", AI_WAIT_RING);
    status_i64(&row, "failures", ai_wait_failures);
    return status_end(&row);
}
/* One census row per keyed restore; evicted rows report evicted=1 so the probe keeps going. */
static int ai_wait_row(uint64_t index, char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&ai_wait_cursor, 0, 0);
    if ((LONG64)index >= cursor) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    if (cursor > (LONG64)AI_WAIT_RING && index < (uint64_t)(cursor - (LONG64)AI_WAIT_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
    } else {
        const ai_wait_row_t *r = &ai_wait_ring[index % AI_WAIT_RING];
        const char *known = ai_wait_name_get(r->script);
        char name[64];
        snprintf(name, sizeof(name), "%s", known ? known : "");
        for (size_t i = 0; name[i]; i++) {
            if ((unsigned char)name[i] <= 32 || (unsigned char)name[i] > 126 || name[i] == '|') {
                name[i] = '_';
            }
        }
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_hex64(&row, "owner", r->owner);
        status_hex64(&row, "script", r->script);
        status_uint(&row, "version", r->version);
        status_u64(&row, "slot", r->slot);
        status_u64(&row, "pc", r->pc);
        status_hex64(&row, "start", r->start);
        status_u64(&row, "ord", r->ordinal);
        status_hex64(&row, "key", r->key);
        status_hex64(&row, "natural", r->natural);
        status_hex64(&row, "exit", r->exit);
        status_i64(&row, "draws", r->draws == UINT32_MAX ? -1LL : (long long)r->draws);
        status_hex64(&row, "due", r->due);
        status_i64(&row, "pre", r->pre == UINT32_MAX ? -1LL : (long long)r->pre);
        status_uint(&row, "thread", r->thread);
        status_text(&row, "name", name[0] ? name : "-");
    }
    return status_end(&row);
}
