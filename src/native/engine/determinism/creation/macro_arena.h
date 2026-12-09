/* Macro arena: every macro of X4's database sits at an address set by its id's hash, the same on all clients.
 * Maps keyed by macro pointer walk in address order, and heap addresses differ per process.
 * It is armed before the load, which rebuilds every macro; an audit every 600 ticks checks the database.
 * Turn on: native_gate_macro_arena = true, on in every session; a misplaced macro stops the gate (175).
 * Limits: the free route stays until the process exits; a constructor that throws is not routed.
 * History: docs/native/history/macro_arena.md */

#ifndef X4MP_RUST_MACRO_ARENA /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The database's one macro allocation is routed into a 2 TiB region reserved at the arm, one slot per value
 * of the low 32 bits of the id's hash, so address order is hash order. The id is predicted the way the
 * constructor will set it. Two ids on one slot, or a second live macro with one id, take the next free slot
 * (counted, with a row). The deleting destructor's free goes to a route that keeps arena pointers and hands
 * the rest to X4's free. The UI's temporary macro stays on the heap. */

/* Entry points (callers in core/gate.c; the lua_* ones in lua/macro_arena_lua.h).
 *   ma_arm()                        lua_macro_arena, from the probe before the load
 *   ma_alloc_entry, ma_ui_entry     called by X4 through the stubs at the two rewritten allocations
 *   ma_free_entry                   called by X4 through the stub at the destructor's free
 *   ma_check()                      every gate tick: the sites still ours, else stop 175
 *   ma_on_drain(), ma_row(i, ...)   lua_macro_arena_row: the audit (first admitted tick, then every 600)
 *   ma_status(out, cap)             lua_macro_arena_status: the MACRO_ARENA status row
 *   ma_restore()                    at the stop: the two allocation sites back; the free route stays */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_macro_arena  true (default)
 * Stop reason MA_STOP_REASON: a macro outside the arena or at a slot its id does not lead to, or a failed
 * commit. */

#include "determinism/creation/macro_arena/types.h"

/* ---- State ---- */

static int ma_installed, ma_restored, ma_free_kept;
static unsigned ma_done;
static unsigned char *ma_page, *ma_base;
static ma_entry_t *ma_table;
static ma_row_t *ma_ring;
static ao_entry_t *ma_audit_entries;
static SRWLOCK ma_lock;
static volatile LONG64 ma_rows, ma_failures;
static uint64_t ma_created, ma_freed, ma_live, ma_ui, ma_fallback, ma_collisions, ma_duplicates, ma_unique,
        ma_bad_free;
static uint64_t ma_db, ma_outside, ma_misplaced, ma_probed, ma_audits, ma_partial, ma_next_audit;
static const char *ma_stage = "idle";
static ma_alloc_fn ma_native_alloc; /* tests substitute */
static ma_free_fn ma_native_free;
static ma_attr_fn ma_attr;

/* ---- Rows ---- */

static void ma_fail(const char *why) {
    ma_stage = why;
    InterlockedIncrement64(&ma_failures);
}
static void ma_note(unsigned kind, uint64_t id, uint32_t slot, uint64_t other) {
    if (!ma_ring) {
        return;
    }
    LONG64 index = InterlockedIncrement64(&ma_rows) - 1;
    ma_row_t *r = &ma_ring[(uint64_t)index % MA_RING];
    InterlockedExchange64(&r->ready, -1);
    r->tick = stats.issued;
    r->id = id;
    r->other = other;
    r->slot = slot;
    r->kind = (uint8_t)kind;
    InterlockedExchange64(&r->ready, index);
}

/* ---- The id the constructor will give ---- */

