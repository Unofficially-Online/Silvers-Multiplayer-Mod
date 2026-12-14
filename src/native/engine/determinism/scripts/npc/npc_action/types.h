/* NPC action, types: the row limit, the cue-name cache size, the row (a nested action sample, the naming
 * answer and the cue's path) and a cache entry, shared by the C module, its Rust shell, md/cue_name.h and
 * the tests (determinism/scripts/npc/npc_action.h; nested_action_sample: npc/nested_action.h). */

#ifndef LOCKSTEP_NPC_ACTION_TYPES_H
#define LOCKSTEP_NPC_ACTION_TYPES_H
#include <stdint.h>

#define NPC_ACTION_LIMIT 16384u
#define NPC_NAME_LIMIT 512u
typedef struct {
    nested_action_sample state;
    unsigned named;
    char cue[256];
} npc_action_sample;
typedef struct {
    uintptr_t definition;
    char cue[256];
} npc_name_entry;
/* A row of md/cue_name.h's CUE_PATH_PINS (the Rust shell reads the list through it). */
typedef struct {
    unsigned rva, size;
    const char *sha;
} npc_cue_pin;
#endif
