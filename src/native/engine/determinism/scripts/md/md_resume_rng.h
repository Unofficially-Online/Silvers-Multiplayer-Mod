/* MD resume RNG: the cue delays X4 draws again while loading a save are drawn from keyed streams.
 * A cue saved during its delay gets a new random delay at load; that draw used a word that differs per PC.
 * Each such draw now takes a key built from the cue's path, its delay slot, its saved time and the tick.
 * Turn on: native_gate_md_resume_rng = true, on in every session.
 * Limits: delays without a range make no draw. Any failure stops the gate (stop 87).
 * History: docs/native/history/md_resume_rng.md */

/* How it works.
 * The call in Cue_ResumeAfterLoad that evaluates a cue's delay again goes through a thunk to md_resume_delay.
 * It draws under lockstep_seed(MD_RESUME_DOMAIN, tick, owner, slot, ordinal, activation): owner hashes the
 * static cue's path (0 when the path is refused), slot is the delay slot, activation the bits of the saved
 * activation time and ordinal the count of that triple in the tick.
 * The caller's word comes back afterwards, also when unwinding.
 * Pointers and runtime IDs never enter the key; rows keep the word the draw would have used. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/md/lua/md_resume_rng_lua.h.
 *   md_resume_arm()                  gate.md_resume_rng(), at boot before the load (UI thread)
 *   md_resume_delay(cue, slot)       called by X4: the redirected call in Cue_ResumeAfterLoad, through thunk
 *                                    slot MD_RESUME_THUNK
 *   md_resume_run(...)               the body; also the Linux gate's entry (linux/gate_md_resume.h)
 *   md_resume_owned()                every gate tick: the patch is still ours
 *   md_resume_restore()              finish(): X4's call back
 *   md_resume_status(out, size)      gate.md_resume_rng_status(): the status row
 *   md_resume_row(index, out, size)  gate.md_resume_rng_row(): one census row per keyed draw */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_md_resume_rng   true (default)
 * Stop reason 87: no RNG word, not a cue, a foreign caller, an unreadable time, a full table or an abnormal
 * unwind. */

/* ---- Keys and state ---- */

#define MD_RESUME_DOMAIN 0x58344c4d44524553ULL /* "X4LMDRES" */
/* The Linux gate (linux/gate_md_resume.h) defines these for its executable, and its own patch. */
#ifndef MD_RESUME_OWN_PLATFORM
#define MD_RESUME_CALLER 0x1115960u /* Cue_ResumeAfterLoad */
#define MD_RESUME_SITE 0x1115badu   /* E8 -> MD_RESUME_DELAY */
#define MD_RESUME_DELAY 0x111f8c0u  /* cue delay evaluator: (cue, slot) -> double seconds */
#define MD_RESUME_THUNK 4032u
#endif
#define MD_RESUME_TABLE 4096u
#define MD_RESUME_PROBES 128u
#define MD_RESUME_RING 1024u
typedef double (*md_resume_fn)(void *, uint64_t);
typedef struct {
    uint64_t tick, owner, slot, activation;
    uint32_t count, used;
} md_resume_slot_t;
typedef struct {
    uint64_t tick, owner, slot, activation, ordinal, key, natural, exit, delay;
    uint32_t draws;
    uint8_t unnamed, thread;
    char name[64];
} md_resume_row_t;
static volatile LONG md_resume_active;
static int md_resume_armed, md_resume_installed, md_resume_restored;
static int32_t md_resume_original_rel, md_resume_patched_rel;
static md_resume_slot_t md_resume_slots[MD_RESUME_TABLE];
static md_resume_row_t md_resume_ring[MD_RESUME_RING];
static uint64_t md_resume_slots_tick = UINT64_MAX, md_resume_draws, md_resume_keyset, md_resume_drawset,
                md_resume_delayset;
static volatile LONG64 md_resume_calls, md_resume_keyed, md_resume_passed, md_resume_unnamed,
        md_resume_threads, md_resume_foreign, md_resume_table_full, md_resume_draws_unknown, md_resume_cursor,
        md_resume_failures;

