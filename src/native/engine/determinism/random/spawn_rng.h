/* Spawn RNG: a ship's loadout follows the generator state its caller passed, not the thread's random word.
 * X4's ship generator picks the macro from the caller's explicit state but the loadout (engines, shields,
 * turrets) from the thread's word, which during the load is seeded from the clock: every load-spawned ship
 * was equipped differently per client. In each Generate call the thread's word is set from the explicit
 * state and put back after. On in every session: native_gate_spawn_rng = 'key'.
 * Limits: a null or unreadable state keeps X4's word (counted). History: docs/native/history/spawn_rng.md */

/* Entry points.
 *   spawn_rng_arm(mode)                 Lua gate.spawn_rng(mode), UI thread, before the load
 *   spawn_rng_begin(), spawn_rng_end()  the shared Generate wrapper behind thunk slot 3072
 *                                       (determinism/random/creation_trace_forward.h), any thread
 *   spawn_rng_owned(), _restore()       core/gate.c: the code check; the stop
 *   spawn_rng_status(), spawn_rng_row(i)  Lua: the SPAWN_RNG row; SPAWN_RNG_ROW rows by absolute index
 * The Linux gate defines SPAWN_RNG_OWN_PLATFORM and brings its own entry, hook and arming.
 * The Lua methods are in determinism/random/lua/spawn_rng_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_spawn_rng        'key' (default) | 'observe': derives the key without writing
 *   native_gate_spawn_rng_rows   diagnostic: SPAWN_RNG rows in a play session
 * Stop: SPAWN_RNG_STOP_REASON (110), a Generate unwound or a thread without a word. The hook shares
 * Generate's entry with the creation trace: each refuses while the other is installed. */

/* ---- Constants and records ---- */

#ifndef SPAWN_RNG_OWN_PLATFORM
#define SPAWN_RNG_ENTRY 0xc841b0u
#define SPAWN_RNG_THUNK 3072u
#endif
#define SPAWN_RNG_DOMAIN 0x58344c5350574e31ULL /* "X4LSPWN1" */
#define SPAWN_RNG_RING 1024u
#define SPAWN_RNG_STOP_REASON 110u
enum {
    SPAWN_RNG_OBSERVE = 0,
    SPAWN_RNG_KEY = 1
};
typedef struct {
    uint64_t *word;
    uint64_t saved, state, key, entry, tick;
    unsigned phase, ui, active;
    uint64_t site;
    uint32_t chain[4];
    uintptr_t at;
} spawn_rng_scope;   /* site: Generate's return RVA; chain: the image frames above it */
typedef struct {
    uint64_t tick, state, key, caller, entry, exit;
    uint32_t draws, phase, ui, normal, mode;
    uint64_t site;
    uint32_t chain[4];
    uintptr_t at;
} spawn_rng_row_t;
static volatile LONG spawn_rng_active;
static int spawn_rng_armed, spawn_rng_installed, spawn_rng_restored, spawn_rng_mode;
static uint64_t spawn_rng_original_word, spawn_rng_patched_word;
static volatile LONG64 spawn_rng_calls, spawn_rng_keyed, spawn_rng_null, spawn_rng_unreadable,
        spawn_rng_failures, spawn_rng_cursor;
static volatile LONG64 spawn_rng_boot_calls;
static spawn_rng_row_t spawn_rng_ring[SPAWN_RNG_RING];
/* The job a generator state belongs to, its ID's FNV-1a hash (0: none; session/join/join.h). */
static uint64_t (*spawn_rng_job)(uintptr_t state);
/* The calling thread's random word; replaceable by the offline tests. */
static uint64_t *(*spawn_rng_word)(void) = interrupt_rng;

/* ---- The scope around Generate ---- */

