/* The own ship's flight by X4's own solver on a private copy, DEFAULT OFF (native_gate_own_solver; per client).
 *   'observe'  measured against the ship, nothing drawn from it
 *   'present'  the own-ship prediction (lockstep_own_predict.h) takes its path from it while the player flies by hand
 *   'both'     drawn and measured
 * Nothing of the simulation is written: one call of X4's is wrapped and passed on, the rest is this module's memory.
 *
 * Today's prediction (lockstep_own_predict.h) guesses X4's flight with fitted models. X4's flight of a hand-flown ship is one
 * call [F 9.00]: PlayerController's integration 0xd93440 calls 0x1197fe0(solver, acceleration, local velocity, pose, velocity)
 * at 0xd93554, with the solver inside the controller (+0x3b0, 0x18f60 bytes: JPM controllers, a 0.02 s fixed step and what is
 * left of the last one). The block owns no heap and points only into itself and the image (hot join's SOLVER and PCSV records
 * carry it whole). Run in an emulator the call wrote nothing but the block and its arguments, and a copy at another address
 * gave the same bits (6 Dec). So a copy of the block, its pointers moved along, flies on ahead of the simulation.
 *
 * The call's rel32 goes through a stub (jmp to osolv_hook) which runs X4's call once with its own arguments. For this
 * client's own ship (slot 1: X4's controller, slot k: C_k inside its scope) it keeps, per step t, what X4 put into the block
 * since the last call (a list of changed words: the wanted velocities, the limits, the clock) and the block after the call.
 * In slot 6, after the predictor's step, for the pose of this step h steps after T = tick - h:
 *   one    the step before's block with everything X4 put in, one call: must equal X4's block word for word
 *   real   T's block with everything X4 put in at T+1..tick: X4's solver is copied exactly when this is 0
 *   want   T's block with the wanted velocities that really occurred, the clock computed and the rest held as at T
 *   chan   the wanted velocities from the control channels that really occurred (a channel times its limit)
 *   pend   ... from the inputs pending at T (all known on this client then), through the predictor's command model. Computed
 *          when tick is there (the mouse exactly, opred_mouse), from the records as they were applied: the same in a game and in a replay of its journal.
 *   now    the predictor's models, made at T too (before smoothing)
 *   shown  what was drawn at T, with everything (the smoothing, the cap near large objects)
 * Each is the distance (m) and the angle (rad) to X4's pose. A pose or a velocity X4 found changed at its next call was
 * changed from outside (a contact, a zone border, a placement): foreign=, with how much.
 * The first run (6 Dec, two clients, 150 ms, 30 Hz: 7 steps ahead, 9,200 steps): 'one' exact every time, 'real' exact but for
 * contacts and placements. What X4 puts in per step is little: the clock, the wanted velocities (a channel times its limit,
 * which the block holds too), zeros in the acceleration argument, a few factors and, for a boost or travel, limits.
 * Drawn: the path T+1..T+h from this step's block and the pending inputs. What was drawn a step before, continued, is the path
 * from the step before's block with the commands expected then: the two differ only by what the pending inputs did not say (a
 * contact), and only that is smoothed. The predictor's own models draw when the solver did not fly the ship: the autopilot, no assist, a highway.
 * Every private call runs on the MoveWorker between X4's own; an exception in one turns the module off (stage=fault).
 * Without flight assist 0xd93440's other branch makes no such call and the flight is plain (os1/os2, 6 Dec, every step of them): the
 * velocity through space stays but for the thrust; the turn rate goes to a channel times its limit one step later, by at most the
 * block's turning acceleration. Drawn from that (osolv_free_path), the last step's thrust held.
 * Not covered: highways, the autopilot's Agent. */
