/* Pick order: weighted picks from the libraries' selection tables walk in file order, not heap order.
 * X4 keys these tables by the address of each parsed record, so its walk, and with it a ship, NPC, drop or
 * station generator's pick, followed the heap. Entries in node-pool order are in XML file order on every PC.
 * On in every session: native_gate_pick_order = 'canonical'; 'observe' picks as X4 does and computes both.
 * Limits: a table whose pool does not account for its size stops the session (stop 174).
 * History: docs/native/history/pick_order.md */

#ifndef X4MP_RUST_PICK_ORDER /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Four copies of one X4 function pick from a selection table. Each one's entry jumps to a stub of ours,
 * which calls po_pick: the same draws from the same generator, walked in the order the mode asks for.
 * The pool order is the node chunks oldest first, ascending, skipping free nodes. It needs no hook at build
 * time and holds for tables built before the gate arms. The stub keeps the registers X4's copies keep. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/lua/pick_order_lua.h.
 *   po_window(from, to), po_arm(mode)   gate.pick_order, before the snapshot load: stubs and patches
 *   po_entry(map, back, target, state)  called by X4 through a stub, on the thread that runs the generator
 *   po_owned()                          every gate tick, with the other sites
 *   po_check()                          every gate tick: sites and pins unchanged, else stop 174
 *   po_restore()                        at the stop: X4's bytes back
 *   po_unwind()                         at arm: the stubs' unwind entries (x4/unwind.h)
 *   po_status(out, size)                the PICK_ORDER status row
 *   po_row(index, out, size)            one row of the window */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pick_order        'canonical' (default) | 'observe'
 *   native_gate_pick_order_rows   diagnostic: {from, to} ticks, at most 600; a row per pick of 2+ entries
 * Stop reason: PO_STOP_REASON. */

#include "determinism/scripts/pick_order/types.h"

/* ---- State ---- */

/* Arming and restore (UI thread at arm, main thread at the check and the stop). */
static int po_mode, po_installed, po_restored;
static unsigned po_done; /* bit i: target i patched */
#include "determinism/scripts/pick_order/c_shared.h"
static po_row_t *po_ring;
/* Counters: rows and failures by any thread (Interlocked); the pick counters by the picking thread. */
static volatile LONG64 po_rows, po_failures;
static uint64_t po_from, po_to, po_picks, po_moved, po_small;
static const char *po_stage = "idle"; /* the last step of arming, or why it failed */
static po_rng_plain_fn po_plain; /* tests substitute */
static po_rng_state_fn po_state;
static void po_fail(const char *why) {
    po_stage = why;
    InterlockedIncrement64(&po_failures);
}

/* ---- Table orders ---- */

/* The entries in insertion order; 0xffffffff when the pool does not account for the map's size. */
static unsigned po_pool(const unsigned char *map, const unsigned char **nodes, unsigned room) {
    const unsigned char *chunks[PO_CHUNKS];
    unsigned n = 0, k = 0;
    for (const unsigned char *c = *(const unsigned char *const *)(map + X4_OFF_SELECTION_TABLE_CHUNKS); c;
         c = *(const unsigned char *const *)(c + 8)) {
        if (n >= PO_CHUNKS) {
            return 0xffffffffu;
        }
        chunks[n++] = c;
    }
    while (n) {
        const unsigned char *c = chunks[--n], *node = c + X4_OFF_NODE_CHUNK_NODES;
        uint64_t count = *(const uint64_t *)c;
        for (uint64_t i = 0; i < count; i++, node += PO_NODE) {
            if (!*(const void *const *)node) {
                continue; /* free: no parent */
            }
            if (k >= room) {
                return 0xffffffffu;
            }
            nodes[k++] = node;
        }
    }
    return k == *(const uint64_t *)(map + X4_OFF_SELECTION_TABLE_SIZE) ? k : 0xffffffffu;
}
/* The map's own order. */
static unsigned po_tree(unsigned char *map, const unsigned char **nodes, unsigned room) {
    unsigned k = 0;
    for (unsigned char *n = *(unsigned char **)(map + X4_OFF_SELECTION_TABLE_FIRST); n != map;
         n = ll_next(n)) {
        if (k >= room) {
            return 0xffffffffu;
        }
        nodes[k++] = n;
    }
    return k;
}