/* Sets the thread's word from the explicit state ('key'); 0 when the scope does not apply. */
static int spawn_rng_begin(uintptr_t state_pointer, spawn_rng_scope *s) {
    memset(s, 0, sizeof(*s));
    if (!InterlockedCompareExchange(&spawn_rng_active, 0, 0)) {
        return 0;
    }
    InterlockedIncrement64(&spawn_rng_calls);
    if (boot_phase < 3) {
        InterlockedIncrement64(&spawn_rng_boot_calls);
    }
    if (!state_pointer) {
        InterlockedIncrement64(&spawn_rng_null);
        return 0;
    }
    uint64_t state = 0, *word = spawn_rng_word();
    if (!script_rng_read((const void *)state_pointer, &state, 8)) {
        InterlockedIncrement64(&spawn_rng_unreadable);
        return 0;
    }
    if (!word) {
        InterlockedIncrement64(&spawn_rng_failures);
        return 0;
    }
    s->word = word;
    s->saved = *word;
    s->state = state;
    s->key = lockstep_seed(SPAWN_RNG_DOMAIN, state, 0, 0, 0, 0);
    s->at = state_pointer;
    s->tick = stats.issued;
    s->phase = (unsigned)boot_phase;
    s->ui = GetCurrentThreadId() == ui_thread;
    if (spawn_rng_mode == SPAWN_RNG_KEY) {
        *word = s->key;
        InterlockedIncrement64(&spawn_rng_keyed);
    }
    s->entry = *word;
    s->active = 1;
    return 1;
}
/* Always restores a keyed scope's caller word, including unwinding. */
static void spawn_rng_end(spawn_rng_scope *s, int normal) {
    if (!s->active) {
        return;
    }
    uint64_t exit = *s->word;
    if (spawn_rng_mode == SPAWN_RNG_KEY) {
        *s->word = s->saved;
    }
    if (!normal) {
        InterlockedIncrement64(&spawn_rng_failures);
    }
    LONG64 index = InterlockedIncrement64(&spawn_rng_cursor) - 1;
    spawn_rng_row_t *r = &spawn_rng_ring[(uint64_t)index % SPAWN_RNG_RING];
    *r = (spawn_rng_row_t){s->tick,
                           s->state,
                           s->key,
                           s->saved,
                           s->entry,
                           exit,
                           script_rng_steps(s->entry, exit),
                           s->phase,
                           s->ui,
                           (uint32_t)(normal != 0),
                           (uint32_t)spawn_rng_mode,
                           s->site,
                           {s->chain[0], s->chain[1], s->chain[2], s->chain[3]},
                           s->at};
    s->active = 0;
}

/* ---- The Windows site ---- */

