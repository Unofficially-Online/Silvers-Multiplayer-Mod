/* Radar events: X4's "radar has scanned" event for AI scripts, run in a creation scope on a checked thread.
 * When a radar scan ends, X4 hands the event to each listening AI script through one virtual slot we swap.
 * Objects a script makes while it handles the event get the radar's creation origin, so their keys match.
 * The serialized radar pass needs the event on the UI thread: another thread, or a fault in X4, stops.
 * Turn on: native_gate_radar_diag, on in every session (native_gate_radar_serial and the gravidar need it).
 * Limits: rows for registered ships' scripts only, RADAR_EVENT_LIMIT until drained, none in play mode.
 * History: docs/native/history/radar.md */

/* How it works.
 * The AI script context's radar slot (RADAR_ENTRY) holds radar_handler instead of X4's handler.
 * radar_handler shows the event's source to the creation registry.
 * radar_execute opens the origin scope, writes a row and calls X4's handler once, with the same arguments.
 * Restoring is one compare-and-swap of the slot. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/lua/radar_lua.h.
 *   radar_install()                 at the start, after the AI hooks: pin X4's handler, swap the slot
 *   radar_handler(context, src, f)  called by X4: the swapped slot, on the UI thread in the frame
 *   radar_execute(...)              radar_handler and the tests: origin scope, row, X4's handler once
 *   radar_restore()                 at the stop: X4's handler back in the slot
 * Also read by core/gate.c: the per-tick slot check, stop 60 on radar_failures, the gate.poll fields and the
 * observer row. determinism/scripts/radar/gravidar.h installs only after this module. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_radar_diag   on: install the hook (boot option bit 36); needs native_gate_ai_diag
 *   native_gate_play_mode    set in play sessions by tools/build_play_overlay.py: counts only, no rows
 * Stops: 59 the hook could not be installed; 60 an event on another thread, or X4's handler faulted. */

/* ---- Hook state and rows ---- */

#define RADAR_ENTRY 0x2c6a970u
#define RADAR_HANDLER 0xcb3da0u
#define RADAR_EVENT_LIMIT 4096u
typedef void (*radar_fn)(void *, void *, unsigned);
typedef struct {
    uint64_t tick, ordinal;
    unsigned actor, source, flags;
    char script[96];
} radar_event;
static radar_event radar_events[RADAR_EVENT_LIMIT];
static unsigned radar_event_count;
static uint64_t radar_calls;
static volatile LONG64 radar_failures;
static uint64_t radar_dropped, radar_unreadable;
static int radar_installed, radar_restored;

/* ---- The handler ---- */

static void radar_execute(radar_fn original, void *context, void *source, unsigned flags, uintptr_t caller) {
    void *tls = registry_origin_tls();
    registry_origin_scope origin;
    registry_origin_enter(&origin, REGISTRY_ORIGIN_RADAR, caller, NULL, context, source, 0, 0, flags, tls,
                          registry_origin_rng(tls));
    unsigned actor = stats.active && boot_phase == 3 ? ai_actor(context) : 0;
    if (actor) {
        if (GetCurrentThreadId() != ui_thread) {
            InterlockedIncrement64(&radar_failures);
        } else if (gate_play_mode) {
            ++radar_calls;
        } else {
            ++radar_calls;
            char script[96] = {0};
            uint64_t source_id = 0;
            unsigned source_actor = 0;
            /* Rows only: a full table or an unreadable name loses a row, not the session. */
            if (radar_event_count == RADAR_EVENT_LIMIT) {
                ++radar_dropped;
            } else if (!ai_script(context, script) ||
                       (source && !read_local((unsigned char *)source + 8, &source_id, 8))) {
                ++radar_unreadable;
            } else {
                for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
                    if (source == actor_components[i] && source_id == actor_ids[i] && source) {
                        source_actor = i + 1;
                    }
                }
                radar_event *e = &radar_events[radar_event_count++];
                e->tick = stats.issued;
                e->ordinal = radar_calls;
                e->actor = actor;
                e->source = source_actor;
                e->flags = flags;
                strcpy(e->script, script);
            }
        }
    }
    __try {
        original(context, source, flags);
        registry_origin_leave(&origin, 0);
    } __finally {
        if (AbnormalTermination()) {
            InterlockedIncrement64(&radar_failures);
            registry_origin_abort(&origin);
        }
    }
}
static __attribute__((noinline)) void radar_handler(void *context, void *source, unsigned flags) {
    uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    registry_observe_chain(source, REGISTRY_RADAR);
    radar_execute((radar_fn)(X4P(RADAR_HANDLER)), context, source, flags, caller);
}

/* ---- Install and restore ---- */

static int radar_swap(void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(RADAR_ENTRY), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((PVOID volatile *)(X4P(RADAR_ENTRY)), value, expected);
    VirtualProtect(X4P(RADAR_ENTRY), 8, old, &ignored);
    return actual == expected;
}
static int radar_install(void) {
    if (!boot_mode || !ai_installed ||
        !hash_ok(X4P(RADAR_HANDLER), 115,
                 "7c63edcea72f348448ceedbd0f1793f89770d5ffa5f02f057110d5d6e159e6f1") ||
        !radar_swap(X4P(RADAR_HANDLER), (void *)radar_handler)) {
        return 0;
    }
    radar_installed = 1;
    return 1;
}
static void radar_restore(void) {
    if (!radar_installed) {
        return;
    }
    radar_restored = radar_swap((void *)radar_handler, X4P(RADAR_HANDLER));
    if (radar_restored) {
        radar_installed = 0;
    }
}
