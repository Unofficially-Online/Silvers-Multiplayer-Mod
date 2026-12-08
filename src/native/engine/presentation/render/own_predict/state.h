/* Own predict, part: the constants, the types and the state every part shares. */

/* ---- Constants ---- */

#define OPRED_STOP_REASON 184u
#define OPRED_HORIZON_MAX 30u
#define OPRED_HORIZON_CAP 10u
#define OPRED_TAU_MS 150u
#define OPRED_TAU_MAX_MS 2000u
#define OPRED_RING 64u
#define OPRED_CURSOR 3u
#define OPRED_RANGES 7u
#define OPRED_STATES 26u
#define OPRED_FEATURES (OPRED_CURSOR + OPRED_RANGES + OPRED_STATES)
#define OPRED_CHANNELS 7u
#define OPRED_CMD_DIM (OPRED_CHANNELS + OPRED_FEATURES + 1u)
#define OPRED_AXES 6u
#define OPRED_AXIS_DIM (OPRED_CHANNELS + 2u)
#define OPRED_READY 30u
#define OPRED_BETTER 0.9
#define OPRED_SLOW 0.002            /* the readiness comparison: long memory, maneuvers dominate it */
#define OPRED_FAST 0.05             /* the outlier scale */
#define OPRED_LAMBDA 0.999
#define OPRED_P0 1000.0
#define OPRED_P_TRACE 1e7           /* no forgetting above it: no wind-up without excitation */
#define OPRED_OUTLIER 16.0          /* squared residual over 16x the mean square: 4 sigma */
#define OPRED_UNEXPLAINED 0.25      /* ... and over half of the step's change unexplained */
/* refusing more often than this (about three steps in a row): the model is wrong, not the samples */
#define OPRED_REFUSING 0.12
#define OPRED_ENVELOPE_DECAY 0.9999
#define OPRED_ENVELOPE_MARGIN 1.0
#define OPRED_ENVELOPE_GROWTH 1.5
#define OPRED_SATURATED 0.8 /* a change this close to the envelope is an acceleration limit, not fitted */
#define OPRED_SNAP_POSITION 20.0 /* m, plus one step of the ship's motion */
#define OPRED_SNAP_ANGLE 0.35 /* rad */
/* m, plus 10 % of a step's motion: a smaller jump is shown at once, not smoothed */
#define OPRED_BAND_POSITION 0.05
#define OPRED_BAND_ANGLE 2e-3 /* rad, plus 10 % of a step's rotation */
#define OPRED_BAND_FRACTION 0.1
#define OPRED_BAND_MOTION 0.01 /* the position's fraction with native_gate_own_predict_smooth */
#define OPRED_CARRY_MIN 30.0 /* m/s: a zone border is flown over; slower, a parent change may be a dock */
/* steps after it the new zone's large objects may still be unknown: the lead's cap waits */
#define OPRED_CARRY_CLEAR 3u
#define OPRED_TELEPORT 50.0 /* m off the previous step's velocity ... */
/* ... plus this many steps of the ship's own motion (a highway at 10 km/s: 360 m a step) */
#define OPRED_TELEPORT_STEPS 1.5
/* m per step: a sample that holds the previous one while the ship moved this much is stale */
#define OPRED_STALE_MOTION 1.0
#define OPRED_SPEED_SUSPEND 8000.0 /* m/s: superhighways */
#define OPRED_SPEED_RESUME 6000.0
/* m: the model off constant velocity beyond this: no lead; near large objects the position lead's cap */
#define OPRED_LEAD_POSITION 300.0
#define OPRED_CAP_STEP_MIN 5.0 /* m per step: the cap's least move */
/* m: a prediction that came due further off (plus 15 % of the lead) stops the lead for 2h steps */
#define OPRED_TRUST_POSITION 50.0
#define OPRED_TRUST_LEAD 0.15
#define OPRED_LEAD_ANGLE 0.6 /* rad */
#define OPRED_RAMP 0.5 /* horizon change per step */
#define OPRED_SAME_POSITION 0.01 /* m: slot 10 finds the sampled block */
#define OPRED_SAME_ROTATION 1e-4
#define OPRED_BLOCK_BYTES 0x60u /* PosRot and the two words after it */
#define OPRED_BLOCK_MIN 0x40u
#define OPRED_BANK_ROT 0x2f4b750u
#define OPRED_BANK_THROTTLE 0x2f4b764u
#define OPRED_BANK_LINEAR 0x2f4b788u
#define OPRED_BANK_FLIGHT 0x2f4b828u
/* qword: the autopilot's target, nonzero while it flies (determinism/navigation/nav_player.h); the rows' only
 * */
#define OPRED_BANK_AUTOPILOT 0x2f4b7d8u
#define OPRED_BUCKETS 8u
/* the two predictors differ in a turn: after a change of one for the other the correction decays this much */
#define OPRED_SOFT 3.0
#define OPRED_SOFT_STEPS 35u /* slower, for this many steps */

/* ---- Types ---- */

