/* NPC ready (experiment): records when the audio thread stores a traced line's real sound length.
 * A stub at the store in the speech ticker calls our observer, then does the original store exactly once.
 * The NPC deadline experiment needs this proof that the length it routes on is the one the audio reported.
 * Turn on: native_gate_npc_deadline (excluded from every session).
 * Limits: UI thread only; NPC_READY_LIMIT rows between drains.
 * History: docs/native/history/npc_ready.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/npc/lua/npc_ready_lua.h.
 *   npc_ready_observe(self, actual)   called from the stub (thunk slot 1664) at the duration store
 *   npc_ready_install(), _restore()   determinism/scripts/interrupt.h, with native_gate_npc_deadline
 *   lua_npc_ready, _clear             the NPC_READY rows */

/* ---- Samples ---- */

#ifndef X4MP_RUST_NPC_SPEAK /* a part of npc_speak: C only (Rust: npc_speak/rust.h) */

static npc_ready_sample npc_ready_samples[NPC_READY_LIMIT];
static unsigned npc_ready_count;
static uint64_t npc_ready_calls, npc_ready_foreign;
static volatile LONG64 npc_ready_seen, npc_ready_foreign_thread;

/* ---- Observer ---- */

static void npc_ready_observe(void *self, double actual) {
    if (!stats.active || boot_phase != 3) {
        return;
    }
    InterlockedIncrement64(&npc_ready_seen);
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&npc_ready_foreign_thread);
        return;
    }
    uint64_t entity;
    if (!read_local((unsigned char *)self + 8, &entity, 8) || !entity) {
        InterlockedIncrement64(&interrupt_failures);
        return;
    }
    npc_speaker *speaker = npc_speaker_find(self, entity, 0);
    if (!speaker || !speaker->active_enqueue) {
        ++npc_ready_foreign;
        return;
    }
    npc_speak_state state;
    uint64_t clock, bits, saved = world_identity_lookup(entity);
    memcpy(&bits, &actual, 8);
    if (!saved || !speaker->active_valid || !speaker->active_serial || !speaker->active_start_event ||
        !isfinite(actual) || actual <= 0 || npc_ready_count == NPC_READY_LIMIT ||
        !npc_speak_read(self, &state) || state.state != X4_ENTITY_SPEAK_DATA_STATE_WAITING_FOR_AUDIO ||
        state.page != speaker->active_page || state.line != speaker->active_line ||
        state.start != speaker->active_start ||
        !read_local(X4P(X4_RVA_TIMER_BASE_UNPAUSED_REAL_TIME), &clock, 8) ||
        (speaker->ready_count &&
         (speaker->ready_serial != speaker->active_serial ||
          speaker->ready_start_event != speaker->active_start_event || speaker->ready_duration != bits))) {
        InterlockedIncrement64(&interrupt_failures);
        return;
    }
    npc_ready_sample *s = &npc_ready_samples[npc_ready_count++];
    memset(s, 0, sizeof(*s));
    s->tick = stats.issued;
    s->ordinal = ++npc_ready_calls;
    s->enqueue = speaker->active_enqueue;
    s->origin = speaker->active_origin;
    s->saved = saved;
    s->start_event = speaker->active_start_event;
    s->generation = speaker->active_serial;
    s->page = state.page;
    s->line = state.line;
    s->duration = bits;
    s->estimate = state.duration;
    s->start = state.start;
    s->clock = clock;
    s->repeat = ++speaker->ready_count;
    speaker->ready_serial = speaker->active_serial;
    speaker->ready_start_event = speaker->active_start_event;
    speaker->ready_duration = bits;
}
#endif
#include "determinism/scripts/npc/npc_speak/c_kept_ready.h" /* both builds */
