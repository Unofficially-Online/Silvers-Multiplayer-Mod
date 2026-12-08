/* Region RNG: a hazard region's Move draws from a word keyed by tick, the region's saved ID and an ordinal.
 * A damage field's next pass at low attention is jittered by a draw from the shared simulation word.
 * One earlier draw on one client moved the pass, and the damage, which grows with the time since the last
 * pass, parted the hull and shield of every ship in the sector. Here the region's Move runs in a keyed
 * scope, and the caller's word is put back.
 * On in every session: native_gate_region_rng = 'key' (needs native_gate_world_identities).
 * Limits: a region without a saved ID keeps X4's word. History: docs/native/history/region_rng.md */

/* Entry points.
 *   region_rng_arm(mode)          Lua gate.region_rng(mode): before the load, UI thread
 *   region_rng_move(self)         called by X4: U::Region's Move slot, from the simulation thread's walk
 *   region_rng_owned()            core/gate.c hook check: the slot still ours
 *   region_rng_restore()          core/gate.c at the stop: X4's Move back
 *   region_rng_status(out, cap)   Lua gate.region_rng_status(): the REGION_RNG row
 *   region_rng_row(index, ...)    Lua gate.region_rng_row(): one row per DamageField pass
 * Read by others: region_rng_failures (stop 93), region_rng_armed and region_rng_restored (the stop path).
 * The Linux gate (linux/gate_region.h) defines REGION_RNG_SLOT and friends and REGION_RNG_OWN_PLATFORM.
 * The Lua methods are in determinism/random/lua/region_rng_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_region_rng   'key' (default) | 'observe': the same keys, derived without writing the word
 * Stop: 93, a failed scope (no thread word, an unreadable region or field vector, a full ordinal table, an
 * exception). */

/* ---- Constants ---- */

#define REGION_RNG_DOMAIN 0x58344c524547494eULL /* "X4LREGIN" */
/* The Linux gate (linux/gate_region.h) defines these for its executable, and its own pins. */
#ifndef REGION_RNG_SLOT
#define REGION_RNG_SLOT 0x2b2c270u          /* U::Region's Move slot */
#define REGION_RNG_MOVE X4_RVA_REGION_MOVE           /* U::Region::Move */
#define REGION_RNG_MOVE_LENGTH 477u
#define REGION_RNG_FIELD_VTABLE X4_RVA_DAMAGE_FIELD_VTABLE  /* U::Regions::DamageField::vftable */
#define REGION_RNG_FIELD_SLOT 0x2c4b330u    /* its per-frame update slot */
#define REGION_RNG_FIELD_UPDATE 0xee16a0u
#define REGION_RNG_FIELD_UPDATE_LENGTH 940u
#define REGION_RNG_FIELDS X4_OFF_REGION_FIELDS            /* Region field vector begin/end */
#endif
#define REGION_RNG_LAST X4_OFF_DAMAGE_FIELD_LAST_PASS_TIME             /* DamageField last pass time */
#define REGION_RNG_DUE X4_OFF_DAMAGE_FIELD_NEXT_PASS_TIME              /* DamageField next pass time */
#define REGION_RNG_FIELD_CAP 8u
#define REGION_RNG_FIELD_MAX 256u
#define REGION_RNG_TABLE 1024u
#define REGION_RNG_PROBES 128u
#define REGION_RNG_RING 4096u
enum {
    REGION_RNG_OBSERVE = 0,
    REGION_RNG_KEY = 1
};
typedef void (*region_rng_fn)(void *);

/* ---- Records and state ---- */

/* One region's Moves in the current tick (the ordinal table). */
typedef struct {
    uint64_t saved;
    uint32_t count, epoch;
} region_rng_slot_t;

/* A DamageField of a region: its place in the vector and its last and due times as double bits. */
typedef struct {
    uintptr_t field;
    uint64_t last, due;
    unsigned index;
} region_rng_field_t;

/* One row per DamageField pass. */
typedef struct {
    uint64_t tick, region, ordinal, key, word, exit, last, due, prior;
    uint32_t draws, field;
    uint8_t seeded, mapped;
} region_rng_row_t;

/* The sums of one tick, compared between clients in the status row. */
typedef struct {
    uint64_t tick, calls, keyed, passes, draws, keyset, dueset;
    uint32_t open;
} region_rng_tally;