enum {
    OPRED_OFF,
    OPRED_OBSERVE,
    OPRED_PRESENT,
    OPRED_SWAP
}; /* swap: present's pointer swap with the block's own pose (a census separation run) */
enum {
    OPRED_RESET_READ,
    OPRED_RESET_PARENT,
    OPRED_RESET_JUMP,
    OPRED_RESET_SHIP,
    OPRED_RESET_DEAD,
    OPRED_RESETS
};
static const char *const opred_reset_names[OPRED_RESETS] = {"read", "parent", "jump", "ship", "dead"};
_Static_assert(sizeof(pstk_replay_ranges) / sizeof(*pstk_replay_ranges) == OPRED_RANGES,
               "stock replay ranges");
_Static_assert(sizeof(pstk_replay_states) / sizeof(*pstk_replay_states) == OPRED_STATES,
               "stock replay states");
typedef struct {
    float range[OPRED_RANGES];
    unsigned char state[OPRED_STATES];
    float cursor[OPRED_CURSOR];
} opred_held;
typedef struct {
    double w[OPRED_CHANNELS][OPRED_CMD_DIM], P[OPRED_CMD_DIM * OPRED_CMD_DIM];
    double err_model[OPRED_CHANNELS], err_hold[OPRED_CHANNELS], lo[OPRED_CHANNELS], hi[OPRED_CHANNELS];
    uint64_t samples;
    unsigned seen;
} opred_command;
typedef struct {
    double w[OPRED_AXIS_DIM], P[OPRED_AXIS_DIM * OPRED_AXIS_DIM];
    double err_model, err_hold, err_fast, envelope[2],
            refusing; /* envelope: largest rise [0] and fall [1] per step */
    uint64_t samples, refused, saturated;
} opred_axis;
/* The rate model of one axis: the rate X4 steers the axis to, target = G [u, 1], fitted on steady ticks:
 * controls held for three ticks, the rate still. And the step towards it, dv = w0 dv_prev + w1 (target -
 * v_prev), fitted on steps inside the envelope and clamped to it. */
typedef struct {
    double G[OPRED_CHANNELS + 1], PG[(OPRED_CHANNELS + 1) * (OPRED_CHANNELS + 1)], w[2], Pw[4], envelope[2];
    double err
            [3]; /* mean square h-step displacement error of the axis: [0] the axis model, [1] this, [2] constant velocity */
    uint64_t steady, fitted, checks, used;
    unsigned ap;
    double ap_err[3];
    uint64_t ap_checks; /* the autopilot flies now; its own scores (native_gate_own_predict_turns) */
} opred_rate;
enum {
    OPRED_PATH_DEAD,
    OPRED_PATH_CHOSEN,
    OPRED_PATH_AXIS,
    OPRED_PATH_RATE
};
typedef struct {
    uint64_t tick, made;
    unsigned valid, rates_valid, u_valid, flight, predicted, display_valid, disp_valid, synthetic,
            autopilot; /* synthetic: sim is the last step continued (a stale sample) */
    predict_pose sim;
    double rates[OPRED_AXES], u[OPRED_CHANNELS];
    predict_pose made_pose[PREDICT_KINDS];
    predict_pose made_old;
    unsigned
            old_valid; /* drawn by X4's own flight: what the models would have predicted (measured beside it) */
    double disp
            [3]
            [OPRED_AXES]; /* the h-step displacement per axis predicted for this tick: axis model, rate model, constant velocity */
} opred_entry;
typedef struct {
    uint64_t n;
    double sum, sq, max;
    uint64_t bucket[OPRED_BUCKETS];
} opred_stat;
typedef struct {
    unsigned enabled, own, suspended, have_end, ready, checked_now;
    unsigned char *object, *parent;
    opred_command cmd;
    opred_axis axis[OPRED_AXES];
    opred_held held;
    uint64_t held_tick;
    double phi[OPRED_FEATURES];
    opred_entry ring[OPRED_RING];
    predict_offset correction;
    predict_pose end, display, sim;
    double end_rates[OPRED_AXES], h_eff;
    float shown[12], sim_floats[12], prev_floats[12];
    unsigned prev_valid;
    uint64_t display_tick;
    opred_stat pos[PREDICT_KINDS], ang[PREDICT_KINDS], lead_pos, lead_ang;
    double old_pos, old_ang, last_shown_pos,
            last_shown_ang; /* the models' error where X4's own flight drew; the drawn pose's (-1 none) */
    double last_pos, last_ang, lead_now_pos, lead_now_ang;
    double cap; /* the position lead's cap (m), lead plus a step while free */
    uint64_t capped,
            clear[3]; /* steps the cap shortened the drawn lead; clearance answers: unknown, near, clear */
    uint64_t carried,
            carry_until; /* zone borders flown over with the lead kept; the cap waits until this tick */
    uint64_t distrust_until, distrusts,
            distrusted; /* the lead waits until this tick after a prediction that came due far off */
    uint64_t samples, predictions, checked, resets[OPRED_RESETS], snaps, bounded, suspends, missing,
            missing_now, actions, edges, nonfinite;
    uint64_t solver_tick, soft_until;
    /* the last step drawn from X4's own flight; until then a change of predictor is eased (opred_solver_path)
     * */
    unsigned solver_h;
    unsigned solver_was, sums_differ;
    uint64_t switched;
    double solver_u[OPRED_HORIZON_MAX][OPRED_CHANNELS]; /* the commands that step expected */
    /* samples that held the previous step's pose while the ship moved (continued instead); stopped: held it
     * again (it stands) */
    uint64_t stale, stopped;
    /* The own ship's drawn step per presented frame (slot 10, not the HUD's): frames, frames that stood still
     * while the ship was faster than 800 m/s, the steps' sum and largest (m); the previous frame's drawn
     * position. */
    uint64_t frame_n, frame_still;
    double frame_sum, frame_max, frame_last[3];
    unsigned char *frame_parent;
    /* ... and its turn per frame: the change of the turn between two frames while it turns (a view that
     * stutters as the own ship turns): count, sum of squares, largest (rad); the previous frame's rotation
     * and turn. */
    uint64_t frame_jerk_n;
    double frame_jerk_sq, frame_jerk_max, frame_rot[9], frame_turn;
    unsigned frame_rot_valid;
    /* The row's raw part (own slot, native_gate_own_predict_rows): this tick's channels, body rates and the
     * shown lead. */
    unsigned raw_valid, raw_flight, raw_autopilot, raw_sample;
    double raw_u[OPRED_CHANNELS], raw_v[OPRED_AXES], raw_lead[OPRED_AXES];
    opred_rate rate[OPRED_AXES];
    double end_dv[OPRED_AXES];
    unsigned rate_mask; /* rate_mask: the axes drawn by their rate model */
} opred_slot;

