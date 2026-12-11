/* Nested action, types: the patched word of ExecState_Run's action call, the row limit, X4's action function
 * and the row, shared by the C module, its Rust shell, npc_action, npc_trigger, npc_provenance and the tests
 * (determinism/scripts/npc/nested_action.h). */

#ifndef LOCKSTEP_NESTED_ACTION_TYPES_H
#define LOCKSTEP_NESTED_ACTION_TYPES_H
#include <stdint.h>

#define NESTED_ACTION_WORD X4_RVA_EXEC_STATE_RUN_ACTION_CALL_SITE
#define NESTED_ACTION_LIMIT 16384u
typedef void (*nested_action_fn)(void *, void *, void *);
typedef struct {
    uint64_t tick, ordinal, interrupt, step, parent, program, pc, next, type, action, before, after;
    unsigned actor, depth, owner, chance, flags_before, flags_after;
} nested_action_sample;
#endif
