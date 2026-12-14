/* Present RNG: a client's own effects and combat check never draw from the simulation's word.
 * Whether an effect spawns, and the player's combat-music check, depend on the client. Inside a keyed ship
 * scope one client's extra draws moved every later draw of that scope. Both X4 functions are hooked: an
 * effect draws from its call's word (tick, site, owner, ordinal), the combat check from a private counter.
 * On in every session: native_gate_present_rng = true (Windows gate; off in mixed Windows and Linux games).
 * Limits: an effect made in a client-local scope keeps the word it found.
 * History: docs/native/history/present_rng.md */

#ifndef X4MP_RUST_PRESENT_RNG /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   prng_arm_mode(swap)           Lua gate.present_rng(mode): before the snapshot load, UI thread
 *   prng_check()                  core/gate.c, every gate tick: 0 stops with 251
 *   prng_uninstall()              core/gate.c at the stop: X4's entries back
 *   prng_effect(...)              called by X4: SpawnEffect's entry, through the page's stub
 *   prng_combat(player)           called by X4: the combat check's entry, through the page's stub
 *   prng_status(out, capacity)    Lua gate.present_rng_status(): the PRESENT_RNG row
 *   prng_row_text(index, ...)     Lua gate.present_rng_row(): the rows
 *   prng_assign_seen(route, id)   determinism/creation/runtime_ids.h's rid_assign_observer, each runtime ID
 * gate.present_rng_trace(first, last) sets the trace window: prng_trace_first, prng_trace_last.
 * The Lua methods are in determinism/random/lua/present_rng_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_present_rng     true (default): both swap | 'effect' | 'combat' | 'hooks' (hooked, no swap)
 *   native_gate_trace_window    diagnostic: {first, last}, a row of every effect call in those ticks
 * Stop: 251 PRNG_STOP_REASON, an entry lost (entry_lost) or an exception through a call. The arming refuses
 * with late, pins, page or entry. */

/* ---- Sites ---- */

#include "determinism/random/present_rng/types.h"
#include "determinism/random/present_rng/c_kept_entries.h"
static int prng_installed;

/* ---- State ---- */

/* Arming and the check: UI and gate threads. The handlers write the counters on the simulation thread. */
static unsigned prng_on; /* bit per entry patched */
/* Bit per entry whose calls swap the word: true both, 'effect' or 'combat' one, 'hooks' neither (an A/B). */
static unsigned prng_swap = 3u;
static unsigned char *prng_page;
static unsigned char prng_patched[PRNG_ENTRIES][5];
static const char *prng_why = "-", *prng_check_why = "-";
static volatile LONG64 prng_failures, prng_foreign;
static uint64_t prng_calls[PRNG_ENTRIES], prng_drew[PRNG_ENTRIES], prng_draws[PRNG_ENTRIES], prng_counter;
static uint64_t *(*prng_word_test)(void); /* tests: the thread's word */

/* ---- Words ---- */

/* On the simulation thread in an admitted frame. */
static int prng_live(void) {
    return prng_installed && stats.active && boot_phase == 3 && GetCurrentThreadId() == ui_thread;
}

/* The combat check's private word (a counter's, mixed; never the simulation's): music, this client's own. */
static uint64_t prng_private(void) {
    return lockstep_seed(PRNG_DOMAIN, ++prng_counter, 0, 0, 0, 0);
}

/* An effect's word is its call's: tick, return address, the owner's portable key (the eighth argument) and
 * the ordinal of the call among that site's and owner's calls in the tick. An effect's draws decide when
 * its EffectObject takes a runtime ID, so the word must be the same on every client that makes the call. */
#define PRNG_EFFECT_KEYS 1024u
static struct {
    uint32_t site;
    uint64_t owner;
    uint32_t count;
} prng_effect_keys[PRNG_EFFECT_KEYS];
static unsigned prng_effect_key_count;
static uint64_t prng_effect_tick = UINT64_MAX, prng_effect_overflow;