/* ---- The pick ---- */

static uint32_t po_draw(unsigned target, int32_t total, void *state) {
    if (po_targets[target].state && state) {
        po_rng_state_fn f = po_state ? po_state : (po_rng_state_fn)(void *)(X4P(PO_RNG_STATE));
        return f(state, (uint32_t)total);
    }
    po_rng_plain_fn f = po_plain ? po_plain : (po_rng_plain_fn)(void *)(X4P(PO_RNG_PLAIN));
    return f((uint32_t)total);
}
/* The walk: subtract weights until below zero; a weight of 0 counts as 1. */
static const unsigned char *po_walk(const unsigned char **nodes, unsigned count, int32_t r) {
    for (unsigned i = 0; i < count; i++) {
        int32_t weight = *(const int32_t *)(nodes[i] + X4_OFF_SELECTION_TABLE_NODE_WEIGHT);
        r -= weight ? weight : 1;
        if (r < 0) {
            return nodes[i];
        }
    }
    return NULL;
}
static int po_position(const unsigned char *const *pool, unsigned count, const unsigned char *node) {
    for (unsigned i = 0; i < count; i++) {
        if (pool[i] == node) {
            return (int)i;
        }
    }
    return -1;
}
static void po_note(unsigned target, uint32_t caller, const unsigned char *map, int32_t mode, int32_t total,
                    uint32_t draw, int native, int canon) {
    LONG64 index = InterlockedIncrement64(&po_rows) - 1;
    po_row_t *r = &po_ring[(uint64_t)index % PO_RING];
    InterlockedExchange64(&r->ready, -1);
    r->tick = stats.issued;
    r->caller = caller;
    r->size = (uint32_t)*(const uint64_t *)(map + X4_OFF_SELECTION_TABLE_SIZE);
    r->total = (uint32_t)total;
    r->draw = draw;
    r->target = target;
    r->native = (uint32_t)native;
    r->canon = (uint32_t)canon;
    r->mode = mode;
    r->moved = native != canon;
    InterlockedExchange64(&r->ready, index);
}
/* The native logic with the order chosen here. */
static uint64_t po_pick(unsigned target, uint32_t caller, unsigned char *map, void *state) {
    int32_t mode = *(const int32_t *)(map + X4_OFF_SELECTION_TABLE_MODE),
            total = *(const int32_t *)(map + X4_OFF_SELECTION_TABLE_TOTAL);
    uint64_t size = *(const uint64_t *)(map + X4_OFF_SELECTION_TABLE_SIZE);
    ++po_picks;
    if (size < 2) {
        /* One order only: the draws are all that matters. */
        ++po_small;
        const unsigned char *only =
                size ? *(const unsigned char *const *)(map + X4_OFF_SELECTION_TABLE_FIRST) : NULL;
        if (mode == 3 || mode == 4) {
            for (int pass = mode == 4 ? 2 : 1; pass > 0; pass--) {
                int32_t r = total > 1 ? (int32_t)po_draw(target, total, state) : total;
                if (only && po_walk(&only, 1, r)) {
                    return *(const uint64_t *)(only + 0x20);
                }
            }
        }
        return only ? *(const uint64_t *)(only + 0x20) : 0;
    }
    const unsigned char *pool[PO_MAX], *tree[PO_MAX];
    unsigned pooled = po_pool(map, pool, PO_MAX), treed = po_tree(map, tree, PO_MAX);
    int canonical = po_mode == PO_CANONICAL;
    if (pooled == 0xffffffffu || treed == 0xffffffffu) {
        if (canonical) {
            po_fail(treed == 0xffffffffu ? "nodes" : "pool");
        }
        canonical = 0;
    }
    if (treed == 0xffffffffu) {
        /* Too large to hold: the native walk, unrecorded. */
        if (mode == 3 || mode == 4) {
            for (int pass = mode == 4 ? 2 : 1; pass > 0; pass--) {
                int32_t r = total > 1 ? (int32_t)po_draw(target, total, state) : total;
                for (unsigned char *n = *(unsigned char **)(map + X4_OFF_SELECTION_TABLE_FIRST); n != map;
                     n = ll_next(n)) {
                    int32_t weight = *(const int32_t *)(n + X4_OFF_SELECTION_TABLE_NODE_WEIGHT);
                    r -= weight ? weight : 1;
                    if (r < 0) {
                        return *(const uint64_t *)(n + 0x20);
                    }
                }
            }
        }
        return *(const uint64_t *)(*(unsigned char **)(map + X4_OFF_SELECTION_TABLE_FIRST) + 0x20);
    }
    if (!treed) {
        return 0;
    }
    const unsigned char *native = NULL, *canon = NULL;
    uint32_t draw = 0;
    if (mode == 3 || mode == 4) {
        for (int pass = mode == 4 ? 2 : 1; pass > 0; pass--) {
            int32_t r = total > 1 ? (int32_t)po_draw(target, total, state) : total;
            draw = (uint32_t)r;
            const unsigned char *a = po_walk(tree, treed, r),
                                *b = pooled != 0xffffffffu ? po_walk(pool, pooled, r) : NULL;
            /* Keep going only if the order in use ran out. */
            if (canonical ? b != NULL : a != NULL) {
                native = a;
                canon = b;
                break;
            }
            native = a;
            canon = b;
        }
    }
    /* Modes 0-2, and a walk that ran out: the first key. */
    if (!native) {
        native = tree[0];
    }
    if (!canon && pooled != 0xffffffffu && pooled) {
        canon = pool[0];
    }
    const unsigned char *picked = canonical ? canon : native;
    if (pooled != 0xffffffffu) {
        int a = po_position(pool, pooled, native), b = canon ? po_position(pool, pooled, canon) : -1;
        if (a != b) {
            ++po_moved;
        }
        if (po_ring && po_to && stats.active && boot_phase == 3 && stats.issued >= po_from &&
            stats.issued <= po_to) {
            po_note(target, caller, map, mode, total, draw, a, b);
        }
    }
    return *(const uint64_t *)(picked + 0x20);
}
#include "determinism/scripts/pick_order/c_kept.h"
static int po_window(uint64_t from, uint64_t to) {
    if (po_installed) {
        return from == po_from && to == po_to;
    }
    if (to && (from < 1 || to < from || to - from > 600)) {
        po_stage = "window";
        return 0;
    }
    po_from = from;
    po_to = to;
    return 1;
}
#include "determinism/scripts/pick_order/c_kept_arm.h"

