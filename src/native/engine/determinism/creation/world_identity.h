/* World identity: the saved UniverseID of every object the snapshot load imports, by runtime ID.
 * Runtime IDs differ between clients; a saved ID names one object on every client, so keyed fixes use it.
 * Ask world_identity_lookup for the saved ID, world_identity_key for any portable key (saved, then created).
 * Turn on: native_gate_world_identities = true, on in every session; it hooks the save's ID import.
 * Limits: objects made after the import have no saved ID; the table is sealed at the first live frame.
 * History: docs/native/history/world_identity.md */

/* How it works.
 * A jump at the import function's entry leads through thunk slot 944 to world_identity_import, which calls
 * X4's original once and records runtime ID -> saved ID. No X4 registry or simulation state is written. At
 * the first live frame the table is sealed: lookups then read it without the lock, through per-thread
 * caches, and a sorted copy answers saved -> runtime. */

/* Entry points (callers in core/gate.c unless named; lua_key_of in lua/world_identity_lua.h).
 *   world_identity_install()           at boot (boot option bit 46); a failure stops with 71
 *   world_identity_import(o, source)   called by X4 through the thunk, on the loading thread
 *   world_identity_seal()              the first live frame, main thread
 *   world_identity_lookup(runtime)     about 45 modules, any thread: the saved ID, 0 when none
 *   world_identity_key(runtime, &c)    the ordering and keying modules: saved, else created, else none
 *   world_identity_generation()        those modules' caches: changes with the created table
 *   world_identity_prefetch(runtime)   determinism/navigation/path_parallel.h, the pathing threads
 *   world_identity_reverse(saved)      players/input/pilot_inputs.h: saved -> runtime
 *   world_identity_runtime_of(saved)   lua_runtime_of (world_created/world_created_lua.h)
 *   world_identity_record(r, s)        tests and the join modules, before the seal
 *   world_identity_restore()           at the stop */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_world_identities  true (default): this table
 *   native_gate_portable_created  true (default; needs native_gate_created_identities): world_identity_key
 *                                 answers created IDs too */

/* ---- X4's import function and the saved table ---- */

#define WORLD_IDENTITY_ENTRY 0x79f720u
/* at most half full: 2.1 million saved objects; a large save imports about half a million */
#define WORLD_IDENTITY_CAPACITY 4194304u
#define WORLD_IDENTITY_PROBES 256u
typedef unsigned char (*world_identity_fn)(void *, void *);
typedef struct {
    uint64_t runtime, saved;
} world_identity_entry;
static world_identity_entry *world_identities;
static SRWLOCK world_identity_lock = SRWLOCK_INIT;
static volatile LONG64 world_identity_calls, world_identity_count, world_identity_failures,
        world_identity_late, world_identity_sealed_writes;
/* Set at the first live frame: the table never changes after it, a later write is refused. */
static volatile LONG world_identity_sealed;
static uint64_t world_identity_original_word, world_identity_patched_word;
static int world_identity_installed, world_identity_restored;

/* ---- A saved ID from the save's text ---- */

/* Only the canonical [0xHEX] form is accepted; X4 importing another form fails closed. */
static int world_identity_parse(void *source, uint64_t *out) {
    unsigned char storage[32], text[21];
    uint64_t length, capacity;
    uintptr_t address;
    if (!read_local(source, storage, sizeof(storage))) {
        return 0;
    }
    memcpy(&length, storage + 16, 8);
    memcpy(&capacity, storage + 24, 8);
    if (length < 5 || length > 20 || capacity < length) {
        return 0;
    }
    if (capacity < 16) {
        address = (uintptr_t)source;
    } else {
        memcpy(&address, storage, 8);
    }
    if (!read_local((void *)address, text, (size_t)length + 1) || text[0] != '[' || text[1] != '0' ||
        text[2] != 'x' || text[length - 1] != ']' || text[length]) {
        return 0;
    }
    uint64_t value = 0;
    for (unsigned i = 3; i < length - 1; i++) {
        unsigned digit = text[i] >= '0' && text[i] <= '9'   ? text[i] - '0'
                         : text[i] >= 'a' && text[i] <= 'f' ? text[i] - 'a' + 10
                                                            : 16;
        if (digit > 15) {
            return 0;
        }
        value = (value << 4) | digit;
    }
    if (!value) {
        return 0;
    }
    *out = value;
    return 1;
}

/* ---- Lookups and per-thread caches ---- */

