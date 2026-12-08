/* Own solver, part: X4 facts, the solver block's layout, records and state. */

/* ---- X4 facts ---- */

#define OSOLV_SITE X4_RVA_PLAYER_CONTROLLER_INTEGRATE_CALL_SOLVE
#define OSOLV_TARGET X4_RVA_MOTION_SOLVER_SOLVE
#define OSOLV_TARGET_SIZE 224u
#define OSOLV_TARGET_SHA "51bfe36495c5f64db4c3c10acd96d19dd5248d0d60f271e12aa3d4829a9e1f28"
#define OSOLV_UPDATE 0xd93440u
#define OSOLV_UPDATE_SIZE 4657u
#define OSOLV_UPDATE_SHA "b6342c28509fe6964c27cea83c31e82867b38b5e20634afafb93d0d38bb4e5af"
/* (sub-object, value, axis, epsilon): a wanted velocity */
#define OSOLV_REQUEST X4_RVA_VELOCITY_CONTROLLER_REQUEST
#define OSOLV_REQUEST_SIZE 214u
#define OSOLV_REQUEST_SHA "ef39acf755eaecacd63bb4b33fe48ad93094952929135412787ef0efe0b3b4b4"
/* floats: the epsilons 0xd90ed0.. and 0xd91da0.. pass */
#define OSOLV_EPS_LINEAR X4_RVA_PLAYER_CONTROLLER_EPSILON_LINEAR_XY
#define OSOLV_EPS_ANGULAR X4_RVA_PLAYER_CONTROLLER_EPSILON_ANGULAR
typedef uint64_t (*osolv_fn)(void *block, void *acceleration, void *local, void *pose, void *velocity);
typedef void (*osolv_request_fn)(void *sub, double value, int axis, double epsilon);

/* ---- The solver block's layout ---- */

#define OSOLV_AT X4_OFF_PLAYER_CONTROLLER_MOTION_SOLVER /* the block in the PlayerController */
#define OSOLV_BYTES 0x18f60u
#define OSOLV_WORDS (OSOLV_BYTES / 8u)
#define OSOLV_ALL (OSOLV_WORDS + 4u) /* and the acceleration argument's 32 bytes */
#define OSOLV_LINEAR 0x6a00u /* the two velocity controllers (axes x y z; pitch yaw roll) */
#define OSOLV_ANGULAR 0x12cd0u
/* in one: 3 rounded and 3 plain wanted velocities, a flag, 3 gains */
#define OSOLV_WANT X4_OFF_VELOCITY_CONTROLLER_WANTED
#define OSOLV_WANT_PLAIN X4_OFF_VELOCITY_CONTROLLER_WANTED_PLAIN
#define OSOLV_WANT_FLAG X4_OFF_VELOCITY_CONTROLLER_CHANGED
#define OSOLV_WANT_GAIN X4_OFF_VELOCITY_CONTROLLER_GAIN
/* the block's limits as X4 last set them (0xd94700): back left down.. x y z each way */
#define OSOLV_LIMITS 0x18e88u
#define OSOLV_LIMITS_TURN 0x18ec4u /* pitch yaw roll */
/* floats, pitch yaw roll each: turning back, turning (OSOLV_LIMITS_TURN), and both accelerations */
#define OSOLV_TURNS 0x18eb8u
#define OSOLV_AGENT 0x40u
#define OSOLV_AGENT_INDEX X4_RVA_PATHING_MANAGER_STATE_BUFFER_INDEX_WRITE /* g_PathingStateBufferIndex2 */

/* ---- Records and state ---- */

#define OSOLV_RING 16u /* steps kept: the horizon is at most OSOLV_RING-2 */
#define OSOLV_DELTAS 768u
#define OSOLV_CHUNK 64u /* words compared at once */
/* One state: the block (its pointers into itself moved to osolv_work's block) and the
 * call's arguments. 102,400 bytes. */
typedef struct {
    __declspec(align(16)) uint64_t words[OSOLV_WORDS];
    float acceleration[8], local[8], pose[16], velocity[8];
} osolv_state;
_Static_assert(sizeof(osolv_state) == 102400u && offsetof(osolv_state, acceleration) == OSOLV_BYTES,
               "the solver's state");
/* What X4 put in between its call of step tick-1 and that of step tick. */
typedef struct {
    uint64_t tick;
    unsigned valid, count, overflow, foreign; /* foreign: 1 the pose, 2 the velocity */
    double foreign_p, foreign_v, foreign_w; /* m, m/s, rad/s */
    float pose[16], velocity[8];
    uint16_t index[OSOLV_DELTAS];
    uint64_t value[OSOLV_DELTAS];
} osolv_delta;
typedef struct {
    uint64_t tick;
    unsigned valid;
    unsigned char *block;
} osolv_note;
typedef struct {
    uint64_t n, exact;
    double sum_p, sum_a, max_p, max_a;
} osolv_stat;
enum {
    OSOLV_OTHER,
    OSOLV_CLOCK,
    OSOLV_WANTED
};
enum {
    OSOLV_REAL,
    OSOLV_WANT_REAL,
    OSOLV_CHAN,
    OSOLV_PEND,
    OSOLV_NOW,
    OSOLV_SHOWN,
    OSOLV_KINDS
};
static const char *const osolv_kind_names[OSOLV_KINDS] = {"real", "want", "chan", "pend", "now", "shown"};
/* Set on the UI thread at arm and restore. draws: 'present'; checks: 'observe'; off: the player drew without
 * it (/flight). */
static int osolv_armed, osolv_installed, osolv_failed, osolv_draws, osolv_checks, osolv_off;
static unsigned char *osolv_page;
static const char *osolv_stage = "off";
/* posts: OSOLV_RING states after X4's call, by tick; pre and work: the MoveWorker's scratch states. */
static osolv_state *osolv_posts, *osolv_pre, *osolv_work;
static osolv_delta *osolv_deltas;
static osolv_note osolv_notes[OSOLV_RING];
static struct {
    uint64_t tick;
    opred_held held;
} osolv_held[OSOLV_RING]; /* the controls held at a step (the predictor's) */
static osolv_stat osolv_stats[OSOLV_KINDS];
static uint64_t osolv_calls, osolv_own, osolv_again, osolv_one, osolv_one_exact, osolv_one_words,
        osolv_one_skipped, osolv_foreigns, osolv_overflows, osolv_bad;
static uint64_t osolv_frames;
/* Time in us: the hook's share; real and want; chan and pend; all of slot 6. */
static double osolv_us[4], osolv_us_sum[4], osolv_us_max[4];
static uint64_t osolv_us_n;
static double osolv_draw_us, osolv_draw_sum, osolv_draw_max; /* both paths of a drawn step */
/* Paths given to the predictor; a step before's; laid from another object's space; refused: the ship
 * elsewhere; pushed. */
static uint64_t osolv_drawn, osolv_continued, osolv_laid, osolv_apart, osolv_pushes;
static unsigned char *osolv_parent;
static struct {
    uint64_t tick;
    double w[3];
} osolv_free[OSOLV_RING]; /* the steps drawn without assist, the ship's velocity through space at each */
static uint64_t osolv_frees;
static osolv_fn osolv_test_fn; /* tests: in place of 0x1197fe0 */
static osolv_request_fn osolv_test_request;