#define OSOLV_SITE 0xd93554u
#define OSOLV_TARGET 0x1197fe0u
#define OSOLV_TARGET_SIZE 224u
#define OSOLV_TARGET_SHA "51bfe36495c5f64db4c3c10acd96d19dd5248d0d60f271e12aa3d4829a9e1f28"
#define OSOLV_UPDATE 0xd93440u
#define OSOLV_UPDATE_SIZE 4657u
#define OSOLV_UPDATE_SHA "b6342c28509fe6964c27cea83c31e82867b38b5e20634afafb93d0d38bb4e5af"
#define OSOLV_REQUEST 0xe5d380u             /* (sub-object, value, axis, epsilon): a wanted velocity */
#define OSOLV_REQUEST_SIZE 214u
#define OSOLV_REQUEST_SHA "ef39acf755eaecacd63bb4b33fe48ad93094952929135412787ef0efe0b3b4b4"
#define OSOLV_EPS_LINEAR 0x3d19b2cu         /* floats: the epsilons 0xd90ed0.. and 0xd91da0.. pass */
#define OSOLV_EPS_ANGULAR 0x3d19b30u
#define OSOLV_AT 0x3b0u                     /* the block in the PlayerController */
#define OSOLV_BYTES 0x18f60u
#define OSOLV_WORDS (OSOLV_BYTES/8u)
#define OSOLV_ALL (OSOLV_WORDS+4u)          /* and the acceleration argument's 32 bytes */
#define OSOLV_LINEAR 0x6a00u                /* the two velocity controllers (axes x y z; pitch yaw roll) */
#define OSOLV_ANGULAR 0x12cd0u
#define OSOLV_WANT 0x36d8u                  /* in one: 3 rounded and 3 plain wanted velocities, a flag, 3 gains */
#define OSOLV_WANT_PLAIN 0x36f0u
#define OSOLV_WANT_FLAG 0x3840u
#define OSOLV_WANT_GAIN 0x3858u
#define OSOLV_LIMITS 0x18e88u               /* the block's limits as X4 last set them (0xd94700): back left down.. x y z each way */
#define OSOLV_LIMITS_TURN 0x18ec4u          /* pitch yaw roll */
#define OSOLV_TURNS 0x18eb8u                /* floats, pitch yaw roll each: turning back, turning (OSOLV_LIMITS_TURN), and both accelerations */
#define OSOLV_AGENT 0x40u
#define OSOLV_AGENT_INDEX 0x2f4b6f4u        /* g_PathingStateBufferIndex2 */
#define OSOLV_RING 16u                      /* steps kept: the horizon is at most OSOLV_RING-2 */
#define OSOLV_DELTAS 768u
#define OSOLV_CHUNK 64u                     /* words compared at once */
typedef uint64_t (*osolv_fn)(void *block,void *acceleration,void *local,void *pose,void *velocity);
typedef void (*osolv_request_fn)(void *sub,double value,int axis,double epsilon);
/* One state: the block (its pointers into itself moved to osolv_work's block) and the call's arguments. 102,400 bytes. */
typedef struct {__declspec(align(16)) uint64_t words[OSOLV_WORDS];float acceleration[8],local[8],pose[16],velocity[8];} osolv_state;
_Static_assert(sizeof(osolv_state)==102400u && offsetof(osolv_state,acceleration)==OSOLV_BYTES,"the solver's state");
/* What X4 put in between its call of step tick-1 and that of step tick. */
typedef struct {
    uint64_t tick;unsigned valid,count,overflow,foreign;   /* foreign: 1 the pose, 2 the velocity */
    double foreign_p,foreign_v,foreign_w;                  /* m, m/s, rad/s */
    float pose[16],velocity[8];
    uint16_t index[OSOLV_DELTAS];uint64_t value[OSOLV_DELTAS];
} osolv_delta;
typedef struct {uint64_t tick;unsigned valid;unsigned char *block;} osolv_note;
typedef struct {uint64_t n,exact;double sum_p,sum_a,max_p,max_a;} osolv_stat;
enum {OSOLV_OTHER,OSOLV_CLOCK,OSOLV_WANTED};
enum {OSOLV_REAL,OSOLV_WANT_REAL,OSOLV_CHAN,OSOLV_PEND,OSOLV_NOW,OSOLV_SHOWN,OSOLV_KINDS};
static const char *const osolv_kind_names[OSOLV_KINDS]={"real","want","chan","pend","now","shown"};
static int osolv_armed,osolv_installed,osolv_failed,osolv_draws,osolv_checks,osolv_off;   /* draws: 'present'; checks: 'observe'; off: the player drew without it (/flight) */
static unsigned char *osolv_page;
static const char *osolv_stage="off";
static osolv_state *osolv_posts,*osolv_pre,*osolv_work;       /* posts: OSOLV_RING states after X4's call, by tick */
static osolv_delta *osolv_deltas;
static osolv_note osolv_notes[OSOLV_RING];
static struct {uint64_t tick;opred_held held;} osolv_held[OSOLV_RING];   /* the controls held at a step (the predictor's) */
static osolv_stat osolv_stats[OSOLV_KINDS];
static uint64_t osolv_calls,osolv_own,osolv_again,osolv_one,osolv_one_exact,osolv_one_words,osolv_one_skipped,osolv_foreigns,osolv_overflows,osolv_bad;
static uint64_t osolv_frames;
static double osolv_us[4],osolv_us_sum[4],osolv_us_max[4];   /* the hook's share; real and want; chan and pend; all of slot 6 */
static uint64_t osolv_us_n;
static double osolv_draw_us,osolv_draw_sum,osolv_draw_max;   /* both paths of a drawn step */
static uint64_t osolv_drawn,osolv_continued,osolv_laid,osolv_apart,osolv_pushes;   /* paths given to the predictor; a step before's; laid from another
                                                                                   * object's space; refused: the ship elsewhere, pushed */
