/* Path transforms, part: X4 facts, sites, modes, limits and state. */

/* ---- X4 facts ---- */

#define PTF_HIER 0x3dde10u
#define PTF_HIER_SIZE 0x811u
#define PTF_HIER_SHA "3b757e4ac925248a081c1a675a3491b28a368289fb7434ced473c75dd073d0eb"
#define PTF_GTR X4_RVA_COMPONENT_TRANSFORM_RELATIVE_TO
#define PTF_GTR_SIZE 0x465u
#define PTF_GTR_SHA "6e28847e1ab6eb2e206ec564645b32dee94a0fdd2eefe0884bdedad46da1ad90"
#define PTF_WALK 0xe8a110u
#define PTF_WALK_SIZE 0x383u
#define PTF_WALK_SHA "39ddd07f5a13f364e7931d8795985f638fb050e9e29d4173c7e4a403bfbbfdfa"
#define PTF_MANAGER X4_RVA_PATHING_MANAGER_INSTANCE   /* the PathingManager */
#define PTF_PASS_TIME X4_OFF_PATHING_MANAGER_PASS_TIME /* manager+0x200: the pass's game time (double) */
#define PTF_NAV_VTABLE X4_RVA_NAVIGATION_CONTROLLER_VTABLE
#define PTF_TLS_VIEW X4_OFF_THREAD_STATE_VIEW_SELECTOR
#define PTF_PARENT X4_OFF_COMPONENT_PARENT
#define PTF_CONTROLLER X4_OFF_POSITIONAL_MOVEMENT_CONTROLLER
#define PTF_CLASS_SLOT 0x11e8u /* IsOfClass(int) */
#define PTF_CLASS_OBJECT 0x49 /* the class 0xf231e0 stops at: an object with a controller */
/* the bank index a thread without a view reads */
#define PTF_PUBLISHED_BANK X4_RVA_COMPONENT_VIEW_CACHE_INDEX
#define PTF_PUBLISHED_PARENT 0xe0u /* + bank * 0x80: the published parent */
#define PTF_BANK_INDEX 0x38f4ee4u /* g_PathingStateBufferIndex: the read bank */
typedef void *(*ptf_hier_fn)(void *, float *, void *, uint64_t);
typedef void (*ptf_gtr_fn)(void *, float *, double, void *, unsigned char);
typedef char (*ptf_class_fn)(void *, int);
typedef void (*ptf_walk_fn)(float *, void *, void **, void **);

/* ---- Sites, modes and limits ---- */

#define PTF_DEPTH 32u
#define PTF_SITES 7u
/* 5, 6: the steering step's dock sites; spans of spaces and parts are diverted too */
#define PTF_SITE_DOCK 5u
#define PTF_SITE_FORMATION 4u
#define PTF_RING 4096u
#define PTF_ROWS_PER_TICK 256u
#define PTF_STOP_REASON 180u /* 179 fp redirect */
/* native_gate_path_transforms. */
enum {
    PTF_OFF,
    PTF_SIM,
    PTF_OBSERVE,
    PTF_ALL
};
/* The seven calls of the hierarchy transform: five in the pathing code, two in the Steering step. */
static const struct {
    uint32_t site;
    const char *name;
} ptf_sites[PTF_SITES] = {{0xe8a221u, "walk"},        {0xe8a416u, "walk_end"},  {0xe8d5eau, "point_space"},
                          {0xe94842u, "agent_space"}, {0xe9a713u, "formation"}, {0xec7cfeu, "dock_point"},
                          {0xec7e1bu, "dock_frame"}};
/* Pinned: the five calls' argument setup outside the walk (pinned whole), the pass time's store and read. */
static const struct {
    uint32_t rva, size;
    const char *sha;
} ptf_pins[7] = {{0xec7cecu, 0x17u, "91dd7f0f0ee28de47dab983b64ffdbafb0085cfd4822d01b0ce5888de99d23c8"},
                 {0xec7e09u, 0x17u, "782801d67c931ef7d5976d0135282bd91004f06f7a8731d9ad607f913b5cf93f"},
                 {0xe8d5dcu, 0x18u, "75692118a89a6db8b99b2dde7b3e44499d4fb01baac1fec01485a98156f982c7"},
                 {0xe94835u, 0x12u, "2334ab86dcfba3ce89d82a2440c24251b4d80934b58ad03e252e19db98235df2"},
                 {0xe9a707u, 0x11u, "a40eb0b04de0975e01a194ad850b2575735d9d111075af12d982af36ceac4c88"},
                 {0xeac058u, 0x37u, "a5c25711b52de8952de8feb587bde3d87496287a827081cec64691712f072d79"},
                 {0xeaed5bu, 0x10u, "179d0a6f39d24ed6350e6308459f7381075a8d99461e62941297eaee8d5a3502"}};

