/* Nested action: the hook on every script action X4 dispatches, and its rows inside fixture interrupts.
 * ExecState_Run calls each action node through one call site, which now passes here: to the NPC action trace,
 * then the original. Under a fixture actor's interrupt instruction each action gets a row (program shape,
 * position, type, chance, flags, RNG words). It only observes: the action runs exactly once.
 * Installed with native_gate_interrupt_diag; rows drained with native_gate_nested_actions (both on in every
 * session: the keyed script RNG needs the hook).
 * Limits: UI thread only; NESTED_ACTION_LIMIT rows between drains.
 * History: docs/native/history/nested_action.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/npc/lua/nested_action_lua.h.
 *   nested_action_run(node, exec, frame)   called by X4: ExecState_Run's action call (thunk slot 1024)
 *   nested_action_install(), _restore()    determinism/scripts/interrupt.h, with the interrupt hooks
 *   nested_action_read(), nested_program_hash()   npc_action, npc_rng, npc_trigger, npc_provenance
 *   world_action_callback                  diagnostics/world_trace/world_action.h: wraps the chain when armed
 *   lua_nested_action, _clear              the NESTED_ACTION rows */

/* Parts, in include order (each needs only the ones above it):
 *   npc/npc_action.h       names an action's cue; NPC use-case rows; the cue-name layout pins
 *   npc/npc_provenance.h   what started a named MD execution; frames per ExecState
 *   npc/npc_pilot.h        one saved pilot's script runs
 *   npc/npc_trigger.h      which fixture interrupt caused an execution
 *   md/script_rng.h        every script and cue on its own keyed stream
 *   npc/npc_rng.h          the interpreter entry hook
 *   npc/npc_speak.h        speech line starts; the speaker table
 *   npc/npc_enqueue.h      speech requests bound to their lines
 *   npc/npc_finish.h       speech line ends
 *   npc/npc_ready.h        the audio's length store
 *   npc/npc_deadline.h     speech lines end on the game clock */

/* ---- Samples ---- */

#define NESTED_ACTION_WORD 0xb58ca0u
#define NESTED_ACTION_LIMIT 16384u
typedef void (*nested_action_fn)(void *, void *, void *);
typedef struct {
    uint64_t tick, ordinal, interrupt, step, parent, program, pc, next, type, action, before, after;
    unsigned actor, depth, owner, chance, flags_before, flags_after;
} nested_action_sample;
static nested_action_sample nested_actions[NESTED_ACTION_LIMIT], *nested_current;
static unsigned nested_action_count;
static uint64_t nested_action_calls;
static int nested_action_installed, nested_action_restored;
static unsigned __int128 nested_action_original, nested_action_patched;

/* ---- Reading an action ---- */

/* The program's shape: a hash of its node types' image offsets, never an address. */
static int nested_program_hash(void *exec, uint64_t *hash_out) {
    uintptr_t program, bounds[2];
    if (!x4_exec_state_read_program_at((unsigned char *)exec, &program, 8) ||
        !read_local((void *)program, bounds, 16) || !bounds[0] || bounds[1] < bounds[0] ||
        ((bounds[1] - bounds[0]) & 7) || (bounds[1] - bounds[0]) / 8 > 1048576) {
        return 0;
    }
    uint64_t hash = 14695981039346656037ULL;
    for (uintptr_t p = bounds[0]; p < bounds[1]; p += 8) {
        uintptr_t n, t;
        if (!read_local((void *)p, &n, 8) || !read_local((void *)n, &t, 8) || t < (uintptr_t)image ||
            t >= (uintptr_t)(X4P(X4_RVA_IMAGE_END))) {
            return 0;
        }
        hash = (hash ^ (X4R(t))) * 1099511628211ULL;
    }
    *hash_out = hash;
    return 1;
}

static int nested_action_read(void *node, void *exec, nested_action_sample *s) {
    uintptr_t type, action, program, bounds[2];
    uint16_t flags;
    if (!read_local(node, &type, 8) || type < (uintptr_t)image || type > (uintptr_t)(X4P(0x6fa9000) - 32) ||
        !read_local((void *)(type + 0x18), &action, 8) || action < (uintptr_t)image ||
        action >= (uintptr_t)(X4P(0x6fa9000)) ||
        !x4_script_node_read_chance_at((unsigned char *)node, &s->chance, 4) ||
        !x4_exec_state_read_program_counter_at((unsigned char *)exec, &s->pc, 8) || !s->pc ||
        !x4_exec_state_read_flags_at((unsigned char *)exec, &flags, 2) ||
        !x4_exec_state_read_context_type_at((unsigned char *)exec, &s->owner, 4) ||
        !x4_exec_state_read_program_at((unsigned char *)exec, &program, 8) ||
        !read_local((void *)program, bounds, 16) || !bounds[0] || bounds[1] < bounds[0] ||
        ((bounds[1] - bounds[0]) & 7) || (bounds[1] - bounds[0]) / 8 > 1048576 ||
        s->pc > (bounds[1] - bounds[0]) / 8) {
        return 0;
    }
    uintptr_t current;
    if (!read_local((void *)(bounds[0] + (s->pc - 1) * 8), &current, 8) || current != (uintptr_t)node) {
        return 0;
    }
    --s->pc;
    s->flags_before = flags;
    s->type = X4R(type);
    s->action = X4R(action);
    /* X4 does not change a program while it runs it. */
    return nested_program_hash(exec, &s->program);
}

/* ---- Observer ---- */

