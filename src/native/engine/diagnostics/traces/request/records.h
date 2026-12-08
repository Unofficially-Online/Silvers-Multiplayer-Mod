/* Request observer, part: the records, the admission lock and the counts. */

/* ---- Records ---- */

#define REQUEST_OPTION (1ULL << 52)
#define REQUEST_CAPACITY 16384u
#define REQUEST_SCOPE_CAPACITY 2048u
#define REQUEST_QUEUE_CAPACITY 16u
typedef struct {
    unsigned queue_count[2], queue_capacity[2], unknown_refs, resource_refs;
    unsigned read_bank, write_bank, model_rva, model_present, solver_present;
    /* In the queue copies an entry's vtable is an RVA, its runtime ID a saved ID, its resource a flag. */
    unsigned char queue[2][REQUEST_QUEUE_CAPACITY * 0x90];
    /* The raw banks keep this PC's references and padding: private data, not portable input. */
    unsigned char banks[0x340], params[0x140], model_state[16];
    void *model, *solver; /* compared, never exported */
    uintptr_t queue_bounds[2][3]; /* to catch a race, never exported */
} request_snapshot;
typedef struct {
    uint64_t tick, owner, ordinal;
    unsigned actor, role, valid, requests, model_same, solver_same, other_requests, other_first_caller;
    request_snapshot state[2];
    volatile LONG ready;
} request_scope_event;
typedef struct {
    uint64_t tick, owner, agent_ordinal, ordinal, caller, value, epsilon;
    unsigned actor, role, group, axis, valid;
    unsigned char targets[2][48], dirty[2][2], gains[48], solver_state[20], model_state[16], params[0x140],
            configuration[16];
    volatile LONG ready;
} request_event;

/* ---- State ---- */

/* One record per reserved index, written by the thread that reserved it; ready when complete. */
static request_event request_events[REQUEST_CAPACITY];
static request_scope_event request_scopes[REQUEST_SCOPE_CAPACITY];
/* Interlocked counts; request_open, request_peak, request_restore_open and request_closing under the lock. */
static volatile LONG request_count, request_scope_count, request_failures, request_excluded, request_open;
static SRWLOCK request_admission_lock = SRWLOCK_INIT;
static LONG request_peak, request_restore_open;
static int request_closing;
/* The patch: UI thread at install and stop; request_installed also under the lock. */
static int request_installed, request_restored;
static uint64_t request_original_word, request_patched_word, request_enabled_tick;
static __thread request_agent_scope *request_current_agent; /* the innermost open scope of this thread */
typedef struct {
    uint64_t tick, ordinal;
    volatile LONG busy;
} request_owner;
/* Actors 1..12: busy by compare-and-swap, the rest by the scope that holds it. */
static request_owner request_owners[12];