static uint64_t prng_effect_owner(uint64_t argument) {
    uint64_t runtime = 0;
    unsigned klass = WORLD_KEY_NONE;
    if (argument < 0x10000u || argument >= 0x800000000000ull ||
        !read_local((const void *)(uintptr_t)(argument + 8), &runtime, 8) || !runtime) {
        return 0;
    }
    return world_identity_key(runtime, &klass);
}

static uint32_t prng_effect_ordinal(uint32_t site, uint64_t owner) {
    if (prng_effect_tick != stats.issued) {
        prng_effect_tick = stats.issued;
        prng_effect_key_count = 0;
    }
    for (unsigned i = 0; i < prng_effect_key_count; i++) {
        if (prng_effect_keys[i].site == site && prng_effect_keys[i].owner == owner) {
            return prng_effect_keys[i].count++;
        }
    }
    if (prng_effect_key_count == PRNG_EFFECT_KEYS) {
        ++prng_effect_overflow;
        return 0x80000000u | prng_effect_key_count;
    }
    prng_effect_keys[prng_effect_key_count].site = site;
    prng_effect_keys[prng_effect_key_count].owner = owner;
    prng_effect_keys[prng_effect_key_count].count = 1;
    ++prng_effect_key_count;
    return 0;
}

static unsigned (*prng_scope_test)(
        void); /* tests: determinism/attention/view_points/view_points.h view_ui_scope */

/* Around one call: the thread's word set to the call's word (seed), the caller's back afterwards.
 * NULL: no swap. */
static uint64_t *prng_enter_with(unsigned which, uint64_t seed, uint64_t *saved) {
    if (!prng_live()) {
        if (GetCurrentThreadId() != ui_thread) {
            InterlockedIncrement64(&prng_foreign);
        }
        return NULL;
    }
    uint64_t *word = prng_word_test ? prng_word_test() : actor_all_tls_rng();
    if (!word) {
        return NULL;
    }
    ++prng_calls[which];
    *saved = *word;
    *word = seed;
    return word;
}

static uint64_t *prng_enter(unsigned which, uint64_t *saved, uint64_t *seed) {
    if (!prng_live()) {
        return prng_enter_with(which, 0, saved);
    }
    *seed = prng_private();
    return prng_enter_with(which, *seed, saved);
}

static void prng_leave(unsigned which, uint64_t *word, uint64_t saved, uint64_t seed) {
    const uint64_t exit = *word;
    *word = saved;
    if (exit != seed) {
        ++prng_drew[which];
        const uint32_t steps = actor_all_steps(seed, exit);
        if (steps != UINT32_MAX) {
            prng_draws[which] += steps;
        }
    }
}

/* ---- Rows ---- */

/* The ring of prng_row_t (types.h). */
static prng_row_t prng_rows_ring[PRNG_ROWS];
static volatile LONG64 prng_rows;
static uint64_t prng_trace_first = 1, prng_trace_last = 0;
static void prng_row_add(prng_row_t row) {
    const LONG64 at = InterlockedIncrement64(&prng_rows) - 1;
    prng_rows_ring[(uint64_t)at % PRNG_ROWS] = row;
}

static int prng_traced(void) {
    return stats.issued >= prng_trace_first && stats.issued <= prng_trace_last;
}

/* The runtime IDs taken inside the current effect call (simulation thread). */
static uint64_t prng_ids_shared, prng_ids_local;
static prng_effect_ids_t prng_effect_ids;

static void prng_assign_seen(unsigned route, uint64_t id) {
    if (!prng_effect_ids.depth || GetCurrentThreadId() != ui_thread) {
        return;
    }
    if (route == RID_ROUTE_SHARED) {
        if (!prng_effect_ids.shared++) {
            prng_effect_ids.first = id;
        }
        ++prng_ids_shared;
    } else {
        ++prng_effect_ids.local;
        ++prng_ids_local;
    }
}

/* ---- The two handlers ---- */

static prng_effect_fn prng_effect_original_test;
static prng_combat_fn prng_combat_original_test;

