/* Parallel pathing, part: X4 facts, constants and types (the C module and its Rust shell share them). */

/* ---- X4 facts ---- */

#define PPAR_WAIT_SITE 0xeae9c8u /* RunPass: ff 15 rel32, call [WaitForSingleObject] on the barrier +0x1c8 */
#define PPAR_WAIT_WORD 0xeae9c8u /* the 8-byte word holding that call (rel32 at +2) */
#define PPAR_WAIT_IAT X4_RVA_IMPORT_WAIT_FOR_SINGLE_OBJECT
/* Agent_UpdatePathing(agent, list, dt, time, cheap) */
#define PPAR_AGENT_UPDATE X4_RVA_NAVIGATION_AGENT_UPDATE
#define PPAR_MANAGER X4_RVA_PATHING_MANAGER_INSTANCE
#define PPAR_JTM X4_RVA_JOB_THREAD_MANAGER_INSTANCE
#define PPAR_CMDQ X4_RVA_EVENT_SYSTEM_COMMAND_QUEUE /* U::g_EventCommandQueue: std::list {sentinel, size} */
#define PPAR_CMDQ_LOCK X4_RVA_EVENT_SYSTEM_COMMAND_QUEUE_LOCK
#define PPAR_CMDQ_DIRTY X4_RVA_EVENT_SYSTEM_COMMAND_QUEUE_DIRTY
/* g_ComponentViewCacheReaders (UpdateBatch registers while it runs) */
#define PPAR_READERS X4_RVA_COMPONENT_VIEW_CACHE_READERS
#define PPAR_READERS_LOCK X4_RVA_COMPONENT_VIEW_CACHE_LOCK
#define PPAR_READERS_EVENT 0x3d79140u
/* manager: the pass's dt (float) and game time (double), as UpdateBatch hands them */
#define PPAR_M_DT X4_OFF_PATHING_MANAGER_PASS_DT
#define PPAR_M_TIME X4_OFF_PATHING_MANAGER_PASS_TIME
/* manager: queued batch jobs not done (RunPass counts, UpdateBatch's tail counts down) */
#define PPAR_M_JOBS X4_OFF_PATHING_MANAGER_JOBS_PENDING
#define PPAR_M_BARRIER X4_OFF_PATHING_MANAGER_BARRIER
#define PPAR_M_LOCK X4_OFF_PATHING_MANAGER_JOBS_LOCK
#define PPAR_FORMATION X4_OFF_NAVIGATION_AGENT_FORMATION /* Agent: its formation (NULL: none) */
/* formation: the members' Agent vector {begin, end}; the leader first */
#define PPAR_F_MEMBERS X4_OFF_FORMATION_MEMBERS
#define PPAR_OBJECT X4_OFF_NAVIGATION_AGENT_COMPONENT /* Agent: its object */
#define PPAR_KIND1_KEPT 0x64u /* UpdateBatch: a kind 1 batch's first 101 agents (index <= 0x64) stay full */

/* ---- Constants and types ---- */

#define PPAR_MAX_BATCHES 64u
#define PPAR_MAX_TASKS 131072u
#define PPAR_MAP 262144u /* agent -> task, open addressing (power of two, twice the tasks) */
#define PPAR_MAX_HELPERS 31u
#define PPAR_TOKENS 8u
#define PPAR_PAYLOAD 0xa0u /* QueueJob copies this much of the payload */
#define PPAR_PAGE_SIZE 0x1000u /* the wait's pointer slot */
#define PPAR_STOP_REASON 242u
#define PPAR_KEY_CHUNK 512u /* tasks per claimed piece of the key stage */
/* The key stage's prefetch distance, in tasks. */
#define PPAR_LOOK 8u
#define PPAR_KEYED_MAX 16u
#define PPAR_ALTS 4u
enum {
    PPAR_ORDER_SIZE,
    PPAR_ORDER_FORWARD,
    PPAR_ORDER_REVERSE
};
enum {
    PPAR_PHASE_KEYS = 1,
    PPAR_PHASE_GROUPS = 2,
    PPAR_PHASE_TAIL = 3
};
typedef void (*ppar_agent_fn)(void *agent, void *list, float dt, double time, unsigned char cheap);
typedef void (*ppar_update_fn)(void *manager, void *list, void *batch, unsigned char kind);
typedef struct ppar_node {
    struct ppar_node *next, *prev;
    unsigned char value[0x30];
} ppar_node; /* a 0x40-byte list node */
typedef struct {
    ppar_node *head;
    uint64_t size;
} ppar_list;
typedef struct {
    /* start: its walk's first node; cursor_after: the cursor UpdateBatch leaves (NULL: unchanged). */
    unsigned char *batch, *start, *cursor_after;
    uint64_t members, hash, chain;
    uint32_t first, count, unmapped_first;
    unsigned ordinal;
    /* determinism/navigation/path_pass.h: a batch of flight model kind 3 (the vector +0x198). */
    unsigned char third;
} ppar_job;
typedef struct {
    unsigned char *agent, *node;
    ppar_list list;
    uint32_t next;
    uint16_t batch;
    unsigned char cheap, mapped;
} ppar_task;
typedef struct {
    uint32_t first, last, count, pad;
} ppar_group;
typedef struct {
    unsigned char *agent;
    uint32_t task, epoch;
} ppar_slot;
typedef struct {
    volatile LONG next, done, refs;
    volatile LONG total;
    volatile LONG64 pass;
    volatile LONG phase, key_next, key_done, key_chunks, key_fault, own, tail_next, tail_done, tail_chunks;
} __attribute__((aligned(64))) ppar_token;
typedef struct {
    uint64_t id;
    uint32_t task;
} ppar_rank;