static unsigned char *osolv_parent;
static struct {uint64_t tick;double w[3];} osolv_free[OSOLV_RING];   /* the steps drawn without assist, the ship's velocity through space at each */
static uint64_t osolv_frees;
static osolv_fn osolv_test_fn;            /* tests: in place of 0x1197fe0 */
static osolv_request_fn osolv_test_request;
static double osolv_now_us(void) {LARGE_INTEGER t,f;QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);return 1e6*(double)t.QuadPart/(double)f.QuadPart;}
static unsigned osolv_class(unsigned index) {
    if(index==1u || index==2u || index==3u || index==8u) return OSOLV_CLOCK;   /* +0x08 left over, +0x10 dt, +0x18 substeps, +0x40 time */
    for(unsigned s=0;s<2;s++) {
        const unsigned at=((s?OSOLV_ANGULAR:OSOLV_LINEAR)+OSOLV_WANT)/8u,flag=((s?OSOLV_ANGULAR:OSOLV_LINEAR)+OSOLV_WANT_FLAG)/8u;
        if((index>=at && index<at+6u) || index==flag) return OSOLV_WANTED;
    }
    return OSOLV_OTHER;
}
/* Copy count words, every one that points into [from, from + the block) moved by delta. */
static void osolv_copy(uint64_t *to,const uint64_t *source,unsigned count,uint64_t from,uint64_t delta) {
    for(unsigned i=0;i<count;i++) {const uint64_t q=source[i];to[i]=q+((q-from<OSOLV_BYTES)?delta:0);}
}
static void osolv_take(osolv_state *to,const void *block,const void *acceleration,const void *local,const void *pose,const void *velocity) {
    osolv_copy(to->words,(const uint64_t*)block,OSOLV_WORDS,(uint64_t)(uintptr_t)block,(uint64_t)(uintptr_t)osolv_work->words-(uint64_t)(uintptr_t)block);
    memcpy(to->acceleration,acceleration,32);memcpy(to->local,local,32);memcpy(to->pose,pose,64);memcpy(to->velocity,velocity,32);
}
static uint64_t *osolv_word(osolv_state *s,unsigned index) {return s->words+index;}   /* the acceleration follows the block */
static double osolv_lanes(const float *a,const float *b) {
    double n=0;for(unsigned i=0;i<3;i++) {const double d=(double)a[i]-(double)b[i];n+=d*d;}
    return sqrt(n);
}
/* pre against the state after the step before: the words X4 put in, and what it did to the pose and the velocity. */
static void osolv_diff(osolv_delta *d,const osolv_state *before,const osolv_state *pre) {
    d->count=d->overflow=d->foreign=0;d->foreign_p=d->foreign_v=d->foreign_w=0;
    for(unsigned at=0;at<OSOLV_ALL;at+=OSOLV_CHUNK) {
        const unsigned n=OSOLV_ALL-at<OSOLV_CHUNK?OSOLV_ALL-at:OSOLV_CHUNK;
        if(!memcmp(before->words+at,pre->words+at,n*8u)) continue;
        for(unsigned i=at;i<at+n;i++) {
            if(before->words[i]==pre->words[i]) continue;
            if(d->count>=OSOLV_DELTAS) {++d->overflow;continue;}
            d->index[d->count]=(uint16_t)i;d->value[d->count++]=pre->words[i];
        }
    }
    memcpy(d->pose,pre->pose,sizeof(d->pose));memcpy(d->velocity,pre->velocity,sizeof(d->velocity));
    if(memcmp(before->pose,pre->pose,sizeof(d->pose))) {d->foreign|=1u;d->foreign_p=osolv_lanes(before->pose,pre->pose);}
    if(memcmp(before->velocity,pre->velocity,sizeof(d->velocity))) {
        d->foreign|=2u;d->foreign_v=osolv_lanes(before->velocity,pre->velocity);d->foreign_w=osolv_lanes(before->velocity+4,pre->velocity+4);
    }
}
static void osolv_apply(osolv_state *s,const osolv_delta *d,unsigned classes) {   /* a bit per class */
    for(unsigned i=0;i<d->count;i++) if(classes>>osolv_class(d->index[i])&1u) *osolv_word(s,d->index[i])=d->value[i];
}
/* X4's clock of the block (0xd94700): the time left over and this step's, in whole substeps. 0: not one X4 leaves. */
static int osolv_clock(osolv_state *s) {
    double step,left,dt,time;memcpy(&step,s->words,8);memcpy(&left,s->words+1,8);memcpy(&dt,s->words+2,8);memcpy(&time,s->words+8,8);
    if(!(step>1e-4 && step<1.0) || !(dt>1e-4 && dt<1.0) || !(left>=-1.0 && left<=1.0) || !isfinite(time)) return 0;
    const double x=dt+left,n=floor(x/step);const int32_t substeps=(int32_t)n;
    left=x-n*step;time+=dt;
    memcpy(s->words+1,&left,8);memcpy((unsigned char*)s->words+0x18,&substeps,4);memcpy(s->words+8,&time,8);
    return 1;
}
/* One private step of osolv_work. 0 after an exception or a block X4 would not leave (its loop runs on the clock). */
static int osolv_step(void) {
    osolv_state *w=osolv_work;double step,time,done;
    memcpy(&step,w->words,8);memcpy(&time,w->words+8,8);memcpy(&done,(unsigned char*)w->words+0x218,8);
    if(osolv_failed || !(step>1e-4) || !isfinite(time) || !isfinite(done) || time-done>2.0) {++osolv_bad;return 0;}
    __try {(osolv_test_fn?osolv_test_fn:(osolv_fn)(void*)(X4P(OSOLV_TARGET)))(w->words,w->acceleration,w->local,w->pose,w->velocity);}
    __except(EXCEPTION_EXECUTE_HANDLER) {osolv_failed=1;osolv_stage="fault";return 0;}
    return 1;
}
static int osolv_wish(unsigned axis,double value) {   /* 0..2 linear x y z, 3..5 pitch yaw roll */
    float epsilon=0;if(!osolv_test_request && !read_local(X4P(axis<3?OSOLV_EPS_LINEAR:OSOLV_EPS_ANGULAR),&epsilon,4)) return 0;
    if(!isfinite(value) || !isfinite(epsilon) || osolv_failed) return 0;
    unsigned char *sub=(unsigned char*)osolv_work->words+(axis<3?OSOLV_LINEAR:OSOLV_ANGULAR);
    __try {(osolv_test_request?osolv_test_request:(osolv_request_fn)(void*)(X4P(OSOLV_REQUEST)))(sub,value,(int)(axis%3u),(double)epsilon);}
    __except(EXCEPTION_EXECUTE_HANDLER) {osolv_failed=1;osolv_stage="fault";return 0;}
    return 1;
}
/* The wanted velocity of an axis as X4 last asked for it (the plain one over its gain). */
static double osolv_wanted(const osolv_state *s,unsigned axis) {
    const unsigned char *sub=(const unsigned char*)s->words+(axis<3?OSOLV_LINEAR:OSOLV_ANGULAR);double v,g;
    memcpy(&v,sub+OSOLV_WANT_PLAIN+8u*(axis%3u),8);memcpy(&g,sub+OSOLV_WANT_GAIN+8u*(axis%3u),8);
    return fabs(g)>1e-9?v/g:v;
}
static int osolv_bits_equal(const float *a,const float *b) {return !memcmp(a,b,16*sizeof(float));}

