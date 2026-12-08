/* Ship: every ship's Move draws from a random word keyed alike on every client.
 * The gate takes the Move slot of the small, medium, large and extra-large ship vtables. A fixture ship's
 * Move and its child walk draw from a seed of (tick, actor, call); every other ship's runs in actor_all's
 * scope, keyed by its portable ID. The caller's word is put back after, also when X4's Move unwinds.
 * On in every session: native_gate_ship_rng, native_gate_actor_rng_ml (off in mixed Windows and Linux games).
 * History: docs/native/history/ship.md */

/* Entry points.
 *   ship_install(seed)              core/gate.c at boot (boot option bits 10, 11), else stop 33
 *   ship_move(self)                 called by X4 through the ShipSmall and ShipExtraLarge Move slots
 *   ship_ml_arm()                   Lua gate.actor_rng_ml(), after gate.actor_rng_all(), before tick 1
 *   ship_ml_move(self)              called by X4 through the ShipMedium and ShipLarge Move slots
 *   ship_ml_owned(), ship_restore() core/gate.c: the code check; the stop (ship_ml's slots too)
 *   ship_ml_status(out, capacity)   Lua gate.actor_rng_ml_status: the ACTOR_RNG_ML row
 * Read by others: ship_installed, ship_owned_slots, ship_seeded, ship_failures (stop 34), ship_samples.
 * The Lua methods are in determinism/random/lua/ship_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ship_rng       default on (boot option bit 11): fixture ships keyed
 *   native_gate_ship_diag      diagnostic, off by default (bit 10): SHIP rows
 *   native_gate_actor_rng_ml   default on; needs native_gate_actor_rng_all; off in mixed games
 *                              (tools/build_play_overlay.py: the Linux scope keys small and extra-large only)
 * Stops: 33 the hook could not be installed; 34 a keyed Move unwound or the thread had no random word. */

/* ---- Fixture ships: sites and records ---- */

/* The scope covers X4's own Move and its recursive child walk; it does not cover event delivery. */
#define SHIP_ENTRY 0x2b813c8u
#define SHIP_XL_ENTRY 0x2b9af98u
#define SHIP_MOVE X4_RVA_SHIP_MOVE
typedef void (*ship_fn)(void *);
typedef struct {
    uint64_t tick, calls, rng_before, rng_after;
} ship_sample;
static ship_sample ship_samples[ACTOR_CAPACITY];
static int ship_installed, ship_restored, ship_seeded;
static unsigned ship_owned_slots;
static uint64_t ship_calls, ship_failures;

/* ---- Fixture ships: the keyed Move ---- */

/* X4's Move with the keyed word; the caller's word comes back even when Move unwinds. */
static void ship_execute(ship_fn original, ship_sample *s, unsigned actor, uint64_t *rng, void *self) {
    uint64_t saved = rng ? *rng : 0;
    const int restore_rng = ship_seeded && rng;
    ++actor_all_ship_depth; /* nested ships continue this stream (native_gate_actor_rng_all) */
    __try {
        if (restore_rng) {
            *rng = actor_seed(0x534849505f4d4f56ULL, stats.issued, actor, 0, s->calls, 0);
        }
        s->rng_before = rng ? *rng : 0;
        original(self);
        s->rng_after = rng ? *rng : 0;
    } __finally {
        DWORD error = GetLastError();
        --actor_all_ship_depth;
        if (restore_rng) {
            *rng = saved;
        }
        if (AbnormalTermination()) {
            InterlockedIncrement64((volatile LONG64 *)&ship_failures);
        }
        SetLastError(error);
    }
}
/* The hook: a fixture ship is keyed here; any other runs in actor_all's scope or as X4's. */
static void ship_move(void *self) {
    registry_observe_object(self, REGISTRY_SHIP);
    ship_fn original = (ship_fn)(X4P(SHIP_MOVE));
    ship_sample *s = NULL;
    unsigned actor = 0;
    const int gated = stats.active && boot_phase == 3 && GetCurrentThreadId() == ui_thread;
    if (gated) {
        for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
            if (actor_components[i] == self &&
                *(uint64_t *)((unsigned char *)self + X4_OFF_COMPONENT_RUNTIME_ID) == actor_ids[i]) {
                s = &ship_samples[i];
                actor = i + 1;
                break;
            }
        }
    }
    if (!s) {
        world_trace_event *event = world_trace_begin(WT_SHIP, self, NULL, 0, 0, 0, 0);
        if (gated && actor_all_on()) {
            actor_all_ship_execute(original, self, actor_all_tls_rng());
        } else {
            original(self);
        }
        world_trace_end(event);
        return;
    }
    if (s->tick != stats.issued) {
        s->tick = stats.issued;
        s->calls = 0;
    }
    ++s->calls;
    ++ship_calls;
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    uint64_t *rng =
            tls && tls[0] ? (uint64_t *)((unsigned char *)tls[0] + X4_OFF_THREAD_STATE_RNG_STATE) : NULL;
    if (!rng) {
        ++ship_failures;
    }
    ship_execute(original, s, actor, rng, self);
}

/* ---- Fixture ships: the vtable slots ---- */

