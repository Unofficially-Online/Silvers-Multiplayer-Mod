/* AI wait RNG, part: the module's constants and records; it defines no variable and no function.
 * Included first by ai_wait_rng.h. */

#define AI_WAIT_DOMAIN 0x58344c4149574149ULL /* "X4LAIWAI" */
/* A busy save restores about 28,000 Waits in its load tick. A new tick clears only the last one's slots. */
#define AI_WAIT_TABLE 262144u
#define AI_WAIT_PROBES 256u
#define AI_WAIT_RING 32768u
#define AI_WAIT_NAMES 1024u
typedef struct {
    uint64_t tick, owner, stream, start;
    uint32_t count, used;
} ai_wait_slot_t;
typedef struct {
    uint64_t hash;
    char name[64];
} ai_wait_name_t;
typedef struct {
    uint64_t tick, owner, script, slot, pc, start, ordinal, key, natural, exit, due;
    uint32_t version, draws, pre;
    uint8_t thread;
} ai_wait_row_t;
