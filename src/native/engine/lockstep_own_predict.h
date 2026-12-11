/* Own-ship and slot-ship display prediction for stock piloting, DEFAULT OFF, stop reason 184
 * (native_gate_own_predict; reports/LOCKSTEP-OWN-SHIP-PREDICTION-20261101.txt). Display only:
 * nothing here writes simulation state, calls engine code or draws RNG. Its one engine write is the
 * scoped pointer swap of a slot ship's published view-cache pose block inside VBI slot 10 (present
 * mode), put back before slot 10 returns. The census cannot see it by construction.
 *
 * Lockstep applies a record captured at tick c at c+d on every client (d = native_gate_pilot_delay).
 * The simulated ship S(t) is the latency-free ship N shifted by d: N(T) = S(T+d). This module shows
 * a slot ship at an estimate of S(T+h_eff) (h_eff <= h = min(d, the horizon cap)) in the frame of
 * tick T: the own ship answers the controls at once, other players' ships are drawn where their
 * owners see them; the world stays at T.
 *
 * Read on the MoveWorker in slot 6, after this tick's stock capture (guarded reads only):
 *   pose    the ship's published view-cache pose block [A] (object+0xe0+A*0x80: +0 the cached parent,
 *           +0x28 the local PosRot, row 0 the translation; A = *0x38f4ee0 on this thread): what slot
 *           10 draws (lockstep_pilot_predict.h section 3 of its report);
 *   u       the slot's processed control channels after this tick's update: input bank 0x2f4b750
 *           yaw/pitch/roll, 0x2f4b764 smoothed throttle, 0x2f4b788 x/y/z, flight control 0x2f4b828
 *           (reports/LOCKSTEP-VIRTUAL-PLAYERS-RE-20261029.txt section 2); slot 1 from the canonical
 *           bank, slots 2..N from their stores (lockstep_pilot_slots.h);
 *   inputs  the stock records (lockstep_pilot_stock.h): the one applied at T from the staging ring,
 *           the pending ones applying at T+1..T+h from this client's capture ring (own slot: all of
 *           them) or from the staging ring (other slots: those that have arrived).
 * Model, fitted online per slot from authoritative ticks only (never from a prediction):
 *   command   u(t) = W [u(t-1), phi(t), 1], phi = the record's cursor outputs, the held ranges and
 *             the held states folded from the event stream (the wheel is an impulse); multi-output
 *             recursive least squares (forgetting 0.999, trace bound): static maps, ramps and
 *             integrators (the throttle) are all of this form;
 *   response  per body axis (linear x y z, angular x y z in the previous pose's frame, as
 *             lockstep_pilot_predict.h): v(t) = a v(t-1) + b.u(t) + c; a residual beyond 4 sigma that
 *             leaves over half of the step's change unexplained while the controls held still (a hit,
 *             a ram, an explosion) is not fitted, unless refusals get frequent (then the model is the
 *             wrong one); a change at 0.8x the envelope of changes (rise and fall apart) or more is
 *             the acceleration limit: not fitted (a saturated step fitted as linear drags the whole fit),
 *             and a predicted change is clamped to the envelope.
 *   A channel or axis uses its model after 30 samples and only while its one-step error stays below
 *   0.9x the error of holding the last value (command) or the velocity (axis); otherwise it holds:
 *   the prediction is never knowingly worse than dead reckoning.
 *   rate      (1 Dec, opred_rate; the adaptive window draws the own ship 9 ticks ahead at a 150 ms round trip) per axis,
 *             fitted beside the response model: X4 steers each rate to target = G [u, 1] (flight assist: input times the
 *             axis's maximum rate, measured 0.87 rad/s yaw, 1.06 pitch, 1.25 roll, 123 m/s forward on the terran1 fighter)
 *             and reaches it at an acceleration limit with a soft start and end (about 0.05 rad/s per tick, 10-15 ticks
 *             from rest to a full turn). G is fitted on steady ticks (controls held three ticks, the rate still), then
 *             dv = w0 dv_prev + w1 (target - v_prev) on the steps inside the envelope, a step clamped to the envelope. The
 *             response model's first-order form with the 0.8x envelope refusal fitted only the ends of a turn, so its
 *             prediction of a turn's start and stop was a fraction of the turn and roll none at all (d1s, 9-tick delay:
 *             h-step error per axis 2x the rate model's, roll no better than constant velocity). Each prediction is also
 *             run with the axis models alone, the rate models alone and constant velocity; when its tick arrives the
 *             three are scored per axis (mean square h-step displacement, opred_rate_score) and an axis is drawn by its
 *             rate model only while that scores below the axis model and below 0.9x constant velocity (opred_rate_use).
 *             The choice (6 Dec, native_gate_own_predict_turns, default on; false: as before): those scores remember about 100
 *             predictions, so after three seconds of straight flight noise had chosen, and a turn began on one model and
 *             changed to another midway (the user's hand test, 37,800 hand-flown steps at 35 a second: of 95 status rows the
 *             turn was drawn at a held rate in 16 % for yaw, 21 % pitch, 42 % roll). So the three turning axes are scored only
 *             by predictions that tell the models apart (their displacements differ by OPRED_TOLD_ANGLE, or the rate changed
 *             by OPRED_TOLD_RATE over the horizon), and autopilot flight, where the stick says nothing about the turn, has
 *             scores of its own for every axis (a prediction across a switch scores in neither).
 *             Status: rate=drawn/ready axis masks, rerr= per axis RMS h-step error (axis model/rate model/constant velocity).
 * Prediction, every tick from the newest authoritative S(T) (a model error never accumulates beyond
 * one horizon): pending records -> u(T+1..T+h) -> v -> pose. A missing record (another player's, not
 * yet arrived) holds the previous one. Flight control off: constant velocity.
 * Correction policy (display D = P(T+h_eff) with a correction offset C):
 *   smooth  C takes the jump between the previous display path continued to this tick and the new
 *           prediction and decays with tau (native_gate_own_predict_tau, default 150 ms): a
 *           misprediction (another player's late input, a hit, a ram) is corrected over about tau;
 *           a new own input causes no jump (the continuation runs on the newest command); the part
 *           of a jump within 5 cm plus 10 % of the step's motion (2 mrad plus 10 % of its rotation) is
 *           shown at once, so the steady update of an accelerating ship does not turn into a lag;
 *   snap    C beyond 20 m plus one step of the ship's own motion, or 0.35 rad, is dropped (counted);
 *   reset   a discontinuity clears the history and the lead (D = S, the lead grows back over 2h
 *           steps): the ship or its parent changed (respawn, docking, undocking, a zone or highway
 *           change), a step 50 m off the ship's own velocity (teleport), an unreadable pose, a dead
 *           slot; counted by cause;
 *           Since 6 Dec (native_gate_own_predict_smooth, default on; false: as before) 1 % of the step's motion for the
 *           position: 10 % let the drawn speed jump by 10 % of the speed in one step whenever the prediction moved (a boost
 *           at 377 m/s: 35 to 40 m/s, travel drive's end at 4,700: 420). A replay of 47,000 hand-flown steps with a
 *           predictor that carries this step's acceleration on, through the same smoothing: the largest false steps (p99)
 *           136 -> 25 m/s and 480 -> 105, the position 0.2 and 2 m further off.
 *   zones   (6 Dec, native_gate_own_predict_zones, default on; false: a reset, as before) a ship that flies over a zone border
 *           keeps its lead. X4 hangs it in the next zone, its pose is in other coordinates, and the reset below drew it
 *           where it was simulated: in the hand test 32 times in 35 minutes, 1,364 m back at 4,774 m/s and then half as fast
 *           again for 19 steps. Body rates are the same in any zone: the step before is made anew in the new zone from this
 *           pose and those rates (never learnt from), and what was predicted in the old one is not scored. Between
 *           OPRED_CARRY_MIN and the superhighways' speed; docking, undocking and all else still reset.
 *   lead    h_eff moves towards its target by half a step per step: 0 above 8000 m/s (superhighways;
 *           back below 6000 m/s), while the full prediction's position is over 300 m off constant
 *           velocity (the model is lost) or its turn over 0.6 rad, else h. The cockpit camera hangs
 *           under the ship and follows D, which never jumps except at a snap or a reset.
 *   reach   (3 Dec, travel drive) the position part of the lead may be long: 730 m at 2,200 m/s and a
 *           10-tick delay. Until then the lead stopped above 1200 m/s and beyond 300 m of lead, so in
 *           travel drive the own ship was drawn where it was simulated and every turn showed the whole
 *           input delay (a 0.25.1 internet game, 333 ms: the lead 0 in 66 % of the ticks, the user:
 *           'piloting latency feels really bad'). Now the turn always leads; the position leads
 *           freely while no station, build storage or L/XL ship of the camera zone's children (the
 *           render display's last step sample) lies within its class's reach plus the lead of the
 *           simulated ship, else (or when that is not known: another zone, a partial sample) it is
 *           capped at 300 m. The cap follows the lead while free and moves by half a step of the
 *           ship's own motion per step (at least 5 m), so it comes and goes without a jump.
 * Measured (logged, never hashed): for each prediction made at T, when T+h is simulated, the position
 * and angle error of the model, of constant velocity, of no prediction (S(T)) and of the displayed
 * pose (when h_eff was h); every tick the lead |D - S(T)|; snaps and resets by cause.
 * Present mode (render RNG split's slot-10 wrapper, called from predict_present_enter): in slot 10 on
 * the MoveWorker, each predicted ship's entry [A]+0x28 points to a private 16-byte aligned copy of
 * its pose block (w lanes and the following words kept) holding D; the engine's pointer goes back
 * before slot 10 returns, also on an exception (the wrapper's __finally). The entry must still hold
 * the sampled S(T) (or, in a render-only frame, the previous step's) under the sampled parent, else
 * that ship is drawn simulated (counted). A nested entry or a failed restore stops the gate (184).
 * Swap mode: the same swap with the block's own pose (nothing drawn differently): a census difference with
 * present but not with swap is the drawn pose reaching the simulation, one with swap the swap itself.
 * Render-frames join (lockstep_render_frames.h): opred_display_offset, when set, returns the display
 * time of the current slot 10 relative to this step, in steps (-1..1, 0 = the step); the displayed
 * pose is advanced by that much at its last rates and the correction decays by it. opred_owns(object)
 * is 1 while slot 10 draws that object at a predicted pose (an interpolator leaves it alone);
 * opred_display_pose(slot, offset, out) gives a slot's displayed pose at any offset.
 * The camera's view bank follows the own ship's displayed pose in every slot 10 call (lockstep_render_display.h,
 * rdisp_follow_enter): without it the characters in the own cockpit, the eye, culling and LOD stayed at the simulated
 * camera (client 2's own pilot drawn from inside its head; report section 13).
 * Not covered (report): HUD brackets and lead marks (simulated, slot 6), world-space effects; projectiles stay simulated.
 *   ramp    (9 Dec, native_gate_own_predict_ramp, default on) the part of a jump within the bands is eased in over the step's
 *           pictures, not shown at the step's own (opred_band_part). */
#define OPRED_STOP_REASON 184u
#define OPRED_HORIZON_MAX 30u
#define OPRED_HORIZON_CAP 10u
#define OPRED_TAU_MS 150u
#define OPRED_TAU_MAX_MS 2000u
#define OPRED_RING 64u
#define OPRED_CURSOR 3u
#define OPRED_RANGES 7u
#define OPRED_STATES 26u
#define OPRED_FEATURES (OPRED_CURSOR+OPRED_RANGES+OPRED_STATES)
#define OPRED_CHANNELS 7u
#define OPRED_CMD_DIM (OPRED_CHANNELS+OPRED_FEATURES+1u)
#define OPRED_AXES 6u
#define OPRED_AXIS_DIM (OPRED_CHANNELS+2u)
#define OPRED_READY 30u
#define OPRED_BETTER 0.9
#define OPRED_SLOW 0.002            /* the readiness comparison: long memory, maneuvers dominate it */
#define OPRED_FAST 0.05             /* the outlier scale */
#define OPRED_LAMBDA 0.999
#define OPRED_P0 1000.0
#define OPRED_P_TRACE 1e7           /* no forgetting above it: no wind-up without excitation */
#define OPRED_OUTLIER 16.0          /* squared residual over 16x the mean square: 4 sigma */
#define OPRED_UNEXPLAINED 0.25      /* ... and over half of the step's change unexplained */
#define OPRED_REFUSING 0.12         /* refusing more often than this (about three steps in a row): the model is wrong, not the samples */
#define OPRED_ENVELOPE_DECAY 0.9999
#define OPRED_ENVELOPE_MARGIN 1.0
#define OPRED_ENVELOPE_GROWTH 1.5
#define OPRED_SATURATED 0.8         /* a change this close to the envelope is an acceleration limit, not fitted */
#define OPRED_SNAP_POSITION 20.0    /* m, plus one step of the ship's motion */
#define OPRED_SNAP_ANGLE 0.35       /* rad */
#define OPRED_BAND_POSITION 0.05    /* m, plus 10 % of a step's motion: a smaller jump is shown at once, not smoothed */
#define OPRED_BAND_ANGLE 2e-3       /* rad, plus 10 % of a step's rotation */
#define OPRED_BAND_FRACTION 0.1
#define OPRED_BAND_MOTION 0.01      /* the position's fraction with native_gate_own_predict_smooth */
#define OPRED_CARRY_MIN 30.0        /* m/s: a zone border is flown over; slower, a parent change may be a dock */
#define OPRED_CARRY_CLEAR 3u        /* steps after it the new zone's large objects may still be unknown: the lead's cap waits */
#define OPRED_TELEPORT 50.0         /* m off the previous step's velocity ... */
#define OPRED_TELEPORT_STEPS 1.5    /* ... plus this many steps of the ship's own motion (a highway at 10 km/s: 360 m a step) */
#define OPRED_STALE_MOTION 1.0      /* m per step: a sample that holds the previous one while the ship moved this much is stale */
#define OPRED_SPEED_SUSPEND 8000.0  /* m/s: superhighways (travel drive leads, 3 Dec) */
#define OPRED_SPEED_RESUME 6000.0
#define OPRED_LEAD_POSITION 300.0   /* m: the model off constant velocity beyond this: no lead; near large objects the position lead's cap */
#define OPRED_CAP_STEP_MIN 5.0      /* m per step: the cap's least move */
#define OPRED_TRUST_POSITION 50.0   /* m: a prediction that came due further off (plus 15 % of the lead) stops the lead for 2h steps */
#define OPRED_TRUST_LEAD 0.15
#define OPRED_LEAD_ANGLE 0.6        /* rad */
#define OPRED_RAMP 0.5              /* horizon change per step */
#define OPRED_SAME_POSITION 0.01    /* m: slot 10 finds the sampled block */
#define OPRED_SAME_ROTATION 1e-4
#define OPRED_BLOCK_BYTES 0x60u     /* PosRot and the two words after it */
#define OPRED_BLOCK_MIN 0x40u
#define OPRED_BANK_ROT 0x2f4b750u
#define OPRED_BANK_THROTTLE 0x2f4b764u
#define OPRED_BANK_LINEAR 0x2f4b788u
#define OPRED_BANK_FLIGHT 0x2f4b828u
#define OPRED_BANK_AUTOPILOT 0x2f4b7d8u /* qword: the autopilot's target, nonzero while it flies (lockstep_nav_player.h); the rows' only */
#define OPRED_BUCKETS 8u
#define OPRED_SOFT 3.0              /* the two predictors differ in a turn: after a change of one for the other the correction decays this much */
#define OPRED_SOFT_STEPS 35u        /* slower, for this many steps */
enum {OPRED_OFF,OPRED_OBSERVE,OPRED_PRESENT,OPRED_SWAP}; /* swap: present's pointer swap with the block's own pose (a census separation run) */
enum {OPRED_RESET_READ,OPRED_RESET_PARENT,OPRED_RESET_JUMP,OPRED_RESET_SHIP,OPRED_RESET_DEAD,OPRED_RESETS};
static const char *const opred_reset_names[OPRED_RESETS]={"read","parent","jump","ship","dead"};
_Static_assert(sizeof(pstk_replay_ranges)/sizeof(*pstk_replay_ranges)==OPRED_RANGES,"stock replay ranges");
_Static_assert(sizeof(pstk_replay_states)/sizeof(*pstk_replay_states)==OPRED_STATES,"stock replay states");
typedef struct {float range[OPRED_RANGES];unsigned char state[OPRED_STATES];float cursor[OPRED_CURSOR];} opred_held;
typedef struct {
    double w[OPRED_CHANNELS][OPRED_CMD_DIM],P[OPRED_CMD_DIM*OPRED_CMD_DIM];
    double err_model[OPRED_CHANNELS],err_hold[OPRED_CHANNELS],lo[OPRED_CHANNELS],hi[OPRED_CHANNELS];
    uint64_t samples;unsigned seen;
} opred_command;
typedef struct {
    double w[OPRED_AXIS_DIM],P[OPRED_AXIS_DIM*OPRED_AXIS_DIM];
    double err_model,err_hold,err_fast,envelope[2],refusing; /* envelope: largest rise [0] and fall [1] per step */
    uint64_t samples,refused,saturated;
} opred_axis;
/* The rate model of one axis (1 Dec, measured at a 9-tick delay: lockstep_own_predict.h "Rate model"): the rate X4 steers
 * the axis to, target = G [u, 1] (fitted on steady ticks: controls held for three ticks, the rate still), and the step
 * towards it, dv = w0 dv_prev + w1 (target - v_prev) (fitted on steps inside the envelope), clamped to the envelope. */
