/* Foot predict, part: the module's types and constants (no variable, no function). */

/* Signed remainder of a turn on a slot's own drawn walking eye. */
typedef struct {
    unsigned pictures, expected, recent[4], at;
    double left[2];
    unsigned parts[2];
    int active, was_active;
} pflook_spread;

/* ---- Constants and types ---- */

#define FPRED_TAU_MS 120.0 /* the correction's decay */
/* rad per unit of mouse look, yaw and pitch: X4's own (d7f349, d7f373: the
 * bank's value times 0x2cbe150; the handler d7d5c0 stores the pitch's with its sign changed) */
#define FPRED_MOUSE 0.004
#define FPRED_RAMP 0.5 /* lead change per step */
#define FPRED_HORIZON_MAX 24u
#define FPRED_HIST 64u /* the walking bank after each applied record (by tick) */
#define FPRED_CHECKS 32u
#define FPRED_LAGS 3u
#define FPRED_STEP_M 2.0 /* m per step: a placement, not a walk */
#define FPRED_STEP_RAD 1.5 /* rad per step: more than the fastest mouse turn seen */
/* a correction larger than this is no walk's (taken at once); smaller ones are eased */
#define FPRED_SNAP_M 2.5
#define FPRED_SNAP_RAD 1.2
#define FPRED_BIG_M 0.3 /* a correction eased although it is this large (counted: eased=) */
#define FPRED_BIG_RAD 0.2
#define FPRED_RESP 16u /* ticks of a turn key's response kept, after its press and after its release */
#define FPRED_SEAT_S 0.5 /* the walk begins (got up from a seat): the simulation's own place for this long */
/* 1/s: the velocity goes this much of the difference towards the wanted one (d7f8d0: dt * 10, at most all) */
#define FPRED_RESPONSE 10.0
#define FPRED_WALLS 24u /* walls known */
#define FPRED_WALL_REACH 0.7 /* m: an older wall's plane counts this far round its point */
#define FPRED_WALL_FRESH_S 0.5
#define FPRED_SMALL_M 0.8 /* m: the place's lead in a cockpit, softly */
/* the walk keys moved the player otherwise than walking: its own place for this long */
#define FPRED_GUARD_TICKS 10u
#define FPRED_STUCK 0.3 /* held walk keys and less than this part of their speed: something is in the way */
/* faster than this times the walk's speed (+ FPRED_PUSHED_M): something moves the player */
#define FPRED_PUSHED_K 1.25
#define FPRED_PUSHED_M 0.5
/* the horizontal speeds of the last ticks (the guard's own, > FPRED_QUIET_S in ticks) */
#define FPRED_SEEN 32u
/* held walk keys for this long (where they apply) before standing still counts as stuck */
#define FPRED_STUCK_TICKS 3u
/* m/s^2: gaining less than this along the keys' way (a reversal gains far more) */
#define FPRED_STUCK_ACC 3.0
/* a check counts for readiness this many ticks after it is due, unless a guard came */
#define FPRED_COMMIT 10u
#define FPRED_PEND 16u
#define FPRED_ROWS 1024u
#define FPRED_FEATURES 7u /* forward, back, strafe, run, slow, crouch, both axes */
#define FPRED_TAP_S 0.4 /* the run's double tap (0x2cbe7c0) */
#define FPRED_PITCH_FLOOR 1.2 /* the pitch limit before a larger pitch was seen */
#define FPRED_PITCH_CAP 1.55
#define FPRED_STEADY 6u /* ticks of unchanged input before a speed or rate sample */
/* per step: the floor gradient's part across the walk (learned walking other ways) */
#define FPRED_GRAD_FADE 0.995
#define FPRED_QUIET_S 0.5 /* a key or stick turn's rate dies away within this after its release */
#define FPRED_READY_N 12.0
#define FPRED_FORGET 0.995
/* X4's walking speeds are constants: no forgetting (it winds the run's term up) */
#define FPRED_SPEED_FORGET 1.0
#define FPRED_ERR_ALPHA 0.05
#define FPRED_LAT_M 0.01 /* the latency's motion threshold */
#define FPRED_LAT_TICKS 90u
enum {
    FPRED_OFF,
    FPRED_PRESENT,
    FPRED_OBSERVE
};
enum {
    FPRED_FORWARD,
    FPRED_BACK,
    FPRED_TURN_LEFT,
    FPRED_TURN_RIGHT,
    FPRED_LOOK_UP,
    FPRED_LOOK_DOWN,
    FPRED_STRAFE_LEFT,
    FPRED_STRAFE_RIGHT,
    FPRED_CROUCH,
    FPRED_SLOW,
    FPRED_JUMP,
    FPRED_RUN_FORWARD,
    FPRED_KEYS
};
enum {
    FPRED_RESET_ROOM,
    FPRED_RESET_GAP,
    FPRED_RESET_STEP,
    FPRED_RESET_WALK,
    FPRED_RESETS
};
typedef struct {
    unsigned char key[FPRED_KEYS], run, tapped;
    float axis[4], mouse[2];
    uint64_t tap;
} fpred_bank;
typedef struct {
    double fwd, strafe, turn, look, mouse[2];
    unsigned char run, slow, crouch, analog;
} fpred_in;
typedef struct {
    double sxx, sxy, syy, n, moved;
} fpred_fit; /* y = k x, forgetting */
typedef struct {
    uint64_t due, epoch;
    rdisp_xf model, hold;
} fpred_check;
typedef struct {
    double n, model, hold;
} fpred_err;
typedef struct {
    rdisp_xf pose;
    double v[3], rate[2], u_prev[2], rel_rate[2];
    unsigned age[2], rel_age[2];
} fpred_state;
typedef struct {
    uint64_t seq, tick;
    unsigned lag, h, got, ready, keys, guard;
    double lead, speed, corr_m, corr_rad, err_m, err_rad, now_m, now_rad, yaw_rate;
} fpred_row;
typedef struct {
    /* the walk's samples: this slot's camera in its room (entry 2) */
    int have, have_v, have_v_prev, have_motion, slope;
    uint64_t tick, epoch;
    unsigned char *anchor, *room;
    rdisp_xf pose;
    double up[3], v[3], v_prev[3], dp[3], w[3], dpsi, grad[3], v_un;
    /* the walking bank after each applied record */
    int bank_valid;
    uint64_t bank_tick;
    fpred_bank bank, hist_bank[FPRED_HIST];
    fpred_in hist[FPRED_HIST];
    uint64_t hist_tick[FPRED_HIST];
    /* the model */
    fpred_fit mouse[2][FPRED_LAGS], rate[2];
    double gain[2], rate_acc[2], rate_last[2];
    int rate_last_valid;
    unsigned lag;
    /* a turn key's rate (per unit of input) at each tick of a press from rest, and after its release how much
     * is gone */
    double turn_on[2][FPRED_RESP], turn_on_n[2][FPRED_RESP], turn_off[2][FPRED_RESP],
            turn_off_n[2][FPRED_RESP], rel_rate[2];
    unsigned guard;
    double now_m, now_rad, seen[FPRED_SEEN];
    uint64_t seen_at[FPRED_SEEN], guard_at;
    struct {
        unsigned char *room;
        double p[3], n[3];
        uint64_t at;
    } walls[FPRED_WALLS];
    uint64_t wall_at;
    int small, stuck, have_want;
    double want[3]; /* head; want: X4's smoothed wanted velocity */
    struct {
        uint64_t at;
        int guarded;
        double em, eh, am, ah;
    } pend[FPRED_PEND]; /* checks not yet counted (by tick % FPRED_PEND) */
    double theta[FPRED_FEATURES], P[FPRED_FEATURES * FPRED_FEATURES], sign[2], pitch_max;
    unsigned used[FPRED_FEATURES];
    fpred_err err_p, err_a;
    int ready_p, ready_a;
    fpred_check checks[FPRED_CHECKS];
    /* the display */
    int path_valid, path_model_p, path_model_a, path_motion;
    uint64_t path_tick, path_epoch;
    unsigned path_n, h;
    rdisp_xf path[FPRED_HORIZON_MAX + 1];
    int live; /* the turn at the path's end and the mouse since the step */
    double lead, cp[3], cr[3], s0_time, path_dp[3], path_w[3], path_up[3],
            path_v_un; /* the path_ fields: as at the path's step */
    pflook_spread spread;
} fpred_slot;

/* ---- The mouse since the step ---- */

#define FPRED_RAW 0x6730u /* the input object: int x, y */
#define FPRED_RAW_SEEN 0x66fau
#define FPRED_RAW_LOOK 0x9053u
#define FPRED_RAW_MIN 6 /* counts: a smaller move judges nothing */
