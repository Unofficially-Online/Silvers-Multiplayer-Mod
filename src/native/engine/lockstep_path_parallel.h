/* Pathing agents in parallel, the inline mode's simulation exactly. DEFAULT OFF: native_gate_path_parallel = H, the number
 * of X4 JobThreads that help the pathing thread (0..31; the pathing thread always works too). Needs
 * native_gate_travel_determinism (its two QueueJob sites in RunPass are this module's entry), native_gate_path_budget (the
 * count rule it replays) and the world identities.
 *
 * Why (28 Nov, rk22 on the rk9 save): a modded step spends about a third of its MoveWorker time waiting for the pathing
 * pass (TRAVEL_DETERMINISM join_wait_us 13.3 of sim_us 38.8 ms on the laptop), because the inline mode runs X4's 30 batch
 * jobs one after another on the pathing thread (pass_us 10.4 ms of job time) while X4's 22 JobThreads stay idle.
 *
 * What the inline mode's result depends on, and how this mode keeps it exactly:
 *  1. Order between agents. Agent_UpdatePathing 0xe8f250 runs for every agent of every batch in RunPass's batch order and,
 *     inside a batch, in UpdateBatch 0xeaecc0's order (from the cursor). Agents read each other through the pathing read
 *     banks, which the pass does not write, except inside a formation: a wingman reads its leader's waypoint flag +0xf7b
 *     (0xe918d5, rewritten by the leader's own update) and more of it (28 Nov, laptop d2c: a parallel pass that froze only
 *     that flag still parted a corvette and its six escorts in a battle, as the travel snapshot of 11 Nov had). So the
 *     agents are put into groups by union-find over formation links (+0xf20, its members' vector +0x48: the leader is the
 *     first), and every group runs on one thread in the inline mode's order (batch ordinal, position). Agents of other
 *     groups do not see each other's writes, whatever thread or time they run at.
 *  2. Random draws. An agent with a portable identity draws on its own key (native_gate_actor_rng_all, which saves the
 *     thread's word, keys it and puts it back); one without draws on the thread's word, which the inline mode seeds per
 *     batch (lockstep_seed(TRAVEL_DOMAIN, tick, ordinal)) and carries from agent to agent. All of a batch's agents without
 *     one join one group, and that batch's word is carried from one of them to the next. Without actor_rng_all every agent
 *     of a batch joins its batch's group.
 *  3. Events. Every agent gets a command list of its own (UpdateBatch's list argument); once every group is done they are
 *     spliced into g_EventCommandQueue in the inline order, under X4's lock: the queue the inline mode leaves.
 *  4. The batch itself. UpdateBatch's count rule (native_gate_path_budget: after N full updates the rest are cheap, a kind 1
 *     batch keeps its first 101), its cursor rotation to the first cheap agent, the barrier count (+0x1b0, released at 0)
 *     and the view cache reader registration are replayed in C, with the same walk (from the cursor, skipping the
 *     sentinel, for the member count). After the pass every batch is walked again: a batch whose members changed during
 *     the pass stops the gate (stage batch_changed), as that would part from the inline walk.
 *  5. The JobThread context: TLS game time 0, previous 0, view 0, as the inline mode sets it on the pathing thread.
 *  The gate modules inside an agent update (actor keys, path transforms, tempzone requests, warp posters, world identity
 *  caches) were written for stock X4's parallel JobThreads (interlocked counters, per-thread scopes and slabs).
 * So a client with this key and one without compute the same world (the mixed test below): it is a client's own choice.
 *
 * Execution. RunPass queues one PathingBatchJob per batch under the manager's lock (+0x1d0) and counts them (+0x1b0); here
 * each queue call is only recorded (the travel module's hook, nothing runs). RunPass then leaves the lock and waits on the
 * barrier semaphore (+0x1c8) through `call [WaitForSingleObject]` at 0xeae9c8, re-pointed into a slot of this module's page.
 * There, on the pathing thread: the walk (tasks, cheap flags, cursors), the groups, H helpers queued on X4's
 * JobThreadManager (QueueJob 0x14bc2d0 with X4's own thunk 0xf29cd0 and category 1, as RunPass queues), then the pathing
 * thread takes groups itself (largest first). When every group is done: the splices, the walk check, the cursors, the
 * barrier; then the (already released) wait, and RunPass goes on. A helper job that starts after its pass finds its token
 * spent and returns; tokens are reused only when no helper holds them. The JobThreads stay X4's and the PC's: their number
 * only changes the speed.
 *
 * Fail closed: pins of RunPass's barrier wait, UpdateBatch (its loop, rule and tail as replayed) and the Agent's formation
 * fields; the wait site holds our bytes at every gate tick (stop reason 242, why site_changed); an unexpected payload, a
 * table overflow, a batch changed during its pass or no TLS block on a worker stops the gate at the next tick (why failure,
 * the stage names it). Other modules' pins over the patched site see the original bytes (fp_patch_view). Windows only.
 * Status PATH_PARALLEL: armed, helpers, passes, agents (tasks), groups, the largest group, the last pass's wall time from
 * the dispatch to the last task (pass_us), its job time summed over threads (job_us), the walk and grouping (walk_us),
 * the splices (splice_us), the pathing thread's wait for the helpers (wait_us), helpers that started in time (joined=),
 * sums over every pass (sum_*_us), the walk's parts (lists_us, keys_us, groups_us), the members' order hash (portable
 * keys in the inline order: comparable between clients), the unmapped (on the batch word) and formation member counts. */
static unsigned pbud_n;static int pbud_installed;   /* lockstep_path_budget.h */
#define PPAR_WAIT_SITE 0xeae9c8u        /* RunPass: ff 15 rel32, call [WaitForSingleObject] on the barrier +0x1c8 */
#define PPAR_WAIT_WORD 0xeae9c8u        /* the 8-byte word holding that call (rel32 at +2) */
#define PPAR_WAIT_IAT 0x1bc14b0u
#define PPAR_AGENT_UPDATE 0xe8f250u     /* Agent_UpdatePathing(agent, list, dt, time, cheap) */
#define PPAR_MANAGER 0x6cf21c8u
#define PPAR_JTM 0x6cf1540u
#define PPAR_CMDQ 0x39943a8u            /* U::g_EventCommandQueue: std::list {sentinel, size} */
#define PPAR_CMDQ_LOCK 0x398a558u
#define PPAR_CMDQ_DIRTY 0x398a52cu
#define PPAR_READERS 0x3d79110u         /* g_ComponentViewCacheReaders (UpdateBatch registers while it runs) */
#define PPAR_READERS_LOCK 0x3d79118u
#define PPAR_READERS_EVENT 0x3d79140u
#define PPAR_M_DT 0x1f8u                /* manager: the pass's dt (float) and game time (double), as UpdateBatch hands them */
#define PPAR_M_TIME 0x200u
#define PPAR_M_JOBS 0x1b0u              /* manager: queued batch jobs not done (RunPass counts, UpdateBatch's tail counts down) */
#define PPAR_M_BARRIER 0x1c8u
#define PPAR_M_LOCK 0x1d0u
#define PPAR_FORMATION 0xf20u           /* Agent: its formation (NULL: none) */
#define PPAR_F_MEMBERS 0x48u            /* formation: the members' Agent vector {begin, end}; the leader first */
#define PPAR_OBJECT 0xef0u              /* Agent: its object */
#define PPAR_MAX_BATCHES 64u
#define PPAR_MAX_TASKS 131072u
#define PPAR_MAP 262144u                /* agent -> task, open addressing (power of two, twice the tasks) */
#define PPAR_MAX_HELPERS 31u
#define PPAR_TOKENS 8u
#define PPAR_PAYLOAD 0xa0u              /* QueueJob copies this much of the payload */
#define PPAR_PAGE_SIZE 0x1000u          /* the wait's pointer slot */
#define PPAR_STOP_REASON 242u
#define PPAR_KIND1_KEPT 0x64u           /* UpdateBatch: a kind 1 batch's first 101 agents (index <= 0x64) stay full */
enum {PPAR_ORDER_SIZE,PPAR_ORDER_FORWARD,PPAR_ORDER_REVERSE};
static const char *const ppar_order_names[3]={"size","forward","reverse"};
typedef void (*ppar_agent_fn)(void *agent,void *list,float dt,double time,unsigned char cheap);
typedef struct ppar_node {struct ppar_node *next,*prev;unsigned char value[0x30];} ppar_node; /* a 0x40-byte list node */
typedef struct {ppar_node *head;uint64_t size;} ppar_list;
typedef struct {
    unsigned char *batch,*start,*cursor_after;   /* its walk's first node; the cursor UpdateBatch leaves (NULL: unchanged) */
    uint64_t members,hash,chain;uint32_t first,count,unmapped_first;unsigned ordinal;
    unsigned char third;   /* lockstep_path_pass.h: a batch of flight model kind 3 (the vector +0x198) */
} ppar_job;
typedef struct {
    unsigned char *agent,*node;ppar_list list;uint32_t next;uint16_t batch;unsigned char cheap,mapped;
} ppar_task;
typedef struct {uint32_t first,last,count,pad;} ppar_group;
typedef struct {unsigned char *agent;uint32_t task,epoch;} ppar_slot;
typedef struct {volatile LONG next,done,refs;volatile LONG total;volatile LONG64 pass;
                volatile LONG phase,key_next,key_done,key_chunks,key_fault,own,tail_next,tail_done,tail_chunks;} __attribute__((aligned(64))) ppar_token;
enum {PPAR_PHASE_KEYS=1,PPAR_PHASE_GROUPS=2,PPAR_PHASE_TAIL=3};
#define PPAR_KEY_CHUNK 512u              /* tasks per claimed piece of the key stage */
static unsigned ppar_key_chunk=PPAR_KEY_CHUNK;   /* tests: smaller pieces */
static ppar_job ppar_jobs[PPAR_MAX_BATCHES];
static ppar_task *ppar_tasks;static ppar_node *ppar_task_heads;static uint32_t *ppar_parent,*ppar_root_group,*ppar_schedule;
static ppar_group *ppar_groups;static ppar_slot *ppar_map;static uint64_t *ppar_ids;static unsigned char **ppar_leaders;
static uint32_t ppar_ntasks,ppar_ngroups,ppar_map_epoch,ppar_map_mask=PPAR_MAP-1u;
static ppar_token ppar_tokens[PPAR_TOKENS+1];   /* the last one is the pathing thread's own when every other is held */
static unsigned char ppar_payload[PPAR_PAYLOAD] __attribute__((aligned(16)));
static volatile LONG ppar_active;
static int ppar_installed,ppar_restored,ppar_wait_installed,ppar_order,ppar_pass_open;
static unsigned ppar_helpers,ppar_count,ppar_pass_batches;   /* recorded so far; the batches of the pass being run */
static unsigned char *ppar_page;                /* +0: the wait's pointer (ppar_wait) */
static uint64_t ppar_wait_original,ppar_wait_patched;
static float ppar_dt;static double ppar_time;
static volatile LONG64 ppar_failures,ppar_helper_starts,ppar_helper_late,ppar_helper_groups,ppar_own_groups,ppar_queue_refused;
static volatile LONG64 ppar_job_us_acc,ppar_hints;
static uint32_t *ppar_klass;   /* path_lean: the class the key stage found with ppar_ids[i] (UINT32_MAX: not handed over) */
static uint64_t ppar_passes,ppar_batches,ppar_last_pass_us,ppar_last_job_us,ppar_last_walk_us,ppar_last_splice_us,ppar_last_wait_us;
static uint64_t ppar_sum_pass_us,ppar_sum_job_us,ppar_sum_walk_us,ppar_sum_splice_us,ppar_sum_wait_us,ppar_max_pass_us;
static uint64_t ppar_last_lists_us,ppar_last_keys_us,ppar_last_groups_us,ppar_sum_lists_us,ppar_sum_keys_us,ppar_sum_groups_us;
static uint64_t ppar_last_hash,ppar_last_unmapped,ppar_last_members,ppar_last_joined,ppar_last_tick=UINT64_MAX;
static uint32_t ppar_last_groups,ppar_last_largest;
static unsigned ppar_last_helpers,ppar_no_token;
static const char *ppar_stage="idle";
/* lockstep_path_pass.h (native_gate_path_pass): RunPass's own walks over every agent in this pass's stages. ppass_manager: not
 * NULL while the pass being run is that module's, called under the manager's write lock. */