/* ---- State ---- */

/* The status row's histogram edges (m). */
static const double opred_pos_edges[OPRED_BUCKETS - 1] = {0.01, 0.03, 0.1, 0.3, 1.0, 3.0, 10.0};
/* Per slot: the frame thread writes in slot 6; slot 10 on the same thread reads. */
static opred_slot opred_slots[PILOT_SLOTS];
/* Arming and the frame: the frame thread; read everywhere. */
static int opred_mode, opred_armed, opred_others;
static unsigned opred_cap, opred_tau_ms, opred_horizon;
static uint64_t opred_frames, opred_last_tick;
static const char *opred_stage = "off";
static volatile LONG64 opred_failures;
/* The render-frames join: the display time of this slot 10 relative to the step, in steps. */
static double (*opred_display_offset)(void);
/* The throttle join (presentation/render/own_throttle.h): the own slot's smoothed throttle at tick+1..tick+h
 * from its pending records (the setpoint by X4's rules), h when that covers every throttle input of the
 * horizon, else 0 (the command model's own). */
static unsigned (*opred_throttle_path)(unsigned slot, uint64_t tick, unsigned h, double *path);
/* The solver join (determinism/flight/own_solver.h 'present'): the own ship's poses at tick+1..tick+steps by
 * X4's own flight on a private copy, with the commands u[0..steps-1]; at, rates: the ship's pose and body
 * rates at tick; again: tick is the step before this one, continued (what was drawn then). */
static int (*opred_solver_path)(uint64_t tick, unsigned steps, const double u_now[OPRED_CHANNELS],
                                const double (*u)[OPRED_CHANNELS], const predict_pose *at,
                                const double rates[OPRED_AXES], int again, predict_pose *path);
static uint64_t opred_solver_drawn, opred_solver_switches;
/* Slot 10: the entries swapped in this call (MoveWorker only). */
static __attribute__((aligned(16))) float opred_blocks[PILOT_SLOTS][32];
static unsigned char *volatile *opred_open_at[PILOT_SLOTS];
static unsigned char *opred_open_saved[PILOT_SLOTS], *opred_open_object[PILOT_SLOTS];
static int opred_open;
static uint64_t opred_present_catchup; /* present calls skipped while this client is a joiner catching up */
static uint64_t opred_present_calls, opred_present_applied, opred_present_restored, opred_present_lost,
        opred_present_refused, opred_present_stale, opred_present_previous, opred_present_thread;
/* The camera's view bank follows the presented own ship (presentation/render/render_display.h,
 * rdisp_follow_enter): bank written and put back, eye put back (render-only frames), skipped because stage
 * 2/3 wrote the bank, swapped ship not in the camera's chain, parent differs, no table, view blocks cached
 * before slot 10. */
static uint64_t opred_follow_written, opred_follow_restored, opred_follow_eye, opred_follow_rdisp,
        opred_follow_outside, opred_follow_parent, opred_follow_table, opred_follow_cached,
        opred_follow_replaced; /* replaced: X4 made the bank anew in the call */
/* The camera bank's layout pins (presentation/render/render_display.h): present and swap follow with the
 * bank. */
static int rdisp_pins(void);
