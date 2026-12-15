/* Render display, part: the X4 facts, the tuning and the types of every part, gathered from
 * their sections in order; it defines no variable and no function. */

/* ---- X4 facts and tuning ---- */

#define RDISP_STOP_REASON 183u
#define RDISP_VIEW_INDEX 0x38f4ee0u      /* the MoveWorker's read bank (0x979ef0, 0x3de630) */
#define RDISP_UNIVERSE 0x3d198f8u
#define RDISP_CAMERA 0x3d0u
#define RDISP_TABLE 0x30u
#define RDISP_TABLE_STRIDE 0x2b0u
#define RDISP_TABLE_ENTRIES 0x10u
#define RDISP_TABLE_CAPACITY 0x290u
#define RDISP_TABLE_COUNT 0x2a0u
#define RDISP_TABLE_INLINE 8u
#define RDISP_ENTRY 0x50u
#define RDISP_ENTRY_POSE 0x10u
#define RDISP_EYE 0x890u
#define RDISP_EYE_BYTES 0x40u
#define RDISP_CAMERA_BLOCKS 0x8e8u       /* the camera's view-block cache in use (cleared by 0x97a160) */
#define RDISP_VC 0xe0u
#define RDISP_VC_STRIDE 0x80u
#define RDISP_VC_CHILDREN 0x10u
#define RDISP_VC_BLOCK 0x28u
#define RDISP_BLOCK_BYTES 0x70u
#define RDISP_ID 0x08u
#define RDISP_CLASS_SLOT 0x11e8u
#define RDISP_ZONE_CLASS 0x6d
#define RDISP_ITEMS 4096u
#define RDISP_HASH_BITS 13u
#define RDISP_HASH (1u << RDISP_HASH_BITS)
#define RDISP_CHAIN_MAX 24u
#define RDISP_OVERRIDES 4u
#define RDISP_SNAP_POSITION 1000.0       /* m per step */
#define RDISP_SNAP_ANGLE 0.5             /* rad per step */
#define RDISP_ROWS 1024u
#define RDISP_BUCKETS 8u
enum {
    RDISP_OFF,
    RDISP_EXTRAPOLATE,
    RDISP_INTERPOLATE
};
typedef struct {
    double r[9], t[3];
} rdisp_xf;   /* p_parent = p_local R + t; R's rows are the local axes */
typedef struct {
    unsigned char *object, *block, *parent;
    uint64_t id;
    float pose[16];                             /* the block's first 64 bytes at the step */
    double dp[3], w[3];                          /* motion N-1 -> N: translation, local rotation vector */
    unsigned char motion, moved, snap, other,
            fresh; /* other: no ship (render_ahead.h asked once); fresh: not there a step ago */
    unsigned short ahead; /* its place there (+1): drawn ahead of the simulation */
} rdisp_item;
typedef struct {
    unsigned char *slot, *engine, *mine;
} rdisp_swap;
typedef struct {
    void *object;
    float pose[12];
} rdisp_override_entry;
typedef struct {
    uint64_t n;
    double sum, max;
    uint64_t bucket[RDISP_BUCKETS];
} rdisp_stat;
typedef struct {
    uint64_t seq, tick, wall_ms;
    double s, cam_rad, cam_m, disp_m;
    unsigned kind, moved, swapped, stale, table;
} rdisp_row;

/* ---- A camera's view bank written for one slot 10 call; the universe's cameras ---- */

/* The mark: a bank as written, to tell at the end of the call whether it is still ours (bank.h). */
typedef struct {
    unsigned char *camera, *entries, *anchor;
    unsigned bank, count;
    unsigned char bytes[RDISP_CHAIN_MAX * RDISP_ENTRY];
} rdisp_mark;
#define RDISP_CAMERA_LIST 0x2c0u /* the universe's cameras (pointers) */
#define RDISP_CAMERA_LIST_COUNT 0x3c0u
#define RDISP_CAMERA_LIST_MAX 32u

/* ---- The walking camera ---- */

#define RDISP_WALK_SNAP_M 2.0 /* m per step: a placement, not a walk */

/* ---- The step's sample: the reaches of the clearance test (rdisp_clear_of) ---- */

#define RDISP_REACH_STATION 12000.0
#define RDISP_REACH_STORAGE 6000.0
#define RDISP_REACH_XL 2500.0
#define RDISP_REACH_L 1500.0

/* ---- Stage 3 beyond and below the camera's zone ---- */

#define RDISP_FAR_M 30000.0
#define RDISP_FAR_ZONE_M 300000.0
#define RDISP_FAR_ZONES 256u
#define RDISP_FAR_WALK 8192u
#define RDISP_NEAR_PER 1024u

/* ---- The display clock ---- */

enum {
    RDISP_CLOCK_GAP,
    RDISP_CLOCK_STEADY,
    RDISP_CLOCK_SMOOTH,
    RDISP_CLOCK_AUTO,
    RDISP_CLOCK_BEST
};
#define RDISP_CLOCK_TARGET 0.5
#define RDISP_CLOCK_GAIN 0.02
#define RDISP_SMOOTH_GAIN 0.04

/* ---- The frames as shown (RENDER_PACE) ---- */

#define RPACE_QUEUE 16u
#define RPACE_BINS 128u /* 1/32 step a bin, 0..4 steps; the last bin holds the rest */
#define RPACE_GAP_MS 250u
enum {
    RPACE_KIND_STEP,
    RPACE_KIND_RENDER,
    RPACE_KIND_MID,
    RPACE_KINDS
};
typedef struct {
    double d;
    int64_t est;
    int kind, has_alt;
    double alt[2];
    uint64_t tick;
    wsm_item eye;
} rpace_item;

/* Presentation samples the clock before prediction. The offset is zero outside a walking frame. */
static struct {
    int armed;
    double shift;
} rdisp_walk;
#define wsm_armed rdisp_walk.armed
#define fpred_shift rdisp_walk.shift
static void wsm_clock(uint64_t n, double s, int64_t at, int64_t unit);
static double wsm_shift(void);
static void wsm_item_pose(void);
static void wsm_item_open(wsm_item *eye, int kind);
static void wsm_present(const wsm_item *eye, double d, uint64_t tick, int64_t now, int64_t step);
typedef struct {
    uint64_t n, stalls, hist_a[RPACE_BINS + 1], hist_r[RPACE_BINS + 1];
    double sum_a, sum_a2, sum_i, sum_j2;
} rpace_stat;

/* ---- The other cameras ---- */

#define RDISP_OTHERS 8u
typedef struct {
    unsigned char *camera, *entries;
    unsigned first, count;
    int eye;
    rdisp_mark mark;
    unsigned char saved[RDISP_CHAIN_MAX][64], written[RDISP_CHAIN_MAX][64], eye_bytes[RDISP_EYE_BYTES];
} rdisp_other;