/* ---- the wrapped call (MoveWorker, slot 3) ---- */
static unsigned char *osolv_controller(void) {
    const unsigned k=stats.slot;
    return k==1?pnat_controller:k>=2 && k<=PILOT_SLOTS && pslots[k].seated?pslots[k].controller:NULL;
}
static const osolv_state *osolv_post(uint64_t tick) {
    const osolv_note *n=&osolv_notes[tick%OSOLV_RING];
    return tick && n->tick==tick && n->valid?&osolv_posts[tick%OSOLV_RING]:NULL;
}
static const osolv_delta *osolv_between(uint64_t tick) {
    const osolv_delta *d=&osolv_deltas[tick%OSOLV_RING];
    return tick && d->tick==tick && d->valid && !d->overflow?d:NULL;
}
static void osolv_before(uint64_t tick,unsigned char *block,const void *acceleration,const void *local,const void *pose,const void *velocity) {
    osolv_delta *d=&osolv_deltas[tick%OSOLV_RING];
    d->tick=tick;d->valid=0;d->count=0;
    const osolv_note *last=&osolv_notes[(tick-1)%OSOLV_RING];const osolv_state *before=osolv_post(tick-1);
    if(!before || last->block!=block) return;
    osolv_take(osolv_pre,block,acceleration,local,pose,velocity);
    osolv_diff(d,before,osolv_pre);d->valid=1;
    if(d->overflow) ++osolv_overflows;
    if(d->foreign) ++osolv_foreigns;
}
static void osolv_after(uint64_t tick,unsigned char *block,const void *acceleration,const void *local,const void *pose,const void *velocity) {
    osolv_note *n=&osolv_notes[tick%OSOLV_RING];osolv_state *post=&osolv_posts[tick%OSOLV_RING];
    n->tick=tick;n->valid=0;n->block=block;
    osolv_take(post,block,acceleration,local,pose,velocity);
    n->valid=1;
    if(!osolv_checks) return;
    const osolv_state *before=osolv_post(tick-1);const osolv_delta *d=osolv_between(tick);
    if(!before || !d) {++osolv_one_skipped;return;}
    /* one: from the step before with all X4 put in, its pose and velocity too */
    memcpy(osolv_work,before,sizeof(*osolv_work));osolv_apply(osolv_work,d,7u);
    memcpy(osolv_work->pose,d->pose,sizeof(d->pose));memcpy(osolv_work->velocity,d->velocity,sizeof(d->velocity));
    if(!osolv_step()) return;
    unsigned words=0;
    if(memcmp(osolv_work->words,post->words,OSOLV_BYTES))
        for(unsigned i=0;i<OSOLV_WORDS;i++) words+=osolv_work->words[i]!=post->words[i];
    ++osolv_one;osolv_one_words+=words;
    if(!words && osolv_bits_equal(osolv_work->pose,post->pose) && !memcmp(osolv_work->velocity,post->velocity,sizeof(post->velocity))) ++osolv_one_exact;
}
static uint64_t osolv_hook(void *block,void *acceleration,void *local,void *pose,void *velocity) {
    const osolv_fn original=osolv_test_fn?osolv_test_fn:(osolv_fn)(void*)(X4P(OSOLV_TARGET));
    unsigned char *c;const uint64_t tick=stats.issued;int own=0;
    ++osolv_calls;
    if(osolv_armed && !osolv_failed && stats.active && tick && GetCurrentThreadId()==ui_thread && !join_catching_up() &&
       (c=osolv_controller())!=NULL && (unsigned char*)block==c+OSOLV_AT) {
        if(osolv_notes[tick%OSOLV_RING].tick==tick) {++osolv_again;osolv_notes[tick%OSOLV_RING].valid=0;}   /* twice in a step: not a step */
        else own=1;
    }
    double us=0;
    if(own) {const double t=osolv_now_us();osolv_before(tick,block,acceleration,local,pose,velocity);us=osolv_now_us()-t;}
    const uint64_t result=original(block,acceleration,local,pose,velocity);
    if(own) {const double t=osolv_now_us();osolv_after(tick,block,acceleration,local,pose,velocity);osolv_us[0]=us+osolv_now_us()-t;++osolv_own;}
    return result;
}

/* ---- slot 6 ---- */
static int osolv_chain(uint64_t from,uint64_t to) {   /* the state at from and all that was put in up to to */
    const osolv_note *a=&osolv_notes[from%OSOLV_RING],*b=&osolv_notes[to%OSOLV_RING];
    if(!osolv_post(from) || !osolv_post(to) || a->block!=b->block) return 0;
    for(uint64_t t=from+1;t<=to;t++) if(!osolv_between(t)) return 0;
    return 1;
}
static int osolv_replay(uint64_t from,uint64_t to,int kind) {
    memcpy(osolv_work,osolv_post(from),sizeof(*osolv_work));
    const osolv_delta *held=osolv_between(from);
    for(uint64_t t=from+1;t<=to;t++) {
        const osolv_delta *d=osolv_between(t);
        if(kind==OSOLV_REAL) osolv_apply(osolv_work,d,7u);
        else {
            if(held) osolv_apply(osolv_work,held,1u<<OSOLV_OTHER);
            if(!osolv_clock(osolv_work)) {++osolv_bad;return 0;}
            osolv_apply(osolv_work,d,1u<<OSOLV_WANTED);
            memset(osolv_work->acceleration,0,sizeof(osolv_work->acceleration));   /* as X4 does before every call */
        }
        if(!osolv_step()) return 0;
    }
    return 1;
}
/* The channel of an axis: linear x y z from x, y and the throttle; pitch yaw roll. */
static const unsigned osolv_channel[6]={5u,4u,3u,1u,0u,2u};
static double osolv_limit(const osolv_state *s,unsigned axis,int back) {
    float l;memcpy(&l,(const unsigned char*)s->words+(axis<3?OSOLV_LIMITS+(back?0u:12u)+4u*axis:OSOLV_LIMITS_TURN+4u*(axis-3u)),4);
    return isfinite(l)?fabs((double)l):0.0;
}
/* X4's control scheme with assist: a channel times the limit of its direction. */
static double osolv_scheme(const osolv_state *s,unsigned axis,const double u[OPRED_CHANNELS]) {
    const double c=u[osolv_channel[axis]];return c*osolv_limit(s,axis,c<0);
}
/* X4's autoroll (0xd94700 and 0xd9bdd0): 0 off in the options; else 2, rolling upright, while nobody rolls, the ship is banked and
 * its nose is less than 67.5 degrees up or down; else 1. Decided before every call, from the pose the last one left. */
#define OSOLV_AUTOROLL 0x58u
static void osolv_autoroll(osolv_state *s,double roll) {
    int32_t mode;memcpy(&mode,(unsigned char*)s->words+OSOLV_AUTOROLL,4);
    if(mode!=1 && mode!=2) return;
    mode=fabs(roll)<1e-4 && fabs(atan2(-(double)s->pose[5],(double)s->pose[9]))>1e-4 && fabs((double)s->pose[13])<0.9238795 ? 2 : 1;
    memcpy((unsigned char*)s->words+OSOLV_AUTOROLL,&mode,4);
}
/* The path tick+1..tick+steps from the block after X4's call of step tick: the wanted velocities by the scheme from u[k] (what X4
 * wanted beside it at tick stays: a boost's full speed, the collision assist), everything else as at tick. Each step as long as
 * it will be (the dynamic step rate, gate_tick_dt_at). */