/* Arming and the scope: UI thread; the counters are atomic. */
static volatile LONG region_rng_active;
static int region_rng_armed, region_rng_installed, region_rng_restored, region_rng_mode, region_rng_depth;
static uint32_t region_rng_epoch;
static uint64_t region_rng_epoch_tick = UINT64_MAX, region_rng_draws;
static region_rng_slot_t region_rng_slots[REGION_RNG_TABLE];
static region_rng_row_t region_rng_ring[REGION_RNG_RING];
static region_rng_tally region_rng_now, region_rng_last;
static volatile LONG64 region_rng_calls, region_rng_scoped, region_rng_keyed, region_rng_passed,
        region_rng_threads, region_rng_nested, region_rng_unmapped, region_rng_table_full,
        region_rng_fields_seen, region_rng_field_overflow, region_rng_passes, region_rng_draws_unknown,
        region_rng_cursor, region_rng_failures;

/* ---- Ordinal ---- */

/* Per-tick ordinal of a region's Moves; 0 when the bounded table is exhausted.
 * A slot of an older epoch is empty, so a new tick costs one increment. */
static uint64_t region_rng_ordinal(uint64_t tick, uint64_t saved) {
    if (region_rng_epoch_tick != tick) {
        region_rng_epoch_tick = tick;
        if (!++region_rng_epoch) {
            memset(region_rng_slots, 0, sizeof(region_rng_slots));
            region_rng_epoch = 1;
        }
    }
    unsigned first = (unsigned)(lockstep_mix(saved) & (REGION_RNG_TABLE - 1));
    for (unsigned n = 0; n < REGION_RNG_PROBES; n++) {
        region_rng_slot_t *s = &region_rng_slots[(first + n) & (REGION_RNG_TABLE - 1)];
        if (s->epoch != region_rng_epoch) {
            s->epoch = region_rng_epoch;
            s->saved = saved;
            s->count = 1;
            return 1;
        }
        if (s->saved == saved) {
            return ++s->count;
        }
    }
    return 0;
}

/* ---- Field walk and memo ---- */

/* The walk of a region's field vector, remembered per region: a vector with the same place, length and
 * pointers holds the same fields, whose vtables are checked again. Two ways a set, by the region's address.
 * Rows and status only: nothing the walk finds reaches the simulation. */
#define REGION_RNG_MEMO 4096u
typedef struct {
    const unsigned char *self;
    uintptr_t begin;
    uint64_t hash;
    uint32_t n, found, overflow;
    uint16_t index[REGION_RNG_FIELD_CAP];
} region_rng_memo_t;
static region_rng_memo_t region_rng_memo[REGION_RNG_MEMO];
static volatile LONG64 region_rng_walks, region_rng_memo_hits;
static void region_rng_memo_flush(void) {
    memset(region_rng_memo, 0, sizeof(region_rng_memo));
}

/* The DamageFields of a region's field vector (guarded reads; at most CAP
 * are followed, the rest counted). 0 when the vector itself is unreadable. */
