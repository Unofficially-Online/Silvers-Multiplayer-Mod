/* Build RNG: a build storage's next update is scheduled from a keyed draw, the same on every client.
 * When X4 reschedules a build storage it adds a random 0..10 s from the loading thread's random word,
 * which differs per client. The one call is redirected to a draw seeded by the storage's portable key and
 * the game time; the thread's word is left untouched. On in every session: native_gate_build_rng = true
 * (needs native_gate_world_identities). Limits: a storage without a portable key draws by its class and
 * the time. History: docs/native/history/build_rng.md */

#ifndef X4MP_RUST_BUILD_RNG /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   brng_arm()                       Lua gate.build_rng, UI thread, before the snapshot load
 *   brng_draw(word, range, storage)  called by X4 through the trampoline, loading or simulation thread
 *   brng_check(), brng_restore()     core/gate.c: every gate tick (stop 152); the stop
 *   brng_status(out, capacity)       Lua gate.build_rng_status: the BUILD_RNG row
 * Status: keyed, loading (draws outside admitted frames), native (never counted, always 0), unmapped
 * (a class outside the image: X4's draw), fallback (no portable key: keyed by class).
 * The Lua methods are in determinism/random/lua/build_rng_lua.h. */

#include "determinism/random/build_rng/types.h"
static int brng_installed, brng_restored, brng_done;
static unsigned char *brng_page;
static uint64_t brng_keyed, brng_loading, brng_native, brng_unmapped, brng_fallback;
static volatile LONG64 brng_failures;
static const char *brng_stage = "idle";

/* ---- The keyed draw ---- */

/* Testable with any draw function. `word` is the thread's random word; the game time sits just before it. */
static float brng_run(brng_draw_fn draw, uint64_t *word, float range, const void *storage) {
    uint64_t now = 0, runtime = 0, key = 0;
    unsigned klass = WORLD_KEY_NONE;
    if (!word || !read_local((const unsigned char *)word - 0x18, &now, 8)) {
        ++brng_unmapped;
        return draw(word, range);
    }
    if (storage && read_local((const unsigned char *)storage + 8, &runtime, 8) && runtime) {
        key = world_identity_key(runtime, &klass);
    }
    if (!(stats.active && boot_phase == 3)) {
        ++brng_loading;
    }
    if (!key) {
        void *vt = NULL;
        uintptr_t base = (uintptr_t)image;
        if (storage && read_local(storage, &vt, 8) && (uintptr_t)vt >= base &&
            (uintptr_t)vt < X4B(base, 0x6fa9000)) {
            uint64_t state = lockstep_seed(BRNG_DOMAIN, 0, 0, (uint64_t)(X4RB(base, (uintptr_t)vt)), now,
                                           WORLD_KEY_NONE);
            ++brng_fallback;
            return draw(&state, range);
        }
        ++brng_unmapped;
        return draw(word, range);
    }
    uint64_t state = lockstep_seed(BRNG_DOMAIN, 0, key, now, 0, klass);
    ++brng_keyed;
    return draw(&state, range);
}
static float brng_draw(uint64_t *word, float range, void *storage) {
    return brng_run((brng_draw_fn)(void *)(X4P(BRNG_DRAW)), word, range, storage);
}

#include "determinism/random/build_rng/c_kept.h"

/* ---- Arm, check, restore ---- */

/* Before the snapshot load and the first admitted frame, on the MoveWorker; needs the world identities. */
static int brng_arm(void) {
    if (brng_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!world_identity_installed) {
        brng_stage = "needs";
        return 0;
    }
    if (!brng_pins() || brng_state() != 0) {
        brng_stage = "pins";
        return 0;
    }
    if (!brng_page) {
        brng_page = brng_alloc_page();
    }
    if (!brng_page) {
        brng_stage = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(brng_page, 0x1000, PAGE_READWRITE, &old)) {
        brng_stage = "page";
        return 0;
    }
    brng_write_trampoline(brng_page);
    if (!VirtualProtect(brng_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        brng_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), brng_page, 0x1000);
    brng_keyed = brng_loading = brng_native = brng_unmapped = brng_fallback = 0;
    brng_failures = 0;
    brng_restored = 0;
    if (!brng_cas(brng_rel(X4P(BRNG_DRAW)), brng_rel(brng_page))) {
        brng_stage = "cas";
        return 0;
    }
    brng_done = 1;
    brng_installed = 1;
    brng_stage = "armed";
    return 1;
}
static int brng_owned(void) {
    return !brng_done || (brng_state() == 1 && brng_trampoline_ok(brng_page));
}
/* Every gate tick on the main thread; any failure stops the gate with reason 152. */
static int brng_check(void) {
    if (InterlockedCompareExchange64(&brng_failures, 0, 0)) {
        return 0;
    }
    const char *why = !brng_owned() ? "site_changed" : !brng_pins() ? "block_changed" : NULL;
    if (why) {
        brng_stage = why;
        InterlockedIncrement64(&brng_failures);
        return 0;
    }
    return 1;
}
static void brng_restore(void) {
    if (!brng_installed) {
        return;
    }
    if (brng_done && brng_state() == 1 && brng_cas(brng_rel(brng_page), brng_rel(X4P(BRNG_DRAW)))) {
        brng_done = 0;
    }
    if (!brng_done) {
        brng_installed = 0;
        brng_restored = 1;
    }
}

/* ---- Status ---- */

static int brng_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", brng_installed);
    status_u64(&row, "frame", stats.issued);
    status_u64(&row, "keyed", brng_keyed);
    status_u64(&row, "loading", brng_loading);
    status_u64(&row, "native", brng_native);
    status_u64(&row, "unmapped", brng_unmapped);
    status_u64(&row, "fallback", brng_fallback);
    status_int(&row, "restored", brng_restored);
    status_text(&row, "stage", brng_stage);
    status_i64(&row, "failures", brng_failures);
    return status_end(&row);
}
#else
#include "determinism/random/build_rng/rust.h"
#endif
