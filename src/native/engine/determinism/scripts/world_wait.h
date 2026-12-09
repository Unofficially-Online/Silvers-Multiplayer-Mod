/* World wait: the hook on X4's restore of a saved AI Wait.
 * While a save loads, X4 re-evaluates every saved Wait's random duration; the hook is where that is keyed.
 * The AI wait RNG (ai_wait_rng.h, on in every session) installs the hook and keys each call.
 * Limits: armed before the load; X4's original call runs exactly once on every path.
 * History: docs/native/history/world_wait.md */

/* Entry points.
 *   world_wait_restore_call(self, exec, value)   called by X4 through the thunk at every WaitAction Reattach
 *   world_wait_restore()                    core/gate.c at the stop, before ai_wait_restore (shared entry)
 *   world_wait_prepare_thunk(page)          x4/thunk_emit.h, while the thunk page is unpublished
 * Shared with ai_wait_rng.h: world_wait_guard_read, world_wait_swap, world_wait_thunk_matches, world_wait_pins
 * and the installation state below. */

/* ---- Records ---- */

#define WORLD_WAIT_ENTRY X4_RVA_WAIT_ACTION_REATTACH /* WaitAction's Reattach: the restore of a saved Wait */
#define WORLD_WAIT_CALLER X4_AI_DIRECTOR_IMPORT_REATTACH_RETURN /* the importer's call of it */
#define WORLD_WAIT_VTABLE X4_RVA_WAIT_ACTION_VTABLE /* WaitAction's vtable */
typedef unsigned char (*world_wait_fn)(void *, void *, void *);
typedef struct {
    uintptr_t self, exec, value, context, context_vtable, entity, script, program, begin, end, vtable;
    uint64_t lifetime, runtime, saved, pc, slot, time;
    unsigned version, since, tag;
    unsigned char blocking;
    uintptr_t listeners;
    unsigned char timeout[16], expression[X4_WAIT_ACTION_DURATION_EXPRESSION_SIZE];
    char name[96];
} world_wait_guard;

/* ---- State ---- */

static unsigned world_wait_installed;
static int world_wait_restoring;
static SRWLOCK world_wait_lock = SRWLOCK_INIT;
static uint64_t world_wait_original, world_wait_patched;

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

#include "determinism/scripts/text_hash.h"
#include "determinism/scripts/ai_wait_rng.h"

/* ---- The hooked call ---- */

static unsigned char world_wait_restore_call(void *self, void *exec, void *value) {
    return ai_wait_call((world_wait_fn)(thunk + 2752), self, exec, value,
                        (uintptr_t)__builtin_return_address(0));
}

/* ---- Entry patch and thunk ---- */

static int world_wait_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(WORLD_WAIT_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(WORLD_WAIT_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(WORLD_WAIT_ENTRY), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(WORLD_WAIT_ENTRY), 8);
    return actual == expected;
}
static void world_wait_restore(void) {
    AcquireSRWLockExclusive(&world_wait_lock);
    world_wait_restoring = 1;
    if (world_wait_installed && world_wait_swap(world_wait_patched, world_wait_original)) {
        world_wait_installed = 0;
    }
    ReleaseSRWLockExclusive(&world_wait_lock);
}
static void world_wait_build_thunk(unsigned char stub[64], unsigned char *entry, void *target) {
    memset(stub, 0, 64);
    memcpy(stub, "\x48\x89\x5c\x24\x08", 5);
    stub[5] = 0xff;
    stub[6] = 0x25;
    void *next = entry + 5;
    memcpy(stub + 11, &next, 8);
    stub[32] = 0xff;
    stub[33] = 0x25;
    memcpy(stub + 38, &target, 8);
}
/* make_thunk owns an unpublished writable page here: no X4 entry jumps to it yet. An unarmed hook does not
 * depend on its pins. */
static void world_wait_prepare_thunk(unsigned char *page) {
    world_wait_build_thunk(page + 2752, X4P(WORLD_WAIT_ENTRY), (void *)world_wait_restore_call);
}
static int world_wait_thunk_matches(void) {
    unsigned char expected[64], actual[64];
    MEMORY_BASIC_INFORMATION info;
    world_wait_build_thunk(expected, X4P(WORLD_WAIT_ENTRY), (void *)world_wait_restore_call);
    if (!thunk || !VirtualQuery(thunk + 2752, &info, sizeof(info)) || info.State != MEM_COMMIT ||
        info.Protect != PAGE_EXECUTE_READ || (uintptr_t)info.BaseAddress > (uintptr_t)(thunk + 2752) ||
        (uintptr_t)(thunk + 2816) - (uintptr_t)info.BaseAddress > info.RegionSize) {
        return 0;
    }
    return read_local(thunk + 2752, actual, sizeof(actual)) && !memcmp(expected, actual, sizeof(actual));
}
/* Full contiguous image pins, including the descriptor+58 saved-version store
 * and exact importer call. This never invokes the pinned engine functions. */
#include "determinism/scripts/world_wait_pins.h"
