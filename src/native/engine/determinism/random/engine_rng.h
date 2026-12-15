/* Engine RNG: a ship's next engine-parameter refresh comes from a keyed draw, the same on every client.
 * X4 reschedules the refresh 8 to 10 s ahead with a draw from the calling thread's word. Earlier draws leave
 * that word per client, so a ship's flight model took a new travel speed at other ticks. The one call is
 * redirected to a draw seeded by (tick, the ship's portable key); at the snapshot load by (0, key).
 * On in every session: native_gate_engine_refresh_rng = true (needs native_gate_world_identities). Stop 136.
 * Limits: a ship without a portable key draws by its class and the tick.
 * History: docs/native/history/engine_rng.md */

#ifndef X4MP_RUST_ENGINE_RNG /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c unless named).
 *   erng_arm()                     Lua gate.engine_refresh_rng(), UI thread, before the first admitted frame
 *   erng_draw(word, range, ship)   X4's refresh call through the trampoline (the simulation thread; the
 *                                  loading thread at the snapshot load)
 *   erng_check()                   every gate tick; false stops the gate (136)
 *   erng_restore()                 at the stop: X4's call back
 *   erng_status(out, size)         the ENGINE_REFRESH_RNG row (Lua gate.engine_refresh_rng_status)
 *   erng_frame(&tick, &stream)     also used by linux/gate_engine_rng.h
 * The Lua methods are in determinism/random/lua/engine_rng_lua.h. */

/* Switches.
 *   native_gate_engine_refresh_rng   true in every session; needs native_gate_world_identities
 * Stop 136 (ERNG_STOP_REASON): the call site or a pinned block changed.
 * ERNG_OWN_PLATFORM (linux/gate_engine_rng.h): the domain, the frame test, the counters and the status are
 * shared; the draw site, the keyed draw's form, the pins, the page and the patch are the platform's own. */

/* ---- Shared by both platforms ---- */

#include "determinism/random/engine_rng/types.h"
static int erng_installed, erng_restored, erng_done;
static unsigned char *erng_page;
static uint64_t erng_keyed, erng_native, erng_unmapped, erng_fallback, erng_load;
static volatile LONG64 erng_failures;
static const char *erng_stage = "idle";
static int erng_attach_installed, erng_attach_done;
static const char *erng_attach_stage = "off";
static uint64_t erng_attach_keyed;
/* The frame of a keyed draw: an admitted frame (its tick, stream 0) or the snapshot's load (X4's boot event
 * passes: tick 0, ERNG_LOAD_STREAM, counted load=). 0 for any other frame, which keeps the thread's word. */
static int erng_frame(uint64_t *tick, uint64_t *stream) {
    if (stats.active && boot_phase == 3) {
        *tick = stats.issued;
        *stream = 0;
        return 1;
    }
    if (stats.active && boot_mode && boot_phase == 2) {
        *tick = 0;
        *stream = ERNG_LOAD_STREAM;
        ++erng_load;
        return 1;
    }
    return 0;
}
#ifndef ERNG_OWN_PLATFORM

/* ---- Keyed draw (Windows) ---- */

/* The keyed draw (testable with any draw function). */
static float erng_ship_draw(erng_draw_fn draw, uint64_t *word, float range, const void *ship, uint64_t tick,
                            uint64_t stream) {
    uint64_t runtime = 0, key = 0;
    unsigned klass = WORLD_KEY_NONE;
    if (ship && read_local((const unsigned char *)ship + 8, &runtime, 8) && runtime) {
        key = world_identity_key(runtime, &klass);
    }
    if (!key) {
        void *vt = NULL;
        uintptr_t base = (uintptr_t)image;
        if (ship && read_local(ship, &vt, 8) && (uintptr_t)vt >= base &&
            (uintptr_t)vt < X4B(base, 0x6fa9000)) {
            uint64_t state = lockstep_seed(ERNG_DOMAIN, tick, 0, (uint64_t)(X4RB(base, (uintptr_t)vt)),
                                           1 + stream, WORLD_KEY_NONE);
            ++erng_fallback;
            return draw(&state, range);
        }
        ++erng_unmapped;
        return draw(word, range);
    }
    uint64_t state = lockstep_seed(ERNG_DOMAIN, tick, key, stream, 0, klass);
    ++erng_keyed;
    return draw(&state, range);
}
static float erng_run(erng_draw_fn draw, uint64_t *word, float range, const void *ship) {
    uint64_t tick = 0, stream = 0;
    if (!erng_frame(&tick, &stream)) {
        ++erng_native;
        return draw(word, range);
    }
    return erng_ship_draw(draw, word, range, ship, tick, stream);
}
static float erng_draw(uint64_t *word, float range, void *ship) {
    return erng_run((erng_draw_fn)(void *)(X4P(ERNG_DRAW)), word, range, ship);
}