static int osolv_predict(uint64_t tick,unsigned steps,const double u_now[OPRED_CHANNELS],const double (*u)[OPRED_CHANNELS],predict_pose *path) {
    const osolv_state *base=osolv_post(tick);
    if(!base) return 0;
    double beside[6];
    for(unsigned i=0;i<6;i++) beside[i]=osolv_wanted(base,i)-osolv_scheme(base,i,u_now);
    memcpy(osolv_work,base,sizeof(*osolv_work));
    const osolv_delta *held=osolv_between(tick);
    double dt_here;memcpy(&dt_here,base->words+2,8);const double dt_then=gate_tick_dt_at(tick);
    for(unsigned k=0;k<steps;k++) {
        const double dt_next=gate_tick_dt_at(tick+1u+k);
        if(held) osolv_apply(osolv_work,held,1u<<OSOLV_OTHER);
        {const double d=dt_next==dt_then?dt_here:dt_here*(dt_next/dt_then);memcpy(osolv_work->words+2,&d,8);}
        memset(osolv_work->acceleration,0,sizeof(osolv_work->acceleration));
        osolv_autoroll(osolv_work,u[k][2]);
        if(!osolv_clock(osolv_work)) {++osolv_bad;return 0;}
        for(unsigned i=0;i<6;i++) if(!osolv_wish(i,osolv_scheme(base,i,u[k])+beside[i])) return 0;
        if(!osolv_step() || !predict_pose_from_bank(osolv_work->pose,&path[k])) return 0;
    }
    return 1;
}
/* The predictor asks (opred_solver_path) for this step's path, or for the step before's, continued.
 * Near a station or a capital ship X4 flies the ship in that object's space: the solver's pose is then another than the drawn
 * one, the turns and the moves the same but for the object's own motion. The path is laid from the drawn pose by its body
 * rates, with what the drawn ship moved otherwise in its last step added to each. Not answered: the ship was placed
 * elsewhere, or something else pushes it for the third step running (then the solver does not know where it goes). */