typedef struct {
    double G[OPRED_CHANNELS+1],PG[(OPRED_CHANNELS+1)*(OPRED_CHANNELS+1)],w[2],Pw[4],envelope[2];
    double err[3];                  /* mean square h-step displacement error of the axis: [0] the axis model, [1] this, [2] constant velocity */
    uint64_t steady,fitted,checks,used;
    unsigned ap;double ap_err[3];uint64_t ap_checks;   /* the autopilot flies now; its own scores (native_gate_own_predict_turns) */
} opred_rate;
/* A slot's fitted models as one set (native_gate_own_predict_suit 'refit': one set for its ships, one for its space suits). */
typedef struct {opred_command cmd;opred_axis axis[OPRED_AXES];opred_rate rate[OPRED_AXES];unsigned valid;} opred_models;
enum {OPRED_PATH_DEAD,OPRED_PATH_CHOSEN,OPRED_PATH_AXIS,OPRED_PATH_RATE};
typedef struct {
    uint64_t tick,made;
    unsigned valid,rates_valid,u_valid,flight,predicted,display_valid,disp_valid,synthetic,autopilot;   /* synthetic: sim is the last step continued (a stale sample) */
    predict_pose sim;double rates[OPRED_AXES],u[OPRED_CHANNELS];
    predict_pose made_pose[PREDICT_KINDS];
    predict_pose made_old;unsigned old_valid;   /* drawn by X4's own flight: what the models would have predicted (measured beside it) */
    double disp[3][OPRED_AXES];     /* the h-step displacement per axis predicted for this tick: axis model, rate model, constant velocity */
} opred_entry;
typedef struct {uint64_t n;double sum,sq,max;uint64_t bucket[OPRED_BUCKETS];} opred_stat;
typedef struct {
    unsigned enabled,own,suspended,have_end,ready,checked_now;
    unsigned char *object,*parent;
    opred_command cmd;opred_axis axis[OPRED_AXES];
    opred_held held;uint64_t held_tick;double phi[OPRED_FEATURES];
    opred_entry ring[OPRED_RING];
    predict_offset correction;predict_pose end,display,sim;double end_rates[OPRED_AXES],h_eff;
    float shown[12],sim_floats[12],prev_floats[12];unsigned prev_valid;uint64_t display_tick;
    opred_stat pos[PREDICT_KINDS],ang[PREDICT_KINDS],lead_pos,lead_ang;
    double old_pos,old_ang,last_shown_pos,last_shown_ang;   /* the models' error where X4's own flight drew; the drawn pose's (-1 none) */
    double last_pos,last_ang,lead_now_pos,lead_now_ang;
    double cap;                     /* the position lead's cap (m), lead plus a step while free */
    uint64_t capped,clear[3];       /* steps the cap shortened the drawn lead; clearance answers: unknown, near, clear */
    uint64_t carried,carry_until;   /* zone borders flown over with the lead kept; the cap waits until this tick */
    uint64_t distrust_until,distrusts,distrusted;   /* the lead waits until this tick after a prediction that came due far off */
    uint64_t samples,predictions,checked,resets[OPRED_RESETS],snaps,bounded,suspends,missing,missing_now,actions,edges,nonfinite;
    uint64_t solver_tick,soft_until;unsigned solver_h;   /* the last step drawn from X4's own flight; until then a change of predictor is eased (opred_solver_path) */
    unsigned solver_was,sums_differ;uint64_t switched;double solver_u[OPRED_HORIZON_MAX][OPRED_CHANNELS];   /* the commands that step expected */
    uint64_t stale,stopped;         /* samples that held the previous step's pose while the ship moved (continued instead); ... held it again (it stands) */
    /* The own ship's drawn step per presented frame (slot 10, not the HUD's): frames, frames that stood still while the ship
     * was faster than 800 m/s (travel, a highway: hw1 1 Dec counted 2-4% of the frames of ordinary flight at 30 m/s and
     * more, two slot 10 calls of one moment), the steps' sum and largest (m); the previous frame's drawn position. */
    uint64_t frame_n,frame_still;double frame_sum,frame_max,frame_last[3];unsigned char *frame_parent;
    /* ... and its turn per frame: the change of the turn between two frames while it turns (a view that stutters as the own
     * ship turns): count, sum of squares, largest (rad); the previous frame's rotation and turn. */
    uint64_t frame_jerk_n;double frame_jerk_sq,frame_jerk_max,frame_rot[9],frame_turn;unsigned frame_rot_valid;
    /* The row's raw part (own slot, native_gate_own_predict_rows): this tick's channels, body rates and the shown lead. */
    unsigned raw_valid,raw_flight,raw_autopilot,raw_sample;double raw_u[OPRED_CHANNELS],raw_v[OPRED_AXES],raw_lead[OPRED_AXES];
    opred_rate rate[OPRED_AXES];double end_dv[OPRED_AXES];unsigned rate_mask;   /* rate_mask: the axes drawn by their rate model */
    predict_offset band;            /* the ramp rule: this step's jump within the bands, eased in over the step's frames (opred_band_part) */
    /* native_gate_own_predict_suit: the slot flies a space suit now; the other class's models ('refit'); steps in a suit, changes
     * of class, steps in a suit drawn by X4's own flight (lockstep_own_solver.h). */
    unsigned suit;opred_models other;uint64_t suit_ticks,suit_swaps,suit_solver;
} opred_slot;
static const double opred_pos_edges[OPRED_BUCKETS-1]={0.01,0.03,0.1,0.3,1.0,3.0,10.0};
static opred_slot opred_slots[PILOT_SLOTS];
static int opred_mode,opred_armed,opred_others;
static unsigned opred_cap,opred_tau_ms,opred_horizon;
static uint64_t opred_frames,opred_last_tick;
static const char *opred_stage="off";
static volatile LONG64 opred_failures;
/* The render-frames join: the display time of this slot 10 relative to the step, in steps. */
static double (*opred_display_offset)(void);
/* The throttle join (lockstep_own_throttle.h): the own slot's smoothed throttle at tick+1..tick+h from its pending records
 * (the setpoint by X4's rules), h when that covers every throttle input of the horizon, else 0 (the command model's own). */
static unsigned (*opred_throttle_path)(unsigned slot,uint64_t tick,unsigned h,double *path);
/* The solver join (lockstep_own_solver.h 'present'): the own ship's poses at tick+1..tick+steps by X4's own flight on a private copy,
 * with the commands u[0..steps-1]; at, rates: the ship's pose and body rates at tick; again: tick is the step before this one,
 * continued (what was drawn then). */
static int (*opred_solver_path)(uint64_t tick,unsigned steps,const double u_now[OPRED_CHANNELS],const double (*u)[OPRED_CHANNELS],const predict_pose *at,
                                const double rates[OPRED_AXES],int again,predict_pose *path);
static uint64_t opred_solver_drawn,opred_solver_switches;
/* Slot 10: the entries swapped in this call (MoveWorker only). */
static __attribute__((aligned(16))) float opred_blocks[PILOT_SLOTS][32];
static unsigned char *volatile *opred_open_at[PILOT_SLOTS];
static unsigned char *opred_open_saved[PILOT_SLOTS],*opred_open_object[PILOT_SLOTS];
static int opred_open;
static uint64_t opred_present_catchup;   /* present calls skipped while this client is a joiner catching up */
static uint64_t opred_present_calls,opred_present_applied,opred_present_restored,opred_present_lost,opred_present_refused,
    opred_present_stale,opred_present_previous,opred_present_thread;
/* The camera's view bank follows the presented own ship (lockstep_render_display.h, rdisp_follow_enter): bank written and
 * put back, eye put back (render-only frames), skipped because stage 2/3 wrote the bank, swapped ship not in the camera's
 * chain, parent differs, no table, view blocks cached before slot 10. */
static uint64_t opred_follow_written,opred_follow_restored,opred_follow_eye,opred_follow_rdisp,opred_follow_outside,
    opred_follow_parent,opred_follow_table,opred_follow_cached,opred_follow_replaced;   /* replaced: X4 made the bank anew in the call */
/* The camera bank's layout pins (lockstep_render_display.h): present and swap follow with the bank. */
static int rdisp_pins(void);

/* ---- features: the held controls of a slot, folded from its stock records ---- */
static int opred_index(const uint16_t *list,unsigned count,unsigned id) {
    for(unsigned i=0;i<count;i++) if(list[i]==id) return (int)i;
    return -1;
}
/* One record's events in order: ranges and states are held, the wheel (range 0xa) is an impulse of
 * its own tick, actions and SPACE edges are counted (not modelled). A record without the cursor
 * flag has zero cursor outputs (d95180 then reads zero). */
static void opred_fold(opred_held *h,const pstk_record *r,uint64_t *actions,uint64_t *edges) {
    int wheel=opred_index(pstk_replay_ranges,OPRED_RANGES,0xa);
    if(wheel>=0) h->range[wheel]=0.0f;
    for(unsigned i=0;i<r->count;i++) {
        const pstk_event *e=&r->events[i];int at;
        if(e->kind==PSTK_RANGE && (at=opred_index(pstk_replay_ranges,OPRED_RANGES,e->id))>=0) {
            float f;memcpy(&f,&e->value,4);if(isfinite(f)) h->range[at]=f;
        } else if(e->kind==PSTK_STATE && (at=opred_index(pstk_replay_states,OPRED_STATES,e->id))>=0) h->state[at]=e->value?1:0;
        else if(e->kind==PSTK_ACTION) {if(actions) ++*actions;}
        else if(e->kind==PSTK_SPACE) {if(edges) ++*edges;}
    }
    for(unsigned i=0;i<OPRED_CURSOR;i++) h->cursor[i]=(r->flags&PSTK_FLAG_CURSOR) && isfinite(r->cursor[i])?r->cursor[i]:0.0f;
}
static void opred_features(const opred_held *h,double phi[OPRED_FEATURES]) {
    for(unsigned i=0;i<OPRED_CURSOR;i++) phi[i]=h->cursor[i];
    for(unsigned i=0;i<OPRED_RANGES;i++) phi[OPRED_CURSOR+i]=h->range[i];
    for(unsigned i=0;i<OPRED_STATES;i++) phi[OPRED_CURSOR+OPRED_RANGES+i]=h->state[i];
}
/* The record a slot applies at tick t, from the staging ring (consumed entries keep their bytes). */
static int opred_record_applied(unsigned slot,uint64_t t,pstk_record *r) {
    if(slot<1 || slot>PILOT_SLOTS) return 0;
    const pstk_staged *e=&pstk_ring[slot-1][t%PSTK_RING];
    return e->tick==t && e->length && pstk_decode(e->bytes,e->length,r);
}
/* A record that applies at t > now: the own slot's from this client's capture ring, another slot's
 * once it has arrived (staged and not yet consumed). */
static int opred_record_pending(unsigned slot,int own,uint64_t t,pstk_record *r) {
    if(own) {
        if(pilot_delay_of) {   /* the delay follows the step rate: the capture whose record applies at t, if any */
            for(uint64_t c=t>1?t-1:0;c && t-c<=OPRED_HORIZON_MAX+2u;c--) {
                const pstk_local *l=&pstk_locals[c%PSTK_RING];
                if(l->used && l->capture==c && l->apply==t) return pstk_decode(l->bytes,l->length,r);
            }
            return 0;
        }
        if(t<pilot_delay) return 0;
        const pstk_local *l=&pstk_locals[(t-pilot_delay)%PSTK_RING];
        return l->used && l->capture==t-pilot_delay && l->apply==t && pstk_decode(l->bytes,l->length,r);
    }
    if(slot<1 || slot>PILOT_SLOTS) return 0;
    const pstk_staged *e=&pstk_ring[slot-1][t%PSTK_RING];
    return e->present && e->tick==t && pstk_decode(e->bytes,e->length,r);
}

/* ---- recursive least squares (P symmetric, row major) ---- */
static void opred_rls_init(double *P,unsigned n) {
    memset(P,0,(size_t)n*n*sizeof(double));
    for(unsigned i=0;i<n;i++) P[i*n+i]=OPRED_P0;
}
/* Gain k = P x / (lambda + x'Px), then P = (P - k x'P) / lambda; no forgetting while the trace is
 * above its bound. 0 for a degenerate or non-finite update (P unchanged). */