/* The call's return address as an image offset; 0 outside the image. */
static uint32_t prng_site_of(uintptr_t back) {
    return back >= (uintptr_t)image && back < (uintptr_t)X4P(0x6fa9000u) ? (uint32_t)(X4R(back)) : 0u;
}

static uint64_t prng_effect_with(uintptr_t back, void *a1, void *a2, void *a3, void *a4, uint64_t a5,
                                 uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9, uint64_t a10) {
    const prng_effect_fn original = prng_effect_original_test ? prng_effect_original_test
                                                              : (prng_effect_fn)(void *)(prng_page + 0x40);
    const int live = prng_live();
    const unsigned scope = live ? (prng_scope_test ? prng_scope_test() : view_ui_scope()) : VIEW_UI_NONE;
    if (!live && GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&prng_foreign);
    }
    const int traced = live && prng_traced();
    if ((prng_swap & 1u) && live && scope == VIEW_UI_NONE) {
        uint64_t saved = 0;
        const uint32_t site = prng_site_of(back);
        const uint64_t owner = prng_effect_owner(a8);
        const uint32_t ordinal = prng_effect_ordinal(site, owner);
        const uint64_t seed = lockstep_seed(PRNG_DOMAIN, stats.issued, site, owner, ordinal, 1);
        uint64_t *word = prng_enter_with(0, seed, &saved);
        if (word) {
            /* the IDs this call takes (an outer call's count goes on after a nested one) */
            const uint32_t outer_shared = prng_effect_ids.shared, outer_local = prng_effect_ids.local;
            const uint64_t outer_first = prng_effect_ids.first;
            prng_effect_ids.shared = prng_effect_ids.local = 0;
            prng_effect_ids.first = 0;
            ++prng_effect_ids.depth;
            volatile uint64_t result = 0;
            __try {
                result = original(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
            } __finally {
                DWORD error = GetLastError();
                const uint64_t exit = *word;
                prng_leave(0, word, saved, seed);
                if (AbnormalTermination()) {
                    InterlockedIncrement64(&prng_failures);
                }
                --prng_effect_ids.depth;
                if (prng_effect_ids.shared || prng_effect_ids.local) {
                    prng_row_add((prng_row_t){stats.issued, owner, prng_effect_ids.first, site, ordinal,
                                              prng_effect_ids.shared, prng_effect_ids.local, 0, scope, 1,
                                              (uint32_t)saved, 0});
                }
                if (traced) {
                    const uint32_t steps = exit == seed ? 0u : actor_all_steps(seed, exit);
                    prng_row_add((prng_row_t){stats.issued, owner, prng_effect_ids.first, site, ordinal,
                                              prng_effect_ids.shared, prng_effect_ids.local, 1, scope, 1,
                                              (uint32_t)saved, steps});
                }
                prng_effect_ids.shared += outer_shared;
                prng_effect_ids.local += outer_local;
                if (outer_shared) {
                    prng_effect_ids.first = outer_first;
                }
                SetLastError(error);
            }
            return result;
        }
    }
    if (!live) {
        /* Outside admitted frames (the load) the effect's view objects take this client's own IDs. */
        volatile uint64_t result = 0;
        ++rid_load_effect_depth;
        __try {
            result = original(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
        } __finally {
            --rid_load_effect_depth;
        }
        return result;
    }
    if (!traced) {
        return original(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
    }
    /* a traced call that keeps the word it found: what it found and what it drew from it */
    uint64_t *word = prng_word_test ? prng_word_test() : actor_all_tls_rng();
    const uint64_t found = word ? *word : 0;
    const uint64_t result = original(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
    const uint64_t exit = word ? *word : 0;
    const uint32_t steps = exit == found ? 0u : actor_all_steps(found, exit);
    prng_row_add((prng_row_t){stats.issued, prng_effect_owner(a8), 0, prng_site_of(back), 0, 0, 0, 1, scope,
                              0, (uint32_t)found, steps});
    return result;
}

#include "determinism/random/present_rng/c_kept_shim.h"

/* In music mode 4 or 5 the combat check reads the player's last pick without a check, and a player
 * 2..N the gate made has none until its first pick. Such a check is left out (unpicked=): it is this
 * client's music. */
/* The music system's state: a pointer; its first 32 bits are the mode. */
#define PRNG_MUSIC_STATE 0x6cf2218u
/* Player: the combat music's last pick. */
#define PRNG_MUSIC_PICK 0x6998u
static volatile LONG64 prng_unpicked;
static int (*prng_unpicked_test)(void *);

static int prng_combat_unpicked(void *player) {
    if (prng_unpicked_test) {
        return prng_unpicked_test(player);
    }
    uint64_t state = 0, pick = 1;
    int32_t mode = 0;
    if (!player || !read_local(X4P(PRNG_MUSIC_STATE), &state, 8) || !state ||
        !read_local((const void *)(uintptr_t)state, &mode, 4)) {
        return 0;
    }
    if ((uint32_t)(mode - 4) > 1u) {
        return 0;
    }
    return read_local((const unsigned char *)player + PRNG_MUSIC_PICK, &pick, 8) && !pick;
}

static void prng_combat(void *player) {
    const prng_combat_fn original = prng_combat_original_test ? prng_combat_original_test
                                                              : (prng_combat_fn)(void *)(prng_page + 0x80);
    if (prng_combat_unpicked(player)) {
        InterlockedIncrement64(&prng_unpicked);
        return;
    }
    uint64_t saved = 0, seed = 0;
    uint64_t *word = (prng_swap & 2u) ? prng_enter(1, &saved, &seed) : NULL;
    if (!word) {
        original(player);
        return;
    }
    __try {
        original(player);
    } __finally {
        DWORD error = GetLastError();
        prng_leave(1, word, saved, seed);
        if (AbnormalTermination()) {
            InterlockedIncrement64(&prng_failures);
        }
        SetLastError(error);
    }
}

/* ---- Page and install ---- */

#include "determinism/random/present_rng/c_kept.h"

/* ---- Status and row text ---- */

static int prng_row_text(uint64_t index, char *out, size_t cap) {
    const LONG64 count = InterlockedCompareExchange64(&prng_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)PRNG_ROWS && index < (uint64_t)(count - (LONG64)PRNG_ROWS)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const prng_row_t r = prng_rows_ring[index % PRNG_ROWS];
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r.tick);
    status_hex(&row, "site", r.site);
    status_hex64(&row, "owner", r.owner);
    status_uint(&row, "ordinal", r.ordinal);
    status_uint(&row, "shared", r.shared);
    status_uint(&row, "local", r.local);
    status_hex_u64(&row, "first_shared", r.first_shared);
    status_uint(&row, "kind", r.kind);
    status_uint(&row, "scope", r.scope);
    status_uint(&row, "swapped", r.swapped);
    status_hex_digits(&row, "found", r.found, 8);
    status_uint(&row, "draws", r.draws);
    return status_end(&row);
}

static int prng_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", prng_installed);
    status_uint(&row, "on", prng_on);
    status_uint(&row, "swap", prng_swap);
    status_key(&row, "effect");
    status_append_u64(&row, prng_calls[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, prng_drew[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, prng_draws[0]);
    status_key(&row, "combat");
    status_append_u64(&row, prng_calls[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, prng_drew[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, prng_draws[1]);
    status_i64(&row, "foreign", prng_foreign);
    status_i64(&row, "failures", prng_failures);
    status_text(&row, "why", prng_why);
    status_text(&row, "check", prng_check_why);
    status_u64(&row, "overflow", prng_effect_overflow);
    status_key(&row, "ids");
    status_append_u64(&row, prng_ids_shared);
    status_append_text(&row, "/");
    status_append_u64(&row, prng_ids_local);
    status_i64(&row, "rows", prng_rows);
    status_i64(&row, "unpicked", prng_unpicked);
    return status_end(&row);
}
#else
#include "determinism/random/present_rng/rust.h"
#endif