static int region_rng_fields(const unsigned char *self, region_rng_field_t *out, unsigned *count,
                             int counted) {
    uintptr_t bounds[2];
    *count = 0;
    if (!script_rng_read(self + REGION_RNG_FIELDS, bounds, sizeof(bounds)) || bounds[1] < bounds[0] ||
        ((bounds[1] - bounds[0]) & 7) || (bounds[1] - bounds[0]) / 8 > REGION_RNG_FIELD_MAX ||
        (bounds[1] > bounds[0] && !bounds[0])) {
        return 0;
    }
    const unsigned n = (unsigned)((bounds[1] - bounds[0]) / 8);
    uintptr_t fields[REGION_RNG_FIELD_MAX];
    if (n && !script_rng_read((const void *)bounds[0], fields, 8u * (size_t)n)) {
        return 0;
    }
    uint64_t hash = lockstep_mix(0x52474e4d454d4f31ull ^ n);   /* "RGNMEMO1" */
    for (unsigned i = 0; i < n; i++) {
        hash = lockstep_mix(hash ^ (uint64_t)fields[i]);
    }
    region_rng_memo_t *const set =
            &region_rng_memo[lockstep_mix((uint64_t)(uintptr_t)self) & (REGION_RNG_MEMO - 2u)];
    region_rng_memo_t *m = set[1].self == self ? &set[1] : &set[0]; /* this region's way, else the first */
    if (m->self == self && m->begin == bounds[0] && m->n == n && m->hash == hash) {
        int same = 1;
        for (unsigned j = 0; j < m->found && same; j++) {
            const unsigned i = m->index[j];
            uintptr_t vtable = 0;
            uint64_t times[2];
            if (!fields[i] || !script_rng_read((const void *)fields[i], &vtable, 8)) {
                return 0;
            }
            if (vtable != (uintptr_t)(X4P(REGION_RNG_FIELD_VTABLE))) {
                same = 0;
                break;
            } /* another object: walk again */
            if (!script_rng_read((const void *)(fields[i] + REGION_RNG_LAST), times, sizeof(times))) {
                return 0;
            }
            region_rng_field_t *f = &out[j];
            f->field = fields[i];
            f->index = i;
            f->last = times[0];
            f->due = times[1];
        }
        if (same) {
            *count = m->found;
            if (counted && m->overflow) {
                InterlockedAdd64(&region_rng_field_overflow, (LONG64)m->overflow);
            }
            InterlockedIncrement64(&region_rng_memo_hits);
            return 1;
        }
    }
    InterlockedIncrement64(&region_rng_walks);
    uint32_t overflow = 0;
    for (unsigned i = 0; i < n; i++) {
        const uintptr_t field = fields[i];
        uintptr_t vtable = 0;
        if (!field || !script_rng_read((const void *)field, &vtable, 8)) {
            *count = 0;
            return 0;
        }
        if (vtable != (uintptr_t)(X4P(REGION_RNG_FIELD_VTABLE))) {
            continue;
        }
        if (*count == REGION_RNG_FIELD_CAP) {
            ++overflow;
            if (counted) {
                InterlockedIncrement64(&region_rng_field_overflow);
            }
            continue;
        }
        region_rng_field_t *f = &out[*count];
        f->field = field;
        f->index = i;
        uint64_t times[2];
        if (!script_rng_read((const void *)(field + REGION_RNG_LAST), times, sizeof(times))) {
            *count = 0;
            return 0;
        }
        f->last = times[0];
        f->due = times[1];
        ++*count;
    }
    if (m->self != self) {
        m = !set[0].self   ? &set[0]
            : !set[1].self ? &set[1]
                           : &set[(lockstep_mix(hash) >> 32) & 1u]; /* a free way, else either */
    }
    m->self = self;
    m->begin = bounds[0];
    m->n = n;
    m->hash = hash;
    m->found = *count;
    m->overflow = overflow;
    for (unsigned j = 0; j < *count; j++) {
        m->index[j] = (uint16_t)out[j].index;
    }
    return 1;
}

/* ---- Tallies and rows ---- */

/* A new tick's tally; the finished one becomes the last. */
static void region_rng_roll(uint64_t tick) {
    if (region_rng_now.open && region_rng_now.tick == tick) {
        return;
    }
    if (region_rng_now.open) {
        region_rng_last = region_rng_now;
    }
    memset(&region_rng_now, 0, sizeof(region_rng_now));
    region_rng_now.tick = tick;
    region_rng_now.open = 1;
}

/* A pass is a changed due time; the field must still sit at the same index. */
static void region_rng_record(const unsigned char *self, const region_rng_field_t *before, unsigned count,
                              uint64_t tick, uint64_t saved, uint64_t ordinal, uint64_t key, uint64_t word,
                              uint64_t exit, int seeded) {
    uint32_t draws = exit == word ? 0 : script_rng_steps(word, exit);
    if (draws == UINT32_MAX) {
        InterlockedIncrement64(&region_rng_draws_unknown);
    } else {
        region_rng_draws += draws;
        region_rng_now.draws += draws;
    }
    if (!count) {
        return;
    }
    region_rng_field_t after[REGION_RNG_FIELD_CAP];
    unsigned now = 0;
    if (!region_rng_fields(self, after, &now, 0)) {
        InterlockedIncrement64(&region_rng_failures);
        return;
    }
    for (unsigned i = 0; i < count; i++) {
        const region_rng_field_t *b = &before[i], *a = NULL;
        for (unsigned j = 0; j < now && !a; j++) {
            if (after[j].field == b->field && after[j].index == b->index) {
                a = &after[j];
            }
        }
        if (!a || a->due == b->due) {
            continue;
        }
        InterlockedIncrement64(&region_rng_passes);
        ++region_rng_now.passes;
        region_rng_now.dueset +=
                lockstep_mix(saved ^ lockstep_mix(((uint64_t)a->index << 32) ^
                                                  lockstep_mix(a->due ^ lockstep_mix(a->last))));
        LONG64 index = InterlockedIncrement64(&region_rng_cursor) - 1;
        region_rng_row_t *r = &region_rng_ring[(uint64_t)index % REGION_RNG_RING];
        r->tick = tick;
        r->region = saved;
        r->ordinal = ordinal;
        r->key = key;
        r->word = word;
        r->exit = exit;
        r->last = a->last;
        r->due = a->due;
        r->prior = b->due;
        r->draws = draws;
        r->field = a->index;
        r->seeded = (uint8_t)seeded;
        r->mapped = saved != 0;
    }
}

