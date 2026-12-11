/* Creation trace wrappers: the functions X4 calls instead of its nine hooked creation calls.
 * Each wrapper opens a trace record, calls X4's original exactly once with the same arguments, and closes
 * it. Generate's wrapper is also the ship-loadout key's hook: it brackets the call with the spawn RNG scope.
 * Turn on: Generate's wrapper runs in every session (native_gate_spawn_rng = 'key', thunk 3072); the
 * other eight only while the creation trace is installed (native_gate_creation_trace_schema = 2, off).
 * Limits: a fault in X4's original aborts the record and goes on unwinding; the thread's last error is kept.
 * History: docs/native/history/creation_trace_forward.md */

#ifndef X4MP_RUST_CREATION_TRACE_FORWARD /* the C module; Rust: src/native/rust/engine */
/* Entry points (all called by X4 through x4/thunk_emit.h's slots 3072..3552, or the two event calls).
 *   creation_generate(...)            ShipGenerator::Generate: spawn RNG scope, call chain, trace record
 *   creation_initialize(...)          InitializeShip
 *   creation_pilot(...)               the pilot creation
 *   creation_navigation(...)          the NavigationController create
 *   creation_agent(...)               the Agent constructor
 *   creation_setter(...)              the movement-controller setter
 *   creation_random(state, bound)     Random::FloatState
 *   creation_event_query(...)         the SendEventImmediate call in the controller create
 *   creation_post(...)                the PostEvent call in the controller create
 *   creation_generate_execute, creation_navigation_execute   the bodies, also driven by the tests
 * A native query is never replaced by a second call for observation. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_spawn_rng                'key' (default): Generate's wrapper keys the loadout draws
 *   native_gate_creation_trace_schema    diagnostic, off: 2 installs the other eight */

/* ---- The record calls, keeping the thread's last error ---- */

static unsigned creation_enter(unsigned, uintptr_t, const uint64_t *, unsigned);
static void creation_leave(unsigned, uint64_t, unsigned);
static void creation_abort(unsigned);
static void creation_rng_begin(unsigned, unsigned, uintptr_t, const uint64_t *, unsigned *);
static void creation_rng_end(unsigned, int);
static void creation_rng_original(unsigned);
static void registry_creation_trace(unsigned, unsigned);
static unsigned creation_call_begin(unsigned kind, uintptr_t caller, const uint64_t *args, unsigned count) {
    DWORD error = GetLastError();
    unsigned index = creation_enter(kind, caller, args, count);
    SetLastError(error);
    return index;
}
static void creation_call_end(unsigned index, uint64_t result, unsigned result_kind) {
    DWORD error = GetLastError();
    creation_leave(index, result, result_kind);
    SetLastError(error);
}
static void creation_call_abort(unsigned index) {
    if (!index) {
        return;
    }
    DWORD error = GetLastError();
    creation_abort(index);
    SetLastError(error);
}

/* ---- Generate: the spawn RNG scope and the trace ---- */

static uintptr_t creation_generate_execute(creation_generate_fn original, uintptr_t caller, uintptr_t a,
                                           uintptr_t b, uintptr_t c, uintptr_t d, unsigned char e,
                                           uintptr_t f, uintptr_t g, unsigned h, unsigned char i,
                                           unsigned char j) {
    uint64_t args[] = {a, b, c, d, e, f, g, h, i, j};
    unsigned index = creation_call_begin(CREATION_GENERATE, caller, args, 10);
    uintptr_t result = 0;
    unsigned rng_scope = 0;
    /* native_gate_spawn_rng: g is the caller's explicit generator state. */
    spawn_rng_scope spawn;
    DWORD spawn_error = GetLastError();
    spawn_rng_begin(g, &spawn);
    SetLastError(spawn_error);
    /* The call site tells job, god and script spawns apart. */
    spawn.site = caller >= (uintptr_t)image && X4R(caller) < 0x6fa9000u ? X4R(caller) : 0;
    /* The first four image frames above the site: which of the job spawn's callers it was. */
    if (spawn.active) {
        void *frames[16];
        const USHORT n = unwind_capture(0, 16, frames, NULL);
        unsigned k = 0;
        int past = 0;
        for (USHORT f = 0; f < n && k < 4u; f++) {
            const uintptr_t a = (uintptr_t)frames[f];
            if (a < (uintptr_t)image || X4R(a) >= 0x6fa9000u) {
                continue;
            }
            if (!past) {
                past = a == caller;
                continue;
            }
            spawn.chain[k++] = (uint32_t)(X4R(a));
        }
    }
    __try {
        registry_creation_trace(index, 0);
        creation_rng_begin(index, CREATION_GENERATE, caller, args, &rng_scope);
        creation_rng_original(rng_scope);
        result = original(a, b, c, d, e, f, g, h, i, j);
        creation_call_end(index, result, 1);
    } __finally {
        creation_rng_end(rng_scope, !AbnormalTermination());
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
        spawn_error = GetLastError();
        spawn_rng_end(&spawn, !AbnormalTermination());
        SetLastError(spawn_error);
    }
    return result;
}
static __attribute__((noinline)) uintptr_t creation_generate(uintptr_t a, uintptr_t b, uintptr_t c,
                                                             uintptr_t d, unsigned char e, uintptr_t f,
                                                             uintptr_t g, unsigned h, unsigned char i,
                                                             unsigned char j) {
    return creation_generate_execute((creation_generate_fn)(thunk + 3072),
                                     (uintptr_t)__builtin_return_address(0), a, b, c, d, e, f, g, h, i, j);
}

