/* Pilot foot doors, part: the module's types and constants (no variable, no function). */

/* ---- X4 code we call and patch ---- */

#define PFDOOR_PRESENT 0x739e30u
#define PFDOOR_PRESENT_SIZE 0x2bfu
#define PFDOOR_PRESENT_SHA "21d4e03f3429cf82ca133a323968fc86f9d66b4a333ca6086fbe9d0c4f4d5ebf"
#define PFDOOR_PASS 0x73a0f0u
#define PFDOOR_PASS_SIZE 0x8e7u
#define PFDOOR_PASS_SHA "4093c861f4ca1ed18c97b61590687c169b79f1d3a6d37b51ac5297c03c600e75"
#define PFDOOR_ROOM 0x75b5f0u /* (positional, out room, 1): the room an entity stands in */
#define PFDOOR_ROOM_SIZE 0x184u
#define PFDOOR_ROOM_SHA "c5003016ebb044f24bc33276d42569ca67c792248f9a8e11f415cb2611061658"
#define PFDOOR_FILTER 0x558740u /* (entity, trigger + 0x20): the trigger's own condition on the entity */
#define PFDOOR_FILTER_SIZE 0xf0u
#define PFDOOR_FILTER_SHA "a33a0032429d1223183b89f2cb3ac372e98d390d3b65d11f5ea90a713e260956"
#define PFDOOR_STUB 0xf80u /* the slots' near page, after the figure's (0xf60): the entry's jump */
#define PFDOOR_TRAMPOLINE 0xfa0u /* X4's first instruction, then a jump to the rest (5 + 14 bytes) */
typedef uint64_t (*pfdoor_present_fn)(void *, void *, void *, void *);
typedef void **(*pfdoor_room_fn)(void *, void **, unsigned char);
typedef unsigned char (*pfdoor_filter_fn)(void *, void *);
/* The last trigger's answer, kept for the rest of that tick's walk of it (pfdoor_last). */
typedef struct {
    const void *component, *trigger;
    uint64_t tick;
    int present, valid;
} pfdoor_kept;

/* Private update call and the last near-page slot, after the view event stub. */
#define PFLOCK_SITE 0x7130a4u /* the refresh call (inside one 16-byte block) */
#define PFLOCK_REFRESH X4_RVA_PLAYER_REFRESH_INTERACTABLES
#define PFLOCK_STUB 0xfe0u /* the slots' near page, the last 0x20 (0xfc0 is the view events' stub) */
#define PFLOCK_MEMORY X4_OFF_PLAYER_INTERACTABLES
#define PFLOCK_ENTRY_BYTES 32u
#define PFLOCK_RECORD_BYTES 104u
#define PFLOCK_STATE 16u
#define PFLOCK_QUEUED 20u /* the entry's queue and count (X4LS_DOOR_TRACE's door_box) */
#define PFLOCK_COUNT 24u
#define PFLOCK_LOCKED 28u
#define PFLOCK_NODES 4096u /* bounds of a walk (X4's memories hold tens of rooms, a few triggers each) */
#define PFLOCK_RECORDS 65536u
#define PFLOCK_TABLE 4096u /* X4's own player's records kept for one update */
typedef void (*pflock_refresh_fn)(void *player);