/* ---- State ---- */

/* Test hooks (NULL in the game). */
static ptf_walk_fn ptf_walk_native; /* tests only: replaces 0xe8a110 */
static ptf_hier_fn ptf_hier_native; /* tests only: replaces 0x3dde10 */
static ptf_gtr_fn ptf_gtr_native; /* tests only: replaces 0x3db8a0 */
static unsigned char *ptf_test_tls; /* tests only: the calling thread's TLS block */
static const uint32_t *ptf_test_bank; /* tests only: the bank index */
static const uint32_t *ptf_test_read_bank; /* tests only: the read bank */
/* Set on the UI thread at arm and restore; ptf_done: a bit per patched site. A failed call sets the stage. */
static int ptf_mode, ptf_installed, ptf_restored;
static unsigned ptf_done;
static volatile LONG ptf_active;
static unsigned char *ptf_page;
static const char *ptf_stage = "idle";
/* Interlocked counters of the calls (pathing threads); ptf_tick_rows is reset every gate tick. */
static volatile LONG64 ptf_site_calls[PTF_SITES], ptf_outside, ptf_trivial, ptf_spaces, ptf_diverted,
        ptf_objects, ptf_nav, ptf_not_ancestor, ptf_differs, ptf_failures, ptf_rows, ptf_dropped,
        ptf_tick_rows;
static volatile LONG64 ptf_dock_agents, ptf_siblings, ptf_parent_calls, ptf_parent_differs;
/* The pass time of the last composed call (pathing threads). */
static double ptf_last_time;
static _Thread_local unsigned ptf_dock_depth; /* this thread is inside a dock site's walk */
/* A portable reference: the key of a component or its nearest keyed ancestor, its class, the links walked. */
typedef struct {
    uint64_t key;
    unsigned klass, depth;
} ptf_ref_t;
/* A row of the ring: ready is its index + 1 once written. */
typedef struct {
    volatile LONG64 ready;
    uint64_t tick;
    unsigned site, mode, differs, object;
    ptf_ref_t a, b, obj;
    /* ctrl_vt: the object's controller vtable RVA; in dock and window rows, the thread class. */
    uint32_t ctrl_vt;
    double time;
    float sim[16], native[16];
    /* win: a window row's outcome + 1. dock: 1 a dock row (native[] its inputs), 2 a row naming the ship,
     * 3 a dock gate row. */
    unsigned win;
    ptf_ref_t ship;
    unsigned dock;
} ptf_row_t;
/* What a call did: outcome= in window and dock rows. */
enum {
    PTF_OUT_OUTSIDE,
    PTF_OUT_TRIVIAL,
    PTF_OUT_NAV,
    PTF_OUT_NOT_ANCESTOR,
    PTF_OUT_SPACES,
    PTF_OUT_FAILURE,
    PTF_OUT_OBSERVE,
    PTF_OUT_DIVERTED
};
static const char *const ptf_outcomes[8] = {"outside", "trivial", "nav",     "not_ancestor",
                                            "spaces",  "failure", "observe", "diverted"};
/* Set on the UI thread before arming. */
static uint64_t ptf_window_from, ptf_window_to; /* formation calls of these ticks are rows; 0/0 none */
/* native_gate_path_transforms_rows_all: the window also rows every call left to the published view caches. */
static int ptf_window_all;
/* PTF_RING rows, allocated at arm: written by the pathing threads, read by the UI thread. */
static ptf_row_t *ptf_ring;
/* native_gate_path_transforms_dock_rows: the dock rows, and every row names its ship (set before arming). */
static int ptf_dock_rows;