/* ---- The scope ---- */

/* rng = the executing thread's RNG word. */
static void region_rng_run(region_rng_fn original, uint64_t *rng, void *self) {
    InterlockedIncrement64(&region_rng_calls);
    if (!InterlockedCompareExchange(&region_rng_active, 0, 0) || !stats.active || boot_phase != 3) {
        InterlockedIncrement64(&region_rng_passed);
        original(self);
        return;
    }
    /* Like the script scopes: another thread runs natively and is counted. */
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&region_rng_threads);
        original(self);
        return;
    }
    if (region_rng_depth) {
        InterlockedIncrement64(&region_rng_nested);
        original(self);
        return;
    }
    unsigned char *object = self;
    uint64_t runtime = 0;
    region_rng_field_t fields[REGION_RNG_FIELD_CAP];
    unsigned count = 0;
    if (!rng || !script_rng_read(object + 8, &runtime, 8) || !runtime ||
        !region_rng_fields(object, fields, &count, 1)) {
        InterlockedIncrement64(&region_rng_failures);
        original(self);
        return;
    }
    uint64_t tick = stats.issued, saved = script_rng_saved(runtime), ordinal = 0, key = 0;
    region_rng_roll(tick);
    ++region_rng_now.calls;
    if (count) {
        InterlockedAdd64(&region_rng_fields_seen, (LONG64)count);
    }
    if (!saved) {
        InterlockedIncrement64(&region_rng_unmapped);
    } else if (!(ordinal = region_rng_ordinal(tick, saved))) {
        InterlockedIncrement64(&region_rng_table_full);
        InterlockedIncrement64(&region_rng_failures);
        original(self);
        return;
    } else {
        key = lockstep_seed(REGION_RNG_DOMAIN, tick, saved, 0, ordinal, 0);
        InterlockedIncrement64(&region_rng_scoped);
    }
    int seeded = saved && region_rng_mode == REGION_RNG_KEY;
    uint64_t natural = *rng, word = natural, exit = natural;
    DWORD error = GetLastError();
    if (seeded) {
        *rng = key;
        word = key;
        InterlockedIncrement64(&region_rng_keyed);
        ++region_rng_now.keyed;
        region_rng_now.keyset += lockstep_mix(key);
    }
    SetLastError(error);
    ++region_rng_depth;
    __try {
        original(self);
    } __finally {
        error = GetLastError();
        --region_rng_depth;
        exit = *rng;
        if (seeded) {
            *rng = natural;
        }
        if (AbnormalTermination()) {
            InterlockedIncrement64(&region_rng_failures);
        }
        SetLastError(error);
    }
    error = GetLastError();
    region_rng_record(object, fields, count, tick, saved, ordinal, key, word, exit, seeded);
    SetLastError(error);
}

/* noinline keeps the TEB read out of the SEH funclet of the scope. */
static __attribute__((noinline)) void region_rng_move(void *self) {
    region_rng_run((region_rng_fn)(X4P(REGION_RNG_MOVE)), interrupt_rng(), self);
}

/* ---- The site ---- */

/* Pins: X4's Move and the DamageField update, and both vtable slots. */
#ifndef REGION_RNG_OWN_PLATFORM
static int region_rng_pinned(void) {
    return hash_ok(X4P(REGION_RNG_MOVE), REGION_RNG_MOVE_LENGTH,
                   "2881619c10d25c81e817fb6a142740b71fe32c99d4ec22ebd43c0a838a9a4ef7") &&
           hash_ok(X4P(REGION_RNG_FIELD_UPDATE), REGION_RNG_FIELD_UPDATE_LENGTH,
                   "9717109c4eaf193fe03575f6cf27297cca1600a766d94820327ead9bd275fc79") &&
           *(void **)(X4P(REGION_RNG_SLOT)) == (void *)(X4P(REGION_RNG_MOVE)) &&
           *(void **)(X4P(REGION_RNG_FIELD_SLOT)) == (void *)(X4P(REGION_RNG_FIELD_UPDATE));
}
#endif

static int region_rng_owned(void) {
    return !region_rng_installed || *(void **)(X4P(REGION_RNG_SLOT)) == (void *)region_rng_move;
}

/* Armed once at boot, before load (idempotent on a loading-UI reload with the
 * same mode). Keys need the world identity map. */