/* ---- Initialize and pilot ---- */

static __attribute__((noinline)) void creation_initialize(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d,
                                                          uintptr_t e, unsigned char f, uintptr_t g,
                                                          unsigned h, unsigned char i) {
    uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    uint64_t args[] = {a, b, c, d, e, f, g, h, i};
    unsigned index = creation_call_begin(CREATION_INITIALIZE, caller, args, 9);
    __try {
        registry_creation_trace(index, 0);
        ((creation_initialize_fn)(thunk + 3136))(a, b, c, d, e, f, g, h, i);
        creation_call_end(index, 0, 0);
    } __finally {
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
    }
}
static __attribute__((noinline)) uintptr_t creation_pilot(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d,
                                                          uintptr_t e, uintptr_t f, uintptr_t g) {
    uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    uint64_t args[] = {a, b, c, d, e, f, g};
    unsigned index = creation_call_begin(CREATION_PILOT, caller, args, 7);
    uintptr_t result = 0;
    __try {
        registry_creation_trace(index, 0);
        result = ((creation_pilot_fn)(thunk + 3200))(a, b, c, d, e, f, g);
        creation_call_end(index, result, 1);
    } __finally {
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
    }
    return result;
}

/* ---- Navigation ---- */

static void creation_navigation_execute(creation_navigation_fn original, uintptr_t caller, uintptr_t a,
                                        uintptr_t b, uintptr_t c, uintptr_t d, unsigned char e,
                                        unsigned char f) {
    uint64_t args[] = {a, b, c, d, e, f};
    unsigned index = creation_call_begin(CREATION_NAVIGATION, caller, args, 6);
    unsigned rng_scope = 0;
    __try {
        creation_rng_begin(index, CREATION_NAVIGATION, caller, args, &rng_scope);
        creation_rng_original(rng_scope);
        original(a, b, c, d, e, f);
        creation_call_end(index, 0, 0);
    } __finally {
        creation_rng_end(rng_scope, !AbnormalTermination());
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
    }
}
static __attribute__((noinline)) void creation_navigation(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d,
                                                          unsigned char e, unsigned char f) {
    creation_navigation_execute((creation_navigation_fn)(thunk + 3264),
                                (uintptr_t)__builtin_return_address(0), a, b, c, d, e, f);
}

/* ---- Agent, setter, random ---- */

static __attribute__((noinline)) uintptr_t creation_agent(uintptr_t a, uintptr_t b, uintptr_t c,
                                                          uintptr_t d) {
    uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    uint64_t args[] = {a, b, c, d};
    unsigned index = creation_call_begin(CREATION_AGENT, caller, args, 4);
    uintptr_t result = 0;
    __try {
        result = ((creation_agent_fn)(thunk + 3328))(a, b, c, d);
        creation_call_end(index, result, 1);
    } __finally {
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
    }
    return result;
}
static __attribute__((noinline)) void creation_setter(uintptr_t a, uintptr_t b, unsigned char c) {
    uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    uint64_t args[] = {a, b, c};
    unsigned index = creation_call_begin(CREATION_SETTER, caller, args, 3);
    __try {
        ((creation_setter_fn)(thunk + 3392))(a, b, c);
        creation_call_end(index, 0, 0);
    } __finally {
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
    }
}
static __attribute__((noinline)) float creation_random(uint64_t *state, float bound) {
    uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    uint32_t bound_bits;
    memcpy(&bound_bits, &bound, 4);
    uint64_t args[] = {(uintptr_t)state, bound_bits};
    unsigned index = creation_call_begin(CREATION_RANDOM, caller, args, 2);
    float result = 0;
    __try {
        result = ((creation_random_fn)(thunk + 3456))(state, bound);
        uint32_t bits;
        memcpy(&bits, &result, 4);
        creation_call_end(index, bits, 2);
    } __finally {
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
    }
    return result;
}

/* ---- Event query and post ---- */

static __attribute__((noinline)) unsigned char
creation_event_query(uintptr_t owner, unsigned type, double minimum, double maximum, unsigned char flag) {
    uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    uint64_t min_bits, max_bits;
    memcpy(&min_bits, &minimum, 8);
    memcpy(&max_bits, &maximum, 8);
    uint64_t args[] = {owner, type, min_bits, max_bits, flag};
    unsigned index = creation_call_begin(CREATION_EVENT_QUERY, caller, args, 5);
    unsigned char result = 0;
    __try {
        result = ((creation_event_query_fn)(X4P(0x99a210)))(owner, type, minimum, maximum, flag);
        creation_call_end(index, result, 3);
    } __finally {
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
    }
    return result;
}
static __attribute__((noinline)) void creation_post(uintptr_t owner, uintptr_t event, double due,
                                                    unsigned char flag) {
    uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    uint64_t due_bits;
    memcpy(&due_bits, &due, 8);
    uint64_t args[] = {owner, event, due_bits, flag};
    unsigned index = creation_call_begin(CREATION_POST, caller, args, 4);
    __try {
        ((creation_post_fn)(X4P(0x99a3f0)))(owner, event, due, flag);
        creation_call_end(index, 0, 0);
    } __finally {
        if (AbnormalTermination()) {
            creation_call_abort(index);
        }
    }
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/creation_trace_forward/rust_check.h"
#endif
#else
#include "determinism/random/creation_trace_forward/rust.h"
#endif