static int opred_rls_gain(double *P,unsigned n,const double *x,double *k) {
    double Px[OPRED_CMD_DIM],trace=0,den;
    for(unsigned i=0;i<n;i++) trace+=P[i*n+i];
    double lambda=trace>OPRED_P_TRACE?1.0:OPRED_LAMBDA;
    den=lambda;
    for(unsigned i=0;i<n;i++) {double s=0;for(unsigned j=0;j<n;j++) s+=P[i*n+j]*x[j];Px[i]=s;den+=x[i]*s;}
    if(!isfinite(den) || den<=1e-12) return 0;
    for(unsigned i=0;i<n;i++) k[i]=Px[i]/den;
    for(unsigned i=0;i<n;i++) for(unsigned j=i;j<n;j++) {
        double v=(P[i*n+j]-k[i]*Px[j])/lambda;
        P[i*n+j]=P[j*n+i]=v;
    }
    return 1;
}
static double opred_dot(const double *a,const double *b,unsigned n) {double s=0;for(unsigned i=0;i<n;i++) s+=a[i]*b[i];return s;}

/* ---- command model ---- */
static void opred_command_reset(opred_command *m) {
    memset(m,0,sizeof(*m));opred_rls_init(m->P,OPRED_CMD_DIM);
    for(unsigned c=0;c<OPRED_CHANNELS;c++) m->w[c][c]=1.0; /* the prior: hold */
}
static void opred_command_input(const double u_prev[OPRED_CHANNELS],const double phi[OPRED_FEATURES],double x[OPRED_CMD_DIM]) {
    memcpy(x,u_prev,OPRED_CHANNELS*sizeof(double));memcpy(x+OPRED_CHANNELS,phi,OPRED_FEATURES*sizeof(double));x[OPRED_CMD_DIM-1]=1.0;
}
static int opred_command_ready(const opred_command *m,unsigned c) {
    return m->samples>=OPRED_READY && m->err_model[c]<OPRED_BETTER*m->err_hold[c];
}
/* One authoritative tick: u_prev and phi -> u_now. */
static void opred_command_learn(opred_command *m,const double u_prev[OPRED_CHANNELS],const double phi[OPRED_FEATURES],const double u_now[OPRED_CHANNELS]) {
    double x[OPRED_CMD_DIM],k[OPRED_CMD_DIM],e[OPRED_CHANNELS];
    opred_command_input(u_prev,phi,x);
    for(unsigned c=0;c<OPRED_CHANNELS;c++) {
        if(!isfinite(u_now[c]) || !isfinite(u_prev[c])) return;
        e[c]=u_now[c]-opred_dot(m->w[c],x,OPRED_CMD_DIM);
        double hold=u_now[c]-u_prev[c];
        m->err_model[c]+=OPRED_SLOW*(e[c]*e[c]-m->err_model[c]);m->err_hold[c]+=OPRED_SLOW*(hold*hold-m->err_hold[c]);
        if(!m->seen || u_now[c]<m->lo[c]) m->lo[c]=u_now[c];
        if(!m->seen || u_now[c]>m->hi[c]) m->hi[c]=u_now[c];
    }
    m->seen=1;
    if(!opred_rls_gain(m->P,OPRED_CMD_DIM,x,k)) return;
    for(unsigned c=0;c<OPRED_CHANNELS;c++) for(unsigned i=0;i<OPRED_CMD_DIM;i++) m->w[c][i]+=k[i]*e[c];
    ++m->samples;
}
/* One predicted step: a ready channel from its model (clamped to the range seen, with a tenth of
 * it as margin), any other held. */
static void opred_command_step(const opred_command *m,const double u_prev[OPRED_CHANNELS],const double phi[OPRED_FEATURES],double u[OPRED_CHANNELS]) {
    double x[OPRED_CMD_DIM];opred_command_input(u_prev,phi,x);
    for(unsigned c=0;c<OPRED_CHANNELS;c++) {
        double v=u_prev[c];
        if(opred_command_ready(m,c)) {
            double margin=0.1*(m->hi[c]-m->lo[c]),y=opred_dot(m->w[c],x,OPRED_CMD_DIM);
            if(isfinite(y)) v=y<m->lo[c]-margin?m->lo[c]-margin:y>m->hi[c]+margin?m->hi[c]+margin:y;
        }
        u[c]=v;
    }
}

/* ---- response model ---- */
static double opred_noise(unsigned axis) {return axis<3?PREDICT_LINEAR_NOISE:PREDICT_ANGULAR_NOISE;}
static void opred_axis_reset(opred_axis *a) {memset(a,0,sizeof(*a));opred_rls_init(a->P,OPRED_AXIS_DIM);a->w[0]=1.0;} /* prior: constant velocity */
static void opred_axis_input(double v_prev,const double u[OPRED_CHANNELS],double x[OPRED_AXIS_DIM]) {
    x[0]=v_prev;memcpy(x+1,u,OPRED_CHANNELS*sizeof(double));x[OPRED_AXIS_DIM-1]=1.0;
}
static int opred_axis_ready(const opred_axis *a) {return a->samples>=OPRED_READY && a->err_model<OPRED_BETTER*a->err_hold;}
/* The model's next velocity as a prediction uses it: a in [0,1], the change within the envelope. */
static double opred_axis_predict(const opred_axis *a,double v,const double u[OPRED_CHANNELS]) {
    double w[OPRED_AXIS_DIM],x[OPRED_AXIS_DIM];memcpy(w,a->w,sizeof(w));
    if(w[0]<0) w[0]=0;
    if(w[0]>1) w[0]=1;
    opred_axis_input(v,u,x);
    double next=opred_dot(w,x,OPRED_AXIS_DIM),up=a->envelope[0]>0?a->envelope[0]:a->envelope[1],down=a->envelope[1]>0?a->envelope[1]:a->envelope[0];
    if(!isfinite(next)) return next;
    if(up>0 && next>v+OPRED_ENVELOPE_MARGIN*up) next=v+OPRED_ENVELOPE_MARGIN*up;
    if(down>0 && next<v-OPRED_ENVELOPE_MARGIN*down) next=v-OPRED_ENVELOPE_MARGIN*down;
    return next;
}
static void opred_axis_learn(opred_axis *a,unsigned axis,double v_prev,const double u_prev[OPRED_CHANNELS],const double u[OPRED_CHANNELS],double v_now) {
    double x[OPRED_AXIS_DIM],k[OPRED_AXIS_DIM];
    if(!isfinite(v_prev) || !isfinite(v_now)) {++a->refused;return;}
    opred_axis_input(v_prev,u,x);
    /* e: the linear fit's residual; p: the error of the prediction as made (clamped), which decides readiness. */
    double e=v_now-opred_dot(a->w,x,OPRED_AXIS_DIM),p=v_now-opred_axis_predict(a,v_prev,u),hold=v_now-v_prev,noise=opred_noise(axis);
    if(!isfinite(e) || !isfinite(p)) {++a->refused;return;}
    /* An impulse the controls did not cause (once the model is in use): the controls held still this step,
     * the prediction error is far beyond the recent ones and leaves most of the change unexplained. A model
     * that keeps refusing (about three steps in a row) is the wrong one: it fits again. */
    int changed=0;
    for(unsigned c=0;c<OPRED_CHANNELS;c++) if(fabs(u[c]-u_prev[c])>1e-6) changed=1;
    double scale=a->err_fast>a->err_model?a->err_fast:a->err_model;
    if(scale<noise*noise) scale=noise*noise;
    int outlier=opred_axis_ready(a) && !changed && a->refusing<OPRED_REFUSING && p*p>OPRED_OUTLIER*scale && p*p>OPRED_UNEXPLAINED*hold*hold;
    a->refusing+=OPRED_FAST*((outlier?1.0:0.0)-a->refusing);
    if(outlier) {++a->refused;return;}
    a->err_model+=OPRED_SLOW*(p*p-a->err_model);a->err_hold+=OPRED_SLOW*(hold*hold-a->err_hold);a->err_fast+=OPRED_FAST*(p*p-a->err_fast);
    /* A change at the envelope is the acceleration limit: the linear fit leaves it to the clamp. */
    double *side=&a->envelope[hold<0];
    int established=a->samples>=OPRED_READY && *side>noise,saturated=*side>noise && fabs(hold)>=OPRED_SATURATED**side;
    /* The envelope follows the changes seen; once established it grows by half at most per step (one
     * impulse cannot open it). */
    double grown=established?OPRED_ENVELOPE_GROWTH**side:fabs(hold);
    a->envelope[0]*=OPRED_ENVELOPE_DECAY;a->envelope[1]*=OPRED_ENVELOPE_DECAY;
    if(fabs(hold)>*side) *side=fabs(hold)<grown?fabs(hold):grown;
    if(saturated) {++a->saturated;return;}
    if(!opred_rls_gain(a->P,OPRED_AXIS_DIM,x,k)) return;
    for(unsigned i=0;i<OPRED_AXIS_DIM;i++) a->w[i]+=k[i]*e;
    ++a->samples;
}
/* One step of every axis: the model where ready (a in [0,1], the change within the envelope), else
 * constant velocity; model = 0 forces constant velocity (flight control off). The tests step the axis models alone with it
 * (the paths take opred_path_step). */
static __attribute__((unused)) void opred_axes_step(const opred_axis *axes,int model,double v[OPRED_AXES],const double u[OPRED_CHANNELS],uint64_t *nonfinite) {
    for(unsigned i=0;i<OPRED_AXES;i++) {
        if(!model || !opred_axis_ready(&axes[i])) continue;
        double next=opred_axis_predict(&axes[i],v[i],u);
        if(!isfinite(next)) {if(nonfinite) ++*nonfinite;continue;}
        v[i]=next;
    }
}
/* ---- rate model (opred_rate) ---- */
#define OPRED_RATE_STEADY 3u        /* ticks the controls are held for a steady sample */
#define OPRED_RATE_STILL 0.01       /* ... and the rate moves less than this fraction (or twice the noise) in each of the last two ticks */
#define OPRED_RATE_SCORE 0.01       /* the h-step error means: about 100 predictions */
#define OPRED_RATE_P0 100.0
#define OPRED_TOLD_RATE 0.02        /* rad/s: ... the rate changed by this over the horizon */
#define OPRED_TOLD_ANGLE 0.002      /* rad: a prediction tells the turn models apart when they differ by this, or ... */
/* gate.own_predict_feel: native_gate_own_predict_stop / _turns / _zones / _smooth / _ramp */
static int opred_stop_rule=1,opred_turns_rule=1,opred_zones_rule=1,opred_smooth_rule=1,opred_ramp_rule=1;
static int opred_feel(int stop,int turns,int zones,int smooth,int ramp) {   /* before gate.own_predict; afterwards the same values only */
    if((stop!=0 && stop!=1) || (turns!=0 && turns!=1) || (zones!=0 && zones!=1) || (smooth!=0 && smooth!=1) || (ramp!=0 && ramp!=1)) return 0;
    if(opred_armed) return opred_stop_rule==stop && opred_turns_rule==turns && opred_zones_rule==zones && opred_smooth_rule==smooth && opred_ramp_rule==ramp;
    opred_stop_rule=stop;opred_turns_rule=turns;opred_zones_rule=zones;opred_smooth_rule=smooth;opred_ramp_rule=ramp;return 1;
}
static void opred_rate_reset(opred_rate *r) {
    memset(r,0,sizeof(*r));opred_rls_init(r->PG,OPRED_CHANNELS+1);opred_rls_init(r->Pw,2);
    for(unsigned i=0;i<(OPRED_CHANNELS+1)*(OPRED_CHANNELS+1);i++) r->PG[i]*=OPRED_RATE_P0/OPRED_P0;
    for(unsigned i=0;i<4;i++) r->Pw[i]*=10.0/OPRED_P0;
    r->w[0]=0.5;r->w[1]=0.3;
}
/* The space suit (native_gate_own_predict_suit, 10 Dec; the owner's hand test of 0.26.5-pre7 at about 16:25: the space suit felt
 * jumpy when flown, as if WASD and the camera moved it the way they move the walking view). In that game player 1 flew a
 * suit twice (ticks 15370-16425, 18529-18831): the walking view's machinery stood still all along (WALK_SMOOTH_ROW pose=0 in all
 * 4,201 frames, FOOT_PREDICT and RENDER_DISPLAY walk= unchanged); the own-ship prediction drew the suit 5 steps ahead, its
 * models fitted on the ship before (the reset at the suit's entry clears the history, not the models): of its h-step
 * predictions in the suit 42 % were 0.3 to 1 m off (ship flight: the models' error is small against the ship's own motion; a
 * suit moves a few m/s next to a hull, so a correction of a metre shows as a jump of the whole view).
 *   'lead'   as before: the suit drawn ahead like a ship, with the models the slot had (the switch's absent value)
 *   'off'    no lead in a suit (h_eff ramps to 0 as at superhighway speeds): no correction can show, the keys show one input
 *            delay late
 *   'refit'  the slot keeps two sets of models, one for its ships and one for its suits, and swaps them when the flown
 *            object's class changes: the suit's own response is learnt from its own steps (none at the first suit: the
 *            models start afresh, constant velocity until they beat it, as at the session's start)
 * A suit: the flown object's vtable is U::SpaceSuit's (lockstep_pilot_death.h PVEH_SUIT_VTABLE, a guarded read). */
enum {OPRED_SUIT_LEAD,OPRED_SUIT_OFF,OPRED_SUIT_REFIT,OPRED_SUIT_MODES};
static int opred_suit_mode=OPRED_SUIT_LEAD;
static const char *const opred_suit_names[OPRED_SUIT_MODES]={"lead","off","refit"};
static int opred_suit_set(int mode) {   /* before gate.own_predict; afterwards the same value only */
    if(mode<0 || mode>=OPRED_SUIT_MODES) return 0;
    if(opred_armed) return opred_suit_mode==mode;
    opred_suit_mode=mode;return 1;
}
static int opred_suit_vtable(const unsigned char *object) {
    void *vtable=NULL;
    return object && pnat_base && read_local(object,&vtable,8) && vtable==(void*)(X4B(pnat_base,PVEH_SUIT_VTABLE));
}
static int (*opred_suit_of)(const unsigned char *object)=opred_suit_vtable;   /* a test's stand-in */
static void opred_suit_change(opred_slot *p,unsigned suit) {
    p->suit=suit;++p->suit_swaps;
    if(opred_suit_mode!=OPRED_SUIT_REFIT) return;
    opred_models was;was.cmd=p->cmd;memcpy(was.axis,p->axis,sizeof(was.axis));memcpy(was.rate,p->rate,sizeof(was.rate));was.valid=1;
    if(p->other.valid) {p->cmd=p->other.cmd;memcpy(p->axis,p->other.axis,sizeof(p->axis));memcpy(p->rate,p->other.rate,sizeof(p->rate));}
    else {opred_command_reset(&p->cmd);for(unsigned a=0;a<OPRED_AXES;a++) {opred_axis_reset(&p->axis[a]);opred_rate_reset(&p->rate[a]);}}
    p->other=was;
}
static double opred_rate_target(const opred_rate *r,const double u[OPRED_CHANNELS]) {
    double t=r->G[OPRED_CHANNELS];
    for(unsigned c=0;c<OPRED_CHANNELS;c++) t+=r->G[c]*u[c];
    return t;
}
static int opred_rate_ready(const opred_rate *r) {return r->steady>=OPRED_READY && r->fitted>=OPRED_READY;}
/* Drawn by the rate model: ready, scored on enough predictions, and better over the horizon than the axis model and than
 * constant velocity (never knowingly worse than what was drawn before). */