static void nested_action_observe(nested_action_fn original, void *node, void *exec, void *frame,
                                  uint64_t *rng) {
    if (GetCurrentThreadId() != ui_thread || !interrupt_current || !interrupt_step_active) {
        original(node, exec, frame);
        return;
    }
    if (nested_action_count == NESTED_ACTION_LIMIT) {
        ++nested_action_dropped;
        original(node, exec, frame);
        return;
    }
    if (!rng) {
        interrupt_fault(IFAULT_ACTION_RNG, interrupt_current->actor, 0, 0, interrupt_current->script);
        original(node, exec, frame);
        return;
    }
    nested_action_sample *s = &nested_actions[nested_action_count++];
    memset(s, 0, sizeof(*s));
    s->tick = stats.issued;
    s->ordinal = ++nested_action_calls;
    s->interrupt = interrupt_current->ordinal;
    s->step = interrupt_step_active->ordinal;
    s->actor = interrupt_current->actor;
    s->parent = nested_current ? nested_current->ordinal : 0;
    s->depth = nested_current ? nested_current->depth + 1 : 1;
    const char *script = interrupt_current->script;
    if (s->depth > 64) {
        interrupt_fault(IFAULT_ACTION_DEPTH, s->actor, 0, s->depth, script);
    } else if (frame != (unsigned char *)exec + X4_OFF_EXEC_STATE_CONTEXT_VALUE) {
        interrupt_fault(IFAULT_ACTION_FRAME, s->actor, 0, s->depth, script);
    } else if (!nested_action_read(node, exec, s)) {
        interrupt_fault(IFAULT_ACTION_READ, s->actor, s->pc, s->depth, script);
    }
    s->before = *rng;
    nested_action_sample *previous = nested_current;
    nested_current = s;
    __try {
        original(node, exec, frame);
        nested_current = previous;
        s->after = *rng;
        uint16_t flags;
        if (!x4_exec_state_read_program_counter_at((unsigned char *)exec, &s->next, 8) ||
            !x4_exec_state_read_flags_at((unsigned char *)exec, &flags, 2)) {
            interrupt_fault(IFAULT_ACTION_AFTER, s->actor, s->pc, s->depth,
                            interrupt_current ? interrupt_current->script : NULL);
        } else {
            s->flags_after = flags;
        }
    } __finally {
        nested_current = previous;
        if (AbnormalTermination()) {
            interrupt_fault(IFAULT_ACTION_UNWIND, s->actor, s->pc, s->depth,
                            interrupt_current ? interrupt_current->script : NULL);
        }
    }
}

/* ---- Parts ---- */

#include "determinism/scripts/npc/npc_action.h"
#include "determinism/scripts/npc/npc_provenance.h"
#include "determinism/scripts/npc/npc_pilot.h"
#include "determinism/scripts/npc/npc_trigger.h"
#include "determinism/scripts/md/script_rng.h"
#include "determinism/scripts/npc/npc_rng.h"
#include "determinism/scripts/npc/npc_speak.h"
#include "determinism/scripts/npc/npc_enqueue.h"
#include "determinism/scripts/npc/npc_finish.h"
#include "determinism/scripts/npc/npc_ready.h"
#include "determinism/scripts/npc/npc_deadline.h"

/* ---- Dispatch chain ---- */

/* An optional observer, published once by its own switch; it calls the chain below exactly once. */
typedef void (*world_action_callback_fn)(nested_action_fn, void *, void *, void *);
static PVOID volatile world_action_callback;
static void nested_action_chain(void *node, void *exec, void *frame) {
    nested_action_fn original = *(nested_action_fn *)(*(unsigned char **)node + 0x18);
    if (stats.active && boot_phase == 3 && GetCurrentThreadId() == ui_thread &&
        (boot_options & 281474976710656ULL)) {
        npc_trigger_action_context context;
        npc_trigger_action_begin(&context, node, exec);
        npc_action_observe(original, node, exec, frame, interrupt_rng());
        npc_trigger_action_end(&context);
    } else {
        npc_action_observe(original, node, exec, frame, interrupt_rng());
    }
}
static void nested_action_run(void *node, void *exec, void *frame) {
    boot_rng_anchor_apply(BOOT_ANCHOR_ACTION);
    world_action_callback_fn observer =
            (world_action_callback_fn)InterlockedCompareExchangePointer(&world_action_callback, NULL, NULL);
    if (observer) {
        observer(nested_action_chain, node, exec, frame);
    } else {
        nested_action_chain(node, exec, frame);
    }
}

/* ---- Patch ---- */

static int nested_action_swap(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(NESTED_ACTION_WORD), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(NESTED_ACTION_WORD)), expected, value);
    VirtualProtect(X4P(NESTED_ACTION_WORD), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(NESTED_ACTION_WORD), 16);
    return actual == expected;
}
static int nested_action_restore(void) {
    if (!nested_action_installed) {
        return 1;
    }
    nested_action_restored = nested_action_swap(nested_action_patched, nested_action_original);
    if (nested_action_restored) {
        nested_action_installed = 0;
    }
    return nested_action_restored;
}
static int nested_action_install(void) {
    if (!IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE128) || !npc_layout_pinned() ||
        !hash_ok(X4P(X4_RVA_EXEC_STATE_RUN), 303,
                 "7509510d2582f326fb87c58a23b715d1f7499577bf681c67377347314e3aa759")) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 1024) - (intptr_t)(X4P(0xb58ca9));
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(1024)) {
        return 0;
    }
    memcpy(&nested_action_original, X4P(NESTED_ACTION_WORD), 16);
    nested_action_patched = nested_action_original;
    unsigned char *patch = (unsigned char *)&nested_action_patched;
    patch[4] = 0xe8;
    int32_t relative = (int32_t)distance;
    memcpy(patch + 5, &relative, 4);
    patch[9] = 0x90;
    if (!nested_action_swap(nested_action_original, nested_action_patched)) {
        return 0;
    }
    nested_action_installed = 1;
    return 1;
}