/* The database's hash: FNV-1 with a 64-bit state, each byte sign-extended; lowercased here first. */
static uint64_t ma_hash_lower(const char *text, size_t length) {
    uint64_t h = 0x811c9dc5u;
    for (size_t i = 0; i < length; i++) {
        signed char c = (signed char)text[i];
        if (c >= 'A' && c <= 'Z') {
            c = (signed char)(c + ('a' - 'A'));
        }
        h *= 0x1000193u;
        h ^= (uint64_t)(int64_t)c;
    }
    return h;
}
/* An MSVC std::string (size +0x10, capacity +0x18) or nothing: the id it holds, hashed. */
static uint64_t ma_hash_string(const unsigned char *s) {
    if (!s) {
        return ma_hash_lower("", 0);
    }
    uint64_t size = *(const uint64_t *)(s + 0x10), capacity = *(const uint64_t *)(s + 0x18);
    if (!size || size > 4096) {
        return ma_hash_lower("", 0);
    }
    const char *text = capacity < 16 ? (const char *)s : *(const char *const *)s;
    return text ? ma_hash_lower(text, (size_t)size) : ma_hash_lower("", 0);
}
/* The id the constructor will give this macro (0xa25904, 0xa266cc .. 0xa2673b). */
static uint64_t ma_predict(const unsigned char *node, const unsigned char *macro_template) {
    const unsigned char *fallback = macro_template ? macro_template + MA_ID : NULL;
    if (!node || !*(const int32_t *)(node + 0xc)) {
        return ma_hash_string(fallback);
    }
    ma_attr_fn get = ma_attr ? ma_attr : (ma_attr_fn)(void *)(X4P(MA_ATTR));
    return ma_hash_string(get(node, MA_NAME_ATTR, fallback));
}

/* ---- Placing a macro ---- */

static ma_entry_t *ma_find(uint32_t slot) {
    uint32_t at = (slot * 2654435761u) >> (32 - MA_TABLE_BITS);
    while (ma_table[at].used && ma_table[at].slot != slot) {
        at = (at + 1) & (MA_TABLE - 1);
    }
    return &ma_table[at];
}
static void *ma_heap_alloc(size_t size) {
    ma_alloc_fn f = ma_native_alloc ? ma_native_alloc : (ma_alloc_fn)(void *)(X4P(MA_ALLOC));
    return f(size, NULL, NULL, NULL, 0x10);
}
#include "determinism/creation/macro_arena/c_kept_memory.h"
/* A slot for this id: its own if free, else the next free one, one count and row per macro
 * that could not have its own. NULL when there is none. */
static void *ma_place(uint64_t id) {
    uint32_t slot = (uint32_t)id;
    void *p = NULL;
    int collided = 0, duplicated = 0;
    uint64_t other = 0;
    AcquireSRWLockExclusive(&ma_lock);
    for (unsigned probes = 0; probes < MA_PROBES; probes++, slot++) {
        ma_entry_t *e = ma_find(slot);
        if (!e->used) {
            if (ma_unique >= MA_TABLE / 2) {
                break;
            }
            e->used = 1;
            e->slot = slot;
            e->id = id;
            ++ma_unique;
        } else if (e->id != id || e->live) {
            if (!collided && !duplicated) {
                other = e->id;
            }
            if (e->id != id) {
                collided = 1;
            } else {
                duplicated = 1;
            }
            continue;
        }
        p = ma_base + (uint64_t)slot * MA_SLOT;
        if (!ma_commit(p)) {
            p = NULL;
            break;
        }
        e->live = 1;
        ++ma_live;
        ++ma_created;
        if (collided) {
            ++ma_collisions;
            ma_note(MA_ROW_COLLISION, id, slot, other);
        } else if (duplicated) {
            ++ma_duplicates;
            ma_note(MA_ROW_DUPLICATE, id, slot, other);
        }
        break;
    }
    ReleaseSRWLockExclusive(&ma_lock);
    return p;
}

/* ---- The three routes ---- */

/* At 0xa2e7e0: size rcx, the node (r13) rdx, the template (r14) r8. */
static void *ma_alloc_entry(size_t size, const unsigned char *node, const unsigned char *macro_template) {
    uint64_t id = ma_predict(node, macro_template);
    void *p = size == MA_SLOT ? ma_place(id) : NULL;
    if (p) {
        return p;
    }
    ++ma_fallback;
    ma_note(MA_ROW_FALLBACK, id, (uint32_t)id, 0);
    ma_fail("fallback");
    return ma_heap_alloc(size);
}
/* At 0x8d21d2: the temporary for SetClusterBackground. */
static void *ma_ui_entry(size_t size) {
    ++ma_ui;
    ma_note(MA_ROW_UI, 0, 0, 0);
    return ma_heap_alloc(size);
}
/* At 0xa27148, and for as long as the process lives. */
static void ma_free_entry(void *p) {
    uintptr_t at = (uintptr_t)p - (uintptr_t)ma_base;
    if (ma_base && at < MA_REGION) {
        AcquireSRWLockExclusive(&ma_lock);
        ma_entry_t *e = ma_find((uint32_t)(at / MA_SLOT));
        if (e->used && e->live) {
            e->live = 0;
            --ma_live;
            ++ma_freed;
        } else {
            ++ma_bad_free;
        }
        ReleaseSRWLockExclusive(&ma_lock);
        return;
    }
    ma_free_fn f = ma_native_free ? ma_native_free : (ma_free_fn)(void *)(X4P(MA_FREE));
    f(p);
}
#include "determinism/creation/macro_arena/c_kept.h"