static unsigned char *ppass_manager;static uint64_t ppass_tail_us,ppass_sum_tail_us;
static void ppass_agent(ppar_task *k);static int ppass_stage_enter(uint64_t *saved);static void ppass_stage_leave(uint64_t saved);
static int ppass_keyed(int fault);static int ppass_tail_range(uint32_t lo,uint32_t hi);static void ppass_upgrade(unsigned char *l);
static int ppass_owned(void);
static HANDLE ppar_lists_event;   /* lockstep_path_stamp.h (NULL: not armed): set once a pass's batches are laid out */
static ppar_agent_fn ppar_agent_override;          /* tests only: replaces the agent update */
static unsigned char *(*ppar_tls_override)(void); /* tests only: the calling thread's TLS block */
static int (*ppar_queue_override)(void *,void *,void *,unsigned,unsigned); /* tests only: replaces QueueJob */
static uint64_t (*ppar_identity_override)(const unsigned char *agent); /* tests only: an agent's portable key (0: none) */
static int ppar_on(void) {return InterlockedCompareExchange(&ppar_active,0,0)!=0;}
static uint64_t ppar_us(LARGE_INTEGER from,LARGE_INTEGER to) {
    static LARGE_INTEGER f;if(!f.QuadPart) QueryPerformanceFrequency(&f);
    return f.QuadPart && to.QuadPart>=from.QuadPart?(uint64_t)((to.QuadPart-from.QuadPart)*1000000/f.QuadPart):0;
}
static void ppar_fail(const char *stage) {ppar_stage=stage;InterlockedIncrement64(&ppar_failures);}
static unsigned char *ppar_tls_here(void) {
    if(ppar_tls_override) return ppar_tls_override();
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    return slots?(unsigned char*)slots[0]:NULL;
}
typedef struct {uint64_t id;uint32_t task;} ppar_rank;
static ppar_rank *ppar_ranks;   /* the splice: the tasks with commands */
static int ppar_tables(void) {
    if(ppar_tasks) return 1;
    ppar_tasks=VirtualAlloc(NULL,sizeof(*ppar_tasks)*PPAR_MAX_TASKS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    ppar_task_heads=VirtualAlloc(NULL,sizeof(*ppar_task_heads)*PPAR_MAX_TASKS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    ppar_parent=VirtualAlloc(NULL,sizeof(uint32_t)*PPAR_MAX_TASKS*3,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    ppar_groups=VirtualAlloc(NULL,sizeof(*ppar_groups)*PPAR_MAX_TASKS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    ppar_map=VirtualAlloc(NULL,sizeof(*ppar_map)*PPAR_MAP,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    ppar_ids=VirtualAlloc(NULL,sizeof(*ppar_ids)*PPAR_MAX_TASKS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    ppar_leaders=VirtualAlloc(NULL,sizeof(*ppar_leaders)*PPAR_MAX_TASKS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    ppar_ranks=VirtualAlloc(NULL,sizeof(*ppar_ranks)*PPAR_MAX_TASKS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    ppar_klass=VirtualAlloc(NULL,sizeof(*ppar_klass)*PPAR_MAX_TASKS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!ppar_tasks || !ppar_task_heads || !ppar_parent || !ppar_groups || !ppar_map || !ppar_ids || !ppar_leaders || !ppar_klass || !ppar_ranks) return 0;
    ppar_root_group=ppar_parent+PPAR_MAX_TASKS;ppar_schedule=ppar_parent+2*PPAR_MAX_TASKS;
    return 1;
}
/* Keyed turns, a session default (5): native_gate_path_keyed = P (1..16; gate.path_keyed), the same on every client.
 * Why. X4 deals new agents round robin to the batches (AssignAgentToBatch 0xeaf2b0: one counter per vector) and the count rule
 * lets the first N of a batch from its cursor have the full update, about every fifth ship per pass in the linear vector's 20
 * batches of ~500. So which ships move this step depends on every ship before them in the batch: one ship made or lost on one
 * client alone moves the cursor of its batch, then, through the counter, every later ship's batch, and within half a minute the
 * flight of nearly every ship of the universe parts (6 Dec: 90 splits kept on disk; in every one that left its sector the
 * agents' count differed first, PATH_DETERMINISM count=; the ones whose count stayed equal stayed in one sector, even with the
 * runtime ID word apart for 40 s).
 * With P a ship's turn is its own: an agent of a kind 1 batch (the far ships' linear flight model: 9,724 of 9,794 agents in
 * pathpar's ps1, about 2,020 of them full a step today) with a portable key gets the full update in the steps where
 * step % P == mix(key) % P, key its formation leader's when the leader is in the pass (a wingman reads what its leader wrote in
 * the same step), else its own; any other agent in every step (the ten kind 0 batches hold a handful each, all full today too);
 * no cursor moves; and a group's tasks and the command lists go in the order of the keys instead of the batches'. Nothing of one
 * ship's update then depends on which other ships exist. A pass the walk cannot lay out stops the gate (inline would deal other
 * turns).
 * P is fixed for the session: one that followed the number of ships would change every ship's turn at once where two clients' numbers
 * straddle its limit. (X4's deal gives 101 ships of each of the 20 batches the full update, however many there are, 2,020 a
 * step; at P = 5 that is a game of 10,100 ships.)
 * Test: native_gate_path_keyed_test = {N, P1, P2, ..}: steps in turns of N with each P
 * (0: X4's deal), the same on every client; PATH_PARALLEL alt= has each one's passes, mean and longest microseconds. */
#define PPAR_KEYED_MAX 16u
#define PPAR_ALTS 4u
static unsigned ppar_keyed,ppar_now;   /* the P armed; this pass's period (0: X4's deal) */
static unsigned ppar_alt[PPAR_ALTS],ppar_alts,ppar_alt_every;
static uint64_t ppar_alt_passes[PPAR_ALTS],ppar_alt_us[PPAR_ALTS],ppar_alt_max[PPAR_ALTS],ppar_alt_full[PPAR_ALTS];
static uint64_t ppar_turn_us[PPAR_KEYED_MAX];static uint32_t ppar_turn_full[PPAR_KEYED_MAX],ppar_last_full,ppar_spliced;
static int ppar_rank_cmp(const void *a,const void *b) {
    const ppar_rank *x=a,*y=b;const uint64_t p=x->id-1u,q=y->id-1u;   /* no key (0): last, in task order */
    return p!=q?(p<q?-1:1):x->task<y->task?-1:x->task>y->task;
}
static unsigned ppar_alt_now(void) {return ppar_alts?(unsigned)(stats.issued/ppar_alt_every%ppar_alts):0u;}
static unsigned ppar_period(void) {return ppar_alts?ppar_alt[ppar_alt_now()]:ppar_keyed;}
/* 1: this step is not the agent's turn. */
static unsigned char ppar_keyed_cheap(uint64_t id,unsigned char flag) {
    return flag && id && lockstep_mix(id)%ppar_now!=stats.issued%ppar_now;
}
/* A group's list of tasks in the order of their keys (no key: last, in task order): a merge sort of the links, on the group's
 * own thread. The new first. */
static uint32_t ppar_by_key(uint32_t head) {
    for(uint32_t run=1;;run*=2u) {
        uint32_t p=head,out=UINT32_MAX,tail=UINT32_MAX,merges=0;
        while(p!=UINT32_MAX) {
            uint32_t q=p,np=0,nq=run;++merges;
            while(np<run && q!=UINT32_MAX) {++np;q=ppar_tasks[q].next;}
            while(np || (nq && q!=UINT32_MAX)) {
                uint32_t e;
                if(!np || (nq && q!=UINT32_MAX && ppar_ids[q]-1u<ppar_ids[p]-1u)) {e=q;q=ppar_tasks[q].next;--nq;}
                else {e=p;p=ppar_tasks[p].next;--np;}
                if(tail==UINT32_MAX) out=e;else ppar_tasks[tail].next=e;
                tail=e;
            }
            p=q;
        }
        if(tail!=UINT32_MAX) ppar_tasks[tail].next=UINT32_MAX;
        if(merges<=1u) return out;
        head=out;
    }
}
/* The deal, DEFAULT OFF, diagnostic: native_gate_path_deal = N (gate.path_keyed's second argument): every N steps the pass as it
 * was dealt, appended to <census record prefix>deal.txt (binary; native_gate_world_record names the prefix): "DEAL", the step
 * (u64), tasks and batches (u32 each), per batch its first byte and its count (u32 each), per task in the walk's order the
 * portable key (u64), its batch (u16), its place after the cursor (u16), cheap (u8) and three zero bytes. Written by the pathing
 * thread after the pass; nothing of the simulation. */
static unsigned ppar_deal_every;static HANDLE ppar_deal_file;static uint64_t ppar_deal_failures;
static void ppar_deal_write(void) {
    if(!ppar_deal_every || stats.issued%ppar_deal_every || !world_record_prefix[0]) return;
    if(!ppar_deal_file) {
        WCHAR path[MAX_PATH+16];const unsigned at=world_record_prefix_length;
        memcpy(path,world_record_prefix,sizeof(WCHAR)*at);memcpy(path+at,L"deal.txt",sizeof(WCHAR)*9u);
        ppar_deal_file=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    }
    if(ppar_deal_file==INVALID_HANDLE_VALUE) {++ppar_deal_failures;return;}
    const size_t size=20u+8u*(size_t)ppar_pass_batches+16u*(size_t)ppar_ntasks;unsigned char *b=calloc(1,size),*p=b;
    if(!b) {++ppar_deal_failures;return;}
    const uint64_t tick=stats.issued;const uint32_t head[2]={ppar_ntasks,ppar_pass_batches};
    memcpy(p,"DEAL",4);memcpy(p+4,&tick,8);memcpy(p+12,head,8);p+=20;
    for(unsigned i=0;i<ppar_pass_batches;i++,p+=8) {const uint32_t v[2]={ppar_jobs[i].batch[0],ppar_jobs[i].count};memcpy(p,v,8);}
    for(uint32_t i=0;i<ppar_ntasks;i++,p+=16) {
        const ppar_task *k=&ppar_tasks[i];const uint16_t place=(uint16_t)(i-ppar_jobs[k->batch].first);
        memcpy(p,&ppar_ids[i],8);memcpy(p+8,&k->batch,2);memcpy(p+10,&place,2);p[12]=k->cheap;
    }
    DWORD done=0;if(!WriteFile(ppar_deal_file,b,(DWORD)size,&done,NULL) || done!=(DWORD)size) ++ppar_deal_failures;
    free(b);
}
/* ---- recording (the travel module's QueueJob hook, the pathing thread inside RunPass's queue loop) ---- */
/* 1: recorded (nothing runs now); 0: refused (the caller queues it natively and the gate stops). */
static int ppar_record(void *payload) {
    if(!ppar_pass_open) {ppar_pass_open=1;ppar_count=0;}
    if(ppar_count>=PPAR_MAX_BATCHES) {ppar_fail("batches");return 0;}
    ppar_job *j=&ppar_jobs[ppar_count];memset(j,0,sizeof(*j));
    j->batch=*(unsigned char**)payload;
    if(!j->batch || !read_local(j->batch+8,&j->members,8)) {ppar_fail("batch");return 0;}
    j->ordinal=++ppar_count;return 1;
}
/* ---- the walk: every batch's agents in UpdateBatch's order, the count rule, the cursor it leaves ---- */
static uint32_t ppar_find(uint32_t x) {
    while(ppar_parent[x]!=x) {ppar_parent[x]=ppar_parent[ppar_parent[x]];x=ppar_parent[x];}
    return x;
}
static void ppar_union(uint32_t a,uint32_t b) {
    a=ppar_find(a);b=ppar_find(b);if(a==b) return;
    if(a<b) ppar_parent[b]=a;else ppar_parent[a]=b;   /* the smaller index is the root: deterministic */
}
static unsigned ppar_slot_of(const unsigned char *agent) {
    uint64_t h=lockstep_mix((uint64_t)(uintptr_t)agent);return (unsigned)h&ppar_map_mask;
}
static void ppar_map_put(unsigned char *agent,uint32_t task) {
    for(unsigned s=ppar_slot_of(agent),n=0;n<=ppar_map_mask;n++,s=(s+1)&ppar_map_mask) {
        ppar_slot *e=&ppar_map[s];
        if(e->epoch!=ppar_map_epoch) {e->agent=agent;e->task=task;e->epoch=ppar_map_epoch;return;}
        if(e->agent==agent) return;   /* an agent in two batches keeps its first task (the walk check refuses such a pass) */
    }
}
static int ppar_map_get(const unsigned char *agent,uint32_t *task) {
    for(unsigned s=ppar_slot_of(agent),n=0;n<=ppar_map_mask;n++,s=(s+1)&ppar_map_mask) {
        const ppar_slot *e=&ppar_map[s];
        if(e->epoch!=ppar_map_epoch) return 0;
        if(e->agent==agent) {*task=e->task;return 1;}
    }
    return 0;
}
/* ---- dock paths in one group: native_gate_dock_path_group = true (a session default) | 'observe' | false ----
 * Why (pb1 replays on kit p5q, 9 Dec, RESHAPE/state/rid-4.md and rid-5.md): five job ships parked in the bays of one wharf's build
 * module (1b5c5 of 1b5af, zone 72b) undock a few steps apart. Two of them (717ab, 717db; pilots 717b0, 717e0) run move.undock in
 * the same step (4101), in the same script order and with the same events (DetachShipFromDock at 4101, TriggerAnimation at 4102)
 * on both clients, and both appear at the undock path's start point in step 4102; on one client 717db already moves in that step
 * (velocity 0.0445) and 717ab rests, on the other the reverse; about one replay in two, and which client gets which is not tied
 * to the slot (rq1 against rw3): a race, not a client's view. The undock flight is the Steering model's U::Path::
 * UndockPathBehaviour (0x2c4e0b0; DockPathBehaviourBase step 0xed2fb0, its step 0xed4320), run by the agents' pathing update in
 * this module's pass, where agents of different groups run on different threads at the same time. Those behaviours share state
 * through their dock object, not through the pathing read banks: the dock object's path slots (0x8111d0: a set per path under
 * the dock's critical section +0x460, map +0x490, the first caller takes the first free slot; released in 0xed2b50) and the dock
 * frame they read through 0x3dde10 (the published view caches, whose bank the thread without a view switches between batches).
 * So two ships undocking from one module in one pass is order dependent, and the order was the threads'.
 * What: an agent whose Steering model (agent +0xf10, vtable 0x2c4e9c8) has a dock or undock behaviour active or as its default
 * (+0x70 / +0x78: U::Path::UndockPathBehaviour 0x2c4e0b0, DockPathBehaviour 0x2c4d850, DockBehaviour 0x2c4dff0, UndockBehaviour
 * 0x2c4df30) joins ONE group with every other such agent of the pass: they run on one thread, one after another, in the group's
 * order (task order, or with native_gate_path_keyed by portable key): a function of the batches and the keys, the same on every
 * client. Read in the key stage (each task's own model); a few dozen agents a pass at most, so the cost is one thread's serial
 * run of them. 'observe': no merge; every such agent's update takes a sequence number, and after the pass the module counts the
 * passes where two of them ran in another order than the merged group would run them (order_differs=: the native order differs
 * from the keyed one), and agents in other groups than the first one's (at_risk=). On: the same counters (order_differs stays 0).
 * Rows (diagnostic, native_gate_dock_path_rows = {from, to}, at most PDOCK_ROWS_PASS a pass): DOCK_PATH_ROW per such agent and
 * pass: its key, batch, place, group, sequence, thread (own: the pathing thread), the behaviour's class and, before and after
 * its update, the dock ID +0x18, path +0x20, slot +0x24, progress +0x28 / +0x2c / +0x90, phase +0xd0 and the dock frame's origin
 * +0x50..+0x58 (exact bits): two clients' rows of one step name the field and the order where they part.
 * Status: PATH_PARALLEL dock=mode:passes:flagged:groups_merged:at_risk:order_differs:last_differs_tick:rows:dropped:asked:late:
 * last_late_tick.
 *
 * The first pass of a fresh behaviour (tc1 replay on kit p5t, 10 Dec, RESHAPE/state/rid-6.md): with the group on, the split at
 * 4102 stayed: in that pass 717ab and 717db ran in groups of their own (flagged=0, the behaviour all zero before their update)
 * and each took the launch slot (+0x24) in its own update: 0 on one client, -1 on the other, and the reverse on the other client;
 * both were merged from 4103, a pass too late. The behaviour does not exist before that update: the Agent update 0xe8f250 moves
 * the pending waypoints (+0x6c0, 0x90-byte entries, the main thread's orders put them there) into its waypoints (+0x6a8), and the
 * waypoint follower 0xe8c380 asks the model for the first waypoint's behaviour type (+0x60, model slot 9 at 0xe8d7d9, the factory
 * 0xec54b0: type 0xc DockBehaviour, 0xd DockPathBehaviour, 0x32 UndockBehaviour, 0x33 UndockPathBehaviour); the behaviour's step
 * in the same update then takes the slot (0x8111d0). So an agent with a Steering model also joins when one of the first
 * PDOCK_WP_SCAN entries of its waypoints or its pending waypoints asks for one of those four types (asked=: such agents without
 * the behaviour yet, summed over passes). late=: agents that were not flagged and came out of their update with a dock or undock
 * behaviour (the rule missed one; 0 is the proof that no first pass escapes), the last such step last_late_tick. Pins: the
 * follower's read of +0x6a8 / +0x60 and its slot 9 call, the update's move of +0x6c0 with its 0x90 stride, the factory's head
 * (types 1..0x33); the same bytes in 9.00 and the hotfix. */
#define PDOCK_STEER 0x2c4e9c8u          /* U::Path::SteeringFlightControlModel */
#define PDOCK_MODEL 0xf10u              /* Agent: its flight model */
#define PDOCK_ACTIVE 0x70u              /* model: the active behaviour */
#define PDOCK_DEFAULT 0x78u             /* model: the default behaviour */
#define PDOCK_WAYPOINTS 0x6a8u          /* Agent: its waypoints {begin, end}; the follower flies the first */
#define PDOCK_PENDING 0x6c0u            /* Agent: the pending waypoints {begin, end}, taken over by its next full update */
#define PDOCK_WP_SIZE 0x90u             /* a waypoint */
#define PDOCK_WP_TYPE 0x60u             /* waypoint: the behaviour type the follower asks for (int) */
#define PDOCK_WP_SCAN 16u               /* waypoints read per vector */
#define PDOCK_FLAGGED_MAX 256u          /* such agents a pass the order check follows */
#define PDOCK_ROWS_PASS 64u
#define PDOCK_RING 512u
static const uint32_t pdock_classes[4]={0x2c4e0b0u,0x2c4d850u,0x2c4dff0u,0x2c4df30u};
static const int32_t pdock_types[4]={0xc,0xd,0x32,0x33};   /* the factory's types of those four classes (its case = type - 1) */
enum {PDOCK_OFF,PDOCK_ON,PDOCK_OBSERVE};
enum {PDOCK_FLAG_ACTIVE=1,PDOCK_FLAG_ASKED=2};
static int pdock_mode;
static uint64_t pdock_rows_from=1,pdock_rows_to=0;
static unsigned char pdock_flag[PPAR_MAX_TASKS];   /* the key stage: 1 the behaviour is there, 2 a waypoint asks for it, 0 neither */
static unsigned char pdock_steer[PPAR_MAX_TASKS];  /* the key stage: a Steering model (only such an agent can have one) */
static uint32_t pdock_seq[PPAR_MAX_TASKS];
static volatile LONG pdock_seq_next;
static _Thread_local int pdock_own_thread;
static uint64_t pdock_passes,pdock_flagged,pdock_merged,pdock_at_risk,pdock_order_differs,pdock_last_differs,pdock_rows,pdock_dropped;
static uint64_t pdock_asked_sum;static volatile LONG64 pdock_late,pdock_late_tick;
typedef struct {uint32_t vt;uint64_t dock;uint32_t path,slot,p28,p2c,p90,fx,fy,fz;unsigned char phase,ok;} pdock_fields;
typedef struct {pdock_fields before,after;unsigned char own,used;} pdock_trace;
static pdock_trace *pdock_traces;   /* PPAR_MAX_TASKS of them, made when rows are asked for */
static char pdock_ring[PDOCK_RING][400];
static volatile LONG pdock_ring_write,pdock_ring_read;
/* The agent's Steering model (NULL: none or another model). */
static unsigned char *pdock_model(const unsigned char *agent) {
    unsigned char *model=NULL;uintptr_t vt=0;
    if(!agent || !read_local(agent+PDOCK_MODEL,&model,8) || !model || !read_local(model,&vt,8) || vt!=(uintptr_t)X4P(PDOCK_STEER)) return NULL;
    return model;
}
/* A Steering model's dock or undock behaviour, active or default (NULL: none). Reads the model's two behaviours only. */
static unsigned char *pdock_model_behaviour(const unsigned char *model) {
    unsigned char *beh=NULL;uintptr_t vt=0;
    if(!model) return NULL;
    for(unsigned s=0;s<2;s++) {
        if(!read_local(model+(s?PDOCK_DEFAULT:PDOCK_ACTIVE),&beh,8) || !beh || !read_local(beh,&vt,8)) continue;
        for(unsigned c=0;c<4;c++) if(vt==(uintptr_t)X4P(pdock_classes[c])) return beh;
    }
    return NULL;
}
/* The behaviour of a dock path agent (NULL: none). */
static unsigned char *pdock_behaviour(const unsigned char *agent) {return pdock_model_behaviour(pdock_model(agent));}
/* 1: one of the first PDOCK_WP_SCAN entries of the agent's waypoints or pending waypoints asks for a dock or undock behaviour. */
static int pdock_asked(const unsigned char *agent) {
    for(unsigned v=0;v<2;v++) {
        const unsigned char *at=NULL,*end=NULL;const unsigned field=v?PDOCK_PENDING:PDOCK_WAYPOINTS;
        if(!read_local(agent+field,&at,8) || !read_local(agent+field+8,&end,8) || !at || end<=at) continue;
        for(unsigned n=0;n<PDOCK_WP_SCAN && (size_t)(end-at)>=PDOCK_WP_SIZE;n++,at+=PDOCK_WP_SIZE) {
            int32_t type=0;
            if(!read_local(at+PDOCK_WP_TYPE,&type,4)) break;
            for(unsigned c=0;c<4;c++) if(type==pdock_types[c]) return 1;
        }
    }
    return 0;
}
/* The follower's read of the first waypoint's type and its slot 9 call (0xe8d7b7..0xe8d7dc), the Agent update's move of the
 * pending waypoints (0xe8fc51..0xe8fc84: +0x6c0 / +0x6c8, the 0x90 stride) and the factory's head (0xec54c9: dec edx, cmp 0x32).
 * The same bytes in 9.00 and the hotfix (no rel32 inside). */
static int pdock_pins(void) {
    return hash_ok(X4P(0xe8d7b7),0x25,"33c6462e4bb484b65bd46b961eaeb63367881aa4ce5a9db2d091328495bc1a7b") &&
        hash_ok(X4P(0xe8fc51),0x33,"c2001c51e2caa9d8d2cefbad0a03f08ff4d18ece292e4a9d8f3ea29f106f7e86") &&
        hash_ok(X4P(0xec54c9),0xe,"637eafafb9f71e5bde4b4d98769c704f9d3e8b710dd92f317acad9591dd0dda0");
}
static void pdock_read(const unsigned char *beh,pdock_fields *f) {
    memset(f,0,sizeof(*f));uintptr_t vt=0;
    if(!beh || !read_local(beh,&vt,8)) return;
    f->vt=(uint32_t)X4R((const void*)vt);
    f->ok=read_local(beh+0x18,&f->dock,8) && read_local(beh+0x20,&f->path,4) && read_local(beh+0x24,&f->slot,4) &&
          read_local(beh+0x28,&f->p28,4) && read_local(beh+0x2c,&f->p2c,4) && read_local(beh+0x50,&f->fx,4) &&
          read_local(beh+0x54,&f->fy,4) && read_local(beh+0x58,&f->fz,4) && read_local(beh+0x90,&f->p90,4);
    if(f->vt==pdock_classes[0]) f->ok=f->ok && read_local(beh+0xd0,&f->phase,1);   /* UndockPathBehaviour's phase byte */
}
/* gate.dock_path_group(mode, from, to): 0 off, 1 on, 2 observe; rows of steps [from, to] (to < from: none). Before the first
 * admitted frame (the pass reads it on the pathing thread). */
static int pdock_arm(int mode,uint64_t from,uint64_t to) {
    if(mode<PDOCK_OFF || mode>PDOCK_OBSERVE) return 0;
    if(mode && to>=from && !pdock_traces &&
       !(pdock_traces=VirtualAlloc(NULL,sizeof(*pdock_traces)*PPAR_MAX_TASKS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE))) return 0;
    pdock_mode=mode;pdock_rows_from=from;pdock_rows_to=to;return 1;
}
static int pdock_rows_now(void) {return pdock_mode && pdock_traces && stats.issued>=pdock_rows_from && stats.issued<=pdock_rows_to;}
/* The key stage, task i (any thread of the pass): the behaviour already there, or asked for by a waypoint (its first pass). */
static void pdock_key(uint32_t i,const unsigned char *agent) {
    if(!pdock_mode) {pdock_flag[i]=0;pdock_steer[i]=0;return;}
    const unsigned char *model=pdock_model(agent);
    pdock_steer[i]=model!=NULL;
    pdock_flag[i]=!model?0:pdock_model_behaviour(model)?PDOCK_FLAG_ACTIVE:pdock_asked(agent)?PDOCK_FLAG_ASKED:0;
}
/* The group order the merged group runs its tasks in: by key with keyed turns (keyless last, in task order), else task order. */
static int pdock_before(uint32_t a,uint32_t b) {
    if(ppar_now) {const uint64_t p=ppar_ids[a]-1u,q=ppar_ids[b]-1u;if(p!=q) return p<q;}
    return a<b;
}
/* After the formations, before the groups (the pathing thread): every flagged task with the first flagged one (on), or only
 * counted (observe). */
static void pdock_merge(uint32_t t) {
    if(!pdock_mode) return;
    uint32_t first=UINT32_MAX,count=0;
    for(uint32_t i=0;i<t;i++) {
        if(!pdock_flag[i]) continue;
        ++count;pdock_seq[i]=0;pdock_asked_sum+=pdock_flag[i]==PDOCK_FLAG_ASKED;
        if(first==UINT32_MAX) {first=i;continue;}
        if(ppar_find(i)!=ppar_find(first)) {++pdock_at_risk;if(pdock_mode==PDOCK_ON) {ppar_union(first,i);++pdock_merged;}}
    }
    pdock_flagged+=count;++pdock_passes;
}
/* Around one agent's update (its group's thread). */
static void pdock_enter(uint32_t i,const unsigned char *agent) {
    if(!pdock_mode) return;
    const int rows=pdock_rows_now();
    if(!pdock_flag[i] && !rows) return;
    if(pdock_flag[i]) pdock_seq[i]=(uint32_t)InterlockedIncrement(&pdock_seq_next);
    if(rows) {pdock_trace *r=&pdock_traces[i];r->used=0;r->own=(unsigned char)pdock_own_thread;pdock_read(pdock_behaviour(agent),&r->before);}
}
static void pdock_leave(uint32_t i,const unsigned char *agent) {
    if(!pdock_mode) return;
    const int rows=pdock_rows_now();
    if(!pdock_flag[i] && !pdock_steer[i] && !rows) return;   /* no Steering model: no dock behaviour can appear in its update */
    const unsigned char *beh=pdock_flag[i] && !rows?NULL:pdock_behaviour(agent);
    if(!pdock_flag[i] && beh) {InterlockedIncrement64(&pdock_late);InterlockedExchange64(&pdock_late_tick,(LONG64)stats.issued);}
    if(!rows) return;
    pdock_trace *r=&pdock_traces[i];
    if(!pdock_flag[i] && !beh) return;   /* a row for an agent that is a dock path agent before or after its update */
    if(!pdock_flag[i]) {r->own=(unsigned char)pdock_own_thread;}
    pdock_read(beh,&r->after);r->used=1;
}
static void pdock_row_push(const char *text,int n) {
    if(n<=0) return;
    const LONG w=pdock_ring_write;
    if(w-InterlockedCompareExchange(&pdock_ring_read,0,0)>=(LONG)PDOCK_RING) {++pdock_dropped;return;}
    memcpy(pdock_ring[w%PDOCK_RING],text,(size_t)n+1u);MemoryBarrier();InterlockedExchange(&pdock_ring_write,w+1);++pdock_rows;
}
static int pdock_fields_text(char *out,size_t cap,const char *tag,const pdock_fields *f) {
    return snprintf(out,cap," %s=%d:%x:%016llx:%x:%d:%08x:%08x:%08x:%u:%08x,%08x,%08x",tag,f->ok,f->vt,(unsigned long long)f->dock,
                    f->path,(int)f->slot,f->p28,f->p2c,f->p90,f->phase,f->fx,f->fy,f->fz);
}
/* After every group is done (the pathing thread): the order check and the rows. */
static void pdock_after_pass(uint32_t t) {
    if(!pdock_mode) return;
    static uint32_t list[PDOCK_FLAGGED_MAX];uint32_t n=0;
    for(uint32_t i=0;i<t && n<PDOCK_FLAGGED_MAX;i++) if(pdock_flag[i]) {
        uint32_t at=n++;   /* insertion into the merged group's order */
        while(at && pdock_before(i,list[at-1])) {list[at]=list[at-1];--at;}
        list[at]=i;
    }
    int differs=0;
    for(uint32_t k=1;k<n;k++) if(pdock_seq[list[k]]<pdock_seq[list[k-1]]) differs=1;
    if(differs) {++pdock_order_differs;pdock_last_differs=stats.issued;}
    if(!pdock_rows_now()) return;
    unsigned written=0;
    for(uint32_t i=0;i<t;i++) {
        pdock_trace *r=&pdock_traces[i];
        if(!r->used) continue;
        r->used=0;
        if(written>=PDOCK_ROWS_PASS) {++pdock_dropped;continue;}
        const ppar_task *k=&ppar_tasks[i];char row[400];
        int at=snprintf(row,sizeof(row),"tick=%llu key=%016llx batch=%u place=%u group=%u seq=%u own=%u flagged=%u differs=%d",
                        (unsigned long long)stats.issued,(unsigned long long)ppar_ids[i],(unsigned)k->batch,
                        (unsigned)(i-ppar_jobs[k->batch].first),ppar_find(i),pdock_seq[i],(unsigned)r->own,(unsigned)pdock_flag[i],differs);
        if(at>0 && (size_t)at<sizeof(row)) at+=pdock_fields_text(row+at,sizeof(row)-(size_t)at,"before",&r->before);
        if(at>0 && (size_t)at<sizeof(row)) at+=pdock_fields_text(row+at,sizeof(row)-(size_t)at,"after",&r->after);
        if(at>0 && (size_t)at<sizeof(row)) {pdock_row_push(row,at);++written;}
    }
}
/* gate.dock_path_group_row(): the next DOCK_PATH_ROW (without its tag) or 0. */
static int pdock_row_next(char *out,size_t cap) {
    const LONG r=pdock_ring_read;
    if(r==InterlockedCompareExchange(&pdock_ring_write,0,0)) return 0;
    const int n=snprintf(out,cap,"%s",pdock_ring[r%PDOCK_RING]);InterlockedExchange(&pdock_ring_read,r+1);
    return n>0 && (size_t)n<cap?n:0;
}
static int pdock_status(char *out,size_t cap) {
    static const char *const names[3]={"off","on","observe"};
    return snprintf(out,cap," dock=%s:%llu:%llu:%llu:%llu:%llu:%llu:%llu:%llu:%llu:%lld:%lld",names[pdock_mode>=0 && pdock_mode<3?pdock_mode:0],
                    (unsigned long long)pdock_passes,(unsigned long long)pdock_flagged,(unsigned long long)pdock_merged,
                    (unsigned long long)pdock_at_risk,(unsigned long long)pdock_order_differs,(unsigned long long)pdock_last_differs,
                    (unsigned long long)pdock_rows,(unsigned long long)pdock_dropped,(unsigned long long)pdock_asked_sum,
                    (long long)InterlockedCompareExchange64(&pdock_late,0,0),(long long)InterlockedCompareExchange64(&pdock_late_tick,0,0));
}
/* UpdateBatch's visit order: from the cursor (+0x18), the sentinel (+0x10) skipped, for the member count (+8); a node's
 * next at +8, its agent at +0x10. N full updates, then cheap (a kind 1 batch: never before index 0x65); the cursor goes to
 * the agent after the one where the rule turned.
 * Speed (laptop e1, a battle of 10,200 agents: 4.2 ms of the pathing thread per pass, one cache miss after another): the
 * lists are walked one node of every batch per round, so the batches' misses overlap; the agents' keys and formations are
 * read in task order through a pipeline of prefetches PPAR_LOOK tasks apart (the agent's lines, then its object's runtime
 * ID and formation vector, then the leader, the identity cache entry and the map slot); the map is sized to the pass. */
#define PPAR_LOOK 8u
/* 1. The lists (the pathing thread, before any helper is queued). */
static int ppar_walk_lists(void) {
    uint32_t t=0;
    const uint64_t n_full=pbud_n?pbud_n:100u;
    static unsigned char *node_of[PPAR_MAX_BATCHES],*sentinel_of[PPAR_MAX_BATCHES],cheap_of[PPAR_MAX_BATCHES];
    LARGE_INTEGER q0,q1;QueryPerformanceCounter(&q0);
    int ok=1;
    __try {
        for(unsigned b=0;b<ppar_pass_batches;b++) {
            ppar_job *j=&ppar_jobs[b];unsigned char *batch=j->batch;
            uint64_t members=*(uint64_t*)(batch+8);
            unsigned char *sentinel=*(unsigned char**)(batch+0x10),*node=*(unsigned char**)(batch+0x18);
            if(!sentinel || members>PPAR_MAX_TASKS || t+members>PPAR_MAX_TASKS) {ok=0;ppar_stage="walk_size";break;}
            if(node==sentinel) node=*(unsigned char**)(sentinel+8);
            j->start=node;j->first=t;j->count=(uint32_t)members;j->cursor_after=NULL;j->unmapped_first=UINT32_MAX;j->members=members;
            j->chain=lockstep_seed(TRAVEL_DOMAIN,stats.issued,j->ordinal,0,0,0);
            node_of[b]=node;sentinel_of[b]=sentinel;cheap_of[b]=0;t+=(uint32_t)members;
        }
        ppar_now=ppar_period();
        for(uint32_t i=0,left=ok?ppar_pass_batches:0;left && ok;i++) {
            left=0;
            for(unsigned b=0;b<ppar_pass_batches;b++) {
                ppar_job *j=&ppar_jobs[b];
                if(i>=j->count) continue;
                ++left;
                unsigned char *sentinel=sentinel_of[b],*node=node_of[b];
                if(node==sentinel) node=*(unsigned char**)(sentinel+8);
                unsigned char *agent=node?*(unsigned char**)(node+0x10):NULL;
                if(!node || node==sentinel || !agent) {ok=0;ppar_stage="walk";break;}
                ppar_task *k=&ppar_tasks[j->first+i];k->agent=agent;k->node=node;k->batch=(uint16_t)b;k->cheap=cheap_of[b];k->next=UINT32_MAX;
                unsigned char *next=*(unsigned char**)(node+8);
                if(next==sentinel) next=*(unsigned char**)(sentinel+8);
                if(!ppar_now && !cheap_of[b] && (j->batch[0]==0 || i>PPAR_KIND1_KEPT) && i>=n_full-1u) {cheap_of[b]=1;j->cursor_after=next;}
                node_of[b]=next;__builtin_prefetch(next);
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {ok=0;ppar_stage="walk_fault";}
    if(!ok) return 0;
    ppar_ntasks=t;
    QueryPerformanceCounter(&q1);ppar_last_lists_us=ppar_us(q0,q1);ppar_sum_lists_us+=ppar_last_lists_us;
    return 1;
}
/* 2. Keys and formation leaders of tasks lo..hi-1, any thread of the pass (each task's own fields only), through the
 * prefetch pipeline: the agent's lines, then its object's runtime ID and formation vector, then the leader and the
 * identity cache entry of the calling thread. 0: a fault. */
static int ppar_keys_range(uint32_t lo,uint32_t hi) {
    unsigned char *ring_object[4*PPAR_LOOK],*ring_formation[4*PPAR_LOOK],**ring_begin[4*PPAR_LOOK];
    uint64_t ring_runtime[4*PPAR_LOOK];
    int ok=1;
    __try {
        for(uint32_t s=lo;s<hi+3u*PPAR_LOOK;s++) {
            if(s<hi) {const unsigned char *a=ppar_tasks[s].agent;__builtin_prefetch(a+PPAR_OBJECT);__builtin_prefetch(a+PPAR_FORMATION);}
            if(s>=lo+PPAR_LOOK && s-PPAR_LOOK<hi) {
                const uint32_t i=s-PPAR_LOOK,r=i&(4*PPAR_LOOK-1u);const unsigned char *a=ppar_tasks[i].agent;
                unsigned char *object=NULL,*f=*(unsigned char**)(a+PPAR_FORMATION);
                if(!actor_all_read(a+PPAR_OBJECT,&object,8)) object=NULL;
                ring_object[r]=object;ring_formation[r]=f;
                if(object) __builtin_prefetch(object+8);
                if(f) __builtin_prefetch(f+PPAR_F_MEMBERS);
            }
            if(s>=lo+2u*PPAR_LOOK && s-2u*PPAR_LOOK<hi) {
                const uint32_t i=s-2u*PPAR_LOOK,r=i&(4*PPAR_LOOK-1u);
                uint64_t runtime=0;
                if(ring_object[r] && !actor_all_read(ring_object[r]+8,&runtime,8)) runtime=0;
                ring_runtime[r]=runtime;
                if(runtime && !ppar_identity_override) world_identity_prefetch(runtime);
                unsigned char **begin=NULL;
                if(ring_formation[r]) {
                    unsigned char **b0=*(unsigned char***)(ring_formation[r]+PPAR_F_MEMBERS),**b1=*(unsigned char***)(ring_formation[r]+PPAR_F_MEMBERS+8);
                    if(b0 && b1>b0) {begin=b0;__builtin_prefetch(b0);}
                }
                ring_begin[r]=begin;
            }
            if(s>=lo+3u*PPAR_LOOK) {
                const uint32_t i=s-3u*PPAR_LOOK,r=i&(4*PPAR_LOOK-1u);
                ppar_task *k=&ppar_tasks[i];unsigned klass=0;
                uint64_t id=ppar_identity_override?ppar_identity_override(k->agent):ring_runtime[r]?world_identity_key(ring_runtime[r],&klass):0;
                k->mapped=id!=0;ppar_ids[i]=id;ppar_klass[i]=ppar_identity_override?UINT32_MAX:klass;   /* path_lean: no hand-over of a test's stand-in ID */
                ppar_leaders[i]=ring_begin[r]?ring_begin[r][0]:NULL;
                ppar_node *h=&ppar_task_heads[i];h->next=h->prev=h;k->list.head=h;k->list.size=0;
                pdock_key(i,k->agent);
                if(ppass_manager) ppass_agent(k);
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {ok=0;}
    return ok;
}
/* Claim pieces of the key stage of t's pass until none is left (the pathing thread and every helper that starts in time). */
static void ppar_keys_work(ppar_token *t) {
    uint64_t saved=0;const int own=InterlockedCompareExchange(&t->own,0,0)!=0;
    if(own && !ppass_stage_enter(&saved)) return;   /* no TLS block: the other threads take the pieces */
    for(;;) {
        LONG c=InterlockedIncrement(&t->key_next)-1;
        if(c>=InterlockedCompareExchange(&t->key_chunks,0,0)) break;
        const uint32_t lo=(uint32_t)c*ppar_key_chunk,hi=lo+ppar_key_chunk<ppar_ntasks?lo+ppar_key_chunk:ppar_ntasks;
        if(!ppar_keys_range(lo,hi)) InterlockedExchange(&t->key_fault,1);
        InterlockedIncrement(&t->key_done);
    }
    if(own) ppass_stage_leave(saved);
}
/* lockstep_path_pass.h's last stage: every agent's count once every update is over (claimed like the key stage's pieces). */
static void ppar_tail_work(ppar_token *t) {
    for(;;) {
        LONG c=InterlockedIncrement(&t->tail_next)-1;
        if(c>=InterlockedCompareExchange(&t->tail_chunks,0,0)) break;
        const uint32_t lo=(uint32_t)c*ppar_key_chunk,hi=lo+ppar_key_chunk<ppar_ntasks?lo+ppar_key_chunk:ppar_ntasks;
        if(!ppass_tail_range(lo,hi)) ppar_fail("pass_tail");
        InterlockedIncrement(&t->tail_done);
    }
}
/* 3. On the pathing thread once every piece is done: the map in task order (an agent in two batches keeps its first task;
 * the walk check refuses such a pass), the unkeyed agents of each batch joined, the batches' order hashes, every
 * formation member with its leader (the first of its members) when the leader is in the pass, the groups. */
static int ppar_walk_finish(void) {
    LARGE_INTEGER q0,q1;QueryPerformanceCounter(&q0);
    const uint32_t t=ppar_ntasks;uint64_t hash=0xcbf29ce484222325ULL,unmapped=0;
    uint32_t size=1024u;while(size<2u*t && size<PPAR_MAP) size<<=1;
    ppar_map_mask=size-1u;
    if(++ppar_map_epoch==0) {memset(ppar_map,0,sizeof(*ppar_map)*PPAR_MAP);ppar_map_epoch=1;}
    const int all=actor_all_on();
    for(uint32_t i=0;i<t;i++) {
        if(i+8<t) __builtin_prefetch(&ppar_map[ppar_slot_of(ppar_tasks[i+8].agent)]);
        ppar_task *k=&ppar_tasks[i];
        ppar_parent[i]=i;ppar_map_put(k->agent,i);
        if(!k->mapped || !all) {
            ppar_job *j=&ppar_jobs[k->batch];++unmapped;
            if(j->unmapped_first==UINT32_MAX) j->unmapped_first=i;else ppar_union(j->unmapped_first,i);
        }
    }
    for(unsigned b=0;b<ppar_pass_batches;b++) {
        ppar_job *j=&ppar_jobs[b];uint64_t bh=0xcbf29ce484222325ULL;
        for(uint32_t i=0;i<j->count;i++) bh=path_det_fnv(bh,&ppar_ids[j->first+i],8);
        j->hash=bh;hash=path_det_fnv(hash,&j->ordinal,4);hash=path_det_fnv(hash,&bh,8);
    }
    ppar_last_hash=hash;ppar_last_unmapped=unmapped;
    uint64_t members=0;uint32_t full=0;
    for(uint32_t i=0;i<t;i++) {
        uint32_t leader;
        const int led=ppar_leaders[i] && ppar_map_get(ppar_leaders[i],&leader);
        if(led) {ppar_union(i,leader);++members;}
        if(ppar_now) ppar_tasks[i].cheap=ppar_keyed_cheap(led && ppar_ids[leader]?ppar_ids[leader]:ppar_ids[i],ppar_jobs[ppar_tasks[i].batch].batch[0]);
        full+=!ppar_tasks[i].cheap;
    }
    ppar_last_members=members;ppar_last_full=full;
    pdock_merge(t);   /* the dock path agents in one group (native_gate_dock_path_group) */
    /* Groups: each root's tasks in the inline order (task index order), linked first..last. */
    uint32_t g=0;
    for(uint32_t i=0;i<t;i++) {
        uint32_t r=ppar_find(i);
        if(r==i) {ppar_root_group[i]=g;ppar_groups[g].first=ppar_groups[g].last=i;ppar_groups[g].count=1;++g;continue;}
        ppar_group *G=&ppar_groups[ppar_root_group[r]];ppar_tasks[G->last].next=i;G->last=i;++G->count;
    }
    ppar_ngroups=g;
    uint32_t largest=0;for(uint32_t i=0;i<g;i++) if(ppar_groups[i].count>largest) largest=ppar_groups[i].count;
    ppar_last_groups=g;ppar_last_largest=largest;
    QueryPerformanceCounter(&q1);ppar_last_groups_us=ppar_us(q0,q1);ppar_sum_groups_us+=ppar_last_groups_us;
    return 1;
}
/* The schedule: indices into ppar_groups. Largest first balances the workers (a counting sort: by size, then by index);
 * forward/reverse (by first task) are the order tests. Which order runs has no effect on the result. */
static void ppar_make_schedule(int order) {
    if(order!=PPAR_ORDER_SIZE) {for(uint32_t i=0;i<ppar_ngroups;i++) ppar_schedule[i]=order==PPAR_ORDER_REVERSE?ppar_ngroups-1-i:i;return;}
    uint32_t *start=ppar_root_group;const uint32_t largest=ppar_last_largest;   /* the root map is free once the groups are built */
    memset(start,0,sizeof(uint32_t)*(largest+1u));
    for(uint32_t i=0;i<ppar_ngroups;i++) ++start[largest-ppar_groups[i].count];
    for(uint32_t d=0,at=0;d<=largest;d++) {uint32_t c=start[d];start[d]=at;at+=c;}
    for(uint32_t i=0;i<ppar_ngroups;i++) ppar_schedule[start[largest-ppar_groups[i].count]++]=i;
}
/* ---- one group, on any worker ---- */
static void ppar_run_group(const ppar_group *G,unsigned char *tls) {
    uint64_t saved_time,saved_previous,saved_rng,zero=0;uint32_t saved_view,zero_view=0;
    memcpy(&saved_time,tls+0x300,8);memcpy(&saved_previous,tls+0x328,8);memcpy(&saved_rng,tls+0x318,8);memcpy(&saved_view,tls+0x314,4);
    ppar_agent_fn update=ppar_agent_override?ppar_agent_override:agent_installed?agent_update:(ppar_agent_fn)(void*)(X4P(PPAR_AGENT_UPDATE));
    LONG64 hinted=0;
    __try {
        /* The inline mode's JobThread context: no synced game time, the published view. */
        memcpy(tls+0x300,&zero,8);memcpy(tls+0x328,&zero,8);memcpy(tls+0x314,&zero_view,4);
        for(uint32_t i=ppar_now && G->count>1u?ppar_by_key(G->first):G->first;i!=UINT32_MAX;i=ppar_tasks[i].next) {
            ppar_task *k=&ppar_tasks[i];ppar_job *j=&ppar_jobs[k->batch];
            /* A keyed agent keys the word itself and puts it back; one without carries its batch's word, which only this
             * group's thread holds (all of a batch's unkeyed agents are in one group). */
            const int carries=!k->mapped || !actor_all_on();
            uint64_t word=carries?j->chain:lockstep_seed(TRAVEL_DOMAIN,stats.issued,j->ordinal,0,0,0);
            memcpy(tls+0x318,&word,8);
            if(lean_mode && k->mapped && ppar_klass[i]!=UINT32_MAX) {actor_all_hint_agent=k->agent;actor_all_hint_id=ppar_ids[i];actor_all_hint_klass=ppar_klass[i];++hinted;}
            pdock_enter(i,k->agent);
            update(k->agent,&k->list,ppar_dt,ppar_time,k->cheap);
            pdock_leave(i,k->agent);
            actor_all_hint_agent=NULL;
            if(carries) memcpy(&j->chain,tls+0x318,8);
        }
    } __finally {
        actor_all_hint_agent=NULL;
        memcpy(tls+0x300,&saved_time,8);memcpy(tls+0x328,&saved_previous,8);memcpy(tls+0x314,&saved_view,4);memcpy(tls+0x318,&saved_rng,8);
    }
    if(hinted) InterlockedExchangeAdd64(&ppar_hints,hinted);   /* once per group: no shared counter per agent */
}
/* Take groups of t's pass until none is left; the groups this thread ran. */
static unsigned ppar_work(ppar_token *t) {
    unsigned char *tls=ppar_tls_here();unsigned ran=0;
    if(!tls) {ppar_fail("tls");return 0;}
    LARGE_INTEGER a,b;QueryPerformanceCounter(&a);
    for(;;) {
        LONG i=InterlockedIncrement(&t->next)-1;
        if(i>=InterlockedCompareExchange(&t->total,0,0)) break;
        ppar_run_group(&ppar_groups[ppar_schedule[i]],tls);++ran;
        InterlockedIncrement(&t->done);
    }
    QueryPerformanceCounter(&b);if(ran) InterlockedExchangeAdd64(&ppar_job_us_acc,(LONG64)ppar_us(a,b));
    return ran;
}
/* A helper job (X4's thunk calls fn(arg) on a JobThread). */
static void ppar_helper(void *arg) {
    ppar_token *t=arg;
    InterlockedIncrement64(&ppar_helper_starts);
    if(InterlockedCompareExchange(&t->phase,0,0)==PPAR_PHASE_KEYS) ppar_keys_work(t);
    for(unsigned spins=0;InterlockedCompareExchange(&t->phase,0,0)==PPAR_PHASE_KEYS;spins++) {
        if(spins<256) YieldProcessor();else SwitchToThread();
    }
    unsigned ran=ppar_work(t);
    if(InterlockedCompareExchange(&t->own,0,0)) {
        for(unsigned spins=0;InterlockedCompareExchange(&t->phase,0,0)!=PPAR_PHASE_TAIL;spins++) {if(spins<256) YieldProcessor();else SwitchToThread();}
        ppar_tail_work(t);
    }
    if(ran) InterlockedExchangeAdd64(&ppar_helper_groups,ran);else InterlockedIncrement64(&ppar_helper_late);
    InterlockedDecrement(&t->refs);
}
static ppar_token *ppar_token_take(void) {
    for(unsigned i=0;i<PPAR_TOKENS;i++) if(!InterlockedCompareExchange(&ppar_tokens[i].refs,1,0)) return &ppar_tokens[i];
    ++ppar_no_token;ppar_tokens[PPAR_TOKENS].refs=1;return &ppar_tokens[PPAR_TOKENS];
}
/* Every task's list into the command queue, in the inline order, under X4's lock (PathingBatchJob's splice, std::list). */
static void ppar_splice_all(void) {
    CRITICAL_SECTION *lock=(CRITICAL_SECTION*)(X4P(PPAR_CMDQ_LOCK));
    ppar_list *queue=(ppar_list*)(X4P(PPAR_CMDQ));
    EnterCriticalSection(lock);
    InterlockedExchange((volatile LONG*)(X4P(PPAR_CMDQ_DIRTY)),1);
    uint32_t n=0;
    for(uint32_t i=0;i<ppar_ntasks;i++) if(ppar_tasks[i].list.size) {ppar_ranks[n].id=ppar_ids[i];ppar_ranks[n++].task=i;}
    if(ppar_now) qsort(ppar_ranks,n,sizeof(*ppar_ranks),ppar_rank_cmp);
    ppar_spliced=n;
    for(uint32_t i=0;i<n;i++) {
        ppar_list *list=&ppar_tasks[ppar_ranks[i].task].list;
        ppar_node *mine=list->head,*first=mine->next,*last=mine->prev,*end=queue->head,*tail=end->prev;
        tail->next=first;first->prev=tail;last->next=end;end->prev=last;
        mine->next=mine->prev=mine;queue->size+=list->size;list->size=0;
    }
    LeaveCriticalSection(lock);
}
/* Every batch's members walked again as UpdateBatch would have walked them: 1 when no batch changed during the pass. */
static int ppar_walk_check(void) {
    int ok=1;
    __try {
        for(unsigned b=0;b<ppar_pass_batches && ok;b++) {
            const ppar_job *j=&ppar_jobs[b];unsigned char *batch=j->batch,*sentinel=*(unsigned char**)(batch+0x10),*node=j->start;
            if(*(uint64_t*)(batch+8)!=j->members) {ok=0;break;}
            for(uint32_t i=0;i<j->count;i++) {
                if(node==sentinel) node=*(unsigned char**)(sentinel+8);
                const ppar_task *k=&ppar_tasks[j->first+i];
                if(i+16<j->count) __builtin_prefetch(k[16].node);   /* where the walk is due in 16 steps (6 Dec: the chain's misses, up to 1 ms of 19,800 agents) */
                if(node!=k->node || *(unsigned char**)(node+0x10)!=k->agent) {ok=0;break;}
                node=*(unsigned char**)(node+8);
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {ok=0;}
    return ok;
}
/* UpdateBatch's view cache reader registration (0xeaecec..0xeaed35) and release (0xeaeea5..0xeaeebe). */
static void ppar_readers_enter(void) {
    volatile LONG *readers=(volatile LONG*)(X4P(PPAR_READERS));
    for(LONG n=*readers;n;n=*readers) if(InterlockedCompareExchange(readers,n+1,n)==n) return;
    EnterCriticalSection((CRITICAL_SECTION*)(X4P(PPAR_READERS_LOCK)));InterlockedIncrement(readers);
    LeaveCriticalSection((CRITICAL_SECTION*)(X4P(PPAR_READERS_LOCK)));
}
static void ppar_readers_leave(void) {
    if(InterlockedExchangeAdd((volatile LONG*)(X4P(PPAR_READERS)),-1)==1) SetEvent(*(HANDLE*)(X4P(PPAR_READERS_EVENT)));
}
/* UpdateBatch's tail once per recorded batch (0xeaee60..0xeaee9e): the barrier count down, released at 0. */
static void ppar_barrier(unsigned char *manager,unsigned batches) {
    CRITICAL_SECTION *lock=(CRITICAL_SECTION*)(manager+PPAR_M_LOCK);
    EnterCriticalSection(lock);
    for(unsigned b=0;b<batches;b++) {
        LONG *jobs=(LONG*)(manager+PPAR_M_JOBS);
        if(*jobs && !--*jobs) ReleaseSemaphore(*(HANDLE*)(manager+PPAR_M_BARRIER),1,NULL);
    }
    LeaveCriticalSection(lock);
}
/* A pass the walk could not lay out (a table too small, a list it could not read): run as the inline mode runs it, on this
 * thread, batch after batch with X4's own UpdateBatch (its tail counts the barrier down), each list spliced after its
 * batch. The same simulation; counted (inline=), no stop. */
typedef void (*ppar_update_fn)(void *manager,void *list,void *batch,unsigned char kind);
static ppar_update_fn ppar_update_override;   /* tests only: replaces UpdateBatch */
static uint64_t ppar_inline_passes;
static void ppar_run_inline(unsigned char *manager,unsigned n) {
    unsigned char *tls=ppar_tls_here();
    if(!tls || !ppar_task_heads) {ppar_fail("inline");ppar_barrier(manager,n);return;}
    ++ppar_inline_passes;
    if(ppar_keyed) ppar_fail("keyed_inline");
    ppar_update_fn update=ppar_update_override?ppar_update_override:(ppar_update_fn)(void*)(X4P(0xeaecc0u));
    for(unsigned b=0;b<n;b++) {
        ppar_job *j=&ppar_jobs[b];ppar_node *s=&ppar_task_heads[b];s->next=s->prev=s;
        ppar_list list={s,0};
        uint64_t saved_time,saved_previous,saved_rng,zero=0,key=lockstep_seed(TRAVEL_DOMAIN,stats.issued,j->ordinal,0,0,0);
        uint32_t saved_view,zero_view=0;
        memcpy(&saved_time,tls+0x300,8);memcpy(&saved_previous,tls+0x328,8);memcpy(&saved_rng,tls+0x318,8);memcpy(&saved_view,tls+0x314,4);
        __try {
            memcpy(tls+0x300,&zero,8);memcpy(tls+0x328,&zero,8);memcpy(tls+0x314,&zero_view,4);memcpy(tls+0x318,&key,8);
            update(manager,&list,j->batch+8,j->batch[0]);
        } __finally {
            memcpy(tls+0x300,&saved_time,8);memcpy(tls+0x328,&saved_previous,8);memcpy(tls+0x314,&saved_view,4);memcpy(tls+0x318,&saved_rng,8);
        }
        CRITICAL_SECTION *lock=(CRITICAL_SECTION*)(X4P(PPAR_CMDQ_LOCK));ppar_list *queue=(ppar_list*)(X4P(PPAR_CMDQ));
        EnterCriticalSection(lock);InterlockedExchange((volatile LONG*)(X4P(PPAR_CMDQ_DIRTY)),1);
        if(list.size) {
            ppar_node *mine=list.head,*first=mine->next,*last=mine->prev,*end=queue->head,*tail=end->prev;
            tail->next=first;first->prev=tail;last->next=end;end->prev=last;mine->next=mine->prev=mine;queue->size+=list.size;
        }
        LeaveCriticalSection(lock);
    }
    ppar_last_tick=stats.issued;++ppar_passes;ppar_batches+=n;
}
/* RunPass's barrier wait, on the pathing thread, the manager's lock left: run the recorded pass, then wait as X4 does. */
static int ppar_pass(unsigned char *manager);
static void ppar_run_pass(void) {
    unsigned n=ppar_count;ppar_pass_open=0;ppar_count=0;ppar_pass_batches=n;
    if(!n) return;
    ppar_pass(*(unsigned char**)(X4P(PPAR_MANAGER)));
}
/* The pass over ppar_jobs' ppar_pass_batches batches. lockstep_path_pass.h's (ppass_manager): 0 when it did not run (nothing
 * updated, the write lock still held), else 1 with the write lock held again. */
static int ppar_pass(unsigned char *manager) {
    const unsigned n=ppar_pass_batches;const int own_pass=ppass_manager!=NULL;
    LARGE_INTEGER t0,t1,t2,t3,t4;QueryPerformanceCounter(&t0);
    memcpy(&ppar_dt,manager+PPAR_M_DT,4);memcpy(&ppar_time,manager+PPAR_M_TIME,8);
    if(!ppar_tables() || !ppar_walk_lists()) {if(own_pass) return 0;ppar_run_inline(manager,n);return 1;}
    /* The helpers are queued before the key stage, so they share it; groups follow once the pathing thread built them. */
    ppar_token *t=ppar_token_take();
    InterlockedExchange(&t->next,0);InterlockedExchange(&t->done,0);InterlockedExchange(&t->total,0);
    InterlockedExchange(&t->key_next,0);InterlockedExchange(&t->key_done,0);InterlockedExchange(&t->key_fault,0);
    InterlockedExchange(&t->tail_next,0);InterlockedExchange(&t->tail_done,0);InterlockedExchange(&t->tail_chunks,0);InterlockedExchange(&t->own,own_pass);
    const LONG chunks=(LONG)((ppar_ntasks+ppar_key_chunk-1u)/ppar_key_chunk);
    InterlockedExchange(&t->key_chunks,chunks);InterlockedExchange64(&t->pass,(LONG64)ppar_passes+1);
    InterlockedExchange64(&ppar_job_us_acc,0);
    MemoryBarrier();InterlockedExchange(&t->phase,PPAR_PHASE_KEYS);
    LONG64 starts=InterlockedCompareExchange64(&ppar_helper_starts,0,0);
    unsigned want=ppar_ntasks>1?ppar_ntasks-1:0;
    unsigned helpers=t==&ppar_tokens[PPAR_TOKENS]?0:(ppar_helpers<want?ppar_helpers:want),queued=0;
    for(unsigned h=0;h<helpers;h++) {
        memset(ppar_payload,0,sizeof(ppar_payload));
        *(void**)ppar_payload=t;*(void**)(ppar_payload+8)=(void*)ppar_helper;
        InterlockedIncrement(&t->refs);
        int r=ppar_queue_override?ppar_queue_override(*(void**)(X4P(PPAR_JTM)),X4P(TRAVEL_JOB_THUNK),ppar_payload,1,0):
            ((travel_queue_fn)(X4P(TRAVEL_QUEUE)))(*(void**)(X4P(PPAR_JTM)),X4P(TRAVEL_JOB_THUNK),ppar_payload,1,0);
        if(r<0) {InterlockedDecrement(&t->refs);InterlockedIncrement64(&ppar_queue_refused);break;}
        ++queued;
    }
    if(!own_pass && ppar_lists_event) SetEvent(ppar_lists_event);
    LARGE_INTEGER k0,k1;QueryPerformanceCounter(&k0);
    ppar_keys_work(t);
    for(unsigned spins=0;InterlockedCompareExchange(&t->key_done,0,0)<chunks;spins++) {if(spins<256) YieldProcessor();else SwitchToThread();}
    QueryPerformanceCounter(&k1);ppar_last_keys_us=ppar_us(k0,k1);ppar_sum_keys_us+=ppar_last_keys_us;
    const int fault=InterlockedCompareExchange(&t->key_fault,0,0)!=0;
    if((own_pass && !ppass_keyed(fault)) || fault || !ppar_walk_finish()) {   /* the groups are always built: the last is never an own pass's */
        /* Release the helpers with nothing to do, then the pass as the inline mode runs it (an own pass: as X4 does). */
        if(fault) ppar_stage="keys_fault";
        MemoryBarrier();InterlockedExchange(&t->phase,own_pass?PPAR_PHASE_TAIL:PPAR_PHASE_GROUPS);InterlockedDecrement(&t->refs);
        ppar_last_helpers=queued;
        if(own_pass) return 0;
        ppar_run_inline(manager,n);return 1;
    }
    if(own_pass && ppar_lists_event) SetEvent(ppar_lists_event);   /* no agent moves to another batch any more */
    ppar_make_schedule(ppar_order);
    QueryPerformanceCounter(&t1);
    ppar_readers_enter();
    InterlockedExchange(&t->total,(LONG)ppar_ngroups);MemoryBarrier();InterlockedExchange(&t->phase,PPAR_PHASE_GROUPS);
    pdock_own_thread=1;unsigned own=ppar_work(t);pdock_own_thread=0;InterlockedExchangeAdd64(&ppar_own_groups,own);
    QueryPerformanceCounter(&t2);
    for(unsigned spins=0;InterlockedCompareExchange(&t->done,0,0)<(LONG)ppar_ngroups;spins++) {
        if(spins<256) YieldProcessor();else SwitchToThread();
    }
    QueryPerformanceCounter(&t3);
    ppar_last_joined=(uint64_t)(InterlockedCompareExchange64(&ppar_helper_starts,0,0)-starts);
    ppar_readers_leave();
    pdock_after_pass(ppar_ntasks);
    if(!ppar_walk_check()) ppar_fail("batch_changed");
    ppar_splice_all();
    ppar_deal_write();
    for(unsigned b=0;b<n;b++) if(ppar_jobs[b].cursor_after) *(unsigned char**)(ppar_jobs[b].batch+0x18)=ppar_jobs[b].cursor_after;
    if(!own_pass) ppar_barrier(manager,n);
    else {
        LARGE_INTEGER u0,u1;QueryPerformanceCounter(&u0);
        ppass_upgrade(manager+0x40u);   /* RunPass's write lock for its last walk; left by ppass_run */
        InterlockedExchange(&t->tail_chunks,chunks);MemoryBarrier();InterlockedExchange(&t->phase,PPAR_PHASE_TAIL);
        ppar_tail_work(t);
        for(unsigned spins=0;InterlockedCompareExchange(&t->tail_done,0,0)<chunks;spins++) {if(spins<256) YieldProcessor();else SwitchToThread();}
        QueryPerformanceCounter(&u1);ppass_tail_us=ppar_us(u0,u1);ppass_sum_tail_us+=ppass_tail_us;
    }
    InterlockedDecrement(&t->refs);
    QueryPerformanceCounter(&t4);
    ppar_last_helpers=queued;
    ppar_last_walk_us=ppar_us(t0,t1);ppar_last_pass_us=ppar_us(t1,t3);ppar_last_wait_us=ppar_us(t2,t3);ppar_last_splice_us=ppar_us(t3,t4);
    ppar_last_job_us=(uint64_t)InterlockedCompareExchange64(&ppar_job_us_acc,0,0);
    ppar_sum_walk_us+=ppar_last_walk_us;ppar_sum_pass_us+=ppar_last_pass_us;ppar_sum_wait_us+=ppar_last_wait_us;
    ppar_sum_splice_us+=ppar_last_splice_us;ppar_sum_job_us+=ppar_last_job_us;if(ppar_last_pass_us>ppar_max_pass_us) ppar_max_pass_us=ppar_last_pass_us;
    if(ppar_alts || ppar_now) {
        const uint64_t us=ppar_us(t0,t4);const unsigned a=ppar_alt_now(),turn=ppar_now?(unsigned)(stats.issued%ppar_now):PPAR_KEYED_MAX;
        ++ppar_alt_passes[a];ppar_alt_us[a]+=us;ppar_alt_full[a]+=ppar_last_full;if(us>ppar_alt_max[a]) ppar_alt_max[a]=us;
        if(turn<PPAR_KEYED_MAX) {ppar_turn_us[turn]+=us;ppar_turn_full[turn]=ppar_last_full;}
    }
    ++ppar_passes;ppar_batches+=n;ppar_last_tick=stats.issued;if(!InterlockedCompareExchange64(&ppar_failures,0,0)) ppar_stage="done";
    /* The travel module's join timing (lockstep_gate.c path_release): head to the dispatch, span of the tasks, job time. */
    travel_tick=stats.issued;travel_first_qpc=(uint64_t)t1.QuadPart;travel_last_qpc=(uint64_t)t4.QuadPart;travel_last_us=ppar_last_job_us;
    if(ppar_last_job_us>travel_max_us) travel_max_us=ppar_last_job_us;
    return 1;
}
static DWORD WINAPI ppar_wait(HANDLE handle,DWORD milliseconds) {
    if(ppar_pass_open) ppar_run_pass();
    return WaitForSingleObject(handle,milliseconds);
}
/* ---- the patch ---- */
static int ppar_disp_fits(unsigned site_end,const unsigned char *target) {
    intptr_t d=(intptr_t)target-(intptr_t)(X4P(site_end));return d>=INT32_MIN && d<=INT32_MAX;
}
static unsigned char *ppar_page_near(void) {
    uintptr_t at=(uintptr_t)(X4P(PPAR_WAIT_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,PPAR_PAGE_SIZE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            if(ppar_disp_fits(PPAR_WAIT_SITE+6,p)) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int ppar_swap8(unsigned site,uint64_t expected,uint64_t value) {
    DWORD old,ignored;if(!VirtualProtect(X4P(site),8,PAGE_EXECUTE_READWRITE,&old)) return 0;
    uint64_t actual=(uint64_t)InterlockedCompareExchange64((volatile LONG64*)(X4P(site)),(LONG64)value,(LONG64)expected);
    VirtualProtect(X4P(site),8,old,&ignored);FlushInstructionCache(GetCurrentProcess(),X4P(site),8);return actual==expected;
}
/* ---- original-byte view (lockstep_gate.c fp_patch_view) ---- */
static int ppar_overlaps(const void *source,size_t bytes) {
    if(!ppar_wait_installed || !image || !source || !bytes) return 0;
    const unsigned char *p=source;
    return p<X4P(PPAR_WAIT_WORD)+8 && p+bytes>X4P(PPAR_WAIT_WORD);
}
static void ppar_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!ppar_overlaps(source,bytes)) return;
    const unsigned char *p=source,*at=X4P(PPAR_WAIT_WORD),*ours=(const unsigned char*)&ppar_wait_patched,*original=(const unsigned char*)&ppar_wait_original;
    size_t lo=at<p?(size_t)(p-at):0,hi=at+8>p+bytes?(size_t)(p+bytes-at):8;
    unsigned char *c=(unsigned char*)copy+(at+lo-p);
    if(!memcmp(c,ours+lo,hi-lo)) memcpy(c,original+lo,hi-lo);
}
static int ppar_pins(void) {
    return hash_ok(X4P(0xeae9b2),0x21,"c56392f7c8b27f2f94479e34db12b5e44b6be120226d3791e9c847c59daa34ff") &&   /* the barrier wait */
        hash_ok(X4P(0xeaecc0),0xb0,"b83d2ecd5752c4ae0de3a7e250064a720a983b3bd427bc530baeceaba558922f") &&    /* UpdateBatch to the agent call */
        hash_ok(X4P(0xeaed74),0x32,"43bec30b2b75922e98319ab9f52ace80e449e1f92389f668f629301a29921e05") &&    /* .. to the budget block */
        hash_ok(X4P(0xeaee09),0xcc,"b8d49b105a37822e560cf00fa4ad750cbac19ba3143bff5b664e49883a51f3fd") &&    /* its tail: barrier, readers */
        hash_ok(X4P(0xe9189d),89,"16bd114b404ed99f27ca3953c15fde2ca6bb44881a6645b437cfec9e5711db8a");        /* the formation reads (+0xf20, +0x48) */
}
static int ppar_owned(void) {
    if(!ppar_installed) return 1;
    if(ppar_wait_installed && *(volatile uint64_t*)(X4P(PPAR_WAIT_WORD))!=ppar_wait_patched) return 0;
    if(ppar_page && *(void*volatile*)ppar_page!=(void*)ppar_wait) return 0;
    return 1;
}
/* Main-thread tick check; any failure stops the gate with reason 242. */
static int ppar_check(void) {
    if(!ppar_installed) return 1;
    if(InterlockedCompareExchange64(&ppar_failures,0,0)) return 0;
    if(!ppar_owned()) {ppar_fail("site_changed");return 0;}
    if(!ppass_owned()) {ppar_fail("pass_site");return 0;}   /* lockstep_path_pass.h */
    return 1;
}
static void ppar_restore(void) {
    if(!ppar_installed) return;
    InterlockedExchange(&ppar_active,0);
    if(ppar_wait_installed && ppar_swap8(PPAR_WAIT_WORD,ppar_wait_patched,ppar_wait_original)) ppar_wait_installed=0;
    ppar_restored=!ppar_wait_installed;
    if(ppar_restored) ppar_installed=0;
}
/* The original read and the patched word made (the page's slot holds ppar_wait). 0: the site is not the pinned build's. */
static int ppar_prepare(unsigned char *page) {
    memcpy(&ppar_wait_original,X4P(PPAR_WAIT_WORD),8);
    const unsigned char *w=(const unsigned char*)&ppar_wait_original;
    int32_t iat;memcpy(&iat,w+2,4);
    if(w[0]!=0xff || w[1]!=0x15 || X4P(PPAR_WAIT_SITE)+6+iat!=X4P(PPAR_WAIT_IAT)) {ppar_stage="wait_site";return 0;}
    void *entry=(void*)ppar_wait;memcpy(page,&entry,8);
    ppar_wait_patched=ppar_wait_original;
    int32_t to_slot=(int32_t)((intptr_t)page-(intptr_t)(X4P(PPAR_WAIT_SITE)+6));memcpy((unsigned char*)&ppar_wait_patched+2,&to_slot,4);
    return 1;
}
/* Armed state and the barrier wait re-pointed (ppar_prepare first). */
static int ppar_install(unsigned helpers,int order) {
    ppar_helpers=helpers;ppar_order=order;ppar_pass_open=0;ppar_count=0;ppar_failures=0;
    for(unsigned i=0;i<=PPAR_TOKENS;i++) {ppar_tokens[i].refs=0;ppar_tokens[i].total=0;ppar_tokens[i].next=0;ppar_tokens[i].done=0;}
    ppar_installed=1;ppar_restored=0;
    InterlockedExchange(&ppar_active,1);
    if(!ppar_swap8(PPAR_WAIT_WORD,ppar_wait_original,ppar_wait_patched)) {InterlockedExchange(&ppar_active,0);ppar_installed=0;ppar_stage="wait_cas";return 0;}
    ppar_wait_installed=1;ppar_stage="armed";return 1;
}
/* gate.path_parallel(H, order): the UI thread before the first admitted frame, after the travel module and the budget. */
static int ppar_arm(unsigned helpers,int order) {
    if(ppar_installed) return stats.active && helpers==ppar_helpers && order==ppar_order;
    if(helpers>PPAR_MAX_HELPERS || order<PPAR_ORDER_SIZE || order>PPAR_ORDER_REVERSE) {ppar_stage="value";return 0;}
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {ppar_stage="state";return 0;}
    if(!travel_installed || tsnap_installed || !pbud_installed || (agent_installed && !agent_seeded)) {ppar_stage="needs";return 0;}
    if(!ppar_tables()) {ppar_stage="tables";return 0;}
    if(!ppar_pins()) {ppar_stage="pins";return 0;}
    if(!ppar_page) ppar_page=ppar_page_near();
    if(!ppar_page) {ppar_stage="page";return 0;}
    if(!ppar_prepare(ppar_page)) return 0;
    return ppar_install(helpers,order);
}
/* gate.path_keyed(P, N, every, count, P1, ..): after gate.path_parallel, before the first admitted frame. */
static int ppar_keyed_arm(unsigned period,unsigned deal,unsigned every,const unsigned *alts,unsigned count) {
    static int set;
    if(period>PPAR_KEYED_MAX || count>PPAR_ALTS || (every!=0)!=(count!=0)) return 0;
    for(unsigned i=0;i<count;i++) if(alts[i]>PPAR_KEYED_MAX) return 0;
    if(set && ppar_installed)   /* the UI's reload after the load arms again */
        return stats.active && period==ppar_keyed && deal==ppar_deal_every && every==ppar_alt_every && count==ppar_alts && !memcmp(alts,ppar_alt,sizeof(*alts)*count);
    if(!ppar_installed || !stats.active || !boot_mode || boot_phase || stats.issued) return 0;
    ppar_keyed=period;ppar_deal_every=deal;ppar_alt_every=every;memcpy(ppar_alt,alts,sizeof(*alts)*count);ppar_alts=count;set=1;return 1;
}
/* " keyed=P:period:full:spliced turns=full/us,.. alt=P:passes:full:us:max,.." (nothing while off). */
static size_t ppar_keyed_status(char *out,size_t capacity) {
    size_t n=0;out[0]=0;
    if(!ppar_keyed && !ppar_alts) return 0;
#define PPAR_PUT(...) do {if(n<capacity) {const int w=snprintf(out+n,capacity-n,__VA_ARGS__);n+=w>0?(size_t)w:0;}} while(0)
    PPAR_PUT(" keyed=%u:%u:%u:%u turns=",ppar_keyed,ppar_now,ppar_last_full,ppar_spliced);
    for(unsigned i=0;i<ppar_now && i<PPAR_KEYED_MAX;i++) PPAR_PUT("%s%u/%llu",i?",":"",ppar_turn_full[i],(unsigned long long)ppar_turn_us[i]);
    PPAR_PUT(" alt=");
    for(unsigned i=0;i<(ppar_alts?ppar_alts:1u);i++) {
        const uint64_t p=ppar_alt_passes[i]?ppar_alt_passes[i]:1u;
        PPAR_PUT("%s%u:%llu:%llu:%llu:%llu",i?",":"",ppar_alts?ppar_alt[i]:ppar_keyed,(unsigned long long)ppar_alt_passes[i],
            (unsigned long long)(ppar_alt_full[i]/p),(unsigned long long)(ppar_alt_us[i]/p),(unsigned long long)ppar_alt_max[i]);
    }
#undef PPAR_PUT
    return n<capacity?n:0;
}
static int ppar_status(char *out,size_t capacity) {
    char keyed[512];ppar_keyed_status(keyed,sizeof(keyed));
    char dock[256];if(pdock_status(dock,sizeof(dock))<=0) dock[0]=0;
    int n=snprintf(out,capacity,"armed=%ld installed=%d wait=%d helpers=%u order=%s tick=%llu passes=%llu batches=%llu "
        "agents=%u groups=%u largest=%u members=%llu unmapped=%llu pass_us=%llu job_us=%llu walk_us=%llu splice_us=%llu wait_us=%llu "
        "max_pass_us=%llu queued=%u joined=%llu sum_pass_us=%llu sum_job_us=%llu sum_walk_us=%llu sum_splice_us=%llu sum_wait_us=%llu "
        "own_groups=%lld helper_groups=%lld helper_starts=%lld helper_late=%lld queue_refused=%lld no_token=%u order_hash=%016llx "
        "inline=%llu lists_us=%llu keys_us=%llu groups_us=%llu sum_lists_us=%llu sum_keys_us=%llu sum_groups_us=%llu restored=%d stage=%s "
        "lean=%d hints=%lld hint_bad=%lld%s%s failures=%lld",
        ppar_active,ppar_installed,ppar_wait_installed,ppar_helpers,ppar_order_names[ppar_order>=0 && ppar_order<3?ppar_order:0],
        (unsigned long long)ppar_last_tick,(unsigned long long)ppar_passes,(unsigned long long)ppar_batches,
        ppar_ntasks,ppar_last_groups,ppar_last_largest,(unsigned long long)ppar_last_members,(unsigned long long)ppar_last_unmapped,
        (unsigned long long)ppar_last_pass_us,(unsigned long long)ppar_last_job_us,(unsigned long long)ppar_last_walk_us,
        (unsigned long long)ppar_last_splice_us,(unsigned long long)ppar_last_wait_us,(unsigned long long)ppar_max_pass_us,
        ppar_last_helpers,(unsigned long long)ppar_last_joined,
        (unsigned long long)ppar_sum_pass_us,(unsigned long long)ppar_sum_job_us,(unsigned long long)ppar_sum_walk_us,
        (unsigned long long)ppar_sum_splice_us,(unsigned long long)ppar_sum_wait_us,(long long)ppar_own_groups,(long long)ppar_helper_groups,
        (long long)ppar_helper_starts,(long long)ppar_helper_late,(long long)ppar_queue_refused,ppar_no_token,
        (unsigned long long)ppar_last_hash,(unsigned long long)ppar_inline_passes,(unsigned long long)ppar_last_lists_us,
        (unsigned long long)ppar_last_keys_us,(unsigned long long)ppar_last_groups_us,(unsigned long long)ppar_sum_lists_us,
        (unsigned long long)ppar_sum_keys_us,(unsigned long long)ppar_sum_groups_us,ppar_restored,ppar_stage,
        lean_mode,(long long)ppar_hints,(long long)lean_hint_bad,keyed,dock,(long long)(ppar_failures+lean_hint_bad));
    return n>0 && (size_t)n<capacity?n:0;
}
