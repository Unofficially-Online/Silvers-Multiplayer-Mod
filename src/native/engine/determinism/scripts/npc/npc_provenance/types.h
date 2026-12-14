/* NPC provenance, types: the row, cue and depth limits, X4's current-ExecState global, the guard of an
 * ExecState's owner, the frame per bracketed interpreter run, the cue token, the link, the decoded value
 * and the row, shared by the C module, its Rust shell, npc_rng, npc_pilot and the tests
 * (determinism/scripts/npc/npc_provenance.h). */

#ifndef LOCKSTEP_NPC_PROVENANCE_TYPES_H
#define LOCKSTEP_NPC_PROVENANCE_TYPES_H
#include <stdint.h>

#define NPC_PROVENANCE_LIMIT 4096u
#define NPC_PROVENANCE_CUES 4096u
#define NPC_PROVENANCE_CURRENT X4_RVA_SCRIPTS_CURRENT_EXEC_STATE
#define NPC_PROVENANCE_DEPTH 64u
#define NPC_PROVENANCE_PARENTS 8u

typedef struct {
    uintptr_t exec, value, context;
    uint64_t id;
    unsigned tag;
} npc_provenance_guard;
typedef struct npc_provenance_frame {
    struct npc_provenance_frame *previous;
    uintptr_t native_parent;
    uint64_t caller, caller_raw;
    npc_provenance_guard self;
    unsigned depth, readable, caller_source, scope_phase;
} npc_provenance_frame;
typedef struct {
    uintptr_t pointer;
    uint64_t id, token;
} npc_provenance_cue;
typedef struct {
    uint64_t token;
    char name[256];
} npc_provenance_link;
typedef struct {
    unsigned tag, kind;
    uint64_t value;
} npc_provenance_value;
typedef struct {
    uint64_t tick, trigger, time, owner_pc, owner_type, owner_action, owner_caller, owner_caller_raw,
            owner_saved;
    unsigned flags, event, state, pending, block, depth, owner_kind, owner_status, ancestry_count,
            owner_caller_source;
    npc_provenance_link cue, links[4], ancestry[NPC_PROVENANCE_PARENTS], owner;
    npc_provenance_value values[4];
} npc_provenance_sample;
#endif
