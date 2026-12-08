/* Engine RNG: a ship's next engine-parameter refresh comes from a keyed draw, the same on every client.
 * X4 reschedules the refresh 8 to 10 s ahead with a draw from the calling thread's word. Earlier draws leave
 * that word per client, so a ship's flight model took a new travel speed at other ticks. The one call is
 * redirected to a draw seeded by (tick, the ship's portable key); at the snapshot load by (0, key).
 * On in every session: native_gate_engine_refresh_rng = true (needs native_gate_world_identities). Stop 136.
 * Limits: a ship without a portable key draws by its class and the tick.
 * History: docs/native/history/engine_rng.md */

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

#define ERNG_DOMAIN 0x454e47524546524eULL /* "ENGREFRN" */
#ifndef ERNG_OWN_PLATFORM
/* call Random::FloatRange in OnUpdateEngineParameters */
#define ERNG_SITE X4_RVA_NAVIGATION_CONTROLLER_UPDATE_ENGINE_PARAMETERS_DELAY_DRAW_CALL
#define ERNG_DRAW X4_RVA_RANDOM_FLOAT_RANGE /* Random::FloatRange(uint64_t *word, float range) */
#endif
#define ERNG_STOP_REASON 136u /* 135 is the shape order module's */
#ifndef ERNG_OWN_PLATFORM
typedef float (*erng_draw_fn)(uint64_t *, float);
#endif
static int erng_installed, erng_restored, erng_done;
static unsigned char *erng_page;
static uint64_t erng_keyed, erng_native, erng_unmapped, erng_fallback, erng_load;
static volatile LONG64 erng_failures;
static const char *erng_stage = "idle";
/* the snapshot load's draws: (0, key, 2, 0, class); the fallback (0, 0, vtable, 3, none) */
#define ERNG_LOAD_STREAM 2u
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

static int32_t erng_rel(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(ERNG_SITE) + 5));
}
/* The keyed draw (testable with any draw function). */
static float erng_run(erng_draw_fn draw, uint64_t *word, float range, const void *ship) {
    uint64_t tick = 0, stream = 0;
    if (!erng_frame(&tick, &stream)) {
        ++erng_native;
        return draw(word, range);
    }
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
static float erng_draw(uint64_t *word, float range, void *ship) {
    return erng_run((erng_draw_fn)(void *)(X4P(ERNG_DRAW)), word, range, ship);
}

/* ---- Trampoline ---- */

/* Hands the ship, which X4's listener holds, to erng_draw as its third argument, then jumps there. */
static void erng_write_trampoline(unsigned char *p) {
    static const unsigned char code[9] = {0x4c, 0x8b, 0xc6, 0xff, 0x25, 0, 0, 0, 0};
    void *t = (void *)erng_draw;
    memcpy(p, code, 9);
    memcpy(p + 9, &t, 8);
}
static int erng_trampoline_ok(const unsigned char *p) {
    unsigned char want[17];
    erng_write_trampoline(want);
    return p && !memcmp(p, want, 17);
}

/* ---- The call site ---- */

/* 0 original, 1 ours, -1 anything else. */
static int erng_state(void) {
    unsigned char now[5];
    if (!read_local(X4P(ERNG_SITE), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == erng_rel(X4P(ERNG_DRAW))) {
        return 0;
    }
    if (erng_page && d == erng_rel(erng_page)) {
        return 1;
    }
    return -1;
}
/* The listener's two blocks around the call, with our displacement read as X4's, and the draw itself. */
static int erng_pins(void) {
    static unsigned char copy[0xd9];
    if (erng_state() < 0 ||
        !hash_ok(X4P(X4_RVA_NAVIGATION_CONTROLLER_ON_UPDATE_ENGINE_PARAMETERS), 0x2a,
                 "972959c3540466f2dce7bd97d07c4cfa3e74047b237c8a6b098d406062e1ade6") ||
        !read_local(X4P(0xea1d9f), copy, 0xd9)) {
        return 0;
    }
    int32_t d = erng_rel(X4P(ERNG_DRAW));
    memcpy(copy + (ERNG_SITE - 0xea1d9fu) + 1, &d, 4);
    return hash_ok(copy, 0xd9, "8a7377b01030ca412452d976698b4fa071b41c8a2e7af5598e025a6bbb917f76") &&
           hash_ok(X4P(ERNG_DRAW), 0x78, "584854a7bdbf956043c7756157888674152bd0ffc0a307c00f29537332e8780e");
}
/* A page within reach of the call's 32-bit displacement. */
static unsigned char *erng_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(ERNG_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(ERNG_SITE) + 5);
            if (d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int erng_cas(int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(ERNG_SITE + 1, e, v, 4);
}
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
    return 1;
}
static int erng_owned(void) {
    return !erng_done || (erng_state() == 1 && erng_trampoline_ok(erng_page));
}
/* Main-thread tick check; any failure stops the gate with reason 136. */
static int erng_check(void) {
    if (InterlockedCompareExchange64(&erng_failures, 0, 0)) {
        return 0;
    }
    const char *why = !erng_owned() ? "site_changed" : !erng_pins() ? "block_changed" : NULL;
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
    return status_end(&row);
}