static int opred_rate_use(const opred_rate *r) {
    const double *err=r->ap?r->ap_err:r->err;
    return opred_rate_ready(r) && (r->ap?r->ap_checks:r->checks)>=OPRED_READY && err[1]<err[0] && err[1]<OPRED_BETTER*err[2];
}
/* One step: the next rate from (v, dv) under u; *dv becomes this step's change. */
static double opred_rate_step(const opred_rate *r,double v,double *dv,const double u[OPRED_CHANNELS]) {
    double d=r->w[0]**dv+r->w[1]*(opred_rate_target(r,u)-v);
    const double up=r->envelope[0]>0?r->envelope[0]:r->envelope[1],down=r->envelope[1]>0?r->envelope[1]:r->envelope[0];
    if(up>0 && d>up) d=up;
    if(down>0 && d<-down) d=-down;
    *dv=d;return v+d;
}
/* One authoritative tick: the rates v2 = v(t-2), v1, v0 = v(t) and the channels u2 = u(t-2), u1, u0 = u(t). */
static void opred_rate_learn(opred_rate *r,unsigned axis,double v2,double v1,double v0,const double u2[OPRED_CHANNELS],
                             const double u1[OPRED_CHANNELS],const double u0[OPRED_CHANNELS]) {
    const double noise=opred_noise(axis),dv=v0-v1,dvp=v1-v2;
    if(!isfinite(dv) || !isfinite(dvp)) return;
    double *side=&r->envelope[dv<0];
    r->envelope[0]*=OPRED_ENVELOPE_DECAY;r->envelope[1]*=OPRED_ENVELOPE_DECAY;
    if(fabs(dv)>*side) *side=r->fitted<OPRED_READY?fabs(dv):fabs(dv)<OPRED_ENVELOPE_GROWTH**side?fabs(dv):OPRED_ENVELOPE_GROWTH**side;
    int held=1;
    for(unsigned c=0;c<OPRED_CHANNELS;c++) if(fabs(u0[c]-u1[c])>1e-6 || fabs(u1[c]-u2[c])>1e-6) held=0;
    const double still=fmax(2.0*noise,OPRED_RATE_STILL*fabs(v0));
    double x[OPRED_CHANNELS+1],k[OPRED_CHANNELS+1];
    if(held && fabs(dv)<still && fabs(dvp)<still) {
        memcpy(x,u0,OPRED_CHANNELS*sizeof(double));x[OPRED_CHANNELS]=1.0;
        const double e=v0-opred_rate_target(r,u0);
        if(isfinite(e) && opred_rls_gain(r->PG,OPRED_CHANNELS+1,x,k)) {for(unsigned i=0;i<=OPRED_CHANNELS;i++) r->G[i]+=k[i]*e;++r->steady;}
    }
    if(r->steady<OPRED_READY) return;
    const double e=opred_rate_target(r,u0)-v1;
    const int saturated=*side>noise && fabs(dv)>=OPRED_SATURATED**side;
    if(saturated || !(fabs(e)>noise || fabs(dvp)>noise)) return;
    x[0]=dvp;x[1]=e;
    const double residual=dv-r->w[0]*dvp-r->w[1]*e;
    if(isfinite(residual) && opred_rls_gain(r->Pw,2,x,k)) {r->w[0]+=k[0]*residual;r->w[1]+=k[1]*residual;++r->fitted;}
}
/* One step of every axis on a path: constant velocity, the axis models (where ready), the rate models (where ready), or
 * the chosen one per axis (the rate model where opred_rate_use, else the axis model where ready). dv carries each axis's
 * last change (the rate model's state). */
static void opred_path_step(const opred_slot *p,int path,double v[OPRED_AXES],double dv[OPRED_AXES],const double u[OPRED_CHANNELS],uint64_t *nonfinite) {
    if(path==OPRED_PATH_DEAD) return;
    for(unsigned i=0;i<OPRED_AXES;i++) {
        const int rate=path==OPRED_PATH_RATE?opred_rate_ready(&p->rate[i]):path==OPRED_PATH_CHOSEN?opred_rate_use(&p->rate[i]):0;
        double next=v[i],d=dv[i];
        if(rate) next=opred_rate_step(&p->rate[i],v[i],&d,u);
        else if(opred_axis_ready(&p->axis[i])) {next=opred_axis_predict(&p->axis[i],v[i],u);d=next-v[i];}
        if(!isfinite(next) || !isfinite(d)) {if(nonfinite) ++*nonfinite;continue;}
        v[i]=next;dv[i]=d;
    }
}
/* steps (>= 0, fractional) from (pose, v, dv): step k applies u[k] (the last one repeats); a partial step moves a fraction
 * of the velocity change and of dt. disp (optional): the displacement per axis (the rates times the time). Step k is the
 * session's step opred_run_from+1+k (0: every step as long as now), as long as that one will be (gate_tick_dt_at). */
static uint64_t opred_run_from;
static void opred_run(const opred_slot *p,int path,const predict_pose *base,const double v0[OPRED_AXES],const double dv0[OPRED_AXES],
                      const double (*u)[OPRED_CHANNELS],unsigned count,double steps,predict_pose *out,double v_out[OPRED_AXES],
                      double dv_out[OPRED_AXES],double disp[OPRED_AXES],uint64_t *nonfinite) {
    double v[OPRED_AXES],dv[OPRED_AXES];*out=*base;memcpy(v,v0,sizeof(v));
    if(dv0) memcpy(dv,dv0,sizeof(dv));else memset(dv,0,sizeof(dv));
    if(disp) memset(disp,0,OPRED_AXES*sizeof(double));
    for(unsigned k=0;steps>1e-9 && k<OPRED_HORIZON_MAX+2;k++) {
        double f=steps>=1.0?1.0:steps,next[OPRED_AXES],d[OPRED_AXES];memcpy(next,v,sizeof(next));memcpy(d,dv,sizeof(d));
        const double dt=opred_run_from?gate_tick_dt_at(opred_run_from+1u+k):PREDICT_DT;
        if(count) opred_path_step(p,path,next,d,u[k<count?k:count-1],nonfinite);
        for(unsigned i=0;i<OPRED_AXES;i++) {v[i]+=f*(next[i]-v[i]);dv[i]=d[i];if(disp) disp[i]+=v[i]*f*dt;}
        predict_advance(out,v,f*dt);
        steps-=f;
    }
    if(v_out) memcpy(v_out,v,sizeof(v));
    if(dv_out) memcpy(dv_out,dv,sizeof(dv));
}
/* The h-step scores: when the tick a prediction was made for arrives, each candidate's displacement per axis against the
 * simulated one (the rates of the h ticks since, all authoritative). */
static void opred_rate_score(opred_slot *p,const opred_entry *now) {
    if(!now->disp_valid || !now->predicted || now->made+opred_horizon!=now->tick) return;
    double actual[OPRED_AXES]={0};
    for(uint64_t t=now->made+1;t<=now->tick;t++) {
        const opred_entry *e=&p->ring[t%OPRED_RING];
        if(e->tick!=t || !e->rates_valid) return;
        for(unsigned i=0;i<OPRED_AXES;i++) actual[i]+=e->rates[i]*PREDICT_DT;
    }
    const opred_entry *made=&p->ring[now->made%OPRED_RING];
    if(opred_turns_rule && (made->tick!=now->made || !made->rates_valid || made->autopilot!=now->autopilot)) return;
    for(unsigned i=0;i<OPRED_AXES;i++) {
        opred_rate *r=&p->rate[i];const int ap=opred_turns_rule && now->autopilot;double *err=ap?r->ap_err:r->err;
        if(opred_turns_rule && !ap && i>=3) {
            const double a=now->disp[0][i],b=now->disp[1][i],c=now->disp[2][i],spread=fmax(a,fmax(b,c))-fmin(a,fmin(b,c));
            if(!(spread>OPRED_TOLD_ANGLE) && !(fabs(now->rates[i]-made->rates[i])>OPRED_TOLD_RATE)) continue;
        }
        for(unsigned k=0;k<3;k++) {const double d=now->disp[k][i]-actual[i];if(isfinite(d)) err[k]+=OPRED_RATE_SCORE*(d*d-err[k]);}
        ++*(ap?&r->ap_checks:&r->checks);
    }
}
/* The commands of the next h steps (u[k] applies at tick+1+k) and how many records were missing. */
static unsigned opred_future(opred_slot *p,unsigned slot,uint64_t tick,unsigned h,const double u_now[OPRED_CHANNELS],double (*u)[OPRED_CHANNELS]) {
    opred_held held=p->held;double phi[OPRED_FEATURES],prev[OPRED_CHANNELS],throttle[OPRED_HORIZON_MAX];unsigned missing=0;
    const unsigned throttles=p->own && opred_throttle_path && h<=OPRED_HORIZON_MAX?opred_throttle_path(slot,tick,h,throttle):0;
    memcpy(prev,u_now,sizeof(prev));
    for(unsigned k=0;k<h;k++) {
        pstk_record r;
        if(opred_record_pending(slot,p->own,tick+1+k,&r)) opred_fold(&held,&r,NULL,NULL);
        else ++missing;   /* held: the same controls, the same cursor */
        opred_features(&held,phi);
        opred_command_step(&p->cmd,prev,phi,u[k]);
        if(k<throttles) u[k][3]=throttle[k];   /* the smoothed throttle by the setpoint's own rules */
        memcpy(prev,u[k],sizeof(prev));
    }
    return missing;
}

/* The turning channels of a later step, exactly, while only the mouse steers (for opred_solver_path): X4 adds the mouse steering,
 * the keys and the stick and cuts the sum at 1, so with the same keys and stick a channel changes as the mouse does. The command
 * model above learns the same from scratch, for its first minute not well (os2, 6 Dec: 60 mrad at 10 steps). u keeps the
 * model's answer when a turning key or the stick changed, and for yaw and roll while the ship is rolled (the sums below come first). */
static double opred_unit(double x) {return x<-1.0?-1.0:x>1.0?1.0:x;}
/* What a key puts on a channel while held, at once and whole (ns1b, 6 Dec: each held for 20 steps): yaw pitch roll, strafing x y. */
#define OPRED_KEYED 5u
static const unsigned opred_keyed[OPRED_KEYED]={0u,1u,2u,4u,5u};   /* the channels */
static const struct {uint16_t id;signed char u[OPRED_KEYED];} opred_keys[]={
    {2,{-1,0,0,0,0}},{3,{1,0,0,0,0}},{4,{0,-1,0,0,0}},{5,{0,1,0,0,0}},{0x12,{0,0,1,0,0}},{0x13,{0,0,-1,0,0}},
    {6,{0,0,0,0,-1}},{7,{0,0,0,0,1}},{8,{0,0,0,1,0}},{9,{0,0,0,-1,0}},
    {0x70,{-1,-1,0,0,0}},{0x71,{1,-1,0,0,0}},{0x72,{-1,1,0,0,0}},{0x73,{1,1,0,0,0}},
    {0x74,{0,0,0,1,-1}},{0x75,{0,0,0,1,1}},{0x76,{0,0,0,-1,-1}},{0x77,{0,0,0,-1,1}}};
/* The channels' sums: the mouse's share, the stick's (the ranges 1 2 3: yaw pitch roll) and the keys', cut at 1. */
static void opred_sum(const opred_held *h,double sum[OPRED_KEYED]) {
    for(unsigned c=0;c<OPRED_KEYED;c++) sum[c]=c<3?(double)h->cursor[c]+(double)h->range[c]:0.0;
    for(unsigned k=0;k<sizeof(opred_keys)/sizeof(*opred_keys);k++) {
        const int at=opred_index(pstk_replay_states,OPRED_STATES,opred_keys[k].id);
        if(at>=0 && h->state[at]) for(unsigned c=0;c<OPRED_KEYED;c++) sum[c]+=opred_keys[k].u[c];
    }
    for(unsigned c=0;c<OPRED_KEYED;c++) sum[c]=opred_unit(sum[c]);
}
/* A channel is that sum, in the same step and without a curve: so in every step of os4 (4,389, three channels). Asked of each
 * step with the stick out or a key down; where it isn't so (another option of X4's), they are left to the model until it is
 * again. Bit 0: the turning channels, bit 1: strafing. */
static int opred_sums(const opred_held *now,const double u_now[OPRED_CHANNELS],unsigned *differs) {
    double sum[OPRED_KEYED];int same=3,out=0;opred_sum(now,sum);
    for(unsigned c=0;c<OPRED_KEYED;c++) {
        const int bit=c<3?1:2;
        if(!(fabs(u_now[opred_keyed[c]]-sum[c])<2e-3)) same&=~bit;
        if(fabs(sum[c]-(c<3?(double)now->cursor[c]:0.0))>0.02) out|=bit;
    }
    *differs=(*differs&~(unsigned)out)|((unsigned)(out&~same));
    return same&~(int)*differs;
}
static void opred_mouse(const opred_held *now,const double u_now[OPRED_CHANNELS],const opred_held *then,int exact,double u[OPRED_CHANNELS]) {
    double sum[OPRED_KEYED];opred_sum(then,sum);
    for(unsigned c=0;c<OPRED_KEYED;c++) if(exact&(c<3?1:2)) u[opred_keyed[c]]=sum[c];   /* the channels are the sums at this step (opred_sums): so they will be */
    if(exact&1) return;
    for(unsigned i=0;i<OPRED_STATES;i++) {
        const unsigned id=pstk_replay_states[i];
        if(((id>=2 && id<=9) || id==0x12 || id==0x13 || (id>=0x70 && id<=0x77)) && now->state[i]!=then->state[i]) return;
    }
    for(unsigned i=0;i<OPRED_RANGES;i++) if(pstk_replay_ranges[i]>=1 && pstk_replay_ranges[i]<=3 && now->range[i]!=then->range[i]) return;
    const int rolled=fabs(u_now[2])>1e-4 || fabs((double)then->cursor[2])>1e-4;
    for(unsigned i=0;i<3;i++) if(i==1 || !rolled) u[i]=opred_unit((double)then->cursor[i]+u_now[i]-opred_unit((double)now->cursor[i]));
}
/* ---- display smoothing ---- */
/* What of a jump exceeds its band (a smaller jump is shown at once: no lag from a small steady misprediction). */
static void opred_shrink(double v[3],double band) {
    double n=sqrt(predict_dot3(v,v)),k=n>band?(n-band)/n:0.0;
    for(unsigned i=0;i<3;i++) v[i]*=k;
}
/* C = lambda (C + the jump's excess over the bands); dropped beyond the snap bounds (1 = snapped). */
static int opred_smooth(predict_offset *c,const predict_pose *continuation,const predict_pose *next,double lambda,double snap_position,
                        double band_position,double band_angle) {
    double e[9],w[3],d[3];
    predict_mul_transposed(continuation->r,next->r,e);predict_log(e,w);
    for(unsigned i=0;i<3;i++) d[i]=continuation->p[i]-next->p[i];
    opred_shrink(d,band_position);opred_shrink(w,band_angle);
    for(unsigned i=0;i<3;i++) {c->p[i]=lambda*(c->p[i]+d[i]);c->r[i]=lambda*(c->r[i]+w[i]);}
    if(!(sqrt(predict_dot3(c->p,c->p))<=snap_position) || !(sqrt(predict_dot3(c->r,c->r))<=OPRED_SNAP_ANGLE)) {memset(c,0,sizeof(*c));return 1;}
    return 0;
}
/* The ramp rule (9 Dec, native_gate_own_predict_ramp, default on; false: as before). The part of a jump within its bands is
 * shown at once (opred_smooth), and with the play's interpolate the step's picture (offset -1) is where it shows: the own ship,
 * and the camera that hangs on it, jump by it at every step whose prediction moved: up to OPRED_BAND_ANGLE plus a tenth of
 * the step's turn (at 20 steps a second in a full yaw turn 6.4 mrad, about 9 px of the whole scene) and OPRED_BAND_POSITION
 * plus 1 % of the step's motion (0.9 m at 1,700 m/s: 4.5 mrad of a ship 200 m off). With the rule it is eased in over the
 * step's pictures instead: drawn whole at offset 0, as before, and not at all at -1, where the picture continues the previous
 * one; linear in between (opred_display_pose_of). Nothing lags: by the step's end the jump is in, as it was. Offsets above 0
 * (extrapolate) as before. This is that in-band part: the jump (the continuation against the new prediction, opred_smooth's
 * d) less what exceeds the bands. Cost: one rotation log a step; six multiply-adds a frame. */
