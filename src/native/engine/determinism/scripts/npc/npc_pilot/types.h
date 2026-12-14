/* NPC pilot, types: the saved pilot, the row and depth limits, the context token, the row and
 * the scope record, shared by the C module, its Rust shell, interrupt, npc_rng and the tests
 * (determinism/scripts/npc/npc_pilot.h; interrupt_origin: scripts/interrupt_origin/types.h). */

#ifndef LOCKSTEP_NPC_PILOT_TYPES_H
#define LOCKSTEP_NPC_PILOT_TYPES_H
#include <stdint.h>

#define NPC_PILOT_SAVED 0x976abULL
#define NPC_PILOT_LIMIT 4096u
#define NPC_PILOT_CONTEXTS 1024u
#define NPC_PILOT_DEPTH 64u
typedef struct {
    uintptr_t context;
    uint64_t id, token;
} npc_pilot_context;
typedef struct {
    uint64_t tick, end_tick, ordinal, nest, enter, exit, context, pc_before, pc_after, rng_before, rng_after,
            begin, end;
    uint64_t parent_saved, parent_pc, parent_caller;
    interrupt_origin irq_origin;
    unsigned kind, depth, mode, event, types[2], flags_before, flags_after, errors, after_status, returned;
    unsigned parent_kind, parent_status, parent_self, parent_caller_source;
    char script[288], script_after[288], parent_name[256];
} npc_pilot_sample;
typedef struct npc_pilot_scope {
    struct npc_pilot_scope *previous;
    npc_pilot_sample *sample;
    uintptr_t context, exec, value, entity;
    uint64_t id, entity_id;
} npc_pilot_scope;
#endif