#define OSOLV_SAME_P 0.02
#define OSOLV_SAME_A 2e-4
#define OSOLV_MOVED 5.0
#define OSOLV_DRIFT 500.0         /* m/s */
#define OSOLV_DRIFT_TURN 0.2      /* rad/s */
static int osolv_pushed(uint64_t tick) {
    for(uint64_t t=tick-2u;t<=tick;t++) {
        const osolv_delta *d=osolv_between(t);
        if(!d || !(d->foreign_v>0.05 || d->foreign_w>0.005)) return 0;
    }
    return 1;
}
/* Flight without assist, by hand, outside a highway. */
static unsigned osolv_drive(const unsigned char *controller);
static int osolv_unassisted(const unsigned char *c) {
    const unsigned k=stats.slot;
    if(!c || (osolv_drive(c)&~7u)) return 0;
    return !(k==1?pnat_assist_of((void*)c):pslots[k].assist[0]);
}
#define OSOLV_THRUST_MIN 0.3      /* m/s in a step: less is the rounding of the poses */
#define OSOLV_THRUST_MAX 20.0     /* more is a contact */
static int osolv_free_path(const unsigned char *c,uint64_t tick,unsigned steps,const double u_now[OPRED_CHANNELS],const double (*u)[OPRED_CHANNELS],
                           const predict_pose *at,const double rates[OPRED_AXES],int again,predict_pose *path) {
    float turns[12];double back[3],from[9],W[3]={0},b[3]={0},w[3];
    if(!c || !rates || !read_local(c+OSOLV_AT+OSOLV_TURNS,turns,sizeof(turns))) return 0;
    for(unsigned i=0;i<12;i++) if(!isfinite(turns[i]) || !(fabsf(turns[i])>1e-3f) || fabsf(turns[i])>100.0f) return 0;
    for(unsigned i=0;i<3;i++) back[i]=-rates[3+i]*gate_tick_dt_at(tick);
    predict_exp(back,from);double r[9];predict_mul(from,at->r,r);   /* the step before's turn: predict_advance undone */
    for(unsigned i=0;i<3;i++) {for(unsigned a=0;a<3;a++) W[i]+=rates[a]*r[3*a+i];w[i]=rates[3+i];}
    const uint64_t last=tick-1u;
    if(osolv_free[last%OSOLV_RING].tick==last) {
        double d[3];for(unsigned i=0;i<3;i++) d[i]=W[i]-osolv_free[last%OSOLV_RING].w[i];
        const double n=sqrt(predict_dot3(d,d));
        if(n>OSOLV_THRUST_MIN && n<OSOLV_THRUST_MAX) for(unsigned a=0;a<3;a++) b[a]=predict_dot3(d,at->r+3*a);
    }
    if(!again) {osolv_free[tick%OSOLV_RING].tick=tick;memcpy(osolv_free[tick%OSOLV_RING].w,W,sizeof(W));}
    predict_pose to=*at;
    for(unsigned k=0;k<steps;k++) {
        const double *cmd=k?u[k-1]:u_now,dt=gate_tick_dt_at(tick+1u+k);double v[OPRED_AXES];
        for(unsigned a=0;a<3;a++) {
            const double ch=cmd[osolv_channel[3+a]],want=ch*fabs((double)turns[(ch<0?0u:3u)+a]);
            double d=want-w[a];const double top=fabs((double)turns[(d<0?6u:9u)+a])*dt;
            if(d>top) d=top;
            if(d<-top) d=-top;
            w[a]+=d;v[3+a]=w[a];
        }
        for(unsigned i=0;i<3;i++) for(unsigned a=0;a<3;a++) W[i]+=b[a]*to.r[3*a+i];
        for(unsigned a=0;a<3;a++) v[a]=predict_dot3(W,to.r+3*a);
        predict_advance(&to,v,dt);path[k]=to;
    }
    if(!again) ++osolv_frees;
    return 1;
}
static int osolv_path(uint64_t tick,unsigned steps,const double u_now[OPRED_CHANNELS],const double (*u)[OPRED_CHANNELS],const predict_pose *at,
                      const double rates[OPRED_AXES],int again,predict_pose *path) {
    const double started=osolv_now_us();predict_pose here,last;double drift[OPRED_AXES]={0};
    if(!osolv_armed || !osolv_draws || osolv_off || osolv_failed || !steps || steps>OPRED_HORIZON_MAX+1u || tick<4 || tick!=(again?stats.issued-1u:stats.issued)) return 0;
    if(again?osolv_free[tick%OSOLV_RING].tick==tick:!osolv_post(tick) && osolv_unassisted(osolv_controller()))
        return osolv_free_path(osolv_controller(),tick,steps,u_now,u,at,rates,again,path);
    const int left=again && osolv_free[stats.issued%OSOLV_RING].tick==stats.issued;   /* the assist went off in this step */
    const osolv_state *post=osolv_post(tick),*before=osolv_post(tick-1u);
    if(!post || (!left && !osolv_post(stats.issued)) || !predict_pose_from_bank(post->pose,&here)) return 0;
    if(osolv_pushed(stats.issued)) {++osolv_pushes;return 0;}
    if(again && !left) {const osolv_delta *d=osolv_between(tick+1u);if(!d || !(d->foreign_p<=OSOLV_MOVED)) return 0;}
    const int same=predict_distance(&here,at)<=OSOLV_SAME_P && predict_angle(here.r,at->r)<=OSOLV_SAME_A;
    if(!same) {
        const osolv_delta *d=osolv_between(tick);
        if(!before || !d || !(d->foreign_p<=OSOLV_MOVED) || !rates || !predict_pose_from_bank(before->pose,&last)) {++osolv_apart;return 0;}
        predict_rates(&last,&here,PREDICT_DT,drift);
        for(unsigned i=0;i<OPRED_AXES;i++) drift[i]=rates[i]-drift[i];
        if(!(sqrt(predict_dot3(drift,drift))<=OSOLV_DRIFT) || !(sqrt(predict_dot3(drift+3,drift+3))<=OSOLV_DRIFT_TURN)) {++osolv_apart;return 0;}
    }
    if(!osolv_predict(tick,steps,u_now,u,path)) return 0;
    if(!same) {
        predict_pose from=here,to=*at;
        for(unsigned k=0;k<steps;k++) {
            double v[OPRED_AXES];predict_rates(&from,&path[k],PREDICT_DT,v);from=path[k];
            for(unsigned i=0;i<OPRED_AXES;i++) v[i]+=drift[i];
            predict_advance(&to,v,PREDICT_DT);path[k]=to;
        }
        ++osolv_laid;
    }
    ++*(again?&osolv_continued:&osolv_drawn);
    const double us=osolv_now_us()-started;osolv_draw_us=again?osolv_draw_us+us:us;
    if(again) {osolv_draw_sum+=osolv_draw_us;if(osolv_draw_us>osolv_draw_max) osolv_draw_max=osolv_draw_us;}
    return 1;
}
static void osolv_score(unsigned kind,double p,double a,int exact) {
    osolv_stat *s=&osolv_stats[kind];
    if(!isfinite(p) || !isfinite(a)) return;
    ++s->n;s->exact+=exact!=0;s->sum_p+=p;s->sum_a+=a;if(p>s->max_p) s->max_p=p;if(a>s->max_a) s->max_a=a;
}
static int osolv_pair(char *out,size_t capacity,const char *name,int have,double p,double a) {
    return have?snprintf(out,capacity," %s=%.4g/%.4g",name,p,a):snprintf(out,capacity," %s=-",name);
}
/* Boost, travel, travel starting, highway of the own ship's Agent: bits 1 2 4 8; 16 unread. */
static unsigned osolv_drive(const unsigned char *controller) {
    unsigned char *agent=NULL,b[4];uint32_t index=2;
    if(!controller || !read_local(controller+OSOLV_AGENT,&agent,8) || !agent || !read_local(X4P(OSOLV_AGENT_INDEX),&index,4) || index>1 ||
       !read_local(agent+index*0x1a0u+0x190u,b,4)) return 16u;
    return (b[1]?1u:0u)|(b[2]?2u:0u)|(b[3]?4u:0u)|(b[0]?8u:0u);
}
/* This step's row, after opred_frame(tick). 0: not armed. */
static int osolv_frame(uint64_t tick,char *out,size_t capacity) {
    if(!osolv_armed || !osolv_checks || !stats.slot || stats.slot>PILOT_SLOTS || !tick || tick!=opred_last_tick) return 0;
    opred_slot *p=&opred_slots[stats.slot-1];const unsigned h=opred_horizon;
    const double started=osolv_now_us();
    ++osolv_frames;
    const osolv_state *post=osolv_post(tick);const osolv_delta *d=osolv_between(tick);
    predict_pose now,pose;double err[OSOLV_KINDS][2]={{0}};int have[OSOLV_KINDS]={0},exact=0;
    const int usable=post && h && h<=OSOLV_RING-2u && !osolv_failed && predict_pose_from_bank(post->pose,&now);
    double part=osolv_now_us();
    if(usable && tick>h && osolv_chain(tick-h,tick)) {
        for(int kind=OSOLV_REAL;kind<=OSOLV_WANT_REAL;kind++)
            if(osolv_replay(tick-h,tick,kind) && predict_pose_from_bank(osolv_work->pose,&pose)) {
                have[kind]=1;err[kind][0]=predict_distance(&pose,&now);err[kind][1]=predict_angle(pose.r,now.r);
                const int same=osolv_bits_equal(osolv_work->pose,post->pose);
                if(kind==OSOLV_REAL) exact=same;
                osolv_score((unsigned)kind,err[kind][0],err[kind][1],same);
            }
    }
    osolv_us[1]=osolv_now_us()-part;
    part=osolv_now_us();
    osolv_held[tick%OSOLV_RING].tick=tick;osolv_held[tick%OSOLV_RING].held=p->held;
    const uint64_t from=tick-h;const opred_entry *base=&p->ring[from%OPRED_RING];
    if(have[OSOLV_REAL] && base->tick==from && base->u_valid && h<=OPRED_HORIZON_MAX) {
        double u[2][OPRED_HORIZON_MAX][OPRED_CHANNELS];predict_pose path[OSOLV_RING];int ready[2]={1,osolv_held[from%OSOLV_RING].tick==from};
        unsigned differ=p->sums_differ;const int sums=opred_sums(&osolv_held[from%OSOLV_RING].held,base->u,&differ);
        opred_held held=osolv_held[from%OSOLV_RING].held;double prev[OPRED_CHANNELS],phi[OPRED_FEATURES];memcpy(prev,base->u,sizeof(prev));
        for(unsigned k=0;k<h;k++) {
            const opred_entry *e=&p->ring[(from+1u+k)%OPRED_RING];pstk_record r;
            if(e->tick==from+1u+k && e->u_valid) memcpy(u[0][k],e->u,sizeof(u[0][k]));else ready[0]=0;
            if(opred_record_applied(stats.slot,from+1u+k,&r)) opred_fold(&held,&r,NULL,NULL);
            opred_features(&held,phi);opred_command_step(&p->cmd,prev,phi,u[1][k]);memcpy(prev,u[1][k],sizeof(prev));
            opred_mouse(&osolv_held[from%OSOLV_RING].held,base->u,&held,sums,u[1][k]);
        }
        for(unsigned i=0;i<2;i++) if(ready[i] && osolv_predict(from,h,base->u,(const double (*)[OPRED_CHANNELS])u[i],path)) {
            const unsigned kind=i?OSOLV_PEND:OSOLV_CHAN;
            have[kind]=1;err[kind][0]=predict_distance(&path[h-1],&now);err[kind][1]=predict_angle(path[h-1].r,now.r);osolv_score(kind,err[kind][0],err[kind][1],0);
        }
    }
    if(usable || (stats.slot && osolv_free[tick%OSOLV_RING].tick==tick)) {
        if(p->checked_now) {have[OSOLV_NOW]=1;err[OSOLV_NOW][0]=p->old_pos;err[OSOLV_NOW][1]=p->old_ang;osolv_score(OSOLV_NOW,p->old_pos,p->old_ang,0);}
        if(p->checked_now && p->last_shown_pos>=0) {have[OSOLV_SHOWN]=1;err[OSOLV_SHOWN][0]=p->last_shown_pos;err[OSOLV_SHOWN][1]=p->last_shown_ang;osolv_score(OSOLV_SHOWN,p->last_shown_pos,p->last_shown_ang,0);}
    }
    const double ended=osolv_now_us();osolv_us[2]=ended-part;osolv_us[3]=ended-started;
    if(usable) {++osolv_us_n;for(unsigned i=0;i<4;i++) {osolv_us_sum[i]+=osolv_us[i];if(osolv_us[i]>osolv_us_max[i]) osolv_us_max[i]=osolv_us[i];}}
    const unsigned char *controller=osolv_controller();
    const int moved=osolv_parent && p->parent && osolv_parent!=p->parent;osolv_parent=p->parent;
    int n=snprintf(out,capacity,"tick=%llu h=%u call=%d zone=%d flight=%u ap=%u drive=%u",(unsigned long long)tick,h,post!=NULL,moved,
        p->raw_valid?p->raw_flight:2u,p->raw_valid?p->raw_autopilot:2u,osolv_drive(controller));
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," drew=%d corr=%.3g/%.3g",p->solver_tick!=tick?0:osolv_free[tick%OSOLV_RING].tick==tick?2:1,sqrt(predict_dot3(p->correction.p,p->correction.p)),
        sqrt(predict_dot3(p->correction.r,p->correction.r)));
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," put=%u foreign=%u/%.3g/%.3g/%.3g exact=%d",d?d->count:0u,d?d->foreign:0u,
        d?d->foreign_p:0.0,d?d->foreign_v:0.0,d?d->foreign_w:0.0,have[OSOLV_REAL]?exact:-1);
    for(unsigned k=0;k<OSOLV_KINDS;k++) if(n>0 && (size_t)n<capacity) n+=osolv_pair(out+n,capacity-(size_t)n,osolv_kind_names[k],have[k],err[k][0],err[k][1]);
    if(post) {
        for(unsigned i=0;i<6;i++) if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n,"%s%.5g",i?",":" wish=",osolv_wanted(post,i));
        for(unsigned i=0;i<9;i++) if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n,"%s%.5g",i?",":" limits=",osolv_limit(post,i<3?i:i-3u,i<3));
    }
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," us=%.0f/%.0f/%.0f/%.0f",osolv_us[0],osolv_us[1],osolv_us[2],osolv_us[3]);
    return n>0 && (size_t)n<capacity?n:0;
}
/* Everything X4 put in before its call of step tick (offline replays): index:word,... */
static int osolv_delta_text(uint64_t tick,char *out,size_t capacity) {
    const osolv_delta *d=osolv_armed?osolv_between(tick):NULL;
    if(!d) return 0;
    int n=snprintf(out,capacity,"tick=%llu n=%u foreign=%u put=",(unsigned long long)tick,d->count,d->foreign);
    for(unsigned i=0;i<d->count && n>0 && (size_t)n<capacity;i++) n+=snprintf(out+n,capacity-(size_t)n,"%s%x:%llx",i?",":"",d->index[i],(unsigned long long)d->value[i]);
    return n>0 && (size_t)n<capacity?n:0;
}
/* Part 0..49 (2048 bytes each) of the state after X4's call of this step. */
#define OSOLV_PART 2048u   /* X4's log cuts a line at 8 KB */
static int osolv_dump_text(unsigned part,char *out,size_t capacity) {
    const uint64_t tick=stats.issued;const osolv_state *s=osolv_armed && part<sizeof(osolv_state)/OSOLV_PART?osolv_post(tick):NULL;
    if(!s || capacity<OSOLV_PART*2u+128u) return 0;
    int n=snprintf(out,capacity,"tick=%llu part=%u at=%llx image=%llx bytes=",(unsigned long long)tick,part,(unsigned long long)(uintptr_t)osolv_work->words,
        (unsigned long long)(uintptr_t)image);
    static const char digits[]="0123456789abcdef";const unsigned char *b=(const unsigned char*)s+part*OSOLV_PART;
    for(unsigned i=0;i<OSOLV_PART;i++) {out[n++]=digits[b[i]>>4];out[n++]=digits[b[i]&15];}
    out[n]=0;return n;
}
static int osolv_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"armed=%d draws=%d checks=%d off=%d switches=%llu installed=%d stage=%s drawn=%llu continued=%llu laid=%llu free=%llu apart=%llu pushed=%llu draw_us=%.0f/%.0f calls=%llu own=%llu again=%llu frames=%llu one=%llu/%llu/%llu skipped=%llu foreign=%llu overflow=%llu bad=%llu us=",
        osolv_armed,osolv_draws,osolv_checks,osolv_off,(unsigned long long)opred_solver_switches,osolv_installed,osolv_stage,(unsigned long long)osolv_drawn,(unsigned long long)osolv_continued,(unsigned long long)osolv_laid,(unsigned long long)osolv_frees,(unsigned long long)osolv_apart,(unsigned long long)osolv_pushes,
        osolv_continued?osolv_draw_sum/(double)osolv_continued:0.0,osolv_draw_max,(unsigned long long)osolv_calls,(unsigned long long)osolv_own,(unsigned long long)osolv_again,(unsigned long long)osolv_frames,
        (unsigned long long)osolv_one,(unsigned long long)osolv_one_exact,(unsigned long long)osolv_one_words,(unsigned long long)osolv_one_skipped,
        (unsigned long long)osolv_foreigns,(unsigned long long)osolv_overflows,(unsigned long long)osolv_bad);
    for(unsigned i=0;i<4;i++) if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n,"%s%.0f/%.0f",i?",":"",osolv_us_n?osolv_us_sum[i]/(double)osolv_us_n:0.0,osolv_us_max[i]);
    for(unsigned k=0;k<OSOLV_KINDS;k++) if(n>0 && (size_t)n<capacity) {
        const osolv_stat *s=&osolv_stats[k];const double m=s->n?(double)s->n:1.0;
        n+=snprintf(out+n,capacity-(size_t)n," %s=%llu/%llu/%.4g/%.4g/%.4g/%.4g",osolv_kind_names[k],(unsigned long long)s->n,(unsigned long long)s->exact,s->sum_p/m,s->max_p,s->sum_a/m,s->max_a);
    }
    return n>0 && (size_t)n<capacity?n:0;
}