static void opred_band_part(const predict_pose *continuation,const predict_pose *next,double band_position,double band_angle,predict_offset *b) {
    double e[9],w[3],d[3],dx[3],wx[3];
    predict_mul_transposed(continuation->r,next->r,e);predict_log(e,w);
    for(unsigned i=0;i<3;i++) {d[i]=continuation->p[i]-next->p[i];dx[i]=d[i];wx[i]=w[i];}
    opred_shrink(dx,band_position);opred_shrink(wx,band_angle);
    for(unsigned i=0;i<3;i++) {b->p[i]=d[i]-dx[i];b->r[i]=w[i]-wx[i];}
}
static void opred_stat_add(opred_stat *s,double value,const double *edges) {
    if(!isfinite(value)) return;
    unsigned b=0;
    if(edges) while(b<OPRED_BUCKETS-1 && value>=edges[b]) ++b;
    ++s->n;s->sum+=value;s->sq+=value*value;if(value>s->max) s->max=value;++s->bucket[b];
}

/* ---- engine reads (MoveWorker, slot 6) ---- */
/* The store offset of an image address in a slot's store (lockstep_pilot_slots.h order), or -1. */
static int opred_store_offset(unsigned address,unsigned size) {
    unsigned n=0;
    for(unsigned i=0;i<VPL_REGION_COUNT;i++) {
        const vpl_region *r=&vpl_regions[i];
        if(r->base!=VPL_BASE_IMAGE || !(PSLOT_CLASSES>>r->cls&1u)) continue;
        if(address>=r->offset && address+size<=r->offset+r->size) return (int)(n+address-r->offset);
        n+=r->size;
    }
    return -1;
}
static int opred_bank_read(unsigned slot,unsigned address,void *out,unsigned size) {
    if(slot==1) return pnat_base && read_local(X4B(pnat_base,address),out,size);
    if(slot<2 || slot>PILOT_SLOTS || !pslots[slot].seated) return 0;
    int at=opred_store_offset(address,size);
    if(at<0 || (unsigned)at+size>VPL_BLOCK_MAX) return 0;
    memcpy(out,pslots[slot].store+at,size);return 1;
}
/* 1 while the slot's autopilot flies, 0 not, 2 unread. */
static unsigned opred_autopilot(unsigned slot) {
    uint64_t target=0;return opred_bank_read(slot,OPRED_BANK_AUTOPILOT,&target,8)?target!=0:2u;
}
/* The slot's processed channels after this tick's update and its flight control. */
static int opred_controls(unsigned slot,double u[OPRED_CHANNELS],unsigned *flight) {
    float rot[3],throttle,linear[3];unsigned char on=0;
    if(!opred_bank_read(slot,OPRED_BANK_ROT,rot,sizeof(rot)) || !opred_bank_read(slot,OPRED_BANK_THROTTLE,&throttle,4) ||
       !opred_bank_read(slot,OPRED_BANK_LINEAR,linear,sizeof(linear)) || !opred_bank_read(slot,OPRED_BANK_FLIGHT,&on,1)) return 0;
    u[0]=rot[0];u[1]=rot[1];u[2]=rot[2];u[3]=throttle;u[4]=linear[0];u[5]=linear[1];u[6]=linear[2];
    for(unsigned c=0;c<OPRED_CHANNELS;c++) if(!isfinite(u[c])) return 0;
    *flight=on!=0;return 1;
}
/* The published pose block [A] of a component: its parent (cached = live), the block's address and
 * its first 16 floats. */
static int opred_view(unsigned char *object,unsigned char **parent,unsigned char *volatile **at,unsigned char **block,float pose[16]) {
    unsigned index=2;unsigned char *cached=NULL,*live=NULL,*b=NULL;
    if(!object || !read_local(X4P(PREDICT_VIEW_INDEX),&index,4) || index>1) return 0;
    unsigned char *vc=object+PREDICT_VIEW_CACHE+index*PREDICT_VIEW_STRIDE;
    if(!read_local(vc,&cached,8) || !read_local(object+0x70,&live,8) || !cached || cached!=live ||
       !read_local(vc+PREDICT_VIEW_BLOCK,&b,8) || !b || !read_local(b,pose,16*sizeof(float))) return 0;
    *parent=live;*block=b;if(at) *at=(unsigned char *volatile*)(vc+PREDICT_VIEW_BLOCK);
    return 1;
}
static void opred_floats(const predict_pose *pose,float out[12]) {predict_floats(pose,out);}
static int opred_same(const float block[16],const float xyz[12]) {
    double deviation[2];predict_view_deviation(block,xyz,deviation);
    return deviation[0]<=OPRED_SAME_POSITION && deviation[1]<=OPRED_SAME_ROTATION;
}

/* ---- the position lead's cap ('reach' in the header) ---- */
/* The next cap: free, it follows the lead (a step above it, so the lead is not shortened); near, it comes down to
 * OPRED_LEAD_POSITION; either way by half a step of the ship's own motion per step, OPRED_CAP_STEP_MIN at least. */
static double opred_cap_step(double cap,double lead,int free,double step) {
    double move=0.5*(isfinite(step) && step>0?step:0.0);if(move<OPRED_CAP_STEP_MIN) move=OPRED_CAP_STEP_MIN;
    if(!isfinite(cap)) cap=OPRED_LEAD_POSITION;
    if(free) {double top=(isfinite(lead) && lead>0?lead:0.0)+move;cap+=move;if(cap>top) cap=top;if(cap<OPRED_LEAD_POSITION) cap=OPRED_LEAD_POSITION;}
    else {cap-=move;if(cap<OPRED_LEAD_POSITION) cap=OPRED_LEAD_POSITION;}
    return cap;
}
/* The shown pose's position at most cap from the simulated one (the turn untouched); 1 when it was shortened. */
static int opred_cap_apply(predict_pose *shown,const predict_pose *sim,double cap) {
    double d[3],n=0;for(unsigned i=0;i<3;i++) {d[i]=shown->p[i]-sim->p[i];n+=d[i]*d[i];}
    n=sqrt(n);
    if(!(n>cap) || !isfinite(cap) || cap<0) return 0;
    const double k=cap/n;for(unsigned i=0;i<3;i++) shown->p[i]=sim->p[i]+d[i]*k;
    return 1;
}
/* ---- a path of poses, one per step (opred_solver_path) ---- */
/* The pose `steps` (>= 0, fractional) along path[0..count-1] from base, and the rates there; past its end the last step's go on. */
static void opred_along(const predict_pose *base,const predict_pose *path,unsigned count,double steps,predict_pose *out,double rates[OPRED_AXES]) {
    unsigned k=steps>0?(unsigned)ceil(steps-1e-9):1u;
    if(k<1) k=1;
    if(k>count) k=count;
    const predict_pose *from=k>1?&path[k-2]:base;
    predict_rates(from,&path[k-1],PREDICT_DT,rates);
    const double part=steps-(double)(k-1);
    *out=fabs(part-1.0)<1e-9?path[k-1]:*from;
    if(fabs(part-1.0)>=1e-9 && part>0) predict_advance(out,rates,part*PREDICT_DT);
}
/* ---- the per-tick step of one slot ---- */
static void opred_reset(opred_slot *p,unsigned cause) {
    memset(p->ring,0,sizeof(p->ring));memset(&p->correction,0,sizeof(p->correction));
    p->have_end=0;p->h_eff=0;p->ready=0;p->prev_valid=0;p->suspended=0;p->cap=OPRED_LEAD_POSITION;p->distrust_until=0;memset(&p->band,0,sizeof(p->band));
    if(cause<OPRED_RESETS) ++p->resets[cause];
}
/* Over a zone border at tick (before: the step before, in the old zone; pose: now, in the new one): 1 when the lead is kept. */
static int opred_carry(opred_slot *p,opred_entry *before,uint64_t tick,const predict_pose *pose) {
    if(!opred_zones_rule || before->tick!=tick-1 || !before->valid || !before->rates_valid || before->synthetic) return 0;
    const double speed=sqrt(predict_dot3(before->rates,before->rates));
    if(!(speed>=OPRED_CARRY_MIN && speed<=OPRED_SPEED_SUSPEND)) return 0;
    double w[3],e[9];
    for(unsigned i=0;i<3;i++) w[i]=-before->rates[3+i]*PREDICT_DT;
    predict_exp(w,e);predict_mul(e,pose->r,before->sim.r);predict_orthonormalize(before->sim.r);   /* predict_advance, undone */
    for(unsigned i=0;i<3;i++)
        before->sim.p[i]=pose->p[i]-(before->rates[0]*before->sim.r[i]+before->rates[1]*before->sim.r[3+i]+before->rates[2]*before->sim.r[6+i])*PREDICT_DT;
    before->synthetic=1;
    for(uint64_t t=tick;t<=tick+OPRED_HORIZON_MAX;t++) {   /* predicted in the old zone */
        opred_entry *ahead=&p->ring[t%OPRED_RING];
        if(ahead->tick==t) ahead->predicted=ahead->display_valid=ahead->disp_valid=0;
    }
    p->have_end=0;p->prev_valid=0;p->frame_rot_valid=0;memset(&p->correction,0,sizeof(p->correction));
    p->carry_until=tick+OPRED_CARRY_CLEAR;++p->carried;return 1;
}
/* Fold the records applied since the last tick into the held controls (a gap over the ring
 * restarts them). */
