/* Path determinism, types: X4's facts the walk uses (the Linux gate defines its own), the budget words, the
 * tables' size, the switches' bits, the callback types, the item and member records and their classes, shared
 * by the C module and its Rust shell (determinism/navigation/path_determinism.h). */

#ifndef LOCKSTEP_PATH_DETERMINISM_TYPES_H
#define LOCKSTEP_PATH_DETERMINISM_TYPES_H
#include <stdint.h>

/* ---- X4 facts (the Linux gate defines its own) ---- */

/* The Linux gate (linux/gate_path.h) defines these for its executable and its own
 * frame and pins; the walk, the order, the stamping and the budget are shared. */
#ifndef PATH_DET_MANAGER
#define PATH_DET_MANAGER X4_RVA_PATHING_MANAGER_INSTANCE
#define PATH_DET_REFRESH 0xea2a20u
#define PATH_DET_SYNC X4_RVA_TIMER_SYNC_THREAD_GAME_TIME
#define PATH_DET_NAV_VTABLE X4_RVA_NAVIGATION_CONTROLLER_VTABLE
/* U::PlayerController: slot copies read as it (pslot_canonical_vtable) */
#define PATH_DET_PLAYER_VTABLE X4_RVA_PLAYER_CONTROLLER_VTABLE
/* The refresh's own reads (RefreshFromPathingState 0xea2a20), prefetched ahead of the stamping walk: the pathing state
 * buffers (+0x30, 0x1a0 bytes a bank; the waypoint fields at +0x150) and the transition entries (+0x50, 16 bytes a bank). */
#define PATH_DET_NAV_STATE X4_OFF_NAVIGATION_CONTROLLER_STATE_SLOTS
#define PATH_DET_NAV_TRANSITIONS X4_OFF_NAVIGATION_CONTROLLER_TRANSITIONS
#define PATH_DET_STATE_STRIDE X4_PATHING_STATE_BANK_SIZE
#define PATH_DET_STATE_EVENT X4_OFF_PATHING_STATE_APPROACHING_WAYPOINT_TIME
#define PATH_DET_READ_BANK X4_RVA_PATHING_MANAGER_STATE_BUFFER_INDEX_READ
#define PATH_DET_BUDGET X4_OFF_PATHING_MANAGER_PASS_BUDGET
#define PATH_DET_BATCH_BEGIN X4_OFF_PATHING_MANAGER_BATCHES
#define PATH_DET_BATCH_END X4_OFF_PATHING_MANAGER_BATCHES_END
#define PATH_DET_AGENT_OWNER X4_OFF_NAVIGATION_AGENT_COMPONENT
#define PATH_DET_AGENT_SLOTS X4_OFF_NAVIGATION_AGENT_STATE_BANKS
#define PATH_DET_NAV_OWNER X4_OFF_NAVIGATION_CONTROLLER_OWNER
#define PATH_DET_NAV_SLOTS X4_OFF_NAVIGATION_CONTROLLER_STATE_SLOTS
#define PATH_DET_NAV_AGENT X4_OFF_NAVIGATION_CONTROLLER_AGENT
#define PATH_DET_TLS_TIME X4_OFF_THREAD_STATE_GAME_TIME
#define PATH_DET_TLS_PREVIOUS X4_OFF_THREAD_STATE_PREVIOUS_TIME
#endif
#define PATH_DET_BUDGET_NATIVE 0x3f50624dd2f1a9fcULL /* 0.001 s */
#define PATH_DET_BUDGET_LIFTED 0x41cdcd6500000000ULL /* 1e9 s */
#define PATH_DET_CAPACITY 131072u
enum {
    PATH_DET_REFRESH_BIT = 1,
    PATH_DET_BUDGET_BIT = 2
};

#ifndef PATH_DET_OWN_PLATFORM
#define PATH_DET_HASH_V 2
#endif
typedef void (*path_det_refresh_fn)(void *);
typedef void (*path_det_sync_fn)(void);
typedef struct {
    uint64_t id;
    unsigned char *controller;
    uint32_t klass;
} path_det_item;
enum {
    PATH_DET_SAVED = 0,
    PATH_DET_CREATED = 1,
    PATH_DET_LOCAL = 2
}; /* item classes */
/* Per-member memory of the previous walk, in traversal order. It serves as
 * the saved-ID cache and as proof that the sorted item list is unchanged.
 * A cached saved ID is reused only for the same Agent, Object and runtime ID
 * and the same identity table generation: recorded mappings never change and
 * a miss can only become a hit when the table grows, which bumps the
 * generation. Entries are rewritten on every walk; nothing is trusted blindly.
 * saved/klass hold the portable key and its WORLD_KEY_* class; the generation
 * also changes with the created table (world_identity_generation). */
typedef struct {
    unsigned char *node, *agent, *object, *controller;
    uint64_t runtime, saved;
    uint16_t admitted, klass;
    uint32_t gen;
    uint8_t sealed_miss;
} path_det_member;   /* sealed_miss: the saved table had no key for runtime, asked after its seal */

#endif