/* ---- the call site ---- */
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
static int32_t osolv_rel(const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(X4P(OSOLV_SITE)+5));}
/* 0 X4's call, 1 ours, -1 anything else (read raw: read_local shows the view). */
static int osolv_site(void) {
    unsigned char now[5];int32_t d;memcpy(now,(const void*)(X4P(OSOLV_SITE)),5);
    if(now[0]!=0xe8) return -1;
    memcpy(&d,now+1,4);
    if(d==osolv_rel(X4P(OSOLV_TARGET))) return 0;
    return osolv_page && d==osolv_rel(osolv_page)?1:-1;
}
static int osolv_swap(const void *expected,const void *value) {
    const int32_t e=osolv_rel(expected),v=osolv_rel(value);unsigned char eb[4],vb[4];memcpy(eb,&e,4);memcpy(vb,&v,4);
    return view_cas_bytes(OSOLV_SITE+1,eb,vb,4);
}
static int osolv_overlaps(const void *source,size_t bytes) {
    if(!*(volatile int*)&osolv_installed || !image || !source) return 0;
    const uintptr_t a=(uintptr_t)source,s=(uintptr_t)(X4P(OSOLV_SITE)+1);
    return s<a+bytes && s+4>a;
}
static void osolv_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!osolv_overlaps(source,bytes)) return;
    const int32_t d=osolv_rel(X4P(OSOLV_TARGET));unsigned char rel[4];memcpy(rel,&d,4);
    const uintptr_t a=(uintptr_t)source,s=(uintptr_t)(X4P(OSOLV_SITE)+1);
    for(unsigned k=0;k<4;k++) if(s+k>=a && s+k<a+bytes) ((unsigned char*)copy)[s+k-a]=rel[k];
}
static int osolv_pins(void) {
    return hash_ok(X4P(OSOLV_UPDATE),OSOLV_UPDATE_SIZE,OSOLV_UPDATE_SHA) && hash_ok(X4P(OSOLV_TARGET),OSOLV_TARGET_SIZE,OSOLV_TARGET_SHA) &&
           hash_ok(X4P(OSOLV_REQUEST),OSOLV_REQUEST_SIZE,OSOLV_REQUEST_SHA);
}
static unsigned char *osolv_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(OSOLV_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(OSOLV_SITE)+5);
            if(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int osolv_memory(void) {
    if(!osolv_posts) osolv_posts=VirtualAlloc(NULL,(OSOLV_RING+2u)*sizeof(osolv_state),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!osolv_deltas) osolv_deltas=VirtualAlloc(NULL,OSOLV_RING*sizeof(osolv_delta),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!osolv_posts || !osolv_deltas) return 0;
    osolv_pre=osolv_posts+OSOLV_RING;osolv_work=osolv_pre+1;return 1;
}
static void osolv_restore(void) {
    osolv_armed=0;if(opred_solver_path==osolv_path) opred_solver_path=NULL;
    if(!osolv_installed) return;
    const int s=osolv_site();
    if(s==0 || (s==1 && osolv_swap(osolv_page,X4P(OSOLV_TARGET)))) {osolv_installed=0;if(!osolv_failed) osolv_stage="restored";}
    else osolv_stage="restore_foreign";   /* the site is someone else's: the stub stays, it only passes on */
}
/* The UI thread, with the own-ship prediction armed. A refusal leaves everything as it was. */
static int osolv_arm(int draws,int checks) {
    if(osolv_installed) return osolv_armed && stats.active && draws==osolv_draws && checks==osolv_checks;   /* again after a loading-UI reload */
    if(!draws && !checks) {osolv_stage="mode";return 0;}
    if(!stats.active || GetCurrentThreadId()!=ui_thread || !opred_armed || !stats.slot || stats.slot>PILOT_SLOTS) {osolv_stage="state";return 0;}
    if(osolv_site()!=0) {osolv_stage="site";return 0;}
    if(((uintptr_t)(X4P(OSOLV_SITE)+1)&15u)>12u) {osolv_stage="line";return 0;}
    if(!osolv_pins()) {osolv_stage="pins";return 0;}
    if(!osolv_memory()) {osolv_stage="memory";return 0;}
    if(!osolv_page) osolv_page=osolv_alloc_page();
    DWORD old,ignored;
    if(!osolv_page || !VirtualProtect(osolv_page,4096,PAGE_READWRITE,&old)) {osolv_stage="page";return 0;}
    {static const unsigned char jump[6]={0xff,0x25,0,0,0,0};void *target=(void*)osolv_hook;memset(osolv_page,0xcc,64);memcpy(osolv_page,jump,6);memcpy(osolv_page+6,&target,8);}
    if(!VirtualProtect(osolv_page,4096,PAGE_EXECUTE_READ,&ignored)) {osolv_stage="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),osolv_page,64);
    memset(osolv_notes,0,sizeof(osolv_notes));memset(osolv_held,0,sizeof(osolv_held));memset(osolv_free,0,sizeof(osolv_free));memset(osolv_deltas,0,OSOLV_RING*sizeof(osolv_delta));
    osolv_installed=1;
    if(!osolv_swap(X4P(OSOLV_TARGET),osolv_page)) {osolv_installed=0;osolv_stage="cas";return 0;}
    osolv_armed=1;osolv_failed=0;osolv_off=0;osolv_draws=draws;osolv_checks=checks;opred_solver_path=draws?osolv_path:NULL;osolv_stage="armed";return 1;
}
