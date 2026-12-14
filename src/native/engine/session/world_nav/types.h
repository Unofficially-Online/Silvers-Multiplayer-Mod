/* World nav, types: the snapshot, its links, the census's preimage sizes and the pending-reference states,
 * shared by the C module and its Rust shell (session/world_nav.h). Only stdint types: includable alone. */

#ifndef LOCKSTEP_WORLD_NAV_TYPES_H
#define LOCKSTEP_WORLD_NAV_TYPES_H
#include <stdint.h>
#include <stddef.h>

/* ---- Snapshot ---- */

#define WORLD_NAV_BANK_BYTES 0x1a0u
#define WORLD_NAV_RAW_BYTES 99u
#define WORLD_NAV_TIMING_BYTES 79u
#define WORLD_NAV_MOTION_BYTES 190u
enum {
    WORLD_NAV_NULL,
    WORLD_NAV_SAVED,
    WORLD_NAV_UNKNOWN
};
typedef int (*world_nav_reader)(const void *, void *, size_t);
typedef uint64_t (*world_nav_resolver)(uint64_t);
typedef struct {
    uintptr_t object, object_vtable, controller, vtable, owner, slots, params, agent, commands, pending,
            agent_owner;
    uint64_t runtime;
    uint32_t attention, read, write;
} world_nav_links;
typedef struct {
    world_nav_links links;
    unsigned char nav[21], banks[2][WORLD_NAV_BANK_BYTES];
    uint64_t pending[2][2], saved[2], bank_saved[2][2];
    unsigned char states[2];
} world_nav_snapshot;

#endif