/* ---- Audit ---- */

/* Every macro of the database: inside the arena, at the slot its id leads to or one probed from it. */
static void ma_audit_map(const unsigned char *map) {
    int partial = 0;
    size_t total = ao_walk(map, ma_audit_entries, AO_MAX, &partial);
    uint64_t outside = 0, misplaced = 0, probed = 0;
    AcquireSRWLockShared(&ma_lock);
    for (size_t i = 0; i < total; i++) {
        uintptr_t at = (uintptr_t)ma_audit_entries[i].address - (uintptr_t)ma_base;
        uint32_t id = ma_audit_entries[i].id;
        if (at >= MA_REGION) {
            ++outside;
            ma_note(MA_ROW_OUTSIDE, id, 0, ma_audit_entries[i].address);
            continue;
        }
        uint32_t slot = (uint32_t)(at / MA_SLOT);
        if (slot == id) {
            continue;
        }
        ma_entry_t *e = ma_find(slot);
        if (e->used && (uint32_t)e->id == id) {
            ++probed;
        } else {
            ++misplaced;
            ma_note(MA_ROW_MISPLACED, id, slot, e->used ? e->id : 0);
        }
    }
    ReleaseSRWLockShared(&ma_lock);
    ma_db = total;
    ma_outside = outside;
    ma_misplaced = misplaced;
    ma_probed = probed;
    ++ma_audits;
    if (partial) {
        ++ma_partial; /* a walk that ended early proves only what it saw: reported, not a stop */
    }
    if (outside) {
        ma_fail("outside");
    } else if (misplaced) {
        ma_fail("misplaced");
    }
}
static void ma_on_drain(void) {
    if (!ma_installed || !stats.active || boot_phase != 3 || !stats.issued || stats.issued < ma_next_audit ||
        GetCurrentThreadId() != ui_thread) {
        return;
    }
    ma_next_audit = stats.issued + MA_AUDIT_EVERY;
    uint64_t db = 0;
    if (read_local(X4P(AO_MACRO_DB), &db, 8) && db) {
        ma_audit_map((const unsigned char *)(uintptr_t)db + AO_MACRO_MAP);
    }
}

/* ---- Status rows ---- */

static int ma_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&ma_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!ma_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)MA_RING && index < (uint64_t)(count - (LONG64)MA_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const ma_row_t *r = &ma_ring[index % MA_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index) {
        return 0;
    }
    static const char *const kinds[6] = {"collision", "duplicate", "ui", "fallback", "outside", "misplaced"};
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_text(&row, "kind", kinds[r->kind < 6 ? r->kind : 0]);
    status_hex64(&row, "id", r->id);
    status_hex_digits(&row, "slot", r->slot, 8);
    status_hex64(&row, "other", r->other);
    return status_end(&row);
}
static int ma_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_int(&row, "installed", ma_installed);
    status_hex_u64(&row, "base", (unsigned long long)(uintptr_t)ma_base);
    status_u64(&row, "frame", stats.issued);
    status_u64(&row, "created", ma_created);
    status_u64(&row, "live", ma_live);
    status_u64(&row, "freed", ma_freed);
    status_u64(&row, "unique", ma_unique);
    status_u64(&row, "ui", ma_ui);
    status_u64(&row, "fallback", ma_fallback);
    status_u64(&row, "collisions", ma_collisions);
    status_u64(&row, "duplicates", ma_duplicates);
    status_u64(&row, "db", ma_db);
    status_u64(&row, "outside", ma_outside);
    status_u64(&row, "misplaced", ma_misplaced);
    status_u64(&row, "probed", ma_probed);
    status_u64(&row, "audits", ma_audits);
    status_u64(&row, "partial", ma_partial);
    status_u64(&row, "bad_free", ma_bad_free);
    status_int(&row, "free_kept", ma_free_kept);
    status_i64(&row, "rows", ma_rows);
    status_int(&row, "restored", ma_restored);
    status_text(&row, "stage", ma_stage);
    status_i64(&row, "failures", ma_failures);
    return status_end(&row);
}
#else
#include "determinism/creation/macro_arena/rust.h"
#endif