#ifndef SPAWN_RNG_OWN_PLATFORM
static int spawn_rng_pins(void) {
    static const unsigned char entry[8] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74};
    return hash_ok(X4P(SPAWN_RNG_ENTRY), 1090,
                   "ed86616b763698739cd1635d6de0e430f804971eb10f63e9c1ae78e856b7cb5e") &&
           hash_ok(X4P(0xc82060), 3073, "fbfd2881e3e95f5225c74c2646046cf2ca3b7f27f9c9f3f77fb3e37becdf78ba") &&
           hash_ok(X4P(0x50e4a0), 4119, "bb77fd0b832098a6478588b40f756ee84ab6c6a9af321826c742900ae428761c") &&
           !memcmp(X4P(SPAWN_RNG_ENTRY), entry, sizeof(entry));
}
static int spawn_rng_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(SPAWN_RNG_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(SPAWN_RNG_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(SPAWN_RNG_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(SPAWN_RNG_ENTRY), 8);
    return actual == expected;
}
static int spawn_rng_owned(void) {
    return !spawn_rng_installed || *(volatile uint64_t *)(X4P(SPAWN_RNG_ENTRY)) == spawn_rng_patched_word;
}
/* diagnostics/traces/creation_trace.h: the other owner of this entry */
static volatile LONG creation_started;
/* Armed before loading, so the load's job spawns are covered; a loading-UI reload that reruns the
 * configuration with the same mode is accepted. */
static int spawn_rng_arm(int mode) {
    mode = mode == SPAWN_RNG_KEY ? SPAWN_RNG_KEY : SPAWN_RNG_OBSERVE;
    if (spawn_rng_armed) {
        return stats.active && spawn_rng_installed && spawn_rng_mode == mode;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || InterlockedCompareExchange(&creation_started, 0, 0) || !spawn_rng_pins() ||
        !thunk_slot_ready(SPAWN_RNG_THUNK)) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + SPAWN_RNG_THUNK + 32) - (intptr_t)(X4P(SPAWN_RNG_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    memcpy(&spawn_rng_original_word, X4P(SPAWN_RNG_ENTRY), 8);
    spawn_rng_patched_word = spawn_rng_original_word;
    unsigned char *patch = (unsigned char *)&spawn_rng_patched_word;
    int32_t rel = (int32_t)distance;
    patch[0] = 0xe9;
    memcpy(patch + 1, &rel, 4);
    spawn_rng_mode = mode;
    if (!spawn_rng_swap(spawn_rng_original_word, spawn_rng_patched_word)) {
        return 0;
    }
    spawn_rng_installed = 1;
    spawn_rng_armed = 1;
    InterlockedExchange(&spawn_rng_active, 1);
    return 1;
}
#else
static int spawn_rng_swap(uint64_t expected, uint64_t value);
#endif

/* ---- Restore, status, rows ---- */

static void spawn_rng_restore(void) {
    if (!spawn_rng_armed) {
        return;
    }
    InterlockedExchange(&spawn_rng_active, 0);
    if (spawn_rng_installed && spawn_rng_swap(spawn_rng_patched_word, spawn_rng_original_word)) {
        spawn_rng_installed = 0;
    }
    spawn_rng_restored = !spawn_rng_installed;
}
static int spawn_rng_status(char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&spawn_rng_cursor, 0, 0);
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", spawn_rng_armed);
    status_int(&row, "installed", spawn_rng_installed);
    status_int(&row, "active", spawn_rng_active);
    status_int(&row, "mode", spawn_rng_mode);
    status_int(&row, "restored", spawn_rng_restored);
    status_i64(&row, "calls", spawn_rng_calls);
    status_i64(&row, "boot_calls", spawn_rng_boot_calls);
    status_i64(&row, "keyed", spawn_rng_keyed);
    status_i64(&row, "null", spawn_rng_null);
    status_i64(&row, "unreadable", spawn_rng_unreadable);
    status_i64(&row, "records", cursor);
    status_i64(&row, "dropped", cursor > (LONG64)SPAWN_RNG_RING ? cursor - (LONG64)SPAWN_RNG_RING : 0);
    status_uint(&row, "ring", SPAWN_RNG_RING);
    status_i64(&row, "failures", spawn_rng_failures);
    return status_end(&row);
}
/* One row per call; the probe walks absolute indices until nil. */
static int spawn_rng_row(uint64_t index, char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&spawn_rng_cursor, 0, 0);
    if ((LONG64)index >= cursor) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    if (cursor > (LONG64)SPAWN_RNG_RING && index < (uint64_t)(cursor - (LONG64)SPAWN_RNG_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
    } else {
        const spawn_rng_row_t *r = &spawn_rng_ring[index % SPAWN_RNG_RING];
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_uint(&row, "phase", r->phase);
        status_uint(&row, "ui", r->ui);
        status_uint(&row, "mode", r->mode);
        status_uint(&row, "normal", r->normal);
        status_hex64(&row, "state", r->state);
        status_hex64(&row, "key", r->key);
        status_hex64(&row, "caller", r->caller);
        status_hex64(&row, "entry", r->entry);
        status_hex64(&row, "exit", r->exit);
        status_i64(&row, "draws", r->draws == UINT32_MAX ? -1LL : (long long)r->draws);
        status_hex_u64(&row, "site", r->site);
        status_key(&row, "chain");
        status_append_hex(&row, r->chain[0]);
        status_append_text(&row, ",");
        status_append_hex(&row, r->chain[1]);
        status_append_text(&row, ",");
        status_append_hex(&row, r->chain[2]);
        status_append_text(&row, ",");
        status_append_hex(&row, r->chain[3]);
        status_hex64(&row, "job", spawn_rng_job ? spawn_rng_job(r->at) : 0u);
    }
    return status_end(&row);
}
