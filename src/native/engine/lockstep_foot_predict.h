/* Own walking prediction: this client's own player on foot answers its keys and the mouse at once (native_gate_foot_predict,
 * a default, 'present'; display only; no stop reason: the session never depends on it).
 *
 * The user (3 Dec, three players over the relay at 133 ms input delay): asked for the delay of walking to be hidden.
 * On foot every input reached the own camera pilot_delay ticks after its capture, plus the tick the camera's refill runs
 * before the walking update (U::UniverseFrameUpdate refills the view bank at 9fe573, then runs the FirstPersonController
 * at 9fe604): a key or a mouse turn showed d+1 ticks late (5 ticks, 167 ms at 30 Hz with d = 4). Flight has the own-ship
 * prediction (lockstep_own_predict.h); this is the same idea for the walk, drawn through stage 2's walking camera
 * (lockstep_render_display.h: the view bank's entries from the room up moved by G = M_2' M_2^-1 inside slot 10, put back
 * after it).
 *
 * What it reads (no engine writes, no engine calls, no pins of its own): the view bank's entry 2 at the step's sample (the
 * camera in the room this client's own player walks in, rdisp_sample_camera: slot 10 entry of the step frame), the own
 * slot's stock records (the applied ones in pstk_ring, the own pending ones in the capture ring pstk_locals: every input
 * of this client up to the tick being drawn) and pilot_delay. What it computes stays in this module and in the bank
 * entries stage 2 writes and puts back inside slot 10: nothing the simulation, the census or a digest reads.
 *
 * The walking bank (9.00; lockstep_pilot_foot.h, reports/LOCKSTEP-ON-FOOT-20261101.txt) folded per record as X4's handlers
 * write it: the states FP_MOVE_FORWARD 0x1a .. FP_JUMP 0x24 and FP_RUN_FORWARD 0x57 held; a forward press sets the run
 * flag when the press before is less than 0.4 s old (the session clock: 12 ticks at 30 Hz), FP_RUN_FORWARD sets it, the
 * action FP_RUN 0xdc toggles it, an update that does not go forward clears it; MOUSELOOK_YAW/PITCH 7/8: the record's last
 * value, consumed by every update; FP_YAW/PITCH/WALK/STRAFE 0xd..0x10 held, the keys win over them; the input context's
 * FIRST_PERSON edge (SPACE 0xd) resets the bank. The update d7f8d0: the look first (d7f0c0: the mouse added straight,
 * the turn and look keys through a rate with an acceleration limit, the pitch clamped), then the motion in the new heading
 * (d80456: forward and strafe, run on forward only, slow walk and crouch on both).
 *
 * The model, fitted online from the authoritative steps (as own_predict fits the ship): the mouse gain per axis (scalar
 * least squares, forgetting 0.995), with the camera's lag found the same way (0, 1 or 2 ticks between a record and the
 * first camera that shows it; 1 as read, the default); the key/stick turn and look rate gains and their acceleration
 * envelopes; the walk's speeds as a log-linear least squares (forward, back, strafe; x run, x slow, x crouch, x both
 * axes at once) from steady samples, and the sign of each axis; the velocity's response (a gain and an acceleration
 * envelope); the floor's gradient from the steps walked on it (stairs, ramps; each step sets its part along that step's
 * walk, the rest fades; kept while standing for the next start): the vertical follows the predicted walk along
 * it. Any other vertical motion (a jump, a fall, a lift) is drawn only by the frame's display offset, as stage 2 draws it:
 * the world is drawn at N+s, so a lift's floor and the eye stay together.
 * Each step N: the camera at N and every record not in it yet (N-lag+1 .. N+d, the last one captured in this tick's slot
 * 6) replayed through the model: the path N .. N+h, h = d + lag (at most FPRED_HORIZON_MAX). Each path is checked when
 * its last tick comes, against holding the camera where it was; the model's position and rotation are each used once
 * their mean error is below 0.6 of hold's (0.8 to stay), else the observed motion of the last step, at most one step on.
 *
 * The display (every frame of the step, the step frame too): the path at lead l + s (s: stage 2's offset; past the end
 * along its last step), plus a correction that keeps the shown camera continuous at each step and decays with
 * FPRED_TAU_MS; more than FPRED_SNAP_M / FPRED_SNAP_RAD is a snap. The lead moves by FPRED_RAMP a step towards h while a
 * part of the model is ready, towards 0 when none is; at 0 with no correction left the module stands aside and stage 2's
 * walking camera draws as before. No prediction across a room or anchor change (a transporter, a lift between rooms), a
 * step of more than FPRED_STEP_M or FPRED_STEP_RAD (a placement), a missing step, or while not walking: the simulated
 * camera, and the lead starts again from 0. Per slot: the state of the own slot (pstk_capture_slot), slots 1..PILOT_SLOTS.
 *
 * The turn (6 Dec; the flicker runs fc5o and fc5n, player 2 standing in its cockpit, the mouse speeds of a real hand: the
 * whole view jumped back against the turn, 21 of 150 moving frames in the first seconds, by up to 0.17 rad). Two causes. The frames between two
 * steps drew the turn on past the last one: stage 2 by the last step's turn until the model was ready, the path past its end
 * after that; a hand is uneven, and where it slowed or stopped the next step took the view back. And the model was late and
 * forgot: the mouse's gain had to be learned from three moved steps, the fit forgot it in some 25 s without a turn, and the
 * first steps of the next look were stage 2's again. Now the view's direction is drawn between two known ones, one step
 * before the place: the path's at lead + s - 1 (while the model is not ready the last two steps', s - 1), so it never goes
 * past what the hand did; that is one step later than the newest input (28 ms at 35 Hz). The gain starts as X4's own
 * (FPRED_MOUSE: the look step d7f0c0 adds the bank's mouse value times 0.004 to the yaw and to the pitch, a
 * record's pitch value with its sign changed), is kept through
 * any rest, and the model's turn counts as ready once 12 of its
 * paths have come due after the seat's guard, the standing ones too (82 steps after the first stand-up; it stays ready).
 *
 * The mouse since the step (6 Dec; so that the view is not that step late). X4's window procedure adds every raw mouse move to
 * two counters of its input object (12aecff: +0x6730 x, +0x6734 y), and the next step's poll (dc94c, slot 4) takes them, sets
 * them to 0 and sends each, times the option's sensitivity (the map at +0x6380), as that step's mouse look: so between two steps the
 * counters are what the next step's record will hold. Read only, every frame: with the model ready and the whole path drawn,
 * the view is the path's end turned on by them, and the next step's record takes their place: nothing guessed, nothing late.
 * Only while it has proved itself on this client (per axis: what the frame before a step saw of the counters against the
 * record that step captured, its sign too: an inverted axis; three of them and four in five agreeing), with X4's mouse look
 * on (+0x9053) and raw moves seen (+0x66fa); else the view is drawn one step before the place as above. Status live=.
 *
 * The walk from the first key (6 Dec; the user's game at 22 steps a second, 10 steps of delay: ready=-a for a whole walk of 8 s,
 * a key shown 476 ms late: no prediction of the place at all). The walk's speeds and its response were learned anew in every
 * session, from steady stretches, and people walk in short ones. They are X4's own from the start now [F, 9.00: the walking
 * update d7f8d0, libraries/parameters.xml <playerfirstperson>]: the wanted velocity is 4 m/s forward (and back: d80456 uses
 * +0x2c for both; the file's reverse 2 is the guidance walk's, d7e420) and 2 m/s sideways, added, not scaled to one length;
 * x 2 forward with the run flag, x 0.5 with the slow walk, x 0.5 crouched; the velocity goes towards it by 10 dt of the
 * difference a step (all of it at 10 steps a second and below) and is handed to the character controller as it is (c3b90:
 * linear acceleration 50 of the file is not used there). The steps still correct the speeds (another race's parameters, an
 * override), slowly; the response is the rule. Both parts count as ready from the start and lose it by their errors as before.
 * The seat's guard is half a second (it was 60 steps), and the lead is whole at once while nothing moves (it took 2 h steps).
 * Walls: the model walks on through one for the length of the lead until the simulation meets it. The step at which the walker
 * goes slower than the keys ask, with no way on along the missing part, names a wall there (its plane: the missing velocity's
 * direction); the path ends at the walls known in the room (a plane of 0.7 m round its point, all of it while it is new), and
 * slides along them; one the walker has passed is forgotten. Aboard anything but a station or an L or XL ship (a cockpit) the
 * place leads by FPRED_SMALL_M at most. Status walls=known/met, small=.
 * Live (w1, one X4 as player 2 in a fighter's cockpit, 7 steps of delay, 364 ms): each of 24 keys drawn in the step that captured
 * it; forward 4.0 and sideways 1.9 m/s and half the difference a step at 20 steps a second seen in the rows: X4's rules as read.
 *
 * Measured: FOOT_PREDICT status (every 600 ticks; FOOT_PREDICT_STOP at the end): the lag, h, the lead, readiness, the
 * fitted values, the matured errors (model and hold, m and rad), the corrections at the steps (mean, max, snaps), the
 * resets by cause, the frames drawn, and the key-to-motion latency: a movement key pressed while standing, from the step
 * whose capture holds it to the first frame whose shown camera moved FPRED_LAT_M (disp) and to the first step whose
 * simulated camera did (sim), in ms and ticks. native_gate_foot_predict_rows: one FOOT_PREDICT_ROW per step.
 * 'observe' computes and measures without drawing (the A/B); native_gate_foot_predict = false turns it off.
 * With native_gate_walk_smooth (lockstep_walk_smooth.h, 10 Dec) the path is drawn at the walking view's own clock: stage 2
 * passes s + fpred_shift (the eye clock's offset from the scene's drawn time) to the step's prediction and to every frame, and
 * a lift's vertical takes it off again (it stays with the floor, on the scene's clock); and the mouse since the step is also
 * drawn when the counters explain the record at a steady scale (fpred_raw_k: the sign rule first, else that scale).
 * Not covered: the crouch's eye height and a jump's rise (they come at the delay, drawn as before), the interaction pick
 * (X4 picks with the simulated camera), the other players' figures (lockstep_render_foot.h). */
#define FPRED_TAU_MS 120.0          /* the correction's decay */
#define FPRED_MOUSE 0.004           /* rad per unit of mouse look, yaw and pitch: X4's own (d7f349, d7f373: the
                                     * bank's value times 0x2cbe150; the handler d7d5c0 stores the pitch's with its sign changed) */