/* Per-tick (owner, slot, activation) ordinal; 0 when the bounded table is exhausted. */
static uint64_t md_resume_ordinal(uint64_t tick, uint64_t owner, uint64_t slot, uint64_t activation) {
    if (md_resume_slots_tick != tick) {
        memset(md_resume_slots, 0, sizeof(md_resume_slots));
        md_resume_slots_tick = tick;
    }
    unsigned first = (unsigned)(lockstep_mix(owner ^ lockstep_mix(slot ^ lockstep_mix(activation))) &
                                (MD_RESUME_TABLE - 1));
    for (unsigned n = 0; n < MD_RESUME_PROBES; n++) {
        md_resume_slot_t *s = &md_resume_slots[(first + n) & (MD_RESUME_TABLE - 1)];
        if (!s->used) {
            s->used = 1;
            s->tick = tick;
            s->owner = owner;
            s->slot = slot;
            s->activation = activation;
            s->count = 1;
            return 1;
        }
        if (s->owner == owner && s->slot == slot && s->activation == activation) {
            return ++s->count;
        }
    }
    return 0;
}

/* ---- Evidence ring ---- */

static void md_resume_record(const script_rng_identity *id, uint64_t tick, uint64_t slot, uint64_t activation,
                             uint64_t ordinal, uint64_t key, uint64_t natural, uint64_t exit, double delay,
                             int unnamed, int thread) {
    uint32_t draws = script_rng_steps(key, exit);
    uint64_t bits;
    memcpy(&bits, &delay, 8);
    if (draws == UINT32_MAX) {
        InterlockedIncrement64(&md_resume_draws_unknown);
    } else {
        md_resume_draws += draws;
    }
    md_resume_keyset += lockstep_mix(key);
    md_resume_drawset += lockstep_mix(key ^ ((uint64_t)draws * 0x9e3779b97f4a7c15ULL));
    md_resume_delayset += lockstep_mix(key ^ lockstep_mix(bits));
    LONG64 index = InterlockedIncrement64(&md_resume_cursor) - 1;
    md_resume_row_t *r = &md_resume_ring[(uint64_t)index % MD_RESUME_RING];
    r->tick = tick;
    r->owner = id->owner;
    r->slot = slot;
    r->activation = activation;
    r->ordinal = ordinal;
    r->key = key;
    r->natural = natural;
    r->exit = exit;
    r->delay = bits;
    r->draws = draws;
    r->unnamed = (uint8_t)unnamed;
    r->thread = (uint8_t)thread;
    memcpy(r->name, id->name, sizeof(r->name));
}

/* ---- The keyed call ---- */

