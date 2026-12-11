/* NPC RNG, types: the patched entry, the experiment's limits, X4's interpreter function and the experiment's
 * row and key, shared by the C module, its Rust shell and the tests (determinism/scripts/npc/npc_rng.h). */

#ifndef LOCKSTEP_NPC_RNG_TYPES_H
#define LOCKSTEP_NPC_RNG_TYPES_H
#include <stdint.h>

#define NPC_EXEC_ENTRY X4_RVA_EXEC_STATE_RUN
#define NPC_EXEC_LIMIT 4096u
#define NPC_EXEC_KEYS 512u
typedef void (*npc_exec_fn)(void *);
typedef struct {
    uint64_t tick, ordinal, parent, key, call, program, pc, before, scoped, after, restored;
    unsigned depth;
    char cue[256];
} npc_exec_sample;
typedef struct {
    uint64_t key, program, pc, tick, calls;
    char cue[256];
} npc_exec_key;
#endif