static unsigned world_identity_bucket(uint64_t runtime) {
    runtime ^= runtime >> 33;
    runtime *= 0xff51afd7ed558ccdULL;
    runtime ^= runtime >> 33;
    return (unsigned)runtime & (WORLD_IDENTITY_CAPACITY - 1);
}
/* Per-thread caches of the sealed table: the busiest askers read a few hundred KB of their own instead of the
 * 64 MB table. A slab belongs to one thread; threads after the last slab ask the table. A write (tests) turns
 * the caches off until the next seal. */
#define WORLD_ID_CACHE_SLABS 16u
/* power of two (1 MB a slab: about one ID in eight of a 10,000-agent pass shares a line) */
#define WORLD_ID_CACHE_ENTRIES 65536u
typedef struct {
    uint64_t runtime, saved;
} world_id_cache_entry;
typedef struct {
    world_id_cache_entry *entries;
    LONG64 epoch, count;
    const void *table;
    uint64_t hits, misses;
} world_id_cache_slab;
static world_id_cache_slab world_id_slabs[WORLD_ID_CACHE_SLABS];
static volatile LONG world_id_slab_next;
static volatile LONG64 world_id_epoch;        /* 0: off; a new value at each seal */
static LONG64 world_id_epochs;                /* seals so far */
static _Thread_local int world_id_slab = -1;    /* this thread's slab; -2: none left */
static world_id_cache_slab *world_id_cache_here(void) {
    int s = world_id_slab;
    if (s == -1) {
        const LONG next = InterlockedIncrement(&world_id_slab_next) - 1;
        s = world_id_slab = next < (LONG)WORLD_ID_CACHE_SLABS ? (int)next : -2;
    }
    if (s < 0) {
        return NULL;
    }
    world_id_cache_slab *slab = &world_id_slabs[s];
    const LONG64 epoch = *(volatile LONG64 *)&world_id_epoch,
                 count = *(volatile LONG64 *)&world_identity_count;
    if (!epoch) {
        return NULL;
    }
    if (slab->epoch != epoch || slab->table != (const void *)world_identities || slab->count != count) {
        if (!slab->entries) {
            slab->entries = VirtualAlloc(NULL, sizeof(*slab->entries) * WORLD_ID_CACHE_ENTRIES,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        }
        if (!slab->entries) {
            return NULL;
        }
        memset(slab->entries, 0, sizeof(*slab->entries) * WORLD_ID_CACHE_ENTRIES);
        slab->epoch = epoch;
        slab->table = world_identities;
        slab->count = count;
    }
    return slab;
}
static int world_identity_record(uint64_t runtime, uint64_t saved) {
    if (!world_identities || !runtime || !saved) {
        return 0;
    }
    int ok = 0;
    unsigned bucket = world_identity_bucket(runtime);
    AcquireSRWLockExclusive(&world_identity_lock);
    if (world_identity_sealed) {
        ++world_identity_sealed_writes;
        ReleaseSRWLockExclusive(&world_identity_lock);
        return 0;
    }
    InterlockedExchange64(&world_id_epoch, 0);   /* the table changes: no cache until it is sealed again */
    for (unsigned i = 0; i < WORLD_IDENTITY_PROBES; i++) {
        world_identity_entry *e = &world_identities[(bucket + i) & (WORLD_IDENTITY_CAPACITY - 1)];
        if (e->runtime == runtime) {
            ok = e->saved == saved;
            break;
        }
        if (!e->runtime) {
            if (world_identity_count >= WORLD_IDENTITY_CAPACITY / 2) {
                break;
            }
            e->runtime = runtime;
            e->saved = saved;
            ++world_identity_count;
            ok = 1;
            break;
        }
    }
    ReleaseSRWLockExclusive(&world_identity_lock);
    return ok;
}
static uint64_t world_identity_probe(uint64_t runtime) {
    unsigned bucket = world_identity_bucket(runtime);
    for (unsigned i = 0; i < WORLD_IDENTITY_PROBES; i++) {
        const world_identity_entry *e = &world_identities[(bucket + i) & (WORLD_IDENTITY_CAPACITY - 1)];
        if (e->runtime == runtime) {
            return e->saved;
        }
        if (!e->runtime) {
            break;
        }
    }
    return 0;
}
static uint64_t world_identity_lookup(uint64_t runtime) {
    if (!world_identities || !runtime) {
        return 0;
    }
    /* The seal was published under the exclusive lock, after every writer left. */
    if (*(volatile LONG *)&world_identity_sealed) {
        world_id_cache_slab *slab = world_id_cache_here();
        if (!slab) {
            return world_identity_probe(runtime);
        }
        world_id_cache_entry *e =
                &slab->entries[world_identity_bucket(runtime) & (WORLD_ID_CACHE_ENTRIES - 1u)];
        if (e->runtime == runtime) {
            ++slab->hits;
            return e->saved;
        }
        const uint64_t saved = world_identity_probe(runtime);
        e->runtime = runtime;
        e->saved = saved;
        ++slab->misses;
        return saved;
    }
    AcquireSRWLockShared(&world_identity_lock);
    uint64_t saved = world_identity_probe(runtime);
    ReleaseSRWLockShared(&world_identity_lock);
    return saved;
}
/* Prefetch the calling thread's cache entry for runtime, ahead of world_identity_lookup; no state changes. */
static void world_identity_prefetch(uint64_t runtime) {
    if (!world_identities || !runtime || !*(volatile LONG *)&world_identity_sealed) {
        return;
    }
    world_id_cache_slab *slab = world_id_cache_here();
    if (slab) {
        __builtin_prefetch(&slab->entries[world_identity_bucket(runtime) & (WORLD_ID_CACHE_ENTRIES - 1u)]);
    }
}
/* Cache hits and misses over every slab, for status rows; each slab's counters are read without a lock. */
static void world_id_cache_counts(uint64_t *hits, uint64_t *misses, unsigned *slabs) {
    *hits = *misses = 0;
    *slabs = 0;
    for (unsigned i = 0; i < WORLD_ID_CACHE_SLABS; i++) {
        if (world_id_slabs[i].entries) {
            *hits += *(volatile uint64_t *)&world_id_slabs[i].hits;
            *misses += *(volatile uint64_t *)&world_id_slabs[i].misses;
            ++*slabs;
        }
    }
}
/* ---- Portable keys ---- */

/* The key's class, the first part of every ordering consumer's order: SAVED by saved ID, then CREATED by
 * created ID (determinism/creation/world_created.h), then NONE by the consumer's own local fallback. An
 * object is NONE during its creation frame on every client and CREATED from the next gate boundary on. */
enum {
    WORLD_KEY_SAVED = 0,
    WORLD_KEY_CREATED = 1,
    WORLD_KEY_NONE = 2
};
static volatile LONG world_portable_created;     /* armed once before the first gated frame */
static volatile LONG64 world_created_generation; /* bumped by every created table change */
static uint64_t created_lookup(uint64_t runtime); /* determinism/creation/world_created.h */
static int world_key_portable(void) {
    return *(volatile LONG *)&world_portable_created != 0;
}
static uint64_t world_identity_key(uint64_t runtime, unsigned *klass) {
    uint64_t id = world_identity_lookup(runtime);
    if (id) {
        *klass = WORLD_KEY_SAVED;
        return id;
    }
    if (runtime && world_key_portable() && (id = created_lookup(runtime))) {
        *klass = WORLD_KEY_CREATED;
        return id;
    }
    *klass = WORLD_KEY_NONE;
    return 0;
}
/* 0 while the portable keys are off (the saved table never changes after the seal). */
static uint64_t world_identity_generation(void) {
    return world_key_portable() ? (uint64_t)InterlockedCompareExchange64(&world_created_generation, 0, 0) : 0;
}

/* ---- Reverse index ---- */

/* Saved ID -> runtime ID. Before the seal a walk of the whole table; after it a sorted copy of the entries
 * answers by binary search, with the walk's answer (0 when none or several). Counters: builds, hits, walks,
 * build time (the gate's stats table). */
typedef struct {
    uint64_t saved, runtime;
} world_identity_rev_entry;
static world_identity_rev_entry *world_identity_rev;
static uint32_t world_identity_rev_n;
static const world_identity_entry *world_identity_rev_table;
static LONG64 world_identity_rev_count = -1;
static SRWLOCK world_identity_rev_lock = SRWLOCK_INIT;
static volatile LONG64 world_identity_rev_builds, world_identity_rev_hits, world_identity_rev_walks,
        world_identity_rev_build_us;
static int world_identity_rev_cmp(const void *a, const void *b) {
    const world_identity_rev_entry *x = a, *y = b;
    return x->saved < y->saved       ? -1
           : x->saved > y->saved     ? 1
           : x->runtime < y->runtime ? -1
           : x->runtime > y->runtime ? 1
                                     : 0;
}
/* Under the exclusive lock: the sorted copy of the sealed table (1 ready). */
static int world_identity_rev_build_locked(void) {
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    const LONG64 count = InterlockedCompareExchange64(&world_identity_count, 0, 0);
    world_identity_rev_entry *rev = count > 0 ? malloc((size_t)count * sizeof(*rev)) : NULL;
    if (count > 0 && !rev) {
        return 0;
    }
    uint32_t n = 0;
    for (unsigned i = 0; i < WORLD_IDENTITY_CAPACITY && n < (uint64_t)count; i++) {
        if (world_identities[i].runtime) {
            rev[n].saved = world_identities[i].saved;
            rev[n].runtime = world_identities[i].runtime;
            ++n;
        }
    }
    if (n) {
        qsort(rev, n, sizeof(*rev), world_identity_rev_cmp);
    }
    free(world_identity_rev);
    world_identity_rev = rev;
    world_identity_rev_n = n;
    world_identity_rev_table = world_identities;
    world_identity_rev_count = count;
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    InterlockedIncrement64(&world_identity_rev_builds);
    InterlockedExchange64(&world_identity_rev_build_us,
                          f.QuadPart ? (LONG64)((t1.QuadPart - t0.QuadPart) * 1000000 / f.QuadPart) : 0);
    return 1;
}
static int world_identity_rev_valid(void) {
    return world_identity_rev_table == world_identities &&
           world_identity_rev_count == InterlockedCompareExchange64(&world_identity_count, 0, 0);
}
static uint64_t world_identity_rev_find(uint64_t saved) {
    uint32_t lo = 0, hi = world_identity_rev_n;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (world_identity_rev[mid].saved < saved) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    if (lo >= world_identity_rev_n || world_identity_rev[lo].saved != saved) {
        return 0;
    }
    if (lo + 1u < world_identity_rev_n && world_identity_rev[lo + 1u].saved == saved) {
        return 0;   /* more than one: as the walk */
    }
    return world_identity_rev[lo].runtime;
}
static uint64_t world_identity_reverse(uint64_t saved) {
    if (!world_identities || !saved) {
        return 0;
    }
    if (*(volatile LONG *)&world_identity_sealed) {
        uint64_t runtime = 0;
        int done = 0;
        AcquireSRWLockShared(&world_identity_rev_lock);
        if (world_identity_rev_valid()) {
            runtime = world_identity_rev_find(saved);
            done = 1;
        }
        ReleaseSRWLockShared(&world_identity_rev_lock);
        if (!done) {
            AcquireSRWLockExclusive(&world_identity_rev_lock);
            if (world_identity_rev_valid() || world_identity_rev_build_locked()) {
                runtime = world_identity_rev_find(saved);
                done = 1;
            }
            ReleaseSRWLockExclusive(&world_identity_rev_lock);
        }
        if (done) {
            InterlockedIncrement64(&world_identity_rev_hits);
            return runtime;
        }
    }
    uint64_t runtime = 0;
    unsigned matches = 0;
    InterlockedIncrement64(&world_identity_rev_walks);
    AcquireSRWLockShared(&world_identity_lock);
    for (unsigned i = 0; i < WORLD_IDENTITY_CAPACITY; i++) {
        if (world_identities[i].runtime && world_identities[i].saved == saved) {
            runtime = world_identities[i].runtime;
            ++matches;
        }
    }
    ReleaseSRWLockShared(&world_identity_lock);
    return matches == 1 ? runtime : 0;
}
/* gate.runtime_of's form: the first entry in table order with that saved ID; from the index when the ID is
 * unique there or absent, else by the walk. */
static uint64_t world_identity_runtime_of(uint64_t saved) {
    if (!world_identities || !saved) {
        return 0;
    }
    if (*(volatile LONG *)&world_identity_sealed) {
        uint64_t runtime = 0;
        int state = 0;   /* 1 answered, 2 several: walk */
        AcquireSRWLockExclusive(&world_identity_rev_lock);
        if (world_identity_rev_valid() || world_identity_rev_build_locked()) {
            uint32_t lo = 0, hi = world_identity_rev_n;
            while (lo < hi) {
                uint32_t mid = lo + (hi - lo) / 2u;
                if (world_identity_rev[mid].saved < saved) {
                    lo = mid + 1u;
                } else {
                    hi = mid;
                }
            }
            if (lo >= world_identity_rev_n || world_identity_rev[lo].saved != saved) {
                state = 1;
            } else if (lo + 1u < world_identity_rev_n && world_identity_rev[lo + 1u].saved == saved) {
                state = 2;
            } else {
                runtime = world_identity_rev[lo].runtime;
                state = 1;
            }
        }
        ReleaseSRWLockExclusive(&world_identity_rev_lock);
        if (state == 1) {
            InterlockedIncrement64(&world_identity_rev_hits);
            return runtime;
        }
    }
    InterlockedIncrement64(&world_identity_rev_walks);
    for (unsigned i = 0; i < WORLD_IDENTITY_CAPACITY; i++) {
        if (world_identities[i].saved == saved) {
            return world_identities[i].runtime;
        }
    }
    return 0;
}

/* ---- Seal ---- */

/* Waits for an import write in progress, then closes writes for good; the reverse index is made at once. */
static void world_identity_seal(void) {
    if (!world_identities || world_identity_sealed) {
        return;
    }
    AcquireSRWLockExclusive(&world_identity_lock);
    InterlockedExchange(&world_identity_sealed, 1);
    InterlockedExchange64(&world_id_epoch, ++world_id_epochs); /* the per-thread caches hold from here on */
    ReleaseSRWLockExclusive(&world_identity_lock);
    AcquireSRWLockExclusive(&world_identity_rev_lock);
    if (!world_identity_rev_valid()) {
        world_identity_rev_build_locked();
    }
    ReleaseSRWLockExclusive(&world_identity_rev_lock);
}

/* ---- Import hook ---- */

static unsigned char world_identity_observe(world_identity_fn original, void *object, void *source,
                                            int loading) {
    if (!loading) {
        InterlockedIncrement64(&world_identity_late);
        return original(object, source);
    }
    uint64_t saved = 0, runtime = 0;
    int parsed = world_identity_parse(source, &saved);
    unsigned char result = original(object, source); /* exactly once, same arguments/result */
    InterlockedIncrement64(&world_identity_calls);
    if (result && parsed) {
        join_ids_imported(object, saved); /* a hot joiner's saved IDs (session/join/join_ids.h) */
    }
    /* A hot joiner (session/join/join.h) records the session's portable key for the save's ID instead. */
    int joined =
            result && parsed && join_import_active() && read_local((unsigned char *)object + 8, &runtime, 8)
                    ? join_import(saved, runtime, &saved)
                    : 0;
    if (joined) {
        return result;
    }
    if (!result || !parsed || !read_local((unsigned char *)object + 8, &runtime, 8) ||
        !world_identity_record(runtime, saved)) {
        InterlockedIncrement64(&world_identity_failures);
    } else {
        snapshot_import_capture(object, runtime, saved);
        world_trace_import_capture(object, runtime, saved);
        portable_import_capture(object, runtime, saved);
        transition_import_capture(object, runtime, saved);
        origin_import_capture(object, runtime, saved);
    }
    return result;
}
static unsigned char world_identity_import(void *object, void *source) {
    return world_identity_observe((world_identity_fn)(thunk + 944), object, source,
                                  boot_mode && boot_phase > 0 && boot_phase < 3);
}

/* ---- Install and restore ---- */

/* The entry's first 8 bytes from expected to value by compare-and-swap. */
static int world_identity_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(WORLD_IDENTITY_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(WORLD_IDENTITY_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(WORLD_IDENTITY_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(WORLD_IDENTITY_ENTRY), 8);
    return actual == expected;
}
static void world_identity_restore(void) {
    if (!world_identity_installed) {
        return;
    }
    world_identity_restored = world_identity_swap(world_identity_patched_word, world_identity_original_word);
    if (world_identity_restored) {
        world_identity_installed = 0;
    }
    /* The table stays allocated: Lua may ask after the stop, and a callback in flight still uses it. */
}
static int world_identity_install(void) {
    if (!hash_ok(X4P(WORLD_IDENTITY_ENTRY), 160,
                 "e4b75e8f26ba55fd42052ef36c992382fdd7a36e2c2cd14a9e61c774a09e68af")) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 976) - (intptr_t)(X4P(WORLD_IDENTITY_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    world_identities = VirtualAlloc(NULL, sizeof(*world_identities) * WORLD_IDENTITY_CAPACITY,
                                    MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!world_identities) {
        return 0;
    }
    if (!thunk_slot_ready(944)) {
        return 0;
    }
    memcpy(&world_identity_original_word, X4P(WORLD_IDENTITY_ENTRY), 8);
    world_identity_patched_word = world_identity_original_word;
    unsigned char *patch = (unsigned char *)&world_identity_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!world_identity_swap(world_identity_original_word, world_identity_patched_word)) {
        return 0;
    }
    world_identity_installed = 1;
    return 1;
}