/* One pointer compare-and-swap of a vtable entry. */
static int ship_swap_at(unsigned entry, void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(entry), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)(X4P(entry)), value, expected);
    VirtualProtect(X4P(entry), 8, old, &ignored);
    return actual == expected;
}
static int ship_swap(void *expected, void *value) {
    return ship_swap_at(SHIP_ENTRY, expected, value);
}
static void ship_ml_restore(void);
static void ship_restore(void) {
    ship_ml_restore();
    if (!ship_installed) {
        return;
    }
    if ((ship_owned_slots & 1) && ship_swap((void *)ship_move, X4P(SHIP_MOVE))) {
        ship_owned_slots &= ~1u;
    }
    if ((ship_owned_slots & 2) && ship_swap_at(SHIP_XL_ENTRY, (void *)ship_move, X4P(SHIP_MOVE))) {
        ship_owned_slots &= ~2u;
    }
    ship_restored = ship_owned_slots == 0;
    ship_installed = !ship_restored;
}
static int ship_install_slots(void) {
    if (ship_owned_slots || !ship_swap(X4P(SHIP_MOVE), (void *)ship_move)) {
        return 0;
    }
    ship_owned_slots = 1;
    ship_installed = 1;
    ship_restored = 0;
    if (!ship_swap_at(SHIP_XL_ENTRY, X4P(SHIP_MOVE), (void *)ship_move)) {
        ship_restore();
        return 0;
    }
    ship_owned_slots |= 2;
    return 1;
}
static int ship_install(int seed) {
    if (!boot_mode || GetModuleHandleW(L"x4lan_fixedtick_64.dll") ||
        !hash_ok(X4P(SHIP_MOVE), 1503, "a0346a6203409b640354b5bef3df9521b06d53da40fd23a1c701e562a863ec8b") ||
        !ship_install_slots()) {
        return 0;
    }
    ship_seeded = seed;
    return 1;
}
/* ---- Medium and large ships ---- */

/* ShipMedium and ShipLarge hold the same Move but kept the frame's word. Their entries point at
 * ship_ml_move: a fixture actor's Move runs as X4's; every other one, in an admitted frame on the simulation
 * thread, runs in actor_all's scope, keyed by (tick, portable ID, Move ordinal).
 * Limits: not U::Ship's own entry (an abstract base) nor U::ShipExtraSmall (its own Move). */
#define SHIP_M_ENTRY 0x2b83950u
#define SHIP_L_ENTRY 0x2b9d508u
static const unsigned ship_ml_entries[2] = {SHIP_M_ENTRY, SHIP_L_ENTRY};
static int ship_ml_installed;
static unsigned ship_ml_slots;
static volatile LONG64 ship_ml_calls, ship_ml_keyed, ship_ml_fixture, ship_ml_native;
static ship_fn ship_ml_original_test;   /* tests: X4's Move */
static void (*ship_ml_scope_test)(ship_fn, void *);
static int ship_ml_fixture_of(void *self) {
    for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
        if (actor_components[i] == self && *(uint64_t *)((unsigned char *)self + 8) == actor_ids[i]) {
            return 1;
        }
    }
    return 0;
}
static void ship_ml_move(void *self) {
    ship_fn original = ship_ml_original_test ? ship_ml_original_test : (ship_fn)(X4P(SHIP_MOVE));
    InterlockedIncrement64(&ship_ml_calls);
    const int gated =
            ship_ml_installed && stats.active && boot_phase == 3 && GetCurrentThreadId() == ui_thread;
    if (gated && ship_ml_fixture_of(self)) {
        InterlockedIncrement64(&ship_ml_fixture);
        original(self);
        return;
    }   /* a fixture actor: as before */
    if (gated && actor_all_on()) {
        InterlockedIncrement64(&ship_ml_keyed);
        if (ship_ml_scope_test) {
            ship_ml_scope_test(original, self);
        } else {
            world_trace_event *event = world_trace_begin(WT_SHIP, self, NULL, 0, 0, 0, 0);
            actor_all_ship_execute(original, self, actor_all_tls_rng());
            world_trace_end(event);
        }
        return;
    }
    InterlockedIncrement64(&ship_ml_native);
    original(self);
}
static void ship_ml_restore(void) {
    for (unsigned i = 0; i < 2; i++) {
        if ((ship_ml_slots & (1u << i)) &&
            ship_swap_at(ship_ml_entries[i], (void *)ship_ml_move, X4P(SHIP_MOVE))) {
            ship_ml_slots &= ~(1u << i);
        }
    }
    if (!ship_ml_slots) {
        ship_ml_installed = 0;
    }
}
/* Both entries still ours (the gate's site check). */
static int ship_ml_owned(void) {
    for (unsigned i = 0; i < 2; i++) {
        if ((ship_ml_slots & (1u << i)) && *(void **)(X4P(ship_ml_entries[i])) != (void *)ship_ml_move) {
            return 0;
        }
    }
    return 1;
}
/* gate.actor_rng_ml(): after gate.actor_rng_all(), before the first tick, on the UI thread; 1 armed.
 * Each entry must hold X4's Move (pinned by the ship module's hash of it). */
static int ship_ml_arm(void) {
    if (ship_ml_installed) {
        return stats.active && actor_all_on();
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !actor_all_on() || !ship_installed) {
        return 0;
    }
    for (unsigned i = 0; i < 2; i++) {
        if (*(void **)(X4P(ship_ml_entries[i])) != (void *)(X4P(SHIP_MOVE))) {
            return 0;
        }
    }
    ship_ml_calls = ship_ml_keyed = ship_ml_fixture = ship_ml_native = 0;
    for (unsigned i = 0; i < 2; i++) {
        if (!ship_swap_at(ship_ml_entries[i], X4P(SHIP_MOVE), (void *)ship_ml_move)) {
            ship_ml_restore();
            return 0;
        }
        ship_ml_slots |= 1u << i;
    }
    ship_ml_installed = 1;
    return 1;
}

/* ---- Status ---- */

static int ship_ml_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", ship_ml_installed);
    status_uint(&row, "slots", ship_ml_slots);
    status_i64(&row, "calls", ship_ml_calls);
    status_i64(&row, "keyed", ship_ml_keyed);
    status_i64(&row, "fixture", ship_ml_fixture);
    status_i64(&row, "native", ship_ml_native);
    status_int(&row, "owned", ship_ml_owned());
    return status_end(&row);
}
