/* Parallel pathing, part: X4 facts, constants, types, shared and own state. */

#include "determinism/navigation/path_parallel/types.h"
static const char *const ppar_order_names[3] = {"size", "forward", "reverse"};

#include "determinism/navigation/path_parallel/c_shared.h"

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
