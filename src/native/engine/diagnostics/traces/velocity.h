/* Velocity trace (diagnostic, off by default): what X4's navigation controller was asked to fly.
 * Wraps NavigationController::SetVelocity through its vtable slot. For a fixture ship's controller it keeps
 * the caller, the game time, the wanted velocity and the controller's state before and after. Reads only.
 * Turn on: native_gate_velocity_diag (VELOCITY rows at the trace ticks).
 * Limits: fixture ships only; 32 calls per ship and tick.
 * History: docs/native/history/velocity.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/traces/lua/velocity_lua.h.
 *   velocity_install()       boot, when native_gate_velocity_diag is set: stop 43 when it is refused
 *   velocity_move(self, v)   called by X4 through the swapped vtable slot; recorded on the UI thread only
 *   velocity_restore()       at the stop: the slot back
 *   velocity_traces[]        lua_velocity, gate.velocity(ship, n): the probe's VELOCITY rows */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_velocity_diag   diagnostic, off
 *   Stop reasons: 43 install refused; 44 a call not kept or not read; 3 the slot changed.
 *   Status: velocity_calls, velocity_failures and velocity_restored in the gate's stop table. */

/* ---- Trace records ---- */

/* The vtable slot of NavigationController::SetVelocity, and the function it holds. */
#define VELOCITY_ENTRY 0x2c51198u
#define VELOCITY_MOVE 0xea5790u
#define VELOCITY_MAX 32u /* calls kept per ship and tick */
typedef void (*velocity_fn)(void *, const void *);
typedef struct {
    uint64_t source, time;
    uint32_t input[8], before[8], after[8];
} velocity_record;
typedef struct {
    uint64_t tick;
    unsigned count;
    velocity_record records[VELOCITY_MAX];
} velocity_trace;

/* ---- State (UI thread: boot, the wrapper, the stop) ---- */

/* One trace per fixture ship, for the current tick. */
static velocity_trace velocity_traces[ACTOR_CAPACITY];
static int velocity_installed, velocity_restored;
static uint64_t velocity_calls, velocity_failures;

/* ---- Reading the controller ---- */

/* The controller's 32 bytes of velocity state in the pathing bank read this frame. */
static int velocity_state(void *controller, uint32_t state[8]) {
    unsigned char *slots;
    unsigned index = *(unsigned *)(X4P(0x38f4ee4));
    return index < 2 && read_local((unsigned char *)controller + 0x30, &slots, 8) &&
           read_local(slots + index * 0x1a0 + 0x40, state, 32);
}

/* ---- The wrapper ---- */

/* X4's SetVelocity through the swapped slot: a fixture ship's call is recorded around the original. */
static void velocity_move(void *self, const void *value) {
    registry_observe_owner(self, 0x28, REGISTRY_VELOCITY);
    velocity_fn original = (velocity_fn)(X4P(VELOCITY_MOVE));
    unsigned actor = 0;
    if (stats.active && boot_phase == 3 && GetCurrentThreadId() == ui_thread) {
        for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
            unsigned char *object = actor_components[i];
            uint64_t id;
            void *controller;
            if (object && read_local(object + 8, &id, 8) && id == actor_ids[i] &&
                read_local(object + 0x200, &controller, 8) && controller == self) {
                actor = i + 1;
                break;
            }
        }
    }
    if (!actor) {
        original(self, value);
        return;
    }
    velocity_trace *trace = &velocity_traces[actor - 1];
    if (trace->tick != stats.issued) {
        trace->tick = stats.issued;
        trace->count = 0;
    }
    if (trace->count >= VELOCITY_MAX) {
        ++velocity_failures;
        original(self, value);
        return;
    }
    velocity_record *r = &trace->records[trace->count++];
    memset(r, 0, sizeof(*r));
    unsigned char *caller = __builtin_return_address(0);
    r->source = caller >= image && caller < X4P(0x6fa9000) ? (uint64_t)(X4R(caller)) : 0;
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (tls && tls[0]) {
        memcpy(&r->time, (unsigned char *)tls[0] + 0x300, 8);
    } else {
        ++velocity_failures;
    }
    if (!read_local(value, r->input, 32) || !velocity_state(self, r->before)) {
        ++velocity_failures;
    }
    original(self, value);
    if (!velocity_state(self, r->after)) {
        ++velocity_failures;
    }
    ++velocity_calls;
}

/* ---- Install and restore ---- */

/* The vtable slot by compare-and-swap, so restore is one swap back. */
static int velocity_swap(void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(VELOCITY_ENTRY), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual =
            InterlockedCompareExchangePointer((void *volatile *)(X4P(VELOCITY_ENTRY)), value, expected);
    VirtualProtect(X4P(VELOCITY_ENTRY), 8, old, &ignored);
    return actual == expected;
}
/* Refused next to the old fixed-tick DLL, which hooks the same paths. */
static int velocity_install(void) {
    if (!boot_mode || GetModuleHandleW(L"x4lan_fixedtick_64.dll") ||
        !hash_ok(X4P(VELOCITY_MOVE), 32,
                 "846e0b6c963b5d1c56fc29abb07f663ed9357b194992419c76cb8f82871b330f")) {
        return 0;
    }
    if (!velocity_swap(X4P(VELOCITY_MOVE), (void *)velocity_move)) {
        return 0;
    }
    velocity_installed = 1;
    return 1;
}
static void velocity_restore(void) {
    if (!velocity_installed) {
        return;
    }
    velocity_restored = velocity_swap((void *)velocity_move, X4P(VELOCITY_MOVE));
    if (velocity_restored) {
        velocity_installed = 0;
    }
}