#define FPRED_RAMP 0.5              /* lead change per step */
#define FPRED_HORIZON_MAX 24u
#define FPRED_HIST 64u              /* the walking bank after each applied record (by tick) */
#define FPRED_CHECKS 32u
#define FPRED_LAGS 3u
#define FPRED_STEP_M 2.0            /* m per step: a placement, not a walk */
#define FPRED_STEP_RAD 1.5          /* rad per step: more than the fastest mouse turn seen */
#define FPRED_SNAP_M 2.5            /* a correction larger than this is no walk's (taken at once); smaller ones are eased */
#define FPRED_SNAP_RAD 1.2
#define FPRED_BIG_M 0.3             /* a correction eased although it is this large (counted: eased=) */
#define FPRED_BIG_RAD 0.2
#define FPRED_RESP 16u              /* ticks of a turn key's response kept, after its press and after its release */
#define FPRED_SEAT_S 0.5            /* the walk begins (got up from a seat): the simulation's own place for this long */
#define FPRED_RESPONSE 10.0         /* 1/s: the velocity goes this much of the difference towards the wanted one (d7f8d0: dt * 10, at most all) */
#define FPRED_WALLS 24u             /* walls known */
#define FPRED_WALL_REACH 0.7        /* m: an older wall's plane counts this far round its point */
#define FPRED_WALL_FRESH_S 0.5
#define FPRED_SMALL_M 0.8           /* m: the place's lead in a cockpit, softly */
#define FPRED_GUARD_TICKS 10u       /* the walk keys moved the player otherwise than walking: its own place for this long */
#define FPRED_STUCK 0.3             /* held walk keys and less than this part of their speed: something is in the way */
#define FPRED_PUSHED_K 1.25         /* faster than this times the walk's speed (+ FPRED_PUSHED_M): something moves the player */
#define FPRED_PUSHED_M 0.5
#define FPRED_SEEN 32u              /* the horizontal speeds of the last ticks (the guard's own, > FPRED_QUIET_S in ticks) */
#define FPRED_STUCK_TICKS 3u        /* held walk keys for this long (where they apply) before standing still counts as stuck */
#define FPRED_STUCK_ACC 3.0         /* m/s^2: gaining less than this along the keys' way (a reversal gains far more) */
#define FPRED_COMMIT 10u            /* a check counts for readiness this many ticks after it is due, unless a guard came */
#define FPRED_PEND 16u
#define FPRED_ROWS 1024u
#define FPRED_FEATURES 7u           /* forward, back, strafe, run, slow, crouch, both axes */
#define FPRED_TAP_S 0.4             /* the run's double tap (0x2cbe7c0) */
#define FPRED_PITCH_FLOOR 1.2       /* the pitch limit before a larger pitch was seen */
#define FPRED_PITCH_CAP 1.55
#define FPRED_STEADY 6u             /* ticks of unchanged input before a speed or rate sample */
#define FPRED_GRAD_FADE 0.995       /* per step: the floor gradient's part across the walk (learned walking other ways) */
#define FPRED_QUIET_S 0.5           /* a key or stick turn's rate dies away within this after its release */
#define FPRED_READY_N 12.0
#define FPRED_FORGET 0.995
#define FPRED_SPEED_FORGET 1.0      /* X4's walking speeds are constants: no forgetting (it winds the run's term up) */
#define FPRED_ERR_ALPHA 0.05
#define FPRED_LAT_M 0.01            /* the latency's motion threshold */
#define FPRED_LAT_TICKS 90u
enum {FPRED_OFF,FPRED_PRESENT,FPRED_OBSERVE};
enum {FPRED_FORWARD,FPRED_BACK,FPRED_TURN_LEFT,FPRED_TURN_RIGHT,FPRED_LOOK_UP,FPRED_LOOK_DOWN,FPRED_STRAFE_LEFT,FPRED_STRAFE_RIGHT,
      FPRED_CROUCH,FPRED_SLOW,FPRED_JUMP,FPRED_RUN_FORWARD,FPRED_KEYS};
enum {FPRED_RESET_ROOM,FPRED_RESET_GAP,FPRED_RESET_STEP,FPRED_RESET_WALK,FPRED_RESETS};
static const char *const fpred_reset_names[FPRED_RESETS]={"room","gap","step","walk"};
typedef struct {unsigned char key[FPRED_KEYS],run,tapped;float axis[4],mouse[2];uint64_t tap;} fpred_bank;
typedef struct {double fwd,strafe,turn,look,mouse[2];unsigned char run,slow,crouch,analog;} fpred_in;
typedef struct {double sxx,sxy,syy,n,moved;} fpred_fit;                 /* y = k x, forgetting */
typedef struct {uint64_t due,epoch;rdisp_xf model,hold;} fpred_check;
typedef struct {double n,model,hold;} fpred_err;
typedef struct {rdisp_xf pose;double v[3],rate[2],u_prev[2],rel_rate[2];unsigned age[2],rel_age[2];} fpred_state;
typedef struct {uint64_t seq,tick;unsigned lag,h,got,ready,keys,guard;double lead,speed,corr_m,corr_rad,err_m,err_rad,now_m,now_rad,yaw_rate;} fpred_row;
typedef struct {
    /* the walk's samples: this slot's camera in its room (entry 2) */
    int have,have_v,have_v_prev,have_motion,slope;uint64_t tick,epoch;unsigned char *anchor,*room;
    rdisp_xf pose;double up[3],v[3],v_prev[3],dp[3],w[3],dpsi,grad[3],v_un;
    /* the walking bank after each applied record */
    int bank_valid;uint64_t bank_tick;fpred_bank bank,hist_bank[FPRED_HIST];fpred_in hist[FPRED_HIST];uint64_t hist_tick[FPRED_HIST];
    /* the model */
    fpred_fit mouse[2][FPRED_LAGS],rate[2];double gain[2],rate_acc[2],rate_last[2];int rate_last_valid;unsigned lag;
    /* a turn key's rate (per unit of input) at each tick of a press from rest, and after its release how much is gone */
    double turn_on[2][FPRED_RESP],turn_on_n[2][FPRED_RESP],turn_off[2][FPRED_RESP],turn_off_n[2][FPRED_RESP],rel_rate[2];
    unsigned guard;double now_m,now_rad,seen[FPRED_SEEN];uint64_t seen_at[FPRED_SEEN],guard_at;
    struct {unsigned char *room;double p[3],n[3];uint64_t at;} walls[FPRED_WALLS];uint64_t wall_at;int small,stuck,have_want;double want[3];   /* head; want: X4's smoothed wanted velocity */
    struct {uint64_t at;int guarded;double em,eh,am,ah;} pend[FPRED_PEND];   /* checks not yet counted (by tick % FPRED_PEND) */
    double theta[FPRED_FEATURES],P[FPRED_FEATURES*FPRED_FEATURES],sign[2],pitch_max;unsigned used[FPRED_FEATURES];
    fpred_err err_p,err_a;int ready_p,ready_a;fpred_check checks[FPRED_CHECKS];
    /* the display */
    int path_valid,path_model_p,path_model_a,path_motion;uint64_t path_tick,path_epoch;unsigned path_n,h;rdisp_xf path[FPRED_HORIZON_MAX+1];
    int live;                                                /* the turn at the path's end and the mouse since the step */
    double lead,cp[3],cr[3],s0_time,path_dp[3],path_w[3],path_up[3],path_v_un;   /* the path_ fields: as at the path's step */
} fpred_slot;
static int fpred_mode,fpred_armed,fpred_rows_on;
static const char *fpred_stage="off";
static fpred_slot fpred_slots[PILOT_SLOTS+1];
static uint64_t fpred_samples,fpred_steps,fpred_predictions,fpred_short,fpred_resets[FPRED_RESETS],fpred_frames,fpred_drawn,fpred_snaps,
    fpred_norecord,fpred_lag_switches,fpred_bank_starts,fpred_checked,fpred_corr_n,fpred_last_tick,fpred_eased,fpred_guards[3];
static uint64_t fpred_walls_met;
static double fpred_corr_m_sum,fpred_corr_m_max,fpred_corr_rad_sum,fpred_corr_rad_max,fpred_err_m_sum,fpred_err_m_max,fpred_err_rad_sum,fpred_err_rad_max;
static int fpred_frame_valid,fpred_last_valid;static rdisp_xf fpred_frame_pose;static double fpred_last_pos[3];
/* The walking view's own clock (lockstep_walk_smooth.h): this frame's offset of the eye's drawn time from the scene's (0: the
 * scene's; stage 2 adds it to s before calling in, and a lift's vertical takes it off again); the frame's shown camera and
 * whether the mouse since the step turned it; the correction set at the last step (its size); the mouse counters' scale. */
static double fpred_shift;
static rdisp_xf fpred_last_shown;static int fpred_live_now;
static double fpred_step_cp_m,fpred_step_cr_rad;static uint64_t fpred_step_n;

/* the key-to-motion latency */
static int fpred_lat_open,fpred_lat_disp_done,fpred_lat_sim_done;static uint64_t fpred_lat_tick,fpred_lat_n[2],fpred_lat_timeouts;
static int64_t fpred_lat_t0;static double fpred_lat_ref[2][3],fpred_lat_ms[2],fpred_lat_ticks[2];
static fpred_row fpred_ring[FPRED_ROWS];static uint64_t fpred_row_seq;

