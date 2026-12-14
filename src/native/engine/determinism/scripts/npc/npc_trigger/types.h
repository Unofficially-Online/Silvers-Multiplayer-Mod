/* NPC trigger, types: the row limits, the status codes, X4's interpreter run as the observer sees
 * it, the cause and execution rows, the action context and the cause key, shared by the C module,
 * its Rust shell, nested_action and the tests (determinism/scripts/npc/npc_trigger.h;
 * interrupt_sample: scripts/interrupt.h). */

#ifndef LOCKSTEP_NPC_TRIGGER_TYPES_H
#define LOCKSTEP_NPC_TRIGGER_TYPES_H
#include <stdint.h>

#define NPC_TRIGGER_LIMIT 4096u
#define NPC_CAUSE_LIMIT 8192u
#define NPC_CAUSE_KEYS 512u
enum {
    NPC_TRIGGER_CANDIDATE = 1,
    NPC_TRIGGER_AMBIENT = 2,
    NPC_TRIGGER_PARAMETER = 3,
    NPC_TRIGGER_FOREIGN = 4,
    NPC_TRIGGER_UNREADABLE = 5,
    NPC_TRIGGER_AMBIGUOUS = 6,
    NPC_TRIGGER_ACTOR = 7,
    NPC_TRIGGER_OVERFLOW = 8
};
typedef void (*npc_trigger_fn)(void *);
typedef struct {
    uint64_t tick, irq, actor, key, occurrence, script, pc, begin, end;
    unsigned event, mode, status;
} npc_cause_sample;
typedef struct {
    uint64_t tick, ordinal, parent, key, cause, irq, step, actor, visit, child, program, pc, caller;
    uint64_t parent_key, action_program, action_pc, action_type, action, before, after, action_visits;
    unsigned depth, status, legacy;
    char cue[256];
    void *native_exec;
    interrupt_sample *native_irq;
} npc_trigger_sample;
typedef struct npc_trigger_action_context {
    struct npc_trigger_action_context *previous;
    npc_trigger_sample *owner;
    uint64_t visit, children, program, pc, type, action;
    unsigned valid;
} npc_trigger_action_context;
typedef struct {
    npc_cause_sample cause;
    char script[96];
    uint64_t calls;
} npc_cause_key;
#endif