static int region_rng_arm(int mode) {
    mode = mode == REGION_RNG_KEY ? REGION_RNG_KEY : REGION_RNG_OBSERVE;
    if (region_rng_armed) {
        return stats.active && region_rng_installed && region_rng_mode == mode;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !world_identity_installed || !region_rng_pinned() ||
        !script_rng_slot_swap(REGION_RNG_SLOT, X4P(REGION_RNG_MOVE), (void *)region_rng_move)) {
        return 0;
    }
    region_rng_memo_flush();
    region_rng_installed = 1;
    region_rng_mode = mode;
    region_rng_armed = 1;
    InterlockedExchange(&region_rng_active, 1);
    return 1;
}

/* Open scopes still restore their own words; this gives the slot back. */
static void region_rng_restore(void) {
    if (!region_rng_armed) {
        return;
    }
    InterlockedExchange(&region_rng_active, 0);
    if (region_rng_installed &&
        script_rng_slot_swap(REGION_RNG_SLOT, (void *)region_rng_move, X4P(REGION_RNG_MOVE))) {
        region_rng_installed = 0;
    }
    region_rng_restored = !region_rng_installed;
}

/* ---- Status and rows ---- */

static int region_rng_status(char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&region_rng_cursor, 0, 0);
    LONG64 dropped = cursor > (LONG64)REGION_RNG_RING ? cursor - (LONG64)REGION_RNG_RING : 0;
    const region_rng_tally *t = &region_rng_now, *l = &region_rng_last;
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", region_rng_armed);
    status_int(&row, "installed", region_rng_installed);
    status_int(&row, "active", region_rng_active);
    status_int(&row, "mode", region_rng_mode);
    status_int(&row, "restored", region_rng_restored);
    status_i64(&row, "calls", region_rng_calls);
    status_i64(&row, "scoped", region_rng_scoped);
    status_i64(&row, "keyed", region_rng_keyed);
    status_i64(&row, "passed", region_rng_passed);
    status_i64(&row, "threads", region_rng_threads);
    status_i64(&row, "nested", region_rng_nested);
    status_i64(&row, "unmapped", region_rng_unmapped);
    status_i64(&row, "table_full", region_rng_table_full);
    status_i64(&row, "fields", region_rng_fields_seen);
    status_i64(&row, "field_overflow", region_rng_field_overflow);
    status_i64(&row, "passes", region_rng_passes);
    status_u64(&row, "draws", region_rng_draws);
    status_i64(&row, "draws_unknown", region_rng_draws_unknown);
    status_u64(&row, "cur_tick", t->tick);
    status_u64(&row, "cur_calls", t->calls);
    status_u64(&row, "cur_keyed", t->keyed);
    status_u64(&row, "cur_passes", t->passes);
    status_u64(&row, "cur_draws", t->draws);
    status_hex64(&row, "cur_keyset", t->keyset);
    status_hex64(&row, "cur_dueset", t->dueset);
    status_u64(&row, "last_tick", l->tick);
    status_u64(&row, "last_calls", l->calls);
    status_u64(&row, "last_keyed", l->keyed);
    status_u64(&row, "last_passes", l->passes);
    status_u64(&row, "last_draws", l->draws);
    status_hex64(&row, "last_keyset", l->keyset);
    status_hex64(&row, "last_dueset", l->dueset);
    status_i64(&row, "records", cursor);
    status_i64(&row, "dropped", dropped);
    status_uint(&row, "ring", REGION_RNG_RING);
    status_i64(&row, "walks", region_rng_walks);
    status_i64(&row, "memo_hits", region_rng_memo_hits);
    status_i64(&row, "failures", region_rng_failures);
    return status_end(&row);
}

/* One census row per DamageField pass; evicted rows report evicted=1. Times
 * are exact double bits: last = this pass, due = next pass, prior = old due. */
static int region_rng_row(uint64_t index, char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&region_rng_cursor, 0, 0);
    if ((LONG64)index >= cursor) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    if (cursor > (LONG64)REGION_RNG_RING && index < (uint64_t)(cursor - (LONG64)REGION_RNG_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
    } else {
        const region_rng_row_t *r = &region_rng_ring[index % REGION_RNG_RING];
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_hex64(&row, "region", r->region);
        status_uint(&row, "field", r->field);
        status_u64(&row, "ord", r->ordinal);
        status_uint(&row, "mapped", r->mapped);
        status_uint(&row, "seeded", r->seeded);
        status_hex64(&row, "key", r->key);
        status_hex64(&row, "word", r->word);
        status_hex64(&row, "exit", r->exit);
        status_i64(&row, "draws", r->draws == UINT32_MAX ? -1LL : (long long)r->draws);
        status_hex64(&row, "last", r->last);
        status_hex64(&row, "due", r->due);
        status_hex64(&row, "prior", r->prior);
    }
    return status_end(&row);
}