/* back = the native return address; rng = the executing thread's TLS word. */
static double md_resume_run(uintptr_t back, md_resume_fn original, uint64_t *rng, void *cue, uint64_t slot) {
    InterlockedIncrement64(&md_resume_calls);
    if (back != (uintptr_t)(X4P(MD_RESUME_SITE) + 5)) {
        InterlockedIncrement64(&md_resume_foreign);
        InterlockedIncrement64(&md_resume_failures);
        return original(cue, slot);
    }
    if (!InterlockedCompareExchange(&md_resume_active, 0, 0) || !stats.active) {
        InterlockedIncrement64(&md_resume_passed);
        return original(cue, slot);
    }
    script_rng_identity id;
    memset(&id, 0, sizeof(id));
    id.kind = SCRIPT_RNG_MD;
    id.local = (uintptr_t)cue;
    unsigned why = rng ? script_rng_md(&id) : SR_UNREADABLE;
    uint64_t activation = 0;
    if ((why != SR_OK && why != SR_UNNAMED) || !read_local((unsigned char *)cue + 0x1f8, &activation, 8)) {
        InterlockedIncrement64(&md_resume_failures);
        return original(cue, slot);
    }
    int unnamed = why == SR_UNNAMED, thread = GetCurrentThreadId() != ui_thread;
    if (unnamed) {
        id.owner = 0;
        id.name[0] = 0;
        InterlockedIncrement64(&md_resume_unnamed);
    }
    if (thread) {
        InterlockedIncrement64(&md_resume_threads);
    }
    uint64_t tick = stats.issued, ordinal = md_resume_ordinal(tick, id.owner, slot, activation);
    if (!ordinal) {
        InterlockedIncrement64(&md_resume_table_full);
        InterlockedIncrement64(&md_resume_failures);
        return original(cue, slot);
    }
    uint64_t key = lockstep_seed(MD_RESUME_DOMAIN, tick, id.owner, slot, ordinal, activation), natural = *rng,
             exit = natural;
    double delay = 0;
    DWORD error = GetLastError();
    *rng = key;
    InterlockedIncrement64(&md_resume_keyed);
    SetLastError(error);
    __try {
        delay = original(cue, slot);
    } __finally {
        error = GetLastError();
        exit = *rng;
        *rng = natural;
        if (AbnormalTermination()) {
            InterlockedIncrement64(&md_resume_failures);
        } else {
            md_resume_record(&id, tick, slot, activation, ordinal, key, natural, exit, delay, unnamed,
                             thread);
        }
        SetLastError(error);
    }
    return delay;
}
/* noinline: the return address is the native caller's (the thunk jumps). */
static __attribute__((noinline)) double md_resume_delay(void *cue, uint64_t slot) {
    return md_resume_run((uintptr_t)__builtin_return_address(0), (md_resume_fn)(X4P(MD_RESUME_DELAY)),
                         interrupt_rng(), cue, slot);
}

/* ---- The patch (Windows; the Linux gate has its own) ---- */