/* Only the first refresh before load needs a separate stream. */
static float erng_attach_run(erng_draw_fn draw, uint64_t *word, float range, const void *ship) {
    ++erng_attach_keyed;
    if (stats.active && boot_mode && boot_phase < 2) {
        return erng_ship_draw(draw, word, range, ship, 0, ERNG_ATTACH_STREAM);
    }
    return erng_run(draw, word, range, ship);
}
static float erng_attach_draw(uint64_t *word, float range, void *ship) {
    return erng_attach_run((erng_draw_fn)(void *)(X4P(ERNG_DRAW)), word, range, ship);
}

#include "determinism/random/engine_rng/c_kept.h"

/* ---- Arming, check, stop ---- */

/* Before the first admitted frame, on the MoveWorker; needs the world identities. */
static int erng_arm(void) {
    if (erng_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!world_identity_installed) {
        erng_stage = "needs";
        return 0;
    }
    if (!erng_pins() || erng_state() != 0) {
        erng_stage = "pins";
        return 0;
    }
    if (!erng_page) {
        erng_page = erng_alloc_page();
    }
    if (!erng_page) {
        erng_stage = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(erng_page, 0x1000, PAGE_READWRITE, &old)) {
        erng_stage = "page";
        return 0;
    }
    erng_write_trampoline(erng_page);
    if (!VirtualProtect(erng_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        erng_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), erng_page, 0x1000);
    erng_keyed = erng_native = erng_unmapped = erng_fallback = erng_load = 0;
    erng_failures = 0;
    erng_restored = 0;
    if (!erng_cas(erng_rel(X4P(ERNG_DRAW)), erng_rel(erng_page))) {
        erng_stage = "cas";
        return 0;
    }
    erng_done = 1;
    erng_installed = 1;
    erng_stage = "armed";
    erng_attach_keyed = 0;
    (void)erng_attach_arm();
    return 1;
}
static int erng_owned(void) {
    return (!erng_done || (erng_state() == 1 && erng_trampoline_ok(erng_page))) && erng_attach_owned();
}
/* Main-thread tick check; any failure stops the gate with reason 136. */
static int erng_check(void) {
    if (InterlockedCompareExchange64(&erng_failures, 0, 0)) {
        return 0;
    }
    const char *why = !erng_owned()                             ? "site_changed"
                      : !erng_pins()                            ? "block_changed"
                      : erng_attach_done && !erng_attach_pins() ? "attach_changed"
                                                                : NULL;
    if (why) {
        erng_stage = why;
        InterlockedIncrement64(&erng_failures);
        return 0;
    }
    return 1;
}
static void erng_restore(void) {
    if (!erng_installed) {
        return;
    }
    erng_attach_restore();
    if (erng_done && erng_state() == 1 && erng_cas(erng_rel(erng_page), erng_rel(X4P(ERNG_DRAW)))) {
        erng_done = 0;
    }
    if (!erng_done) {
        erng_installed = 0;
        erng_restored = 1;
    }
}
#endif

/* ---- Status row ---- */

static int erng_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", erng_installed);
    status_u64(&row, "frame", stats.issued);
    status_u64(&row, "keyed", erng_keyed);
    status_u64(&row, "native", erng_native);
    status_u64(&row, "unmapped", erng_unmapped);
    status_u64(&row, "fallback", erng_fallback);
    status_int(&row, "restored", erng_restored);
    status_text(&row, "stage", erng_stage);
    status_i64(&row, "failures", erng_failures);
    status_u64(&row, "load", erng_load);
    status_key(&row, "attach");
    status_append_int(&row, erng_attach_installed);
    status_append_text(&row, "/");
    status_append_text(&row, erng_attach_stage);
    status_append_text(&row, "/");
    status_append_u64(&row, erng_attach_keyed);
    return status_end(&row);
}
#else
#include "determinism/random/engine_rng/rust.h"
#endif