static void opred_fold_applied(opred_slot *p,unsigned slot,uint64_t tick) {
    if(!p->held_tick || tick<=p->held_tick || tick-p->held_tick>PSTK_RING/2) {memset(&p->held,0,sizeof(p->held));p->held_tick=tick-1;}
    for(uint64_t t=p->held_tick+1;t<=tick;t++) {
        pstk_record r;
        if(opred_record_applied(slot,t,&r)) opred_fold(&p->held,&r,&p->actions,&p->edges);
        else {int wheel=opred_index(pstk_replay_ranges,OPRED_RANGES,0xa);if(wheel>=0) p->held.range[wheel]=0.0f;}
    }
    p->held_tick=tick;opred_features(&p->held,p->phi);
}
static void opred_check(opred_slot *p,const opred_entry *now) {
    p->checked_now=0;p->last_shown_pos=p->last_shown_ang=-1;
    if(!now->predicted || now->made+opred_horizon!=now->tick) return;
    for(unsigned k=0;k<PREDICT_KINDS;k++) {
        if(k==PREDICT_DISPLAY && !now->display_valid) continue;
        double dp=predict_distance(&now->made_pose[k],&now->sim),da=predict_angle(now->made_pose[k].r,now->sim.r);
        opred_stat_add(&p->pos[k],dp,opred_pos_edges);opred_stat_add(&p->ang[k],da,NULL);
        if(k==PREDICT_MODEL) {p->last_pos=dp;p->last_ang=da;}
        if(k==PREDICT_DISPLAY) {p->last_shown_pos=dp;p->last_shown_ang=da;}
    }
    p->old_pos=now->old_valid?predict_distance(&now->made_old,&now->sim):p->last_pos;p->old_ang=now->old_valid?predict_angle(now->made_old.r,now->sim.r):p->last_ang;
    ++p->checked;p->checked_now=1;
}
static void opred_slot_frame(unsigned index,uint64_t tick) {
    opred_slot *p=&opred_slots[index];const pilot_slot *s=&pilot_slots[index];const unsigned slot=index+1;
    p->ready=0;p->checked_now=0;p->missing_now=0;p->raw_valid=0;
    opred_fold_applied(p,slot,tick);
    opred_entry *before=&p->ring[(tick-1)%OPRED_RING];
    predict_pose pose;unsigned char *parent=NULL,*block=NULL;float raw[16];int cause=-1,sampled=0,stale=0,stopped=0;
    if(s->dead || !s->resolved || !s->object) cause=OPRED_RESET_DEAD;
    else if(p->object && p->object!=s->object) cause=OPRED_RESET_SHIP;
    if(cause!=OPRED_RESET_DEAD) {
        sampled=opred_view(s->object,&parent,NULL,&block,raw) && predict_pose_from_bank(raw,&pose);
        if(!sampled) cause=OPRED_RESET_READ;
        else if(cause<0 && p->parent && parent!=p->parent) cause=opred_carry(p,before,tick,&pose)?-1:OPRED_RESET_PARENT;
        else if(cause<0 && before->tick==tick-1 && before->rates_valid) {
            /* A superhighway (1 Dec, the user's 0.24 test as player 2: 'riding the highway looks choppy'): at a steady
             * 10 km/s (PILOT_SHIPS: 21.4 km every 60 ticks) the old 50 m test reset the predictor on every tick it could
             * check (resets jump:1128, 300 per 600 ticks), so every other step was drawn without motion and the camera,
             * which follows the drawn ship, stood still for that step's frames. Every check failing at a steady mean
             * speed means uneven samples [I: the published pose block holding the previous step's pose on alternate
             * steps, the rates reading 0 and 2 steps in turn; not yet seen in rows]. A sample that holds the previous
             * one while the ship moved is continued from the previous step (once; never learnt from, never scored,
             * counted as stale=), and the test allows one and a half steps of the ship's own motion besides the 50 m. */
            predict_pose expected=before->sim;predict_advance(&expected,before->rates,PREDICT_DT);
            const double step=sqrt(predict_dot3(before->rates,before->rates))*PREDICT_DT;
            /* The same sample a second time: the ship stands (hand test, 6 Dec: placed 67 m on and parked; from tick 2004 the
             * first repeat was continued by 67 m, the next read as 67 m back, which made the one after it 'stale' again: 81
             * snaps, every second step for 4.6 s, until it moved). The continued step is taken back: at rest, no change of
             * the rates (the models' state), nothing learnt from it. A single repeat is continued as before. */
            if(opred_stop_rule && before->synthetic && opred_same(raw,p->sim_floats)) {before->sim=pose;memset(before->rates,0,sizeof(before->rates));stopped=1;++p->stopped;}
            else if(!before->synthetic && step>OPRED_STALE_MOTION && opred_same(raw,p->sim_floats)) {stale=1;pose=expected;++p->stale;}
            else if(predict_distance(&expected,&pose)>OPRED_TELEPORT+OPRED_TELEPORT_STEPS*step) cause=OPRED_RESET_JUMP;
        }
    }
    if(cause>=0 && (cause!=OPRED_RESET_DEAD || p->object)) opred_reset(p,(unsigned)cause);
    p->object=cause==OPRED_RESET_DEAD?NULL:s->object;
    if(p->object) {const unsigned suit=opred_suit_of(p->object)?1u:0u;if(suit!=p->suit) opred_suit_change(p,suit);}
    if(!sampled) {p->parent=NULL;return;}
    if(p->suit) ++p->suit_ticks;
    p->parent=parent;
    opred_entry *now=&p->ring[tick%OPRED_RING];
    int have_before=before->tick==tick-1 && before->valid;
    if(now->tick!=tick) {memset(now,0,sizeof(*now));now->tick=tick;} /* else: the prediction made for this tick stays */
    now->valid=1;now->sim=pose;now->rates_valid=0;now->synthetic=(unsigned)stale;++p->samples;
    now->u_valid=opred_controls(slot,now->u,&now->flight);
    now->autopilot=opred_autopilot(slot)==1;
    for(unsigned i=0;i<OPRED_AXES;i++) p->rate[i].ap=opred_turns_rule && now->autopilot;
    if(have_before) {predict_rates(&before->sim,&pose,PREDICT_DT,now->rates);now->rates_valid=1;}
    /* Learn from this authoritative tick (flight control on at both ends). */
    int driven=have_before && before->u_valid && now->u_valid && before->flight && now->flight && !now->synthetic && !before->synthetic;
    if(driven) opred_command_learn(&p->cmd,before->u,p->phi,now->u);
    if(driven && before->rates_valid && now->rates_valid)
        for(unsigned i=0;i<OPRED_AXES;i++) opred_axis_learn(&p->axis[i],i,before->rates[i],before->u,now->u,now->rates[i]);
    const opred_entry *before2=&p->ring[(tick-2)%OPRED_RING];
    if(driven && tick>=2 && before2->tick==tick-2 && before2->valid && before2->u_valid && before2->flight && before2->rates_valid &&
       !before2->synthetic && before->rates_valid && now->rates_valid)
        for(unsigned i=0;i<OPRED_AXES;i++) opred_rate_learn(&p->rate[i],i,before2->rates[i],before->rates[i],now->rates[i],before2->u,before->u,now->u);
    if(!now->synthetic) {opred_check(p,now);opred_rate_score(p,now);}
    /* sim_floats: the block as sampled (slot 10 finds it there); p->sim: the pose predicted from (continued when stale). */
    p->sim=pose;opred_floats(&pose,p->sim_floats);
    if(stale) for(unsigned i=0;i<3;i++) {p->sim_floats[i]=raw[i];for(unsigned j=0;j<3;j++) p->sim_floats[3*(i+1)+j]=raw[4*(i+1)+j];}
    if(!now->rates_valid) { /* no velocity yet: shown as simulated */
        p->display=pose;opred_floats(&pose,p->shown);memset(p->end_rates,0,sizeof(p->end_rates));
        p->end=pose;p->have_end=0;p->h_eff=0;memset(&p->correction,0,sizeof(p->correction));memset(&p->band,0,sizeof(p->band)); /* the next tick starts its path afresh */
        p->display_tick=tick;p->ready=1;p->lead_now_pos=p->lead_now_ang=0;
        return;
    }
    /* Predict: the full horizon (measured) and the shown one (h_eff). */
    const unsigned h=opred_horizon;double u[OPRED_HORIZON_MAX][OPRED_CHANNELS],u_now[OPRED_CHANNELS];
    int model=now->u_valid && now->flight;
    if(now->u_valid) memcpy(u_now,now->u,sizeof(u_now));else memset(u_now,0,sizeof(u_now));
    p->missing_now=opred_future(p,slot,tick,h,u_now,u);p->missing+=p->missing_now;
    predict_pose full,dead,shown,cont;double rates_end[OPRED_AXES],speed=sqrt(predict_dot3(now->rates,now->rates));
    /* The rate models' state: this tick's change of every rate (none after a reset). */
    double dv_now[OPRED_AXES]={0},disp[3][OPRED_AXES];
    if(have_before && before->rates_valid) for(unsigned i=0;i<OPRED_AXES;i++) dv_now[i]=now->rates[i]-before->rates[i];
    const int path=model?OPRED_PATH_CHOSEN:OPRED_PATH_DEAD;
    const double (*uu)[OPRED_CHANNELS]=(const double (*)[OPRED_CHANNELS])u;
    opred_run_from=tick;
    opred_run(p,path,&pose,now->rates,dv_now,uu,h,(double)h,&full,NULL,NULL,NULL,&p->nonfinite);
    opred_run(p,OPRED_PATH_DEAD,&pose,now->rates,NULL,NULL,0,(double)h,&dead,NULL,NULL,disp[2],NULL);
    {   /* the candidates of the per-axis choice, scored when tick+h arrives (opred_rate_score) */
        predict_pose scratch;
        opred_run(p,model?OPRED_PATH_AXIS:OPRED_PATH_DEAD,&pose,now->rates,dv_now,uu,h,(double)h,&scratch,NULL,NULL,disp[0],NULL);
        opred_run(p,model?OPRED_PATH_RATE:OPRED_PATH_DEAD,&pose,now->rates,dv_now,uu,h,(double)h,&scratch,NULL,NULL,disp[1],NULL);
    }
    /* The own ship flown by hand: X4's own flight instead of the models (lockstep_own_solver.h). */
    predict_pose solved[OPRED_HORIZON_MAX+2],before_solved[OPRED_HORIZON_MAX+2];
    const predict_pose models=full;
    double us[OPRED_HORIZON_MAX+1][OPRED_CHANNELS];   /* this step's channels, then the commands */
    int solver=p->own && model && !now->autopilot && !now->synthetic && h>=1 && h<=OPRED_HORIZON_MAX && opred_solver_path;
    if(solver) {
        const int sums=opred_sums(&p->held,u_now,&p->sums_differ);
        opred_held held=p->held;memcpy(us[0],u_now,sizeof(us[0]));memcpy(us+1,u,h*sizeof(us[0]));
        for(unsigned k=0;k<h;k++) {
            pstk_record r;
            if(opred_record_pending(slot,1,tick+1+k,&r)) opred_fold(&held,&r,NULL,NULL);
            opred_mouse(&p->held,u_now,&held,sums,us[1+k]);
        }
        solver=opred_solver_path(tick,h,u_now,(const double (*)[OPRED_CHANNELS])(us+1),&pose,now->rates,0,solved);
    }
    if(solver) {full=solved[h-1];++opred_solver_drawn;}
    if(p->own && (unsigned)solver!=p->solver_was) {p->solver_was=(unsigned)solver;p->soft_until=tick+OPRED_SOFT_STEPS;++opred_solver_switches;p->switched=tick;}
    p->rate_mask=0;
    for(unsigned i=0;model && i<OPRED_AXES;i++) if(opred_rate_use(&p->rate[i])) {p->rate_mask|=1u<<i;++p->rate[i].used;}
    ++p->predictions;
    /* The lead's target: none at superhighway speeds (hysteresis), with the model off constant velocity or a turn beyond the bound. */
    if(!p->suspended && speed>OPRED_SPEED_SUSPEND) {p->suspended=1;++p->suspends;}
    else if(p->suspended && speed<OPRED_SPEED_RESUME) p->suspended=0;
    int bounded=predict_distance(&full,&dead)>OPRED_LEAD_POSITION || predict_angle(full.r,pose.r)>OPRED_LEAD_ANGLE;
    /* Trust (3 Dec, the travel tests): what no model of the controls foresees (a collision, the travel drive's engage and
     * stop) makes a prediction miss by up to its whole lead. Under the old 1,200 m/s suspension that stayed small; with the
     * lead kept at speed one miss near the start's stations reached 312 m and 1.5 rad (the stock-script scenario at 800 m/s:
     * 3 snaps, the drawn turn's jerk 4 -> 50 rms). A prediction that came due this tick further off than
     * OPRED_TRUST_POSITION plus 15 % of the lead stops the lead for 2h steps (it ramps down and back as ever). */
    if(p->checked_now && p->last_pos>OPRED_TRUST_POSITION+OPRED_TRUST_LEAD*predict_distance(&full,&pose)) {
        if(tick>=p->distrust_until) ++p->distrusts;
        p->distrust_until=tick+2u*h;
    }
    if(tick<p->distrust_until) {bounded=1;++p->distrusted;}
    /* X4's own flight is not a model that can be lost: after a contact it goes on from the ship as it is now. Its lead never stops
     * in a fast turn, and the position is not held to 300 m near a station (os3, 6 Dec: the whole of the position's error there,
     * up to 340 m at 2,200 m/s, came and went as a drawn speed half or one and a half times the real one). */
    if(solver) bounded=0;
    if(bounded) ++p->bounded;
    if(solver && p->suit) ++p->suit_solver;
    const int suit_off=p->suit && opred_suit_mode==OPRED_SUIT_OFF;   /* native_gate_own_predict_suit 'off': no lead in a suit */
    double target=p->suspended || bounded || suit_off?0.0:(double)h,previous=p->h_eff,h_eff=previous;
    if(h_eff<target) {h_eff+=OPRED_RAMP;if(h_eff>target) h_eff=target;}
    else if(h_eff>target) {h_eff-=OPRED_RAMP;if(h_eff<target) h_eff=target;}
    double dv_end[OPRED_AXES];
    opred_run(p,path,&pose,now->rates,dv_now,uu,h,h_eff,&shown,rates_end,dv_end,NULL,&p->nonfinite);
    if(solver) {if(h_eff>0) opred_along(&pose,solved,h,h_eff,&shown,rates_end);memset(dv_end,0,sizeof(dv_end));}
    {   /* The position lead's cap near large objects ('reach' above). */
        const double lead=predict_distance(&shown,&pose);
        const int clear=solver?1:rdisp_clear_of(parent,s->object,pose.p,lead);
        ++p->clear[clear<0?0:clear?2:1];
        if(clear>=0 || tick>=p->carry_until) p->cap=opred_cap_step(p->cap,lead,clear>0,speed*PREDICT_DT);
        if(opred_cap_apply(&shown,&pose,p->cap)) ++p->capped;
    }
    /* The previous display path continued to this tick's end time, on the newest command. */
    if(p->have_end) {
        double steps=1.0+h_eff-previous;if(steps<0) steps=0;
        const double (*last)[OPRED_CHANNELS]=h_eff>0?(const double (*)[OPRED_CHANNELS])&u[(unsigned)ceil(h_eff)-1]:(const double (*)[OPRED_CHANNELS])&u_now;
        opred_run_from=tick-1u+(uint64_t)ceil(previous);
        opred_run(p,path,&p->end,p->end_rates,p->end_dv,last,1,steps,&cont,NULL,NULL,NULL,&p->nonfinite);
        /* Drawn by the solver a step ago too: from that step's state with the commands expected then, and the newest. Only a
         * surprise is left (a contact; a command the pending inputs did not give, as the command model learns a stick). */
        if(solver && p->solver_tick==tick-1 && p->solver_h==h && before->tick==tick-1 && before->u_valid) {
            double ignored[OPRED_AXES],then[OPRED_HORIZON_MAX+1][OPRED_CHANNELS];memcpy(then,p->solver_u,h*sizeof(then[0]));memcpy(then[h],us[h],sizeof(then[0]));
            if(before->rates_valid && opred_solver_path(tick-1,h+1,before->u,(const double (*)[OPRED_CHANNELS])then,&before->sim,before->rates,1,before_solved)) {
                opred_along(&before->sim,before_solved,h+1,1.0+h_eff,&cont,ignored);
                opred_cap_apply(&cont,&pose,p->cap);
            }
        }
        double lambda=opred_tau_ms?exp(-1000.0*PREDICT_DT/((double)opred_tau_ms*(tick<p->soft_until?OPRED_SOFT:1.0))):0.0;
        double spin=sqrt(predict_dot3(now->rates+3,now->rates+3));
        const double band_position=p->switched==tick?0.0:OPRED_BAND_POSITION+(opred_smooth_rule?OPRED_BAND_MOTION:OPRED_BAND_FRACTION)*speed*PREDICT_DT;
        const double band_angle=p->switched==tick?0.0:OPRED_BAND_ANGLE+OPRED_BAND_FRACTION*spin*PREDICT_DT;
        const int snapped=opred_smooth(&p->correction,&cont,&shown,lambda,OPRED_SNAP_POSITION+speed*PREDICT_DT,band_position,band_angle);
        if(snapped) ++p->snaps;
        if(opred_ramp_rule && !snapped) opred_band_part(&cont,&shown,band_position,band_angle,&p->band);else memset(&p->band,0,sizeof(p->band));
    } else {memset(&p->correction,0,sizeof(p->correction));memset(&p->band,0,sizeof(p->band));}
    predict_pose display;predict_offset_apply(&shown,&p->correction,&display);
    opred_run_from=0;
    if(solver) {p->solver_tick=tick;p->solver_h=h;memcpy(p->solver_u,us+1,h*sizeof(us[0]));}
    p->end=shown;memcpy(p->end_rates,rates_end,sizeof(rates_end));memcpy(p->end_dv,dv_end,sizeof(dv_end));p->h_eff=h_eff;p->have_end=1;
    p->display=display;opred_floats(&display,p->shown);p->display_tick=tick;p->ready=1;
    p->lead_now_pos=predict_distance(&display,&pose);p->lead_now_ang=predict_angle(display.r,pose.r);
    p->raw_autopilot=opred_autopilot(slot);
    p->raw_sample=stale?1u:stopped?2u:0u;
    p->raw_valid=1;p->raw_flight=now->u_valid?now->flight:2u;memcpy(p->raw_u,u_now,sizeof(p->raw_u));memcpy(p->raw_v,now->rates,sizeof(p->raw_v));
    predict_rates(&pose,&display,1.0,p->raw_lead);
    opred_stat_add(&p->lead_pos,p->lead_now_pos,NULL);opred_stat_add(&p->lead_ang,p->lead_now_ang,NULL);
    /* Store the predictions for tick+h. */
    opred_entry *target_entry=&p->ring[(tick+h)%OPRED_RING];
    memset(target_entry,0,sizeof(*target_entry));target_entry->tick=tick+h;target_entry->predicted=1;target_entry->made=tick;
    target_entry->made_old=models;target_entry->old_valid=1;
    target_entry->made_pose[PREDICT_MODEL]=full;target_entry->made_pose[PREDICT_DEAD]=dead;target_entry->made_pose[PREDICT_NONE]=pose;
    target_entry->made_pose[PREDICT_DISPLAY]=display;target_entry->display_valid=fabs(h_eff-(double)h)<1e-9;
    memcpy(target_entry->disp,disp,sizeof(disp));target_entry->disp_valid=model;
}
/* The displayed pose of a predicted slot at a display offset (steps from this tick, -1..1): the
 * shown pose moved at its last rates, the correction decayed by the offset. 0 without one. */