#ifndef MD_RESUME_OWN_PLATFORM
/* The caller with the call site, the evaluator, and the cue-name layout. */
static int md_resume_pinned(void) {
    return npc_layout_pinned() &&
           hash_ok(X4P(0x1111a40), 905, "bde488a4463be31fa0a9d096c61c1b5922d2b1e3191a939bf11302905e688ee4") &&
           hash_ok(X4P(MD_RESUME_CALLER), 716,
                   "13f50df874238bf75f8b6ed321847b42ef380e507775f419843ede0aefc93439") &&
           hash_ok(X4P(MD_RESUME_DELAY), 204,
                   "4ef0d708fd22c34127043a5c56f56315650175e786359ee323448e75414afd56");
}
/* The rel32 at site+1 is unaligned but inside one 64-byte line: one locked CAS. */
static int md_resume_swap(int32_t expected, int32_t value) {
    unsigned char *rel = X4P(MD_RESUME_SITE) + 1;
    DWORD old, ignored;
    if (((uintptr_t)rel & 63) > 60 || !VirtualProtect(rel, 4, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    int32_t actual = (int32_t)InterlockedCompareExchange((volatile LONG *)rel, (LONG)value, (LONG)expected);
    VirtualProtect(rel, 4, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(MD_RESUME_SITE), 5);
    return actual == expected;
}
/* Original and patched rel32: E8 to the evaluator becomes E8 to the thunk. */
static int md_resume_prepare(void) {
    unsigned char call[5];
    int32_t rel;
    if (!read_local(X4P(MD_RESUME_SITE), call, 5) || call[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, call + 1, 4);
    if ((uintptr_t)(X4P(MD_RESUME_SITE) + 5) + (intptr_t)rel != (uintptr_t)(X4P(MD_RESUME_DELAY))) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + MD_RESUME_THUNK) - (intptr_t)(X4P(MD_RESUME_SITE) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    md_resume_original_rel = rel;
    md_resume_patched_rel = (int32_t)distance;
    return 1;
}
static int md_resume_owned(void) {
    int32_t rel = 0;
    if (!md_resume_installed) {
        return 1;
    }
    memcpy(&rel, X4P(MD_RESUME_SITE) + 1, 4);
    return rel == md_resume_patched_rel;
}
/* Armed once at boot, before load (idempotent on a loading-UI reload). */
static int md_resume_arm(void) {
    if (md_resume_armed) {
        return stats.active && md_resume_installed;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || !md_resume_pinned() || !thunk_slot_ready(MD_RESUME_THUNK) || !md_resume_prepare() ||
        !md_resume_swap(md_resume_original_rel, md_resume_patched_rel)) {
        return 0;
    }
    md_resume_installed = 1;
    md_resume_armed = 1;
    InterlockedExchange(&md_resume_active, 1);
    return 1;
}
/* Open scopes still restore their own words; this gives the call back. */
static void md_resume_restore(void) {
    if (!md_resume_armed) {
        return;
    }
    InterlockedExchange(&md_resume_active, 0);
    if (md_resume_installed && md_resume_swap(md_resume_patched_rel, md_resume_original_rel)) {
        md_resume_installed = 0;
    }
    md_resume_restored = !md_resume_installed;
}
#endif

/* ---- Status and rows ---- */

static int md_resume_status(char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&md_resume_cursor, 0, 0);
    LONG64 dropped = cursor > (LONG64)MD_RESUME_RING ? cursor - (LONG64)MD_RESUME_RING : 0;
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", md_resume_armed);
    status_int(&row, "installed", md_resume_installed);
    status_int(&row, "active", md_resume_active);
    status_int(&row, "restored", md_resume_restored);
    status_i64(&row, "calls", md_resume_calls);
    status_i64(&row, "keyed", md_resume_keyed);
    status_i64(&row, "passed", md_resume_passed);
    status_i64(&row, "unnamed", md_resume_unnamed);
    status_i64(&row, "threads", md_resume_threads);
    status_i64(&row, "foreign", md_resume_foreign);
    status_i64(&row, "table_full", md_resume_table_full);
    status_u64(&row, "draws", md_resume_draws);
    status_i64(&row, "draws_unknown", md_resume_draws_unknown);
    status_hex64(&row, "keyset", md_resume_keyset);
    status_hex64(&row, "drawset", md_resume_drawset);
    status_hex64(&row, "delayset", md_resume_delayset);
    status_i64(&row, "records", cursor);
    status_i64(&row, "dropped", dropped);
    status_uint(&row, "ring", MD_RESUME_RING);
    status_i64(&row, "failures", md_resume_failures);
    status_i64(&row, "cue_refused", InterlockedCompareExchange64(&cue_path_refusals, 0, 0));
    status_text(&row, "cue_refusal", cue_path_refusal);
    return status_end(&row);
}
/* One census row per call; evicted rows report evicted=1 so the probe keeps going. */
static int md_resume_row(uint64_t index, char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&md_resume_cursor, 0, 0);
    if ((LONG64)index >= cursor) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    if (cursor > (LONG64)MD_RESUME_RING && index < (uint64_t)(cursor - (LONG64)MD_RESUME_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
    } else {
        const md_resume_row_t *r = &md_resume_ring[index % MD_RESUME_RING];
        char name[sizeof(r->name)];
        memcpy(name, r->name, sizeof(name));
        name[sizeof(name) - 1] = 0;
        for (size_t i = 0; name[i]; i++) {
            if ((unsigned char)name[i] <= 32 || (unsigned char)name[i] > 126 || name[i] == '|') {
                name[i] = '_';
            }
        }
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_hex64(&row, "owner", r->owner);
        status_u64(&row, "slot", r->slot);
        status_hex64(&row, "activation", r->activation);
        status_u64(&row, "ord", r->ordinal);
        status_hex64(&row, "key", r->key);
        status_hex64(&row, "natural", r->natural);
        status_hex64(&row, "exit", r->exit);
        status_i64(&row, "draws", r->draws == UINT32_MAX ? -1LL : (long long)r->draws);
        status_hex64(&row, "delay", r->delay);
        status_uint(&row, "unnamed", r->unnamed);
        status_uint(&row, "thread", r->thread);
        status_text(&row, "name", name[0] ? name : "-");
    }
    return status_end(&row);
}
