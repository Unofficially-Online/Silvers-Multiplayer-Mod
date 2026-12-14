/* Pilot foot agent, part: the module's types and constants (no variable, no function). */

/* ---- X4 code and layout ---- */

#define PFAGENT_INDEX 0x420u /* Entity: its crowd agent's index (int32, -1 none) */
#define PFAGENT_ID 0x8u /* Component: its runtime ID */
#define PFAGENT_SIZE 0x270u /* dtCrowdAgent */
#define PFAGENT_OWNER 0x200u /* agent: its params' user data, the entity's ID */
#define PFAGENT_HELPER_CROWD 0x10u
#define PFAGENT_CACHE 0x6cf21f8u /* AI::NavMeshCache * */
#define PFAGENT_CACHE_LOCK 0xa0u
/* helpers by object ID: head; root at head +8; node +8/+0x10 children, +0x20 key, +0x28 helper */
#define PFAGENT_CACHE_MAP 0xd0u
#define PFAGENT_WALKABLE 0x75b5f0u
#define PFAGENT_WALKABLE_SIZE 0x184u
#define PFAGENT_WALKABLE_SHA "c5003016ebb044f24bc33276d42569ca67c792248f9a8e11f415cb2611061658"
#define PFAGENT_HELPER 0x75b300u
#define PFAGENT_HELPER_SIZE 0xc5u
#define PFAGENT_HELPER_SHA "f287a6f384bf28749d940b4061fdd6b2631b32ed2bc6cabb24ccfd1b94f253cf"
#define PFAGENT_REMOVE 0x10869d0u
#define PFAGENT_REMOVE_SIZE 0xd1u
#define PFAGENT_REMOVE_SHA "6a68eb9a6b9a4e11d9a8711806651d273bce7647b11564036790b3680e252205"
/* Player::Move: the index test, the walkable, the helper, the write, vfunc 938 */
#define PFAGENT_MOVE_PART 0x71325du
#define PFAGENT_MOVE_PART_SIZE 0xf9u
#define PFAGENT_MOVE_PART_SHA "9d670ce6b5b8a9d16bb4bc96048929d00bf9aea26177f7e0d4c6993d15322047"
/* Our limits on reading X4's data: the cache map's depth, and a crowd's agent count. */
#define PFAGENT_DEPTH 64u
#define PFAGENT_AGENTS_MAX 4096
typedef void **(*pfagent_walkable_fn)(void *entity, void **out, unsigned char walkable);
typedef void *(*pfagent_helper_fn)(void *object);
typedef void **(*pfagent_remove_fn)(void *helper, void **out, int index);
/* Where a slot's agent was last its own (pfagent_where). */
typedef struct {
    uint64_t walk;
    int32_t index;
    int known;
} pfagent_place;