static int opred_display_pose_of(unsigned slot,double offset,float out[12],uint64_t tick,double limit) {
    if(!opred_armed || slot<1 || slot>pilot_slot_count) return 0;
    const opred_slot *p=&opred_slots[slot-1];
    if(!p->enabled || !p->ready || p->display_tick!=tick) return 0;
    if(!isfinite(offset) || offset==0.0) {memcpy(out,p->shown,sizeof(p->shown));return 1;}
    if(offset<-1.0) offset=-1.0;
    if(offset>limit) offset=limit;
    predict_pose moved=p->end,display;predict_offset c=p->correction;
    predict_advance(&moved,p->end_rates,offset*PREDICT_DT);
    double lambda=opred_tau_ms?exp(-1000.0*offset*PREDICT_DT/(double)opred_tau_ms):(offset>0?0.0:1.0);
    for(unsigned i=0;i<3;i++) {c.p[i]*=lambda;c.r[i]*=lambda;}
    if(offset<0) for(unsigned i=0;i<3;i++) {c.p[i]-=offset*p->band.p[i];c.r[i]-=offset*p->band.r[i];}   /* the ramp rule: none of it at 0 */
    predict_offset_apply(&moved,&c,&display);predict_floats(&display,out);
    return 1;
}
static int opred_display_pose(unsigned slot,double offset,float out[12]) {return opred_display_pose_of(slot,offset,out,stats.issued,1.0);}
/* The display offsets slot 10 drew with during the last step (the step frame's and each render-only frame's), as their
 * mean: where the HUD's projections aim (lockstep_own_predict_hud.h). Slot 6 runs once per step, slot 10 once per frame,
 * and the offsets are not around 0: with native_gate_render_motion = 'interpolate' (the play default) every frame draws
 * step N-1 advanced, so the step frame is at -1 and a render-only frame at about -0.5 (rdisp_sample). Markers placed for
 * offset 0 were then a whole step of camera motion ahead of the step frame's picture (hud4: the mean read 0 because only
 * 0..1 was counted; the user: better, still lagging). Placed for the mean they are off by half the spread at most. */
static uint64_t opred_offset_tick;static double opred_offset_sum,opred_offset_mean;static unsigned opred_offset_count;
static void opred_offset_note(double offset) {
    if(opred_offset_tick!=stats.issued) {
        if(opred_offset_count) opred_offset_mean=0.5*opred_offset_mean+0.5*(opred_offset_sum/(double)opred_offset_count);
        opred_offset_tick=stats.issued;opred_offset_sum=0.0;opred_offset_count=0;
    }
    if(isfinite(offset) && offset>=-1.0 && offset<=1.0) {opred_offset_sum+=offset;++opred_offset_count;}
}
static double opred_hud_offset(void) {
    const double mean=opred_offset_mean;
    return !isfinite(mean)?0.0:mean<-1.0?-1.0:mean>1.0?1.0:mean;
}

/* ---- slot 10 (present mode; MoveWorker, inside the render RNG split's wrapper) ---- */
static __attribute__((unused)) int opred_owns(const void *object) {
    for(unsigned i=0;opred_open && i<PILOT_SLOTS;i++) if(opred_open_at[i] && opred_open_object[i]==object) return 1;
    return 0;
}
/* hud = 0: slot 10's draw. hud = 1: the UI's projections in slot 6 (lockstep_own_predict_hud.h): the same swap at offset
 * 0, and before this tick's opred_frame has run (the start of slot 6) the pose is the previous tick's display advanced by
 * one step at its last rates (provisional: the block then holds this tick's simulated pose, which the predictor has not
 * sampled yet, so there is nothing to compare it with; the pointer swap and its restore are checked as ever). */
static uint64_t opred_hud_exact,opred_hud_provisional,opred_hud_stale,opred_hud_refused;
static int opred_present_enter_as(int hud) {
    if(!opred_armed || (opred_mode!=OPRED_PRESENT && opred_mode!=OPRED_SWAP) || !stats.active) return 0;
    if(join_catching_up()) {++opred_present_catchup;return 0;}   /* a joiner before its handover draws the plain steps */
    if(!hud) ++opred_present_calls;
    if(opred_open) {InterlockedIncrement64(&opred_failures);opred_stage=hud?"hud_nested":"present_nested";return 0;}
    if(GetCurrentThreadId()!=ui_thread) {++opred_present_thread;return 0;}
    double offset=hud?opred_hud_offset():opred_display_offset?opred_display_offset():0.0;
    if(!hud) opred_offset_note(offset);
    unsigned opened=0;
    for(unsigned i=0;i<pilot_slot_count && i<PILOT_SLOTS;i++) {
        opred_slot *p=&opred_slots[i];const pilot_slot *s=&pilot_slots[i];
        opred_open_at[i]=NULL;
        if(!p->enabled || !p->ready || !p->object) continue;
        const int provisional=hud && stats.issued && p->display_tick+1==stats.issued;
        if((p->display_tick!=stats.issued && !provisional) || s->object!=p->object) {++*(hud?&opred_hud_stale:&opred_present_stale);continue;}
        unsigned char *parent=NULL,*block=NULL,*volatile *at=NULL;float now[16];
        if(!opred_view(p->object,&parent,&at,&block,now) || parent!=p->parent) {++*(hud?&opred_hud_refused:&opred_present_refused);continue;}
        if(!provisional && !opred_same(now,p->sim_floats)) {
            if(hud || !p->prev_valid || !opred_same(now,p->prev_floats)) {++*(hud?&opred_hud_refused:&opred_present_refused);continue;}
            ++opred_present_previous; /* a render-only frame on the other bank */
        }
        float *mine=opred_blocks[i],shown[12];
        if(!read_local(block,mine,OPRED_BLOCK_BYTES)) {
            if(!read_local(block,mine,OPRED_BLOCK_MIN)) {++opred_present_refused;continue;}
            memset(mine+OPRED_BLOCK_MIN/4,0,sizeof(opred_blocks[i])-OPRED_BLOCK_MIN);
        }
        if(opred_mode==OPRED_SWAP) for(unsigned r=0;r<4;r++) memcpy(shown+3*r,now+4*r,3*sizeof(float)); /* the block's own pose */
        else if(provisional?!opred_display_pose_of(i+1,1.0+offset,shown,stats.issued-1,2.0):!opred_display_pose(i+1,offset,shown)) {
            ++*(hud?&opred_hud_stale:&opred_present_stale);continue;
        }
        for(unsigned r=0;r<4;r++) memcpy(mine+4*r,shown+3*r,3*sizeof(float)); /* w lanes stay the engine's */
        if(!hud && p->own) {   /* the drawn step since the previous frame (a choppy view: frames standing still at speed) */
            const double step=sqrt(predict_dot3(p->end_rates,p->end_rates))*PREDICT_DT;
            if(p->frame_parent==p->parent) {
                double d[3];for(unsigned c=0;c<3;c++) d[c]=(double)shown[c]-p->frame_last[c];
                const double moved=sqrt(predict_dot3(d,d));
                if(isfinite(moved)) {
                    ++p->frame_n;p->frame_sum+=moved;if(moved>p->frame_max) p->frame_max=moved;
                    if(step>OPRED_SPEED_RESUME*PREDICT_DT && moved<0.05*step) ++p->frame_still;   /* at travel and highway speeds */
                }
            }
            double rot[9];for(unsigned c=0;c<9;c++) rot[c]=(double)shown[3+c];
            if(p->frame_parent==p->parent && p->frame_rot_valid) {
                const double turn=predict_angle(p->frame_rot,rot);
                if(isfinite(turn) && p->frame_rot_valid>1 && turn>1e-3 && p->frame_turn>1e-3) {
                    const double jerk=fabs(turn-p->frame_turn);
                    ++p->frame_jerk_n;p->frame_jerk_sq+=jerk*jerk;if(jerk>p->frame_jerk_max) p->frame_jerk_max=jerk;
                }
                p->frame_turn=isfinite(turn)?turn:0.0;p->frame_rot_valid=2;
            } else p->frame_rot_valid=1;
            memcpy(p->frame_rot,rot,sizeof(rot));
            for(unsigned c=0;c<3;c++) p->frame_last[c]=shown[c];
            p->frame_parent=p->parent;
        }
        int swapped=0;
        __try {swapped=InterlockedCompareExchangePointer((void*volatile*)at,(void*)mine,(void*)block)==(void*)block;}
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {swapped=0;}
        if(!swapped) {++opred_present_refused;continue;}
        opred_open_at[i]=at;opred_open_saved[i]=block;opred_open_object[i]=p->object;++opened;
        if(!hud) ++opred_present_applied;else if(provisional) ++opred_hud_provisional;else ++opred_hud_exact;
    }
    opred_open=opened!=0;
    return opred_open;
}
static int opred_present_enter(void) {return opred_present_enter_as(0);}
/* After the original (also on unwind): every swapped entry back unless the engine replaced it. */
static void opred_present_leave(int entered) {
    if(!entered) return;
    for(unsigned i=PILOT_SLOTS;i-->0;) {
        unsigned char *volatile *at=opred_open_at[i];
        if(!at) continue;
        int back=-1;
        __try {back=InterlockedCompareExchangePointer((void*volatile*)at,(void*)opred_open_saved[i],(void*)opred_blocks[i])==(void*)opred_blocks[i];}
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {back=-1;}
        if(back==1) ++opred_present_restored;
        else if(back==0) ++opred_present_lost;   /* the engine's own pointer stands */
        else {InterlockedIncrement64(&opred_failures);opred_stage="present_restore";}
        opred_open_at[i]=NULL;
    }
    opred_open=0;
}
/* Main-thread gate tick: a present failure stops the gate (184). */
static int opred_check_live(void) {
    return !opred_armed || (opred_mode!=OPRED_PRESENT && opred_mode!=OPRED_SWAP) || !InterlockedCompareExchange64(&opred_failures,0,0);
}

/* ---- arming, the per-tick frame, rows ---- */
static int opred_arm(int mode,int others,unsigned tau_ms,unsigned cap,const char **why) {
    *why="-";
    if(opred_armed) {
        if(mode==opred_mode && others==opred_others && tau_ms==opred_tau_ms && cap==opred_cap && stats.active) return 1;
        *why="armed_differently";return 0;
    }
    if(mode!=OPRED_OBSERVE && mode!=OPRED_PRESENT && mode!=OPRED_SWAP) {*why="mode";return 0;}
    if(tau_ms>OPRED_TAU_MAX_MS || cap<1 || cap>OPRED_HORIZON_MAX || (others!=0 && others!=1)) {*why="range";return 0;}
    if(!stats.active || stats.issued) {*why="after_first_tick";return 0;}
    if(!pilot_armed || pilot_source!=PILOT_SOURCE_WIRE || !pilot_delay) {*why="needs_wire_pilot";return 0;}
    if(!pnat_armed || pnat_mode!=PNAT_MODE_STOCK || !pstk_capturing) {*why="needs_stock_capture";return 0;}
    if(stats.slot<1 || stats.slot>pilot_slot_count || stats.slot>PILOT_SLOTS || pstk_capture_slot!=stats.slot ||
       !(pstk_slot_mask>>(stats.slot-1)&1u)) {*why="own_slot_not_stock";return 0;}
    if(predict_armed) {*why="pilot_predict_armed";return 0;}
    if(mode!=OPRED_OBSERVE && (!render_rng_installed || render_rng_mode!=RENDER_RNG_SPLIT)) {*why="present_without_render_split";return 0;}
    if(mode!=OPRED_OBSERVE && (!predict_pins() || !rdisp_pins())) {*why="present_pins";return 0;}
    memset(opred_slots,0,sizeof(opred_slots));
    for(unsigned i=0;i<pilot_slot_count && i<PILOT_SLOTS;i++) {
        opred_slot *p=&opred_slots[i];
        p->own=i+1==stats.slot;
        p->enabled=(pstk_slot_mask>>i&1u) && (p->own || others);
        opred_command_reset(&p->cmd);
        for(unsigned a=0;a<OPRED_AXES;a++) {opred_axis_reset(&p->axis[a]);opred_rate_reset(&p->rate[a]);}
    }
    opred_mode=mode;opred_others=others;opred_tau_ms=tau_ms;opred_cap=cap;
    opred_horizon=pilot_delay<cap?pilot_delay:cap;
    if(opred_horizon>OPRED_HORIZON_MAX) opred_horizon=OPRED_HORIZON_MAX;
    opred_frames=opred_last_tick=0;opred_failures=0;opred_open=0;memset(opred_open_at,0,sizeof(opred_open_at));
    opred_present_calls=opred_present_applied=opred_present_restored=opred_present_lost=opred_present_refused=0;
    opred_present_stale=opred_present_previous=opred_present_thread=0;
    opred_follow_written=opred_follow_restored=opred_follow_eye=opred_follow_rdisp=opred_follow_outside=0;
    opred_follow_parent=opred_follow_table=opred_follow_cached=opred_follow_replaced=0;
    opred_armed=1;opred_stage="armed";return 1;
}
/* An adaptive plan replaced the delay armed at the menu (kmax+2): the horizon follows, or the ship would be
 * drawn up to the cap ahead whatever the real delay is. Arrives with tick 0's permits, before any prediction. */
static void opred_delay_adopted(void) {
    if(!opred_armed) return;
    unsigned h=pilot_delay<opred_cap?pilot_delay:opred_cap;
    opred_horizon=h>OPRED_HORIZON_MAX?OPRED_HORIZON_MAX:h;
}
/* The delay that follows the step rate (lockstep_pilot_early.h): the horizon reaches the record captured in this step; the
 * drawn lead goes there by OPRED_RAMP a step as ever. */
