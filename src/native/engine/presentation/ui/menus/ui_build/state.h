/* UI build, part: the two pinned plot functions, the functions of other modules this one calls,
 * the state; a refusal, and the open batch emptied. */

/* ---- The pins ---- */

/* GetBuildPlotSize and GetBuildPlotCenterOffset, pinned. */
static const struct {
    unsigned rva, size;
    const char *sha;
} uibuild_pin_table[] = {
        {UIBUILD_PLOT_SIZE, 0xa4,
         "6128e55da7880a565acf5cdcf118040db98e9064462b36a03f32c0fdab4cdfdb"}, /* GetBuildPlotSize: hidden pointer, station */
        {UIBUILD_PLOT_CENTER, 0x9d,
         "532c9825a60c284002e7dfa97e90b1cdfb790f3044bfb2efe1255ca7a7dfcc60"}, /* GetBuildPlotCenterOffset */
};

/* ---- Functions of other modules, defined further down the unit ---- */

/* presentation/ui/menus/ui_trade.h: the trade family's faction scope and owners. */
static int uitrade_wanted(void);
static int uitrade_scope_enter(unsigned slot);
static int uitrade_scope_leave(void);
static void *uitrade_slot_faction(unsigned slot);
static void *uitrade_owner(void *object);
static void *volatile *uitrade_player_faction(void);
/* players/missions/mission_owners.h: slot k's own call scope. */
static int mpp_call_enter(unsigned k);
static int mpp_call_leave(unsigned k);
/* presentation/ui/menus/ui_construct.h: the station plans, included at the end. */
static uint64_t uicons_rx_base(void);
static uint64_t uicons_apply(unsigned slot, uint64_t container, const char **skip, int *ran);
static volatile uint64_t *uicons_cid_counter(void);
static void uicons_reset(void);
static int uicons_pins(void);
static void uicons_bind_image(void);

/* ---- State ---- */

/* Arming: the UI thread at arming. uibuild_faction_id is slot k's faction ID, the identity plan's:
 * ReserveBuildPlot names its faction by ID. */
static int uibuild_armed, uibuild_factions;
static const char *uibuild_arm_why = "-";
static unsigned short uibuild_guard_of[UIBUILD_CLAIMS]; /* the guard table's index of each claim */
static const uibuild_claim *uibuild_claim_at[UIGUARD_MAX];
static char uibuild_faction_id[PILOT_SLOTS][UIBUILD_FACTION_ID + 1];
/* X4's functions: where a claimed function is (tests: stand-ins), and the plot's size and centre. */
static struct {
    void *(*entry)(unsigned claim); /* where a claimed function is (tests: stand-ins) */
    uibuild_coord_fn plot_size, plot_center; /* GetBuildPlotSize, GetBuildPlotCenterOffset */
} uibuild_fn;
/* Refusals: the capture writes the ring on the UI thread, the Lua surface drains it. */
static uibuild_refusal uibuild_ring[UIBUILD_RING];
static unsigned uibuild_ring_head, uibuild_ring_tail;
/* Counters of the status row: interlocked. The plan commit's counts (ui_construct.h) live here too: captured
 * and refused at the capture; ran, X4 kept a task, skipped at the apply. */
static volatile LONG64 uibuild_captured, uibuild_refused, uibuild_batches_out, uibuild_parts_out,
        uibuild_dropped, uibuild_parts_in, uibuild_torn, uibuild_batches_in, uibuild_records_ran,
        uibuild_records_skipped, uibuild_lua_records, uibuild_checks;
static volatile LONG64 uicons_captured, uicons_refused, uicons_ran, uicons_valid, uicons_skipped,
        uicons_cid_rewound, uicons_cid_rewinds;
static const char *uicons_last_why = "-";
static volatile LONG64 uibuild_own_scopes;
/* The open batch of this client's slot, the record being written and the predicted tokens: the UI thread at
 * the capture, the probe's frame at the flush. */
static unsigned char uibuild_open[UIBUILD_BATCH_MAX];
static unsigned uibuild_open_length, uibuild_open_records, uibuild_open_strings;
static unsigned char uibuild_open_claim[UIBUILD_RECORDS_MAX]; /* 1 + claim index, 0 a Lua record */
static unsigned uibuild_open_string_at[UIBUILD_STRINGS_MAX]; /* each literal's place in the pool */
static char uibuild_open_pool[UIBUILD_BATCH_MAX];
static unsigned uibuild_open_pool_length;
static unsigned char uibuild_seq; /* the open batch's sequence */
static int uibuild_flushing;
static unsigned char uibuild_record_buffer[UIBUILD_BATCH_MAX];
static char uibuild_record_pool[UIBUILD_BATCH_MAX];
static uint64_t uibuild_tokens[UIBUILD_RECORDS_MAX];
/* Test seams: slot k's own scope in place of mission_owners.h's. */
static int (*uibuild_own_enter)(unsigned k), (*uibuild_own_leave)(unsigned k);
/* Received batches per slot and the frame's receipt: the frame thread at the apply. */
static uibuild_rx uibuild_rx_slot[PILOT_SLOTS];
static uint64_t uibuild_frame_tick, uibuild_frame_hash;
static unsigned uibuild_frame_batches;
static __attribute__((aligned(16))) unsigned char uibuild_arena[UIBUILD_BATCH_MAX * 4];
static unsigned uibuild_arena_used;
/* ui_construct.h's switches, defined here because this family's rows read them first: the construction ID
 * counter is kept canonical; its pins held and its functions are bound. */
static int uicons_cid_on;
static int uicons_ready;

/* ---- Refusals and the open batch ---- */

/* A refusal: counted, and into the ring when it has room. */
static void uibuild_note(const char *what, const char *why) {
    InterlockedIncrement64(&uibuild_refused);
    if (!strcmp(what, UIBUILD_PLAN_CLAIM)) {
        InterlockedIncrement64(&uicons_refused);
        uicons_last_why = why;
    }
    if (uibuild_ring_head - uibuild_ring_tail >= UIBUILD_RING) {
        return;
    }
    uibuild_refusal *r = &uibuild_ring[uibuild_ring_head % UIBUILD_RING];
    r->tick = stats.issued;
    r->what = what;
    r->why = why;
    ++uibuild_ring_head;
}
/* The open batch emptied. */
static void uibuild_reset_open(void) {
    uibuild_open_length = uibuild_open_records = uibuild_open_strings = uibuild_open_pool_length = 0;
    memset(uibuild_open_claim, 0, sizeof(uibuild_open_claim));
}
