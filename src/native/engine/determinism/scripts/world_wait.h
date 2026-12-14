/* World wait: the hook on X4's restore of a saved AI Wait.
 * While a save loads, X4 re-evaluates every saved Wait's random duration; the hook is where that is keyed.
 * The AI wait RNG (ai_wait_rng.h, on in every session) installs the hook and keys each call.
 * Limits: armed before the load; X4's original call runs exactly once on every path.
 * History: docs/native/history/world_wait.md */

#ifndef X4MP_RUST_WORLD_WAIT /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   world_wait_restore_call(self, exec, value)   called by X4 through the thunk at every WaitAction Reattach
 *   world_wait_restore()                    core/gate.c at the stop, before ai_wait_restore (shared entry)
 *   world_wait_prepare_thunk(page)          x4/thunk_emit.h, while the thunk page is unpublished
 * Shared with ai_wait_rng.h: world_wait_guard_read, world_wait_swap, world_wait_thunk_matches, world_wait_pins
 * and the installation state (c_shared.h). */

/* ---- Records ---- */

#include "determinism/scripts/world_wait/types.h"

/* ---- State ---- */

#include "determinism/scripts/world_wait/c_shared.h"

/* ---- Reading a Wait ---- */

/* Shallow canonical owner lookup (the first part of the full read); no script/Agent getters. */
static int world_wait_owner(void *self, void *exec, void *value, world_wait_guard *g) {
    memset(g, 0, sizeof(*g));
    g->self = (uintptr_t)self;
    g->exec = (uintptr_t)exec;
    g->value = (uintptr_t)value;
    uintptr_t payload = 0;
    if (!self || !exec || g->exec > UINTPTR_MAX - 0x40 ||
        g->value != g->exec + X4_OFF_EXEC_STATE_CONTEXT_VALUE || !read_local(value, &g->tag, 4) ||
        g->tag != X4_AI_SCRIPT_CONTEXT_REF_TYPE_AI_SCRIPT_CONTEXT ||
        !read_local((unsigned char *)value + X4_OFF_VALUE_SCRIPT_VALUE_PAYLOAD, &payload, 8) ||
        payload < X4_OFF_AI_SCRIPT_CONTEXT_SCRIPT_REF_BASE) {
        return 0;
    }
    g->context = payload - X4_OFF_AI_SCRIPT_CONTEXT_SCRIPT_REF_BASE;
    if (!read_local((void *)g->context, &g->context_vtable, 8) ||
        g->context_vtable != (uintptr_t)(X4P(X4_RVA_AI_SCRIPT_CONTEXT_VTABLE)) ||
        !read_local((void *)(g->context + X4_OFF_AI_SCRIPT_CONTEXT_ID), &g->lifetime, 8) || !g->lifetime ||
        !read_local((void *)(g->context + X4_OFF_AI_SCRIPT_CONTEXT_ENTITY), &g->entity, 8) || !g->entity ||
        !read_local((void *)(g->entity + X4_OFF_COMPONENT_RUNTIME_ID), &g->runtime, 8) || !g->runtime) {
        return 0;
    }
    g->saved = world_identity_lookup(g->runtime);
    return 1;
}
static int world_wait_guard_read(void *self, void *exec, void *value, world_wait_guard *g) {
    if (!world_wait_owner(self, exec, value, g)) {
        return 0;
    }
    if (!read_local(self, &g->vtable, 8) ||
        !x4_wait_action_read_since_version_at((unsigned char *)self, &g->since, 4) ||
        !read_local((unsigned char *)self + 0x30, &g->listeners, 8) ||
        !x4_wait_action_read_timeout_at((unsigned char *)self, g->timeout, 16) ||
        !x4_wait_action_read_duration_expression_at((unsigned char *)self, g->expression,
                                                    sizeof(g->expression)) ||
        !read_local((void *)(g->context + X4_OFF_AI_SCRIPT_CONTEXT_SCRIPT), &g->script, 8) || !g->script ||
        !read_local((void *)(g->script + X4_OFF_AI_SCRIPT_SAVED_VERSION), &g->version, 4) ||
        !ai_script((void *)g->context, g->name) ||
        !x4_exec_state_read_program_at((unsigned char *)exec, &g->program, 8) || !g->program ||
        !read_local((void *)g->program, &g->begin, 8) || !read_local((void *)(g->program + 8), &g->end, 8) ||
        !x4_exec_state_read_program_counter_at((unsigned char *)exec, &g->pc, 8) ||
        !x4_exec_state_read_blocking_action_index_at((unsigned char *)exec, &g->slot, 8) ||
        !x4_exec_state_read_ai_exec_state_action_start_time_at((unsigned char *)exec, &g->time, 8) ||
        !read_local((unsigned char *)exec + 0x30, &g->blocking, 1)) {
        return 0;
    }
    if (!g->begin || g->end < g->begin || (g->end - g->begin) % 8 || g->end - g->begin > 65536 * 8 ||
        g->slot >= (g->end - g->begin) / 8) {
        return 0;
    }
    uintptr_t node = 0;
    return read_local((void *)(g->begin + g->slot * 8), &node, 8) && node == g->self;
}

/* ---- The AI wait RNG (it needs the above) ---- */
#else
#include "determinism/scripts/world_wait/rust.h"
#endif
#include "determinism/scripts/text_hash.h"
#include "determinism/scripts/ai_wait_rng.h"

#ifndef X4MP_RUST_WORLD_WAIT /* an own part between other modules: C only */
#include "determinism/scripts/world_wait/entry.h"
#endif
/* Full contiguous image pins, including the descriptor+58 saved-version store and exact importer call. */
/* This never invokes the pinned engine functions. The list stays C's in both builds (the tests read it). */
#include "determinism/scripts/world_wait_pins.h"
#ifndef X4MP_RUST_WORLD_WAIT

#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/world_wait/rust_check.h"
#endif
#endif
