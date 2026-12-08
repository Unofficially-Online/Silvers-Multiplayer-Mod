/* Parallel pathing, part: X4 facts, constants, types, shared and own state. */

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
static const char *const ppar_order_names[3] = {"size", "forward", "reverse"};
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

/* ---- Other pathing modules' state (this file is included first) ---- */

/* determinism/navigation/path_budget.h: tentative definitions. */
static unsigned pbud_n;
static int pbud_installed; /* determinism/navigation/path_budget.h */
/* determinism/navigation/path_pass.h (native_gate_path_pass): RunPass's own walks in this pass's stages.
 * ppass_manager: not NULL while the pass being run is that module's, under the manager's write lock. */
static unsigned char *ppass_manager;
static uint64_t ppass_tail_us, ppass_sum_tail_us;
static void ppass_agent(ppar_task *k);
static int ppass_stage_enter(uint64_t *saved);
static void ppass_stage_leave(uint64_t saved);
static int ppass_keyed(int fault);
static int ppass_tail_range(uint32_t lo, uint32_t hi);
static void ppass_upgrade(unsigned char *l);
static int ppass_owned(void);
/* determinism/navigation/path_stamp.h (NULL: not armed): set once a pass's batches are laid out. */
static HANDLE ppar_lists_event;

/* ---- State ---- */

/* Set on the UI thread at arm and restore; ppar_pass_open by the pathing thread between record and wait. */
static volatile LONG ppar_active;
static int ppar_installed, ppar_restored, ppar_wait_installed, ppar_order, ppar_pass_open;
/* ppar_count: the batches recorded so far; ppar_pass_batches: the batches of the pass being run. */
static unsigned ppar_helpers, ppar_count, ppar_pass_batches;
static unsigned char *ppar_page; /* +0: the wait's pointer (ppar_wait) */
static uint64_t ppar_wait_original, ppar_wait_patched;
/* Keyed turns and the deal: set at gate.path_keyed; ppar_now by the pathing thread every pass. */
static unsigned ppar_keyed, ppar_now; /* the P armed; this pass's period (0: X4's deal) */
static unsigned ppar_alt[PPAR_ALTS], ppar_alts, ppar_alt_every;
static unsigned ppar_deal_every;
static HANDLE ppar_deal_file;
static uint64_t ppar_deal_failures;
/* The pass (pathing thread): its batches, the map's size and epoch, UpdateBatch's dt and time. */
static ppar_job ppar_jobs[PPAR_MAX_BATCHES];
static uint32_t ppar_ntasks, ppar_ngroups, ppar_map_epoch, ppar_map_mask = PPAR_MAP - 1u;
static float ppar_dt;
static double ppar_time;
/* Tables allocated once (ppar_tables): the key stage writes each task's own entries from any worker, the
 * pathing thread the rest. */
static ppar_task *ppar_tasks;
static ppar_node *ppar_task_heads;
static uint32_t *ppar_parent, *ppar_root_group, *ppar_schedule;
static ppar_group *ppar_groups;
static ppar_slot *ppar_map;
static uint64_t *ppar_ids;
static unsigned char **ppar_leaders;
static ppar_rank *ppar_ranks; /* the splice: the tasks with commands */
/* path_lean: the class the key stage found with ppar_ids[i] (UINT32_MAX: not handed over). */
static uint32_t *ppar_klass;
/* The helpers' tokens; the last one is the pathing thread's own when every other is held. */
static ppar_token ppar_tokens[PPAR_TOKENS + 1];
static unsigned char ppar_payload[PPAR_PAYLOAD] __attribute__((aligned(16)));
/* Interlocked counters (any worker). */
static volatile LONG64 ppar_failures, ppar_helper_starts, ppar_helper_late, ppar_helper_groups,
        ppar_own_groups, ppar_queue_refused;
static volatile LONG64 ppar_job_us_acc, ppar_hints;
/* The pathing thread's counters and timings, after each pass. */
static uint64_t ppar_passes, ppar_batches, ppar_last_pass_us, ppar_last_job_us, ppar_last_walk_us,
        ppar_last_splice_us, ppar_last_wait_us;
static uint64_t ppar_sum_pass_us, ppar_sum_job_us, ppar_sum_walk_us, ppar_sum_splice_us, ppar_sum_wait_us,
        ppar_max_pass_us;
static uint64_t ppar_last_lists_us, ppar_last_keys_us, ppar_last_groups_us, ppar_sum_lists_us,
        ppar_sum_keys_us, ppar_sum_groups_us;
static uint64_t ppar_last_hash, ppar_last_unmapped, ppar_last_members, ppar_last_joined,
        ppar_last_tick = UINT64_MAX;
static uint32_t ppar_last_groups, ppar_last_largest;
static unsigned ppar_last_helpers, ppar_no_token;
static uint64_t ppar_inline_passes;
static uint64_t ppar_alt_passes[PPAR_ALTS], ppar_alt_us[PPAR_ALTS], ppar_alt_max[PPAR_ALTS],
        ppar_alt_full[PPAR_ALTS];
static uint64_t ppar_turn_us[PPAR_KEYED_MAX];
static uint32_t ppar_turn_full[PPAR_KEYED_MAX], ppar_last_full, ppar_spliced;
/* The last arm step, or the failure that stops the gate (any thread). */
static const char *ppar_stage = "idle";
/* Tests only. */
static unsigned ppar_key_chunk = PPAR_KEY_CHUNK; /* tests: smaller pieces */
static ppar_agent_fn ppar_agent_override; /* tests only: replaces the agent update */
static unsigned char *(*ppar_tls_override)(void); /* tests only: the calling thread's TLS block */
/* Tests only: replaces QueueJob. */
static int (*ppar_queue_override)(void *, void *, void *, unsigned, unsigned);
/* Tests only: an agent's portable key (0: none). */
static uint64_t (*ppar_identity_override)(const unsigned char *agent);
static ppar_update_fn ppar_update_override; /* tests only: replaces UpdateBatch */