/* ---- Status and rows ---- */

static int po_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&po_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!po_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)PO_RING && index < (uint64_t)(count - (LONG64)PO_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const po_row_t *r = &po_ring[index % PO_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index) {
        return 0;
    }
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex(&row, "fn", po_targets[r->target < PO_TARGETS ? r->target : 0].rva);
    status_hex(&row, "caller", r->caller);
    status_uint(&row, "size", r->size);
    status_int(&row, "mode", r->mode);
    status_uint(&row, "total", r->total);
    status_uint(&row, "draw", r->draw);
    status_int(&row, "native", r->native);
    status_int(&row, "canon", r->canon);
    status_uint(&row, "moved", r->moved);
    return status_end(&row);
}
static int po_status(char *out, size_t cap) {
    static const char *const modes[3] = {"off", "observe", "canonical"};
    status_row row = status_begin(out, cap);
    status_int(&row, "installed", po_installed);
    status_text(&row, "mode", modes[po_mode >= 0 && po_mode < 3 ? po_mode : 0]);
    status_u64(&row, "frame", stats.issued);
    status_u64(&row, "picks", po_picks);
    status_u64(&row, "small", po_small);
    status_u64(&row, "moved", po_moved);
    status_i64(&row, "rows", po_rows);
    status_key(&row, "window");
    status_append_u64(&row, po_from);
    status_append_text(&row, "-");
    status_append_u64(&row, po_to);
    status_int(&row, "restored", po_restored);
    status_text(&row, "stage", po_stage);
    status_i64(&row, "failures", po_failures);
    return status_end(&row);
}
#else
#include "determinism/scripts/pick_order/rust.h"
#endif