static void opred_delay_follows(uint64_t tick) {
    if(!pilot_delay_of) return;
    unsigned h=pilot_delay_for(tick);
    if(h>opred_cap) h=opred_cap;
    if(h>OPRED_HORIZON_MAX) h=OPRED_HORIZON_MAX;
    if(h) opred_horizon=h;
}
/* Once per admitted tick on the MoveWorker (slot 6), after this tick's stock capture. */
static int opred_frame(uint64_t tick,const char **why) {
    *why="-";
    if(!opred_armed) {*why="not_armed";return 0;}
    if(!tick || tick<=opred_last_tick || pstk_frame_tick!=tick) {*why="tick";return 0;}
    if(opred_open) {InterlockedIncrement64(&opred_failures);opred_stage="frame_in_render";*why="open";return 0;}
    opred_delay_follows(tick);
    for(unsigned i=0;i<pilot_slot_count && i<PILOT_SLOTS;i++) {
        opred_slot *p=&opred_slots[i];
        /* The previous tick's shown block, for a render-only frame on the other bank. */
        if(p->ready) {memcpy(p->prev_floats,p->sim_floats,sizeof(p->prev_floats));p->prev_valid=1;} else p->prev_valid=0;
        /* Absent (hot join): nobody steers it before its handover, so nothing to predict or present; it starts afresh at H. */
        if(p->enabled && !pilot_slot_present(i+1,tick)) {
            if(p->object) opred_reset(p,OPRED_RESETS);   /* not counted: no cause of the prediction's own */
            p->ready=0;p->object=NULL;p->parent=NULL;continue;
        }
        if(p->enabled) opred_slot_frame(i,tick);
    }
    opred_last_tick=tick;++opred_frames;
    if(!InterlockedCompareExchange64(&opred_failures,0,0)) opred_stage="live";   /* a counted failure keeps its name for the stop row */
    return 1;
}
static double opred_mean(const opred_stat *s) {return s->n?s->sum/(double)s->n:0.0;}
static double opred_rms(const opred_stat *s) {return s->n?sqrt(s->sq/(double)s->n):0.0;}
static unsigned opred_ready_mask(const opred_slot *p) { /* bits 0..6 command channels, 8..13 axes */
    unsigned m=0;
    for(unsigned c=0;c<OPRED_CHANNELS;c++) if(opred_command_ready(&p->cmd,c)) m|=1u<<c;
    for(unsigned a=0;a<OPRED_AXES;a++) if(opred_axis_ready(&p->axis[a])) m|=1u<<(8+a);
    return m;
}
/* Per tick: sK=h_eff/model error landed this tick (m, rad; - when none)/lead now (m, rad)/snaps/missing records. */
static int opred_row(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"tick=%llu h=%u",(unsigned long long)opred_last_tick,opred_horizon);
    for(unsigned i=0;n>0 && (size_t)n<capacity && i<pilot_slot_count && i<PILOT_SLOTS;i++) {
        const opred_slot *p=&opred_slots[i];int more;
        if(!p->enabled) continue;
        if(!p->ready) more=snprintf(out+n,capacity-(size_t)n," s%u=-",i+1);
        else if(p->checked_now) more=snprintf(out+n,capacity-(size_t)n," s%u=%.2g/%.3g/%.3g/%.3g/%.3g/%llu/%llu",i+1,p->h_eff,p->last_pos,p->last_ang,
            p->lead_now_pos,p->lead_now_ang,(unsigned long long)p->snaps,(unsigned long long)p->missing_now);
        else more=snprintf(out+n,capacity-(size_t)n," s%u=%.2g/-/-/%.3g/%.3g/%llu/%llu",i+1,p->h_eff,p->lead_now_pos,p->lead_now_ang,
            (unsigned long long)p->snaps,(unsigned long long)p->missing_now);
        if(more<0) return 0;
        n+=more;
    }
    /* raw=u (7 processed channels);v (body rates: linear x y z m/s, angular x y z rad/s);lead (the shown pose against the
     * simulated one, the same units per second of one: m, rad);flight;held ranges;held states (hex mask);cursor;autopilot (1 it flies, 2 unread);
     * sample (1 the previous one held, continued; 2 held again, it stands): the own slot. */
    for(unsigned i=0;n>0 && (size_t)n<capacity && i<pilot_slot_count && i<PILOT_SLOTS;i++) {
        const opred_slot *p=&opred_slots[i];
        if(!p->enabled || !p->own || !p->raw_valid) continue;
        int more=snprintf(out+n,capacity-(size_t)n," raw=");
        for(unsigned c=0;more>0 && c<OPRED_CHANNELS+2*OPRED_AXES;c++) {
            const double v=c<OPRED_CHANNELS?p->raw_u[c]:c<OPRED_CHANNELS+OPRED_AXES?p->raw_v[c-OPRED_CHANNELS]:p->raw_lead[c-OPRED_CHANNELS-OPRED_AXES];
            const int k=n+more<(int)capacity?snprintf(out+n+more,capacity-(size_t)(n+more),"%s%.5g",c==0?"":c==OPRED_CHANNELS||c==OPRED_CHANNELS+OPRED_AXES?";":",",v):-1;
            more=k<0?-1:more+k;
        }
        if(more>0 && n+more<(int)capacity) {
            uint32_t states=0;
            for(unsigned b=0;b<OPRED_STATES && b<32;b++) if(p->held.state[b]) states|=1u<<b;
            const int k=snprintf(out+n+more,capacity-(size_t)(n+more),";%u;%.3g,%.3g,%.3g,%.3g,%.3g,%.3g,%.3g;%x;%.3g,%.3g,%.3g;%u;%u",p->raw_flight,
                p->held.range[0],p->held.range[1],p->held.range[2],p->held.range[3],p->held.range[4],p->held.range[5],p->held.range[6],states,
                p->held.cursor[0],p->held.cursor[1],p->held.cursor[2],p->raw_autopilot,p->raw_sample);
            more=k<0?-1:more+k;
        }
        if(more<0) return 0;
        n+=more;break;   /* one own slot */
    }
    return n>0 && (size_t)n<capacity?n:0;
}
static int opred_status(char *out,size_t capacity) {
    static const char *kinds[PREDICT_KINDS]={"model","dead","none","display"};
    int n=snprintf(out,capacity,"mode=%s armed=%d horizon=%u cap=%u delay=%u tau_ms=%u others=%d frames=%llu tick=%llu stage=%s failures=%lld "
        "present_calls=%llu present_applied=%llu present_restored=%llu present_lost=%llu present_refused=%llu present_stale=%llu "
        "present_previous=%llu present_thread=%llu follow=%llu/%llu/%llu/%llu/%llu/%llu/%llu/%llu/%llu",
        opred_mode==OPRED_OBSERVE?"observe":opred_mode==OPRED_PRESENT?"present":opred_mode==OPRED_SWAP?"swap":"off",opred_armed,opred_horizon,opred_cap,pilot_delay,opred_tau_ms,
        opred_others,(unsigned long long)opred_frames,(unsigned long long)opred_last_tick,opred_stage,(long long)opred_failures,
        (unsigned long long)opred_present_calls,(unsigned long long)opred_present_applied,(unsigned long long)opred_present_restored,
        (unsigned long long)opred_present_lost,(unsigned long long)opred_present_refused,(unsigned long long)opred_present_stale,
        (unsigned long long)opred_present_previous,(unsigned long long)opred_present_thread,
        (unsigned long long)opred_follow_written,(unsigned long long)opred_follow_restored,(unsigned long long)opred_follow_eye,
        (unsigned long long)opred_follow_rdisp,(unsigned long long)opred_follow_outside,(unsigned long long)opred_follow_parent,
        (unsigned long long)opred_follow_table,(unsigned long long)opred_follow_cached,(unsigned long long)opred_follow_replaced);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," stop_rule=%d turns_rule=%d zones_rule=%d smooth_rule=%d ramp_rule=%d",opred_stop_rule,opred_turns_rule,opred_zones_rule,opred_smooth_rule,opred_ramp_rule);
    if(n>0 && (size_t)n<capacity) {   /* the space suit: mode/steps in a suit/class changes/suit steps drawn by X4's own flight (all slots) */
        uint64_t steps=0,swaps=0,solved=0;
        for(unsigned i=0;i<pilot_slot_count && i<PILOT_SLOTS;i++) {steps+=opred_slots[i].suit_ticks;swaps+=opred_slots[i].suit_swaps;solved+=opred_slots[i].suit_solver;}
        n+=snprintf(out+n,capacity-(size_t)n," suit=%s/%llu/%llu/%llu",opred_suit_names[opred_suit_mode],(unsigned long long)steps,
            (unsigned long long)swaps,(unsigned long long)solved);
    }
    if(n>0 && (size_t)n<capacity && opred_present_catchup) n+=snprintf(out+n,capacity-(size_t)n," present_catchup=%llu",(unsigned long long)opred_present_catchup);
    for(unsigned i=0;n>0 && (size_t)n<capacity && i<pilot_slot_count && i<PILOT_SLOTS;i++) {
        const opred_slot *p=&opred_slots[i];int more;
        if(!p->enabled) continue;
        more=snprintf(out+n,capacity-(size_t)n," s%u: own=%u samples=%llu predictions=%llu checked=%llu h_eff=%.2g snaps=%llu bounded=%llu suspends=%llu "
            "missing=%llu actions=%llu edges=%llu nonfinite=%llu stale=%llu stopped=%llu cap=%.0f capped=%llu clear=%llu/%llu/%llu distrusts=%llu/%llu carried=%llu ",i+1,p->own,(unsigned long long)p->samples,(unsigned long long)p->predictions,
            (unsigned long long)p->checked,p->h_eff,(unsigned long long)p->snaps,(unsigned long long)p->bounded,(unsigned long long)p->suspends,
            (unsigned long long)p->missing,(unsigned long long)p->actions,(unsigned long long)p->edges,(unsigned long long)p->nonfinite,(unsigned long long)p->stale,(unsigned long long)p->stopped,
            p->cap,(unsigned long long)p->capped,(unsigned long long)p->clear[0],(unsigned long long)p->clear[1],(unsigned long long)p->clear[2],
            (unsigned long long)p->distrusts,(unsigned long long)p->distrusted,(unsigned long long)p->carried);
        if(more<0) return 0;
        n+=more;
        if(p->own && n>0 && (size_t)n<capacity) {
            more=snprintf(out+n,capacity-(size_t)n,"frame_steps=%llu/%llu/%.4g/%.4g frame_turn_jerk=%llu/%.3g/%.3g ",(unsigned long long)p->frame_n,
                (unsigned long long)p->frame_still,p->frame_n?p->frame_sum/(double)p->frame_n:0.0,p->frame_max,(unsigned long long)p->frame_jerk_n,
                p->frame_jerk_n?1000.0*sqrt(p->frame_jerk_sq/(double)p->frame_jerk_n):0.0,1000.0*p->frame_jerk_max);
            if(more<0) return 0;
            n+=more;
        }
        if(n>0 && (size_t)n<capacity) {more=snprintf(out+n,capacity-(size_t)n,"resets=");if(more<0) return 0;n+=more;}
        for(unsigned r=0;n>0 && (size_t)n<capacity && r<OPRED_RESETS;r++) {
            more=snprintf(out+n,capacity-(size_t)n,"%s%s:%llu",r?",":"",opred_reset_names[r],(unsigned long long)p->resets[r]);
            if(more<0) return 0;
            n+=more;
        }
        if(n>0 && (size_t)n<capacity) {
            more=snprintf(out+n,capacity-(size_t)n," ready=%04x command=%llu axes=%llu,%llu,%llu,%llu,%llu,%llu refused=%llu,%llu,%llu,%llu,%llu,%llu",
                opred_ready_mask(p),(unsigned long long)p->cmd.samples,(unsigned long long)p->axis[0].samples,(unsigned long long)p->axis[1].samples,
                (unsigned long long)p->axis[2].samples,(unsigned long long)p->axis[3].samples,(unsigned long long)p->axis[4].samples,
                (unsigned long long)p->axis[5].samples,(unsigned long long)p->axis[0].refused,(unsigned long long)p->axis[1].refused,
                (unsigned long long)p->axis[2].refused,(unsigned long long)p->axis[3].refused,(unsigned long long)p->axis[4].refused,
                (unsigned long long)p->axis[5].refused);
            if(more<0) return 0;
            n+=more;
        }
        if(n>0 && (size_t)n<capacity) {   /* rate=drawn/ready masks, rerr=per axis RMS h-step error: axis model/rate model/constant velocity */
            unsigned ready=0;
            for(unsigned a=0;a<OPRED_AXES;a++) if(opred_rate_ready(&p->rate[a])) ready|=1u<<a;
            more=snprintf(out+n,capacity-(size_t)n," rate=%02x/%02x rerr=",p->rate_mask,ready);
            for(unsigned a=0;more>0 && a<OPRED_AXES && n+more<(int)capacity;a++) {
                const opred_rate *r=&p->rate[a];
                const int k=snprintf(out+n+more,capacity-(size_t)(n+more),"%s%.3g/%.3g/%.3g",a?",":"",sqrt(fmax(r->err[0],0)),sqrt(fmax(r->err[1],0)),sqrt(fmax(r->err[2],0)));
                more=k<0?-1:more+k;
            }
            if(more<0) return 0;
            n+=more;
        }
        for(unsigned k=0;n>0 && (size_t)n<capacity && k<PREDICT_KINDS;k++) {
            more=snprintf(out+n,capacity-(size_t)n," %s=%.4g/%.4g/%.4g,%.4g/%.4g/%.4g",kinds[k],opred_mean(&p->pos[k]),opred_rms(&p->pos[k]),p->pos[k].max,
                opred_mean(&p->ang[k]),opred_rms(&p->ang[k]),p->ang[k].max);
            if(more<0) return 0;
            n+=more;
        }
        if(n>0 && (size_t)n<capacity) {
            more=snprintf(out+n,capacity-(size_t)n," lead=%.4g/%.4g/%.4g,%.4g/%.4g/%.4g hist=",opred_mean(&p->lead_pos),opred_rms(&p->lead_pos),
                p->lead_pos.max,opred_mean(&p->lead_ang),opred_rms(&p->lead_ang),p->lead_ang.max);
            if(more<0) return 0;
            n+=more;
        }
        for(unsigned b=0;n>0 && (size_t)n<capacity && b<OPRED_BUCKETS;b++) {
            more=snprintf(out+n,capacity-(size_t)n,"%s%llu",b?",":"",(unsigned long long)p->pos[PREDICT_MODEL].bucket[b]);
            if(more<0) return 0;
            n+=more;
        }
    }
    return n>0 && (size_t)n<capacity?n:0;
}
/* The dynamic step rate (lockstep_tick_rate.h) switched from from_hz to to_hz at a step boundary (main thread, before the
 * step's FrameTick): the models' per-step values to the new step, f = new dt / old dt. The axis model v' = a v + b u + c
 * (a first-order step) becomes a^f with the same fixed point ((b, c) scaled by (1 - a^f) / (1 - a)); the rate model's
 * step dv = w0 dv_prev + w1 (target - v) takes w0^f and 1 - (1 - w1)^f; the envelopes (largest change per step) and the
 * last step's change scale by f. Rates (per second) and poses stay. The RLS fits go on from there and forget the rest. */
static __attribute__((unused)) void opred_rate_switched(unsigned from_hz,unsigned to_hz) {
    if(!from_hz || !to_hz || from_hz==to_hz) return;
    const double f=(double)from_hz/(double)to_hz;
    for(unsigned s=0;s<PILOT_SLOTS;s++) {
        opred_slot *p=&opred_slots[s];
        for(unsigned i=0;i<OPRED_AXES;i++) {
            opred_axis *a=&p->axis[i];
            const double a0=a->w[0];
            if(a0>0 && a0<1) {
                const double a1=pow(a0,f),k=(1-a1)/(1-a0);
                a->w[0]=a1;for(unsigned j=1;j<OPRED_AXIS_DIM;j++) a->w[j]*=k;
            }
            a->envelope[0]*=f;a->envelope[1]*=f;
            opred_rate *r=&p->rate[i];
            if(r->w[0]>0 && r->w[0]<1) r->w[0]=pow(r->w[0],f);
            if(r->w[1]>0 && r->w[1]<1) r->w[1]=1-pow(1-r->w[1],f);
            r->envelope[0]*=f;r->envelope[1]*=f;p->end_dv[i]*=f;
        }
    }
}