/* ---- vectors ---- */
static double fpred_dot(const double *a,const double *b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
static void fpred_cross(const double *a,const double *b,double *out) {
    const double t[3]={a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};memcpy(out,t,sizeof(t));
}
static int fpred_unit(double *v) {
    const double n=sqrt(fpred_dot(v,v));
    if(!(n>1e-9)) return 0;
    for(unsigned i=0;i<3;i++) v[i]/=n;
    return 1;
}
static double fpred_distance(const double *a,const double *b) {const double d[3]={a[0]-b[0],a[1]-b[1],a[2]-b[2]};return sqrt(fpred_dot(d,d));}
/* v turned about the unit axis by angle (right hand). */
static void fpred_turn(const double *v,const double *axis,double angle,double *out) {
    double k[3];const double c=cos(angle),s=sin(angle),d=fpred_dot(axis,v);fpred_cross(axis,v,k);
    double t[3];for(unsigned i=0;i<3;i++) t[i]=v[i]*c+k[i]*s+axis[i]*d*(1.0-c);
    memcpy(out,t,sizeof(t));
}
static void fpred_turn_rows(rdisp_xf *x,const double *axis,double angle) {for(unsigned i=0;i<3;i++) fpred_turn(x->r+3*i,axis,angle,x->r+3*i);}
/* The room's up (y) square to the camera's right axis (row 0): the axis the walk turns about. */
static void fpred_up(const rdisp_xf *x,double *u) {
    double right[3]={x->r[0],x->r[1],x->r[2]};u[0]=0;u[1]=1;u[2]=0;
    if(!fpred_unit(right)) return;
    for(unsigned i=0;i<3;i++) u[i]-=right[1]*right[i];
    if(!fpred_unit(u)) {u[0]=0;u[1]=1;u[2]=0;}
}
static double fpred_pitch(const rdisp_xf *x,const double *u) {
    double d=fpred_dot(x->r+6,u);d=d>1?1:d<-1?-1:d;return asin(d);
}
/* The yaw of b against a about u (the right axes in the floor's plane). */
static double fpred_yaw(const rdisp_xf *a,const rdisp_xf *b,const double *u) {
    double ra[3],rb[3],c[3];
    for(unsigned i=0;i<3;i++) {ra[i]=a->r[i]-fpred_dot(a->r,u)*u[i];rb[i]=b->r[i]-fpred_dot(b->r,u)*u[i];}
    fpred_cross(ra,rb,c);return atan2(fpred_dot(u,c),fpred_dot(ra,rb));
}
/* The pitch changed by d about the camera's right axis: the forward row's elevation over the floor grows by d. */
static void fpred_pitch_by(rdisp_xf *x,const double *u,double d) {
    double axis[3]={x->r[0],x->r[1],x->r[2]},c[3];
    if(d==0 || !fpred_unit(axis)) return;
    fpred_cross(axis,x->r+6,c);fpred_turn_rows(x,axis,fpred_dot(c,u)>=0?d:-d);
}
/* The heading in the floor's plane: forward h and right rt. */
static int fpred_axes(const rdisp_xf *x,const double *u,double *h,double *rt) {
    for(unsigned i=0;i<3;i++) {h[i]=x->r[6+i]-fpred_dot(x->r+6,u)*u[i];rt[i]=x->r[i]-fpred_dot(x->r,u)*u[i];}
    return fpred_unit(h) && fpred_unit(rt);
}
/* a advanced by f along its motion to b (f = 1: b; past 1 on along it). */
static void fpred_between(const rdisp_xf *a,const rdisp_xf *b,double f,rdisp_xf *out) {
    double dp[3],w[3];rdisp_motion_of(a,b,dp,w);rdisp_advance(a,dp,w,f,out);
}

/* ---- the walking bank ---- */
static int fpred_key_index(unsigned id) {return id>=0x1a && id<=0x24?(int)(id-0x1au):id==0x57u?FPRED_RUN_FORWARD:-1;}
static double fpred_dead(float x) {const double v=(double)x;return fabs(v)<0.05?0.0:v>1?1.0:v<-1?-1.0:v;}
/* One record (NULL: none) into the bank as X4's handlers write it, then what the update at tick t takes from it. */
static void fpred_fold(fpred_bank *b,const pstk_record *r,uint64_t t,fpred_in *in) {
    b->mouse[0]=b->mouse[1]=0.0f;
    for(unsigned i=0;r && i<r->count && i<PSTK_EVENTS_MAX;i++) {
        const pstk_event *e=&r->events[i];
        if(e->kind==PSTK_SPACE && e->id==0xd) {memset(b,0,sizeof(*b));continue;}   /* the FIRST_PERSON edge: d7d6c0 resets the bank */
        if(e->kind==PSTK_ACTION && e->id==0xdc) {b->run=(unsigned char)!b->run;continue;}   /* FP_RUN */
        if(e->kind==PSTK_STATE) {
            const int k=fpred_key_index(e->id);
            if(k<0) continue;
            const unsigned char on=e->value!=0;
            if(on && k==FPRED_FORWARD) {   /* the double tap */
                if(b->tapped && t>=b->tap && (double)(t-b->tap)*gate_tick_dt()<FPRED_TAP_S-1e-9) b->run=1;
                b->tap=t;b->tapped=1;
            }
            if(on && k==FPRED_RUN_FORWARD) b->run=1;
            b->key[k]=on;continue;
        }
        if(e->kind==PSTK_RANGE) {
            float f;memcpy(&f,&e->value,4);
            if(!isfinite(f)) continue;
            if(e->id==7) b->mouse[0]=f;else if(e->id==8) b->mouse[1]=f;else if(e->id>=0xd && e->id<=0x10) b->axis[e->id-0xd]=f;
        }
    }
    const unsigned char *k=b->key;
    const int fk=k[FPRED_FORWARD] || k[FPRED_RUN_FORWARD],bk=k[FPRED_BACK],sl=k[FPRED_STRAFE_LEFT],sr=k[FPRED_STRAFE_RIGHT];
    memset(in,0,sizeof(*in));
    if(fk || bk) in->fwd=fk && !bk?1.0:bk && !fk?-1.0:0.0;
    else if((in->fwd=-fpred_dead(b->axis[2]))!=0) in->analog|=1;       /* FP_WALK: 0x38f4e68 = -value */
    if(sl || sr) in->strafe=(double)sr-(double)sl;
    else if((in->strafe=fpred_dead(b->axis[3]))!=0) in->analog|=2;
    if(k[FPRED_TURN_LEFT] || k[FPRED_TURN_RIGHT]) in->turn=(double)k[FPRED_TURN_RIGHT]-(double)k[FPRED_TURN_LEFT];
    else in->turn=fpred_dead(b->axis[0]);
    if(k[FPRED_LOOK_UP] || k[FPRED_LOOK_DOWN]) in->look=(double)k[FPRED_LOOK_UP]-(double)k[FPRED_LOOK_DOWN];
    else in->look=-fpred_dead(b->axis[1]);
    if(!(in->fwd>1e-6)) b->run=0;                                         /* d80456: no run unless forward */
    in->run=b->run;in->slow=k[FPRED_SLOW];in->crouch=k[FPRED_CROUCH];
    in->mouse[0]=b->mouse[0];in->mouse[1]=b->mouse[1];
}
static const fpred_in *fpred_in_at(const fpred_slot *p,uint64_t t) {
    const unsigned i=(unsigned)(t%FPRED_HIST);
    return p->bank_valid && t && p->hist_tick[i]==t?&p->hist[i]:NULL;
}
/* The applied records through n into the bank (a new start, empty, FPRED_HIST/2 back after a long gap). */
static void fpred_bank_to(fpred_slot *p,unsigned slot,uint64_t n) {
    if(!p->bank_valid || n<p->bank_tick || n-p->bank_tick>FPRED_HIST/2) {
        memset(&p->bank,0,sizeof(p->bank));p->bank_tick=n>FPRED_HIST/2?n-FPRED_HIST/2:0;p->bank_valid=1;++fpred_bank_starts;
    }
    for(uint64_t t=p->bank_tick+1;t<=n;t++) {
        pstk_record r;const int have=opred_record_applied(slot,t,&r);fpred_in in;
        if(!have) ++fpred_norecord;
        fpred_fold(&p->bank,have?&r:NULL,t,&in);
        const unsigned i=(unsigned)(t%FPRED_HIST);p->hist[i]=in;p->hist_bank[i]=p->bank;p->hist_tick[i]=t;
    }
    p->bank_tick=n;
}

/* ---- the model ---- */
static void fpred_fit_add(fpred_fit *f,double x,double y) {
    f->sxx=FPRED_FORGET*f->sxx+x*x;f->sxy=FPRED_FORGET*f->sxy+x*y;f->syy=FPRED_FORGET*f->syy+y*y;f->n=FPRED_FORGET*f->n+1.0;
    f->moved=FPRED_FORGET*f->moved+(x!=0?1.0:0.0);
}
static unsigned fpred_quiet_ticks(void) {return (unsigned)ceil(FPRED_QUIET_S/gate_tick_dt());}
static double fpred_fit_gain(const fpred_fit *f) {return f->sxx>1e-12?f->sxy/f->sxx:0.0;}
static double fpred_fit_unexplained(const fpred_fit *f) {
    const double r=f->sxx>1e-12?f->syy-f->sxy*f->sxy/f->sxx:f->syy;return r>0?r/(f->syy+1e-12):0.0;
}
static double fpred_mouse_gain(const fpred_slot *p,unsigned axis) {
    return p->gain[axis];   /* X4's rule (fpred_slot_init), or what the steps showed instead (fpred_learn) */
}
static double fpred_pitch_limit(const fpred_slot *p) {
    const double l=p->pitch_max>FPRED_PITCH_FLOOR?p->pitch_max:FPRED_PITCH_FLOOR;return l<FPRED_PITCH_CAP?l:FPRED_PITCH_CAP;
}
static void fpred_features(int axis,const fpred_in *in,double *x) {
    memset(x,0,FPRED_FEATURES*sizeof(double));
    if(!axis) {x[0]=in->fwd>0;x[1]=in->fwd<0;x[3]=in->run && in->fwd>0;x[6]=in->strafe!=0;}
    else {x[2]=1;x[6]=in->fwd!=0;}
    x[4]=in->slow;x[5]=in->crouch;
}
static double fpred_speed(const fpred_slot *p,int axis,const fpred_in *in) {
    double x[FPRED_FEATURES],y=0;fpred_features(axis,in,x);
    for(unsigned i=0;i<FPRED_FEATURES;i++) y+=p->theta[i]*x[i];
    return exp(y>3.5?3.5:y<-6?-6:y);
}
/* One steady sample of an axis's speed (log), recursive least squares. */
static void fpred_speed_fit(fpred_slot *p,int axis,const fpred_in *in,double y) {
    double x[FPRED_FEATURES],px[FPRED_FEATURES],d=FPRED_SPEED_FORGET,e=y,trace=0;fpred_features(axis,in,x);
    for(unsigned i=0;i<FPRED_FEATURES;i++) {px[i]=0;for(unsigned j=0;j<FPRED_FEATURES;j++) px[i]+=p->P[i*FPRED_FEATURES+j]*x[j];d+=x[i]*px[i];e-=p->theta[i]*x[i];}
    for(unsigned i=0;i<FPRED_FEATURES;i++) p->theta[i]+=px[i]/d*e;
    for(unsigned i=0;i<FPRED_FEATURES;i++) for(unsigned j=0;j<FPRED_FEATURES;j++) {
        double *q=&p->P[i*FPRED_FEATURES+j];*q=(*q-px[i]*px[j]/d)/FPRED_SPEED_FORGET;
    }
    for(unsigned i=0;i<FPRED_FEATURES;i++) trace+=p->P[i*FPRED_FEATURES+i];
    if(trace>1e4) for(unsigned i=0;i<FPRED_FEATURES*FPRED_FEATURES;i++) p->P[i]*=1e4/trace;
    for(unsigned i=0;i<FPRED_FEATURES;i++) if(x[i]!=0) ++p->used[i];
}
static void fpred_desired(const fpred_slot *p,const fpred_in *in,const double *h,const double *rt,double *out) {
    const double f=in->fwd!=0?(p->sign[0]<0?-1.0:1.0)*in->fwd*fpred_speed(p,0,in):0.0,
        s=in->strafe!=0?(p->sign[1]<0?-1.0:1.0)*in->strafe*fpred_speed(p,1,in):0.0;
    for(unsigned i=0;i<3;i++) out[i]=f*h[i]+s*rt[i];
}
static double fpred_response(void) {const double k=FPRED_RESPONSE*gate_tick_dt();return k<1.0?k:1.0;}
static void fpred_respond(const double *target,double *v) {
    const double k=fpred_response();
    for(unsigned i=0;i<3;i++) v[i]+=(target[i]-v[i])*k;
}
/* A turn key's response table: the mean at tick k (a running mean over the last 50), and its value at k once seen twice
 * (past the table its last tick; a tick not seen yet has none: a press longer than any before it goes on as the fit). */
static void fpred_resp_add(double *mean,double *count,unsigned k,double y) {
    if(k>=FPRED_RESP || !isfinite(y)) return;
    count[k]+=1.0;mean[k]+=(y-mean[k])/(count[k]<50.0?count[k]:50.0);
}
static int fpred_resp_at(const double *mean,const double *count,unsigned k,double *out) {
    if(k>=FPRED_RESP) k=FPRED_RESP-1;
    if(count[k]<2.0) return 0;
    *out=mean[k];return 1;
}
/* The turn and look keys' rate at the next tick (input u): X4's own response as learned, tick by tick from the press
 * (its acceleration however short the press) and from the release; before that the steady fit with its envelope. */
static double fpred_rate_step(const fpred_slot *p,unsigned axis,fpred_state *s,double u) {
    const double rate=s->rate[axis];double g;
    if(u!=0) {
        if(u==s->u_prev[axis]) {if(s->age[axis]<1000u) ++s->age[axis];} else s->age[axis]=0;
        s->u_prev[axis]=u;
        if(fpred_resp_at(p->turn_on[axis],p->turn_on_n[axis],s->age[axis],&g)) return g*u;
    } else {
        if(s->u_prev[axis]!=0) {s->rel_rate[axis]=rate;s->rel_age[axis]=0;s->u_prev[axis]=0;}
        else if(s->rel_age[axis]<1000u) ++s->rel_age[axis];
        if(s->rel_age[axis]>=FPRED_RESP) return 0.0;
        if(p->turn_off_n[axis][0]>=2.0) {   /* learned: along the deceleration (past its learned ticks on at its last slope) */
            const unsigned k=s->rel_age[axis];unsigned j=k;
            while(j && p->turn_off_n[axis][j]<2.0) --j;
            double gone=p->turn_off[axis][j];
            if(j<k) {
                double slope=j?p->turn_off[axis][j]-p->turn_off[axis][j-1]:p->turn_off[axis][0];
                if(slope<=1e-3) slope=fabs(s->rel_rate[axis]);
                gone+=(double)(k-j)*slope;
            }
            const double left=fabs(s->rel_rate[axis])-gone;
            return left>0?(s->rel_rate[axis]>0?left:-left):0.0;
        }
    }
    if(p->rate[axis].moved<3) return u!=0?rate:0.0;   /* no fit yet: a held key keeps the rate seen */
    double d=fpred_fit_gain(&p->rate[axis])*u-rate;const double limit=p->rate_acc[axis]*gate_tick_dt();
    if(limit>0 && fabs(d)>limit) d=d>0?limit:-limit;
    return rate+d;
}
/* One update of the walk (d7f8d0): the look, then the motion in the new heading. */
static void fpred_tick_model(const fpred_slot *p,const fpred_in *in,const double *u,fpred_state *s) {
    const double dt=gate_tick_dt();
    {const double r0=fpred_rate_step(p,0,s,in->turn),r1=fpred_rate_step(p,1,s,in->look);s->rate[0]=r0;s->rate[1]=r1;}
    const double dpsi=fpred_mouse_gain(p,0)*in->mouse[0]+s->rate[0]*dt,dtheta=fpred_mouse_gain(p,1)*in->mouse[1]+s->rate[1]*dt;
    if(dpsi!=0) fpred_turn_rows(&s->pose,u,dpsi);
    if(dtheta!=0) {
        const double theta=fpred_pitch(&s->pose,u),limit=fpred_pitch_limit(p);double next=theta+dtheta;
        if(next>limit) next=limit;
        if(next<-limit) next=-limit;
        if(fabs(next)<=limit || fabs(next)<fabs(theta)) fpred_pitch_by(&s->pose,u,next-theta);
    }
    predict_orthonormalize(s->pose.r);
    double h[3],rt[3],target[3];
    if(fpred_axes(&s->pose,u,h,rt)) {fpred_desired(p,in,h,rt,target);fpred_respond(target,s->v);}
    const double along=p->slope?fpred_dot(s->v,p->grad):0.0;
    for(unsigned i=0;i<3;i++) s->pose.t[i]+=(s->v[i]+along*u[i])*dt;
}
static int fpred_same_motion(const fpred_in *a,const fpred_in *b) {
    return a->fwd==b->fwd && a->strafe==b->strafe && a->run==b->run && a->slow==b->slow && a->crouch==b->crouch;
}
/* What the step n-1 -> n teaches: the mouse gains per lag, the lag, the key rates, the speeds, the response. */
static void fpred_learn(fpred_slot *p,const rdisp_xf *was,const rdisp_xf *now,uint64_t n,const double *u) {
    const double dt=gate_tick_dt(),dpsi=fpred_yaw(was,now,u),theta0=fpred_pitch(was,u),theta1=fpred_pitch(now,u),dtheta=theta1-theta0;
    const double edge=p->pitch_max>0.9?p->pitch_max-0.005:10.0;
    const int pitch_free=fabs(theta0)<edge && fabs(theta1)<edge;
    p->dpsi=dpsi;
    if(fabs(theta1)>p->pitch_max) p->pitch_max=fabs(theta1);
    for(unsigned lag=0;lag<FPRED_LAGS;lag++) {
        const fpred_in *in=n>lag+FPRED_STEADY?fpred_in_at(p,n-lag):NULL;int keys=!in;
        for(unsigned j=0;!keys && j<fpred_quiet_ticks();j++) {const fpred_in *q=n>lag+j?fpred_in_at(p,n-lag-j):NULL;keys=!q || q->turn!=0 || q->look!=0;}
        if(keys) continue;
        fpred_fit_add(&p->mouse[0][lag],in->mouse[0],dpsi);
        if(pitch_free) fpred_fit_add(&p->mouse[1][lag],in->mouse[1],dtheta);
    }
    {   /* the lag: the one whose fit leaves least unexplained, switched only for half the rest */
        double best=-1,current=0;unsigned at=p->lag;int ok=1;
        for(unsigned lag=0;lag<FPRED_LAGS && ok;lag++) {
            const fpred_fit *a=&p->mouse[0][lag],*b=&p->mouse[1][lag];
            if(a->moved<10) {ok=0;break;}
            const double r=fpred_fit_unexplained(a)+(b->moved>=10?fpred_fit_unexplained(b):0.0);
            if(lag==p->lag) current=r;
            if(best<0 || r<best) {best=r;at=lag;}
        }
        if(ok && at!=p->lag && best<0.5*current) {
            p->lag=at;++fpred_lag_switches;++p->epoch;memset(&p->err_p,0,sizeof(p->err_p));memset(&p->err_a,0,sizeof(p->err_a));
            memset(p->pend,0,sizeof(p->pend));
            p->ready_p=p->ready_a=0;
        }
    }
    /* The gain is X4's rule; ten moved steps that a gain explains set it (and it stays through any rest: the fit forgets). */
    for(unsigned axis=0;axis<2;axis++) {
        const fpred_fit *f=&p->mouse[axis][p->lag];
        if(f->moved>=10 && fpred_fit_unexplained(f)<0.1) p->gain[axis]=fpred_fit_gain(f);
    }
    const fpred_in *in=n>p->lag?fpred_in_at(p,n-p->lag):NULL;
    if(!in) return;
    for(unsigned axis=0;axis<2;axis++) {   /* the turn and look keys / stick (the mouse's part taken off once it is fitted) */
        const double u_=axis?in->look:in->turn,rate=((axis?dtheta:dpsi)-fpred_mouse_gain(p,axis)*in->mouse[axis])/dt;
        const int clean=(in->mouse[axis]==0 || p->mouse[axis][p->lag].moved>=10) && (axis==0 || pitch_free);
        int steady=clean && p->rate_last_valid && fabs(rate-p->rate_last[axis])<0.03*fabs(rate)+0.01,changed=0;
        for(unsigned j=1;j<=FPRED_STEADY;j++) {
            const fpred_in *q=n>p->lag+j?fpred_in_at(p,n-p->lag-j):NULL;
            if(!q) {steady=0;continue;}
            if((axis?q->look:q->turn)!=u_) {steady=0;if(j<=3) changed=1;}
        }
        if(u_!=0 && steady) fpred_fit_add(&p->rate[axis],u_,rate);
        if(p->rate_last_valid && changed && clean) {   /* the envelope: up at once, down only with changes near it */
            const double a=fabs(rate-p->rate_last[axis])/dt;double *acc=&p->rate_acc[axis];
            if(a>*acc) *acc=a;else if(a>0.8**acc) *acc+=0.05*(a-*acc);
        }
        /* The response tick by tick (X4's key turns on foot are short presses that never settle, live 3 Dec): from a press
         * that began at rest (eight ticks without the key before it), the rate per unit of input at its tick; after the
         * release, how much of the released rate is gone (a deceleration's, whatever the rate released). */
        if(clean && u_!=0) {
            unsigned age=0;int rest=0;
            for(;;) {
                const fpred_in *q=n>p->lag+age+1?fpred_in_at(p,n-p->lag-age-1):NULL;
                if(!q) break;
                if((axis?q->look:q->turn)!=u_) {
                    rest=1;
                    for(unsigned j=1;j<=8 && rest;j++) {const fpred_in *b=n>p->lag+age+j?fpred_in_at(p,n-p->lag-age-j):NULL;rest=b && (axis?b->look:b->turn)==0;}
                    break;
                }
                if(++age>=FPRED_RESP) break;
            }
            if(rest) fpred_resp_add(p->turn_on[axis],p->turn_on_n[axis],age,rate/u_);
        } else if(clean) {
            unsigned since=0;double was=0;
            for(;;) {
                const fpred_in *q=n>p->lag+since+1?fpred_in_at(p,n-p->lag-since-1):NULL;
                if(!q) break;
                was=axis?q->look:q->turn;
                if(was!=0 || ++since>=FPRED_RESP) break;
            }
            if(was!=0 && since==0) p->rel_rate[axis]=p->rate_last_valid?p->rate_last[axis]:0.0;
            if(was!=0 && fabs(p->rel_rate[axis])>0.3) {   /* while it still turns (once stopped the rest says nothing) */
                const double sign=p->rel_rate[axis]>0?1.0:-1.0;
                if(sign*rate>0.02) fpred_resp_add(p->turn_off[axis],p->turn_off_n[axis],since,fabs(p->rel_rate[axis])-sign*rate);
            }
        }
        p->rate_last[axis]=rate;
    }
    p->rate_last_valid=1;
    double h[3],rt[3],vh[3],vh_prev[3];
    if(!fpred_axes(now,u,h,rt)) return;
    for(unsigned i=0;i<3;i++) {vh[i]=p->v[i]-fpred_dot(p->v,u)*u[i];vh_prev[i]=p->v_prev[i]-fpred_dot(p->v_prev,u)*u[i];}
    int steady=p->have_v_prev && fabs(dpsi)<0.05 && !p->guard && (!p->wall_at || n>p->wall_at+FPRED_STEADY);
    for(unsigned j=1;steady && j<=FPRED_STEADY;j++) {const fpred_in *q=n>p->lag+j?fpred_in_at(p,n-p->lag-j):NULL;steady=q && fpred_same_motion(q,in);}
    if(steady) {
        const double dv=fpred_distance(vh,vh_prev),speed=sqrt(fpred_dot(vh,vh));
        if(dv<0.03*speed+0.02) {
            if(in->fwd!=0) {
                const double c=fpred_dot(vh,h);
                if(fabs(c)>0.05) {fpred_speed_fit(p,0,in,log(fabs(c)/fabs(in->fwd)));p->sign[0]+=(c*in->fwd>0?1.0:-1.0);}
            }
            if(in->strafe!=0) {
                const double c=fpred_dot(vh,rt);
                if(fabs(c)>0.05) {fpred_speed_fit(p,1,in,log(fabs(c)/fabs(in->strafe)));p->sign[1]+=(c*in->strafe>0?1.0:-1.0);}
            }
            for(unsigned i=0;i<2;i++) p->sign[i]=p->sign[i]>50?50:p->sign[i]<-50?-50:p->sign[i];
        }
    }
}
static void fpred_err_add(fpred_err *e,double model,double hold) {
    const double a=e->n<1.0/FPRED_ERR_ALPHA?1.0/(e->n+1.0):FPRED_ERR_ALPHA;
    e->model+=a*(model-e->model);e->hold+=a*(hold-e->hold);e->n+=1.0;
}
static int fpred_ready(const fpred_err *e,int was,double floor) {
    return e->n<FPRED_READY_N?was:e->model<=(was?0.8:0.6)*e->hold+floor;   /* too few yet: as it was (ready from the start, X4's rules) */
}
/* The path that ends at n: its error against holding the camera, counted for readiness FPRED_COMMIT ticks later unless a
 * guard came in the meantime or came at most FPRED_STUCK_TICKS + 1 before it (a wall's, a carry's error is not the walk's:
 * live 4 Dec, player 2 walking into the same wall again and again lost its readiness for the walk). */
static void fpred_check_due(fpred_slot *p,uint64_t n,const rdisp_xf *now) {
    fpred_check *c=&p->checks[n%FPRED_CHECKS];
    if(c->due!=n || c->epoch!=p->epoch) return;
    c->due=0;
    const double em=fpred_distance(c->model.t,now->t),eh=fpred_distance(c->hold.t,now->t),
        am=predict_angle(c->model.r,now->r),ah=predict_angle(c->hold.r,now->r);
    p->now_m=em;p->now_rad=am;
    const unsigned k=(unsigned)(n%FPRED_PEND);
    p->pend[k].at=n;p->pend[k].guarded=p->guard>0;p->pend[k].em=em;p->pend[k].eh=eh;p->pend[k].am=am;p->pend[k].ah=ah;
}
static void fpred_commit(fpred_slot *p,uint64_t n) {
    if(n<=FPRED_COMMIT) return;
    const uint64_t at=n-FPRED_COMMIT;const unsigned k=(unsigned)(at%FPRED_PEND);
    if(p->pend[k].at!=at) return;
    p->pend[k].at=0;
    if(p->pend[k].guarded || (p->guard_at && p->guard_at+FPRED_STUCK_TICKS+1>=at)) return;   /* a guard since at-4 */
    const double em=p->pend[k].em,am=p->pend[k].am;
    fpred_err_add(&p->err_p,em,p->pend[k].eh);fpred_err_add(&p->err_a,am,p->pend[k].ah);
    p->ready_p=fpred_ready(&p->err_p,p->ready_p,0.002);
    p->ready_a=fpred_ready(&p->err_a,p->ready_a,2e-4);   /* from the first steps on foot: the mouse's rule is X4's */
    ++fpred_checked;fpred_err_m_sum+=em;fpred_err_rad_sum+=am;
    if(em>fpred_err_m_max) fpred_err_m_max=em;
    if(am>fpred_err_rad_max) fpred_err_rad_max=am;
}
static void fpred_reset(fpred_slot *p,unsigned why) {
    ++fpred_resets[why];++p->epoch;p->path_valid=0;p->lead=0;memset(p->cp,0,sizeof(p->cp));memset(p->cr,0,sizeof(p->cr));
    p->have_v=p->have_v_prev=p->have_motion=p->slope=p->have_want=p->stuck=0;p->v_un=0;p->rate_last_valid=0;memset(p->grad,0,sizeof(p->grad));
}
/* The guard: the walk keys against what the player did this step (live 3 Dec: backing out of a
 * docked ship it stopped against the hatch, then was carried at 7 m/s; walking into a wall it stood still): held walk keys
 * that move it at less than FPRED_STUCK of their speed (a wall: fpred_wall_step), or a jump in speed beyond both the walk the keys of the last half
 * second ask for and the speeds it had then (X4 walking the player itself: the keys idle), hold the model's place back for
 * FPRED_GUARD_TICKS (drawn where the simulation is, eased from where it was). The speeds seen count too (live 4 Dec: a walk
 * faster than the speed learned so far set it off, and the guard then kept that speed from being learned). */
static void fpred_guard_step(fpred_slot *p,uint64_t n) {
    if(p->guard) --p->guard;
    if(!p->have_v) return;
    double vh[3];for(unsigned i=0;i<3;i++) vh[i]=p->v[i]-fpred_dot(p->v,p->up)*p->up[i];
    const double speed=sqrt(fpred_dot(vh,vh));
    double seen=0;
    for(unsigned j=1;j<=fpred_quiet_ticks() && j<FPRED_SEEN && j<n;j++) {
        const unsigned k=(unsigned)((n-j)%FPRED_SEEN);
        if(p->seen_at[k]==n-j && p->seen[k]>seen) seen=p->seen[k];
    }
    const unsigned at=(unsigned)(n%FPRED_SEEN);p->seen_at[at]=n;p->seen[at]=speed;
    const fpred_in *in=n>p->lag?fpred_in_at(p,n-p->lag):NULL;
    if(!in) return;
    double expect=0,most=seen;int held=1;
    for(unsigned j=0;j<fpred_quiet_ticks();j++) {
        const fpred_in *q=n>p->lag+j?fpred_in_at(p,n-p->lag-j):NULL;
        if(!q) {held=0;break;}
        double e=0;
        if(q->fwd!=0) e+=fabs(q->fwd)*fpred_speed(p,0,q);
        if(q->strafe!=0) e+=fabs(q->strafe)*fpred_speed(p,1,q);
        if(!j) expect=e;
        if(e>most) most=e;
        if(j<FPRED_STUCK_TICKS && !fpred_same_motion(q,in)) held=0;
    }
    /* Stuck: along the way the keys ask for, less than FPRED_STUCK of its speed and no gain on it (a reversal through
     * standing still gains on it at the walk's acceleration). */
    int stuck=0;double h[3],rt[3],target[3];
    if(held && expect>0.5 && p->have_v_prev && fpred_axes(&p->pose,p->up,h,rt)) {
        fpred_desired(p,in,h,rt,target);const double want=sqrt(fpred_dot(target,target));
        if(want>0.5) {
            double along=0,gain=0;
            for(unsigned i=0;i<3;i++) {along+=vh[i]*target[i]/want;gain+=(p->v[i]-p->v_prev[i])*target[i]/want;}
            stuck=along<FPRED_STUCK*want && gain<FPRED_STUCK_ACC*gate_tick_dt();
        }
    }
    const int pushed=speed>FPRED_PUSHED_K*most+FPRED_PUSHED_M;
    if(pushed) p->seen[at]=seen;   /* carried on: measured against the speed before it */
    if(stuck) {if(!p->stuck) ++fpred_guards[1];p->guard_at=n;}   /* a wall (fpred_wall_step): the way off it stays predicted (live w1: held back 10 steps) */
    p->stuck=stuck;
    if(pushed) {
        if(!p->guard) ++fpred_guards[2];
        p->guard=FPRED_GUARD_TICKS;p->guard_at=n;
    }
}

/* ---- the walls (head) ---- */
static unsigned fpred_seat_ticks(void) {return (unsigned)ceil(FPRED_SEAT_S/gate_tick_dt());}
/* This step's velocity against what the keys of its update ask of the one before (X4's rule): less, with no way on along the
 * missing part, is a wall. */
static void fpred_wall_step(fpred_slot *p,uint64_t n) {
    const fpred_in *in=n>p->lag?fpred_in_at(p,n-p->lag):NULL;double h[3],rt[3],target[3],want[3],e[3],vh[3];
    /* walls the walker has passed */
    for(unsigned i=0;i<FPRED_WALLS;i++) {
        if(p->walls[i].room && (double)(n-p->walls[i].at)*gate_tick_dt()>120.0) p->walls[i].room=NULL;   /* two minutes: forgotten */
        if(p->walls[i].room!=p->room || !p->room) continue;
        double d[3],side=0,s=0;for(unsigned k=0;k<3;k++) {d[k]=p->pose.t[k]-p->walls[i].p[k];s+=d[k]*p->walls[i].n[k];}
        for(unsigned k=0;k<3;k++) {const double q=d[k]-s*p->walls[i].n[k];side+=q*q;}
        if(s>0.2 && side<FPRED_WALL_REACH*FPRED_WALL_REACH) p->walls[i].room=NULL;
    }
    if(!in || !p->have_v || !p->have_v_prev || p->guard || !fpred_axes(&p->pose,p->up,h,rt)) {p->have_want=0;return;}
    fpred_desired(p,in,h,rt,target);
    for(unsigned i=0;i<3;i++) {vh[i]=p->v[i]-fpred_dot(p->v,p->up)*p->up[i];want[i]=p->have_want?p->want[i]:p->v_prev[i]-fpred_dot(p->v_prev,p->up)*p->up[i];}
    fpred_respond(target,want);
    for(unsigned i=0;i<3;i++) e[i]=want[i]-vh[i];
    const double miss=sqrt(fpred_dot(e,e)),asked=sqrt(fpred_dot(want,want)),speed=sqrt(fpred_dot(vh,vh));
    memcpy(p->want,vh,sizeof(vh));p->have_want=1;   /* unless a wall holds it: X4's smoothed velocity (FPC+0x280) goes on behind one */
    if(asked<0.3 || miss<0.15*asked+0.15 || fpred_dot(e,target)<=0) return;
    if(speed>0.1 && fabs(fpred_dot(e,vh))>0.7*miss*speed && sqrt(fpred_dot(p->v,p->v))>0.85*asked) return;   /* a slope or stairs take it: slower over the floor */
    for(unsigned i=0;i<3;i++) e[i]/=miss;
    if(!p->stuck && fpred_dot(vh,e)>0.25*fpred_dot(target,e)) return;   /* it still gets on that way: slower, no wall */
    memcpy(p->want,want,sizeof(want));
    ++fpred_walls_met;p->wall_at=p->guard_at=n;            /* its errors are not the walk's */
    unsigned at=0;
    for(unsigned i=0;i<FPRED_WALLS;i++) {
        double off=0,side=0,d[3];
        if(p->walls[i].room==p->room) {
            for(unsigned k=0;k<3;k++) {d[k]=p->pose.t[k]-p->walls[i].p[k];off+=d[k]*p->walls[i].n[k];}
            for(unsigned k=0;k<3;k++) {const double q=d[k]-off*p->walls[i].n[k];side+=q*q;}
            if(fpred_dot(p->walls[i].n,e)>0.9 && fabs(off)<0.3 && side<FPRED_WALL_REACH*FPRED_WALL_REACH) {at=i;break;}   /* the same one */
        }
        if(!p->walls[at].room) continue;
        if(!p->walls[i].room || p->walls[i].at<p->walls[at].at) at=i;
    }
    p->walls[at].room=p->room;p->walls[at].at=n;memcpy(p->walls[at].p,p->pose.t,sizeof(p->pose.t));memcpy(p->walls[at].n,e,sizeof(e));
}
/* A place of the path held at the room's walls. */
static void fpred_wall_clip(const fpred_slot *p,uint64_t n,double *t) {
    int held=0;
    for(unsigned i=0;i<FPRED_WALLS;i++) {
        if(p->walls[i].room!=p->room || !p->room) continue;
        double d[3],s=0,side=0;for(unsigned k=0;k<3;k++) {d[k]=t[k]-p->walls[i].p[k];s+=d[k]*p->walls[i].n[k];}
        if(s<=0) continue;
        for(unsigned k=0;k<3;k++) {const double q=d[k]-s*p->walls[i].n[k];side+=q*q;}
        if((double)(n-p->walls[i].at)*gate_tick_dt()>FPRED_WALL_FRESH_S && side>FPRED_WALL_REACH*FPRED_WALL_REACH) continue;
        for(unsigned k=0;k<3;k++) t[k]-=s*p->walls[i].n[k];
        held=1;
    }
    if(held && p->slope) {   /* as far up or down the floor as it gets along it */
        double d[3];for(unsigned k=0;k<3;k++) d[k]=t[k]-p->pose.t[k];
        const double up=fpred_dot(d,p->up);for(unsigned k=0;k<3;k++) d[k]-=up*p->up[k];
        const double rise=fpred_dot(d,p->grad);for(unsigned k=0;k<3;k++) t[k]+=(rise-up)*p->up[k];
    }
}
/* Aboard something that is no station, build storage or L or XL ship (by the camera's chain above the room). */
static int fpred_small_place(void) {
    int own=0;
    for(unsigned i=3;i<rdisp_cam.count && i<RDISP_CHAIN_MAX && image;i++) {
        unsigned char *const key=rdisp_entry_key(rdisp_cam.bytes,i);uintptr_t vt=0;
        if(!key || !sample_read(key,&vt,8) || vt<(uintptr_t)image || vt>=(uintptr_t)X4P(0x6fa9000u)) continue;
        if(rdisp_reach_of((uint32_t)(X4R(vt)))>0) return 0;
        own=1;
    }
    return own;
}

/* ---- the mouse since the step (head) ---- */
#define FPRED_RAW 0x6730u            /* the input object: int x, y */
#define FPRED_RAW_SEEN 0x66fau
#define FPRED_RAW_LOOK 0x9053u
#define FPRED_RAW_MIN 6              /* counts: a smaller move judges nothing */
static int fpred_raw[2],fpred_raw_ok;static uint64_t fpred_raw_tick,fpred_live_frames;
static float fpred_sens[2];
static double fpred_raw_yes[2],fpred_raw_against[2],fpred_raw_none[2];
static int (*fpred_raw_test)(int counts[2],float sens[2]);   /* tests: in place of X4's input object */
/* The record against the counters, least squares through 0 per axis (lockstep_walk_smooth.h, 'on' only): a steady scale is
 * taken where the sign rule refuses (the owner's game of 10 Dec: the record held less than 0.8 of the counters at every
 * judged step, so the turn since the step was never drawn). */
#define FPRED_SCALE_MIN 0.2
#define FPRED_SCALE_MAX 1.0
#define FPRED_SCALE_N 8.0
#define FPRED_SCALE_UNEXPLAINED 0.2
static int fpred_raw_scale_on;static fpred_fit fpred_raw_fit[2];
static int fpred_raw_read(int c[2],float sens[2]) {
    if(fpred_raw_test) return fpred_raw_test(c,sens);
    unsigned char *const input=pfoot_input(),look=0,seen=0;
    return input && read_local(input+FPRED_RAW_LOOK,&look,1) && look && read_local(input+FPRED_RAW_SEEN,&seen,1) && seen && read_local(input+FPRED_RAW,c,8) &&
        abs(c[0])<20000 && abs(c[1])<20000 && pfoot_sensitivity(input,7,&sens[0]) && pfoot_sensitivity(input,8,&sens[1]) &&
        isfinite(sens[0]) && isfinite(sens[1]) && sens[0]>0 && sens[1]>0;
}
/* An axis's counters are the next record's: 1, with the sign changed: -1, not shown to be: 0. */
static int fpred_raw_sign(unsigned axis) {
    const double yes=fpred_raw_yes[axis],against=fpred_raw_against[axis],none=fpred_raw_none[axis];
    return yes>=3 && yes>4*(against+none)?1:against>=3 && against>4*(yes+none)?-1:0;
}
/* The scale of an axis's counters in its next record: 0 unless taken (above). */
static double fpred_raw_scale(unsigned axis) {
    const fpred_fit *f=&fpred_raw_fit[axis];const double k=fpred_fit_gain(f);
    return fpred_raw_scale_on && f->n>=FPRED_SCALE_N && fpred_fit_unexplained(f)<=FPRED_SCALE_UNEXPLAINED && fabs(k)>=FPRED_SCALE_MIN &&
        fabs(k)<=FPRED_SCALE_MAX?k:0.0;
}
/* What the counters are worth in the next record: the sign rule's 1 or -1, else the scale, else 0 (not drawn). */
static double fpred_raw_k(unsigned axis) {const int sign=fpred_raw_sign(axis);return sign?(double)sign:fpred_raw_scale(axis);}
/* Step n, its record captured: the counters as the last frame before it saw them, against that record. */
static void fpred_raw_judge(unsigned slot,uint64_t n) {
    pstk_record r;fpred_bank bank;fpred_in in;
    if(!fpred_raw_ok || fpred_raw_tick+1!=n || !opred_record_pending(slot,1,n+pilot_delay,&r)) return;
    memset(&bank,0,sizeof(bank));fpred_fold(&bank,&r,n,&in);
    for(unsigned axis=0;axis<2;axis++) {
        if(abs(fpred_raw[axis])<FPRED_RAW_MIN) continue;
        const double want=(double)fpred_raw[axis]*(double)fpred_sens[axis],got=in.mouse[axis];
        fpred_fit_add(&fpred_raw_fit[axis],want,got);
        fpred_raw_yes[axis]*=0.97;fpred_raw_against[axis]*=0.97;fpred_raw_none[axis]*=0.97;
        *(fabs(got)<0.8*fabs(want)?&fpred_raw_none[axis]:got*want>0?&fpred_raw_yes[axis]:&fpred_raw_against[axis])+=1.0;
    }
}

/* ---- the display ---- */
/* The path at q (ticks after the step): before 0 back along the last step's motion, past the end on along its last step. */
static void fpred_path_at(const fpred_slot *p,double q,rdisp_xf *out) {
    const unsigned n=p->path_n;
    if(q<=0 || !n) {
        if(p->path_motion) rdisp_advance(&p->path[0],p->path_dp,p->path_w,q<0 || !n?(q<1?q:1.0):0.0,out);else *out=p->path[0];
        return;
    }
    if(q>=(double)n) {fpred_between(&p->path[n-1],&p->path[n],1.0+q-(double)n,out);return;}
    const unsigned i=(unsigned)floor(q);fpred_between(&p->path[i],&p->path[i+1],q-(double)i,out);
}
/* What is shown at q: the place there, the view's direction one step before (head, 'the turn'), or at q with the mouse since
 * the step known (live); never past the path's end. */
static void fpred_shown_at(const fpred_slot *p,double q,rdisp_xf *out) {
    rdisp_xf turn;double r=p->live?q:q-1.0;if(r>(double)p->path_n) r=(double)p->path_n;
    fpred_path_at(p,q,out);fpred_path_at(p,r,&turn);memcpy(out->r,turn.r,sizeof(turn.r));
    if(p->small) {   /* in a cockpit near the walker, softly */
        double d[3],m=0;for(unsigned k=0;k<3;k++) {d[k]=out->t[k]-p->path[0].t[k];m+=d[k]*d[k];}
        m=sqrt(m);
        if(m>1e-6) {const double f=FPRED_SMALL_M*(1.0-exp(-m/FPRED_SMALL_M))/m;for(unsigned k=0;k<3;k++) out->t[k]=p->path[0].t[k]+d[k]*f;}
    }
}
/* What the frame at stage 2's offset s_cam (s_time: the display clock's, for the decay) shows of the own camera. */
static void fpred_eval(const fpred_slot *p,double s_cam,double s_time,rdisp_xf *out) {
    const double q=p->lead+s_cam,dt=gate_tick_dt();
    fpred_shown_at(p,q,out);
    if(p->path_model_p && q>0 && p->path_n) for(unsigned i=0;i<3;i++) out->t[i]+=p->path_up[i]*p->path_v_un*dt*(s_cam-fpred_shift);   /* a lift, a jump: at the scene's s */
    /* A part the model does not draw (not ready, or held back by the guard), whatever the lead of the other part: the place as
     * stage 2's own camera has it, the step's pose on along its last motion by s. */
    if(!p->path_model_p || !p->path_model_a) {
        rdisp_xf x;if(p->path_motion) rdisp_advance(&p->path[0],p->path_dp,p->path_w,s_cam,&x);else x=p->path[0];
        if(!p->path_model_p) memcpy(out->t,x.t,sizeof(x.t));
        if(!p->path_model_a) {   /* the turn: between the last two steps, never past */
            if(p->path_motion) rdisp_advance(&p->path[0],p->path_dp,p->path_w,s_cam<1.0?s_cam-1.0:0.0,&x);
            memcpy(out->r,x.r,sizeof(x.r));
        }
    }
    const double since=s_time-p->s0_time,f=exp(-(since>0?since:0.0)*dt*1000.0/FPRED_TAU_MS);
    double w[3]={p->cr[0]*f,p->cr[1]*f,p->cr[2]*f},e[9];
    for(unsigned i=0;i<3;i++) out->t[i]+=p->cp[i]*f;
    predict_exp(w,e);predict_mul(e,out->r,out->r);
}
static int fpred_idle(const fpred_slot *p) {
    return p->lead<=0 && fpred_dot(p->cp,p->cp)<1e-8 && fpred_dot(p->cr,p->cr)<1e-10 &&
        !(p->path_motion && fpred_dot(p->path_w,p->path_w)>1e-14);   /* a turn: stage 2 would draw it on past the step */
}
static void fpred_row_add(const fpred_slot *p,uint64_t n,unsigned got,double corr_m,double corr_rad,double err_m,double err_rad) {
    if(!fpred_rows_on) return;
    fpred_row *r=&fpred_ring[fpred_row_seq%FPRED_ROWS];const fpred_in *in=fpred_in_at(p,n);
    r->seq=fpred_row_seq;r->tick=n;r->lag=p->lag;r->h=p->h;r->got=got;r->ready=(unsigned)(p->ready_p?1:0)|(unsigned)(p->ready_a?2:0);
    r->lead=p->lead;r->speed=p->have_v?sqrt(fpred_dot(p->v,p->v)):0.0;r->corr_m=corr_m;r->corr_rad=corr_rad;r->err_m=err_m;r->err_rad=err_rad;
    r->now_m=p->now_m;r->now_rad=p->now_rad;r->yaw_rate=p->rate_last_valid?p->rate_last[0]:0.0;r->guard=p->guard;
    r->keys=0;
    if(in) r->keys=(unsigned)(in->fwd>0)|(unsigned)(in->fwd<0)<<1|(unsigned)(in->strafe<0)<<2|(unsigned)(in->strafe>0)<<3|
        (unsigned)in->run<<4|(unsigned)in->slow<<5|(unsigned)in->crouch<<6|(unsigned)(in->mouse[0]!=0 || in->mouse[1]!=0)<<7|
        (unsigned)(in->turn!=0)<<8|(unsigned)(in->look!=0)<<9;
    ++fpred_row_seq;
}
/* The step's prediction: the path through the records not in the camera yet, the lead, the correction. */
static void fpred_predict(fpred_slot *p,unsigned slot,uint64_t n,double s_cam,double s_time) {
    const double dt=gate_tick_dt(),*u=p->up;const unsigned lag=p->lag;
    unsigned h=pilot_delay+lag,got=0;if(h>FPRED_HORIZON_MAX) h=FPRED_HORIZON_MAX;
    rdisp_xf model[FPRED_HORIZON_MAX+1];model[0]=p->pose;
    const fpred_in *start=n>lag?fpred_in_at(p,n-lag):NULL;
    if(start) {
        fpred_bank bank=p->hist_bank[(n-lag)%FPRED_HIST];fpred_state st;st.pose=p->pose;memset(st.v,0,sizeof(st.v));st.rate[0]=st.rate[1]=0;
        if(p->have_v) for(unsigned i=0;i<3;i++) st.v[i]=p->have_want?p->want[i]:p->v[i]-fpred_dot(p->v,u)*u[i];
        if(p->have_motion) for(unsigned axis=0;axis<2;axis++) {   /* a key or stick turn under way keeps its rate */
            int keys=0;
            for(unsigned j=0;j<fpred_quiet_ticks() && !keys;j++) {const fpred_in *q=n>lag+j?fpred_in_at(p,n-lag-j):NULL;keys=q && (axis?q->look:q->turn)!=0;}
            if(keys && p->rate_last_valid) {const double r=p->rate_last[axis];st.rate[axis]=fabs(r)<0.05?0.0:r>20?20:r<-20?-20:r;}
        }
        for(unsigned axis=0;axis<2;axis++) {   /* where the start's key stands in its press or after its release */
            const double u0=axis?start->look:start->turn;
            st.u_prev[axis]=u0;st.age[axis]=0;st.rel_age[axis]=FPRED_RESP;st.rel_rate[axis]=0;
            for(unsigned j=1;j<FPRED_RESP+1;j++) {
                const fpred_in *q=n>lag+j?fpred_in_at(p,n-lag-j):NULL;
                if(!q) break;
                const double was=axis?q->look:q->turn;
                if(u0!=0) {if(was!=u0) break;++st.age[axis];}
                else if(was!=0) {st.rel_age[axis]=j-1;st.rel_rate[axis]=p->rel_rate[axis];break;}
            }
        }
        for(unsigned k=1;k<=h;k++) {
            const uint64_t t=n-lag+k;fpred_in in;
            if(t<=n) {const fpred_in *q=fpred_in_at(p,t);if(!q) break;in=*q;bank=p->hist_bank[t%FPRED_HIST];}
            else {pstk_record r;if(!opred_record_pending(slot,1,t,&r)) break;fpred_fold(&bank,&r,t,&in);}
            fpred_tick_model(p,&in,u,&st);fpred_wall_clip(p,n,st.pose.t);model[k]=st.pose;got=k;   /* the walk goes on from the wall, not from behind it */
        }
        ++fpred_predictions;
    }
    if(got<h) ++fpred_short;
    if(got) {fpred_check *c=&p->checks[(n+got)%FPRED_CHECKS];c->due=n+got;c->epoch=p->epoch;c->model=model[got];c->hold=p->pose;}
    /* The last step's display (before the path is replaced): its continuation at this frame, its path's end and parts. */
    rdisp_xf cont,old_end;const int had=p->path_valid && p->path_tick+1==n && p->path_epoch==p->epoch;const double lead_was=had?p->lead:0.0;
    double cp_was[3],cr_was[3],f_was=1.0;memcpy(cp_was,p->cp,sizeof(cp_was));memcpy(cr_was,p->cr,sizeof(cr_was));
    const unsigned old_n=had?p->path_n:0;const int old_p=had && p->path_model_p,old_a=had && p->path_model_a;
    if(had) {
        fpred_eval(p,s_cam+1.0,s_time+1.0,&cont);old_end=p->path[old_n];
        const double since=s_time+1.0-p->s0_time;f_was=exp(-(since>0?since:0.0)*dt*1000.0/FPRED_TAU_MS);
    }
    /* The new path: per part the model's while ready, else the last step's motion (at most one step on). */
    rdisp_xf dr;if(p->have_motion) rdisp_advance(&p->pose,p->dp,p->w,1.0,&dr);else dr=p->pose;
    p->live=p->ready_a && got && fpred_raw_ok && fpred_raw_k(0)!=0;
    p->path_model_p=p->ready_p && !p->guard;p->path_model_a=p->ready_a;p->path_n=got;p->h=h;p->path_motion=p->have_motion;p->path_v_un=p->v_un;
    memcpy(p->path_dp,p->dp,sizeof(p->dp));memcpy(p->path_w,p->w,sizeof(p->w));memcpy(p->path_up,u,sizeof(p->path_up));
    for(unsigned k=0;k<=got;k++) {
        const rdisp_xf *base=k?&dr:&p->pose;
        memcpy(p->path[k].t,p->path_model_p?model[k].t:base->t,sizeof(p->path[k].t));memcpy(p->path[k].r,p->path_model_a?model[k].r:base->r,sizeof(p->path[k].r));
    }
    double target=p->path_model_p || p->path_model_a?(double)got:0.0,lead=lead_was+(target>lead_was?FPRED_RAMP:-FPRED_RAMP);
    if(fabs(target-lead_was)<=FPRED_RAMP) lead=target;
    if(had && got && target>lead_was && old_n && (!p->have_motion || (rdisp_norm3(p->dp)<1e-4 && rdisp_norm3(p->w)<1e-5))) {   /* nothing moves: the whole lead at once */
        int still=1;for(unsigned k=0;k<lead_was+1 && k<got && still;k++) still=fpred_distance(model[k].t,p->pose.t)<1e-4 && predict_angle(model[k].r,p->pose.r)<1e-5;
        if(still && fpred_distance(model[got-1].t,p->pose.t)<1e-4 && predict_angle(model[got-1].r,p->pose.r)<1e-5) lead=target;
    }
    if(!had || lead<0) lead=0;   /* after a reset: from the simulated camera, the lead ramps again from the next step */
    if(lead>(double)got) lead=(double)got;
    p->lead=lead;p->s0_time=s_time;memset(p->cp,0,sizeof(p->cp));memset(p->cr,0,sizeof(p->cr));
    double corr_m=0,corr_rad=0;
    if(had && (lead_was>0 || lead>0)) {
        /* The display stays continuous, except for what the inputs new to this step change: per part, where the last path
         * and this one used the model, the correction is the last one (decayed) plus the misprediction (the last path's end
         * against this path one tick earlier: the same camera tick from the same inputs) plus the lead's change; a part
         * drawn from the last step's motion is kept continuous at this frame. */
        rdisp_xf raw,a,b,c;double e[9];fpred_eval(p,s_cam,s_time,&raw);
        const int overlap=old_n>=1 && old_n-1<=got;
        if(overlap) {fpred_path_at(p,(double)(old_n-1),&a);fpred_shown_at(p,lead_was+s_cam,&b);fpred_shown_at(p,lead+s_cam,&c);}
        /* A part drawn as stage 2 draws it in both (not modelled): its correction decays, nothing new (stage 2's own frames). */
        if(overlap && old_p && p->path_model_p) {
            double m[3];for(unsigned i=0;i<3;i++) {m[i]=old_end.t[i]-a.t[i];p->cp[i]=cp_was[i]*f_was+m[i]+b.t[i]-c.t[i];}
            corr_m=sqrt(fpred_dot(m,m));
        } else if(!old_p && !p->path_model_p) for(unsigned i=0;i<3;i++) p->cp[i]=cp_was[i]*f_was;
        else {for(unsigned i=0;i<3;i++) p->cp[i]=cont.t[i]-raw.t[i];corr_m=sqrt(fpred_dot(p->cp,p->cp));}
        if(!old_a && !p->path_model_a) for(unsigned i=0;i<3;i++) p->cr[i]=cr_was[i]*f_was;
        else if(overlap && old_a && p->path_model_a) {
            double m[3],r[3],w[3],em[9],er[9],ew[9],t9[9];
            predict_mul_transposed(old_end.r,a.r,e);predict_log(e,m);predict_mul_transposed(b.r,c.r,e);predict_log(e,r);
            for(unsigned i=0;i<3;i++) w[i]=cr_was[i]*f_was;
            predict_exp(w,ew);predict_exp(m,em);predict_exp(r,er);predict_mul(ew,em,t9);predict_mul(t9,er,e);predict_log(e,p->cr);
            corr_rad=sqrt(fpred_dot(m,m));
        } else {predict_mul_transposed(cont.r,raw.r,e);predict_log(e,p->cr);corr_rad=sqrt(fpred_dot(p->cr,p->cr));}
        /* Larger than any walk's error: taken at once; large but a walk's: eased like any other (counted). */
        const double cpn=sqrt(fpred_dot(p->cp,p->cp)),crn=sqrt(fpred_dot(p->cr,p->cr));
        if(cpn>FPRED_SNAP_M || crn>FPRED_SNAP_RAD) {
            memset(p->cp,0,sizeof(p->cp));memset(p->cr,0,sizeof(p->cr));++fpred_snaps;
        } else if(corr_m>FPRED_BIG_M || corr_rad>FPRED_BIG_RAD) ++fpred_eased;
        if(cpn<=FPRED_SNAP_M && crn<=FPRED_SNAP_RAD && lead_was>0 && lead==lead_was) {   /* the prediction's own error (the lead steady) */
            ++fpred_corr_n;fpred_corr_m_sum+=corr_m;fpred_corr_rad_sum+=corr_rad;
            if(corr_m>fpred_corr_m_max) fpred_corr_m_max=corr_m;
            if(corr_rad>fpred_corr_rad_max) fpred_corr_rad_max=corr_rad;
        }
    } else if(had) for(unsigned i=0;i<3;i++) {p->cp[i]=cp_was[i]*f_was;p->cr[i]=cr_was[i]*f_was;}   /* at lead 0: the rest decays */
    p->path_valid=1;p->path_tick=n;p->path_epoch=p->epoch;
    fpred_step_cp_m=sqrt(fpred_dot(p->cp,p->cp));fpred_step_cr_rad=sqrt(fpred_dot(p->cr,p->cr));++fpred_step_n;
    fpred_row_add(p,n,got,corr_m,corr_rad,p->err_p.model,p->err_a.model);
}
/* A movement key pressed while standing: its record is the newest pending one (captured in this tick). */
static void fpred_latency_step(const fpred_slot *p,unsigned slot,uint64_t n) {
    if(fpred_lat_open) {
        if(!fpred_lat_sim_done && fpred_distance(p->pose.t,fpred_lat_ref[1])>FPRED_LAT_M) {
            fpred_lat_sim_done=1;++fpred_lat_n[1];fpred_lat_ms[1]+=(double)(rf_qpc()-fpred_lat_t0)*1000.0/(double)rf_freq();
            fpred_lat_ticks[1]+=(double)(n-fpred_lat_tick);
        }
        if(fpred_lat_disp_done && fpred_lat_sim_done) fpred_lat_open=0;
        else if(n>fpred_lat_tick+FPRED_LAT_TICKS) {fpred_lat_open=0;++fpred_lat_timeouts;}
        return;
    }
    if(!p->have_v || !fpred_last_valid) return;
    double vh[3];for(unsigned i=0;i<3;i++) vh[i]=p->v[i]-fpred_dot(p->v,p->up)*p->up[i];
    if(sqrt(fpred_dot(vh,vh))>0.05) return;
    pstk_record r;
    if(!opred_record_pending(slot,1,n+pilot_delay,&r)) return;
    for(unsigned i=0;i<r.count && i<PSTK_EVENTS_MAX;i++) {
        const pstk_event *e=&r.events[i];
        if(e->kind!=PSTK_STATE || !e->value || !(e->id==0x1a || e->id==0x1b || e->id==0x20 || e->id==0x21 || e->id==0x57)) continue;
        fpred_lat_open=1;fpred_lat_disp_done=fpred_lat_sim_done=0;fpred_lat_tick=n;fpred_lat_t0=rf_qpc();
        memcpy(fpred_lat_ref[0],fpred_last_pos,sizeof(fpred_last_pos));memcpy(fpred_lat_ref[1],p->pose.t,sizeof(p->pose.t));
        return;
    }
}
static unsigned fpred_own(void) {return pstk_capture_slot?pstk_capture_slot:1u;}
/* The step's sample (rdisp_sample_camera, slot 10 entry of the step frame): this client's own player walks (anchor, room:
 * entry 1's and entry 2's keys, m2: entry 2) or not (NULL); landed: it landed at this step; air: in the air (1), on the
 * ground (0), unknown (-1). */
static void fpred_sample(unsigned char *anchor,unsigned char *room,const rdisp_xf *m2,int landed,int air) {
    if(!fpred_armed || fpred_mode==FPRED_OFF) return;
    const unsigned slot=fpred_own();
    if(slot<1 || slot>PILOT_SLOTS) return;
    fpred_slot *p=&fpred_slots[slot];const uint64_t n=stats.issued;const double dt=gate_tick_dt();
    ++fpred_samples;fpred_last_tick=n;fpred_bank_to(p,slot,n);
    if(!m2 || !room || !anchor) {
        if(p->have) fpred_reset(p,FPRED_RESET_WALK);
        p->have=0;p->path_valid=0;fpred_lat_open=0;return;
    }
    int cont=p->have && p->tick+1==n && p->anchor==anchor && p->room==room;
    if(!p->have) {p->guard=fpred_seat_ticks();p->guard_at=n;++fpred_guards[0];}   /* the walk begins (got up from a seat): X4 moves the player */
    if(p->have && !cont) fpred_reset(p,p->tick+1!=n?FPRED_RESET_GAP:FPRED_RESET_ROOM);
    const rdisp_xf was=p->pose;double u[3];int met=0;fpred_up(m2,u);
    p->have_motion=0;
    if(cont) {
        double dp[3],w[3];rdisp_motion_of(&was,m2,dp,w);
        if(rdisp_norm3(dp)>FPRED_STEP_M || rdisp_norm3(w)>FPRED_STEP_RAD) {fpred_reset(p,FPRED_RESET_STEP);cont=0;}
        else {
            if(landed) dp[1]=0;   /* a landing: along the floor only, as stage 2 draws it */
            memcpy(p->dp,dp,sizeof(dp));memcpy(p->w,w,sizeof(w));p->have_motion=1;
            memcpy(p->v_prev,p->v,sizeof(p->v));p->have_v_prev=p->have_v;
            for(unsigned i=0;i<3;i++) p->v[i]=dp[i]/dt;
            p->have_v=1;
            fpred_guard_step(p,n);   /* before the learning: a step the walk keys did not make teaches nothing of the walk */
            fpred_learn(p,&was,m2,n,u);met=1;
            /* The vertical: along the floor with the walk, or drawn at s (a jump, a fall, a lift). */
            double vh[3];const double vv=fpred_dot(p->v,u),vv_prev=p->have_v_prev?fpred_dot(p->v_prev,u):vv;
            for(unsigned i=0;i<3;i++) vh[i]=p->v[i]-vv*u[i];
            const double nh=sqrt(fpred_dot(vh,vh));
            const int in_air=air==1 || (air<0 && fabs(vv-vv_prev)/dt>3.0);
            if(!in_air && nh>0.3 && fabs(vv)<=1.2*nh) {   /* walking on the floor: its gradient along this step's walk */
                double d[3];for(unsigned i=0;i<3;i++) d[i]=vh[i]/nh;
                const double was=fpred_dot(p->grad,d);
                for(unsigned i=0;i<3;i++) p->grad[i]=(p->grad[i]-was*d[i])*FPRED_GRAD_FADE+vv/nh*d[i];
                p->slope=1;p->v_un=0;
            } else if(!in_air && nh<=0.3 && fabs(vv)<=0.05+1.2*nh) {p->slope=1;p->v_un=0;}   /* standing, starting, stopping: kept */
            else {p->slope=0;p->v_un=vv;}   /* in the air, a lift: drawn at s */
            fpred_check_due(p,n,m2);
        }
        fpred_commit(p,n);
    }
    if(!cont) {p->have_v=p->have_v_prev=0;p->slope=0;p->v_un=0;memset(p->grad,0,sizeof(p->grad));}
    p->have=1;p->tick=n;p->anchor=anchor;p->room=room;p->pose=*m2;memcpy(p->up,u,sizeof(u));p->small=fpred_small_place();
    if(met) fpred_wall_step(p,n);
    ++fpred_steps;fpred_raw_judge(slot,n);
    fpred_predict(p,slot,n,rdisp_s_camera+fpred_shift,rdisp_s_time+fpred_shift);
    fpred_latency_step(p,slot,n);
}
/* Every frame of the step (rdisp_enter, before stage 2 decides what it draws): the shown own camera, kept for
 * rdisp_cam_apply; the latency's frame side. */
static void fpred_frame(double s_cam,double s_time) {
    fpred_frame_valid=0;
    if(!fpred_armed || fpred_mode==FPRED_OFF) return;
    const unsigned slot=fpred_own();
    if(slot<1 || slot>PILOT_SLOTS) return;
    const fpred_slot *p=&fpred_slots[slot];
    if(!p->path_valid || p->path_tick!=stats.issued) {fpred_last_valid=0;return;}
    rdisp_xf x;fpred_eval(p,s_cam,s_time,&x);++fpred_frames;fpred_live_now=0;
    {int c[2]={0,0};float sens[2]={0,0};fpred_raw_ok=fpred_raw_read(c,sens);fpred_raw_tick=stats.issued;memcpy(fpred_raw,c,sizeof(c));memcpy(fpred_sens,sens,sizeof(sens));}
    if(p->live && fpred_raw_ok && p->path_n && p->lead>=(double)p->path_n && (fpred_raw[0] || fpred_raw[1])) {   /* the mouse since the step */
        const double dpsi=p->gain[0]*(double)fpred_sens[0]*(fpred_raw_k(0)*(double)fpred_raw[0]),
            dtheta=p->gain[1]*(double)fpred_sens[1]*(fpred_raw_k(1)*(double)fpred_raw[1]);
        fpred_turn_rows(&x,p->path_up,dpsi);
        const double theta=fpred_pitch(&x,p->path_up),limit=fpred_pitch_limit(p);double next=theta+dtheta;
        if(next>limit) next=limit;
        if(next<-limit) next=-limit;
        if(dtheta!=0 && (fabs(theta)<=limit || fabs(next)<fabs(theta))) fpred_pitch_by(&x,p->path_up,next-theta);
        predict_orthonormalize(x.r);++fpred_live_frames;fpred_live_now=1;
    }
    if(fpred_lat_open && !fpred_lat_disp_done && fpred_distance(x.t,fpred_lat_ref[0])>FPRED_LAT_M) {
        fpred_lat_disp_done=1;++fpred_lat_n[0];fpred_lat_ms[0]+=(double)(rf_qpc()-fpred_lat_t0)*1000.0/(double)rf_freq();
        fpred_lat_ticks[0]+=(double)(stats.issued-fpred_lat_tick);
        if(fpred_lat_sim_done) fpred_lat_open=0;
    }
    memcpy(fpred_last_pos,x.t,sizeof(fpred_last_pos));fpred_last_shown=x;fpred_last_valid=1;
    if(fpred_mode==FPRED_PRESENT && !fpred_idle(p)) {fpred_frame_pose=x;fpred_frame_valid=1;}
}
/* Stage 2 draws the own walking camera from this frame's prediction (rdisp_enter, rdisp_cam_apply). */
static int fpred_leads(void) {return fpred_frame_valid;}
static int fpred_pose(rdisp_xf *out) {
    if(!fpred_frame_valid) return 0;
    *out=fpred_frame_pose;++fpred_drawn;return 1;
}

/* ---- arming, status, rows ---- */
static int fpred_mode_of(const char *text,size_t length) {
    if(text && length==7 && !memcmp(text,"present",7)) return FPRED_PRESENT;
    if(text && length==7 && !memcmp(text,"observe",7)) return FPRED_OBSERVE;
    return FPRED_OFF;
}
static void fpred_slot_init(fpred_slot *p) {
    memset(p,0,sizeof(*p));p->lag=1;p->epoch=1;p->ready_p=p->ready_a=1;p->gain[0]=FPRED_MOUSE;p->gain[1]=-FPRED_MOUSE;
    /* X4's own (head): ln of 4, 4, 2 m/s, x 2, x 0.5, x 0.5, x 1 */
    static const double prior[FPRED_FEATURES]={1.3862943611,1.3862943611,0.6931471806,0.6931471806,-0.6931471806,-0.6931471806,0.0},
        spread[FPRED_FEATURES]={0.25,0.25,0.25,0.1,0.1,0.1,0.1};
    for(unsigned i=0;i<FPRED_FEATURES;i++) {p->theta[i]=prior[i];p->P[i*FPRED_FEATURES+i]=spread[i];}
}
/* gate.foot_predict(mode): before the start (with stage 2, gate.render_camera, armed); afterwards the same mode only. Reads
 * no engine memory. */
static int fpred_arm(int mode,int started) {
    if(mode!=FPRED_PRESENT && mode!=FPRED_OBSERVE) return 0;
    if(started) return fpred_armed && fpred_mode==mode;
    if(!rdisp_camera_mode) {fpred_stage="refused";return 0;}
    fpred_mode=mode;fpred_armed=1;fpred_stage="armed";fpred_rows_on=0;
    for(unsigned k=0;k<=PILOT_SLOTS;k++) fpred_slot_init(&fpred_slots[k]);
    fpred_samples=fpred_steps=fpred_predictions=fpred_short=fpred_frames=fpred_drawn=fpred_snaps=fpred_norecord=fpred_lag_switches=0;
    fpred_bank_starts=fpred_checked=fpred_corr_n=fpred_last_tick=fpred_row_seq=fpred_eased=0;memset(fpred_resets,0,sizeof(fpred_resets));
    memset(fpred_guards,0,sizeof(fpred_guards));fpred_walls_met=0;
    fpred_corr_m_sum=fpred_corr_m_max=fpred_corr_rad_sum=fpred_corr_rad_max=fpred_err_m_sum=fpred_err_m_max=fpred_err_rad_sum=fpred_err_rad_max=0;
    fpred_frame_valid=fpred_last_valid=fpred_lat_open=0;fpred_lat_timeouts=0;
    fpred_raw_ok=0;fpred_raw_tick=fpred_live_frames=0;memset(fpred_raw,0,sizeof(fpred_raw));memset(fpred_sens,0,sizeof(fpred_sens));
    memset(fpred_raw_yes,0,sizeof(fpred_raw_yes));memset(fpred_raw_against,0,sizeof(fpred_raw_against));memset(fpred_raw_none,0,sizeof(fpred_raw_none));
    memset(fpred_raw_fit,0,sizeof(fpred_raw_fit));fpred_shift=0;fpred_live_now=0;fpred_step_cp_m=fpred_step_cr_rad=0;fpred_step_n=0;
    memset(fpred_lat_n,0,sizeof(fpred_lat_n));memset(fpred_lat_ms,0,sizeof(fpred_lat_ms));memset(fpred_lat_ticks,0,sizeof(fpred_lat_ticks));
    return 1;
}
/* gate.foot_predict_rows(): a FOOT_PREDICT_ROW per step, after gate.foot_predict. */
static int fpred_rows_arm(int started) {
    if(!fpred_armed) return 0;
    if(started) return fpred_rows_on;
    fpred_rows_on=1;return 1;
}
/* The session's stop: nothing is drawn any more (the module writes nothing of its own; stage 2 puts its bank back). */
static void fpred_restore(void) {
    fpred_frame_valid=0;
    if(fpred_armed && strcmp(fpred_stage,"failed")) fpred_stage="stopped";
}
static int fpred_row_text(uint64_t seq,char *out,size_t capacity,uint64_t *next) {
    if(seq>=fpred_row_seq) return 0;
    if(fpred_row_seq-seq>FPRED_ROWS) seq=fpred_row_seq-FPRED_ROWS;
    const fpred_row *r=&fpred_ring[seq%FPRED_ROWS];
    const int n=snprintf(out,capacity,"seq=%llu tick=%llu lag=%u h=%u got=%u lead=%.2f ready=%u keys=0x%03x speed=%.3f corr_mm=%.1f corr_mrad=%.2f "
        "err_mm=%.1f err_mrad=%.2f now_mm=%.1f now_mrad=%.2f yaw_rate=%.3f guard=%u",(unsigned long long)r->seq,(unsigned long long)r->tick,r->lag,r->h,
        r->got,r->lead,r->ready,r->keys,r->speed,r->corr_m*1000.0,r->corr_rad*1000.0,r->err_m*1000.0,r->err_rad*1000.0,r->now_m*1000.0,r->now_rad*1000.0,
        r->yaw_rate,r->guard);
    *next=seq+1;
    return n>0 && (size_t)n<capacity?n:0;
}
static int fpred_status(char *out,size_t capacity) {
    const unsigned slot=fpred_own();const fpred_slot *p=&fpred_slots[slot>=1 && slot<=PILOT_SLOTS?slot:0];
    const double c=fpred_corr_n?(double)fpred_corr_n:1.0,k=fpred_checked?(double)fpred_checked:1.0;
    unsigned walls=0;for(unsigned i=0;i<FPRED_WALLS;i++) if(p->walls[i].room) ++walls;
    const double ld=fpred_lat_n[0]?(double)fpred_lat_n[0]:1.0,ls=fpred_lat_n[1]?(double)fpred_lat_n[1]:1.0;
    int n=snprintf(out,capacity,
        "mode=%s armed=%d stage=%s slot=%u tick=%llu lag=%u h=%u lead=%.2f ready=%s%s samples=%llu steps=%llu predictions=%llu short=%llu "
        "checked=%llu frames=%llu drawn=%llu resets=%s:%llu,%s:%llu,%s:%llu,%s:%llu snaps=%llu eased=%llu guards=seat:%llu,stuck:%llu,pushed:%llu guard=%u "
        "lag_switches=%llu bank_starts=%llu norecord=%llu turn_on=%.3g,%.3g,%.3g/%.0f turn_off=%.3g,%.3g,%.3g/%.0f "
        "mouse=%.5g,%.5g rate=%.4g,%.4g rate_acc=%.4g,%.4g speed=%.3f,%.3f,%.3f run=%.3f slow=%.3f crouch=%.3f both=%.3f "
        "fits=%u,%u,%u,%u,%u,%u,%u sign=%+.0f,%+.0f acc_k=%.3f walls=%u/%llu small=%d pitch_max=%.3f "
        "err_m=%.4f/%.4f err_rad=%.5f/%.5f err_n=%.0f model_m=%.4f/%.4f model_rad=%.5f/%.5f "
        "corr_m=%.4f/%.4f corr_rad=%.5f/%.5f corr_n=%llu lat_disp_ms=%.1f lat_disp_ticks=%.2f lat_sim_ms=%.1f lat_sim_ticks=%.2f lat_n=%llu/%llu lat_timeouts=%llu "
        "live=%d/%d,%d/%llu raw=%d sens=%.3g,%.3g judged=%.1f/%.1f/%.1f,%.1f/%.1f/%.1f",
        fpred_mode==FPRED_PRESENT?"present":fpred_mode==FPRED_OBSERVE?"observe":"off",fpred_armed,fpred_stage,slot,(unsigned long long)fpred_last_tick,
        p->lag,p->h,p->lead,p->ready_p?"p":"-",p->ready_a?"a":"-",(unsigned long long)fpred_samples,(unsigned long long)fpred_steps,
        (unsigned long long)fpred_predictions,(unsigned long long)fpred_short,(unsigned long long)fpred_checked,(unsigned long long)fpred_frames,
        (unsigned long long)fpred_drawn,fpred_reset_names[0],(unsigned long long)fpred_resets[0],fpred_reset_names[1],(unsigned long long)fpred_resets[1],
        fpred_reset_names[2],(unsigned long long)fpred_resets[2],fpred_reset_names[3],(unsigned long long)fpred_resets[3],(unsigned long long)fpred_snaps,
        (unsigned long long)fpred_eased,(unsigned long long)fpred_guards[0],(unsigned long long)fpred_guards[1],(unsigned long long)fpred_guards[2],p->guard,
        (unsigned long long)fpred_lag_switches,(unsigned long long)fpred_bank_starts,(unsigned long long)fpred_norecord,
        p->turn_on[0][0],p->turn_on[0][3],p->turn_on[0][8],p->turn_on_n[0][0],p->turn_off[0][0],p->turn_off[0][3],p->turn_off[0][8],p->turn_off_n[0][0],
        fpred_mouse_gain(p,0),fpred_mouse_gain(p,1),fpred_fit_gain(&p->rate[0]),fpred_fit_gain(&p->rate[1]),p->rate_acc[0],p->rate_acc[1],
        exp(p->theta[0]),exp(p->theta[1]),exp(p->theta[2]),exp(p->theta[3]),exp(p->theta[4]),exp(p->theta[5]),exp(p->theta[6]),
        p->used[0],p->used[1],p->used[2],p->used[3],p->used[4],p->used[5],p->used[6],p->sign[0],p->sign[1],fpred_response(),walls,(unsigned long long)fpred_walls_met,p->small,p->pitch_max,
        p->err_p.model,p->err_p.hold,p->err_a.model,p->err_a.hold,p->err_p.n,fpred_err_m_sum/k,fpred_err_m_max,fpred_err_rad_sum/k,fpred_err_rad_max,
        fpred_corr_m_sum/c,fpred_corr_m_max,fpred_corr_rad_sum/c,fpred_corr_rad_max,(unsigned long long)fpred_corr_n,
        fpred_lat_ms[0]/ld,fpred_lat_ticks[0]/ld,fpred_lat_ms[1]/ls,fpred_lat_ticks[1]/ls,(unsigned long long)fpred_lat_n[0],(unsigned long long)fpred_lat_n[1],
        (unsigned long long)fpred_lat_timeouts,p->live,fpred_raw_sign(0),fpred_raw_sign(1),(unsigned long long)fpred_live_frames,fpred_raw_ok,
        (double)fpred_sens[0],(double)fpred_sens[1],fpred_raw_yes[0],fpred_raw_against[0],fpred_raw_none[0],fpred_raw_yes[1],fpred_raw_against[1],fpred_raw_none[1]);
    return n>0 && (size_t)n<capacity?n:0;
}
