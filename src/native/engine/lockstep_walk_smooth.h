/* The walking view drawn evenly (native_gate_walk_smooth, a default: 'on'; 'observe' measures and draws nothing; false or
 * 'off': as before). Display only: nothing here is read by the simulation, the wire, a save, the census or a digest; no stop
 * reason (the session never depends on it).
 *
 * The owner, 10 Dec 01:13, in the pre6 hand test (two clients on one PC, both full screen at 3840x2160, 95 ms, the game at
 * about 0.77 x real time): walking around still stuttered somewhat. That game's rows: the own
 * walking eye is drawn in every frame (lockstep_foot_predict.h, 'present': 21,226 of 21,244 frames of a long walk, at a lead of
 * 4 steps, step corrections of 4 mm and 0.1 mrad on average), but at the scene's drawn time N + s (lockstep_render_display.h's
 * display clock, 'best', which drew 'gap' there), and that drawn time moved unevenly against the real time between the
 * presents: RENDER_PACE drawn speed p10/p50/p90 0.52/0.95/1.64 and judder 0.15 steps rms with client 1 focused at 120 frames a
 * second (steps with 1/2/3/4 frames: 51/31/16/2 %), 0.7/0.98/1.2 at 60. On foot the whole view moves with the eye, so each
 * picture's error is a jerk of the whole screen. The scene's clock cannot do better on its own: it draws the world between
 * known steps (s within 0..1), so a picture just before a late step holds and the step's own picture is anchored at its step
 * whenever it comes ('gap'). The walking eye is predicted (a path d + lag steps long through the own pending inputs), so it
 * can be drawn at any time within a step or so of the newest one.
 *
 * The eye clock (lockstep_walk_smooth_clock.h, slot 10 of every frame, before the step's sample): a drawn time E of its own,
 * advanced by the real time between this picture's estimated presentation and the last one's (the scene clock's own
 * estimate: rdisp_present_smooth plus that kind's measured lateness, RENDER_PACE late_us) over the steps' period (rdisp_unit:
 * the tick, or the measured period while the session runs below the tick rate: a step rate under 30 degrades evenly), pulled
 * WSM_PULL of the way towards the scene's drawn time each picture, held within WSM_AHEAD past and WSM_BEHIND before the newest
 * step, anew at the scene's beyond WSM_RESET (a pause, a load, a join). The own walk's prediction draws its path at E - N
 * instead of s (stage 2 passes s + the offset, fpred_shift, to fpred_sample's prediction and to fpred_frame, so the step's
 * correction keeps the shown eye continuous under the same clock); a lift's or a jump's vertical, drawn at the scene's s like
 * the floor under it, takes the offset off again (fpred_eval), so the eye and what it stands on move together. The world, the
 * other players' figures (lockstep_render_foot.h), the radar and the HUD keep the scene's clock.
 *
 * Neither clock is trusted (as 'best' does for the scene): at each present (rpace_present, the main thread) both drawn times
 * are scored against the real interval (wsm_even: the advance against the even motion, a moving mean square over about 256
 * pictures); the eye clock draws unless the scene's has scored under WSM_MARGIN of it for WSM_DWELL pictures, then the scene's
 * until the eye's scores that much better again (a switch to the eye starts it at the scene's drawn time). A model of the hand
 * test (steps every 1.3 ticks +-0.4, 120 frames a second, the step's picture as soon as the step is there, presents 0.02 of a
 * tick off their estimate) puts the scene's evenness at 0.40 and the eye clock's at 0.09 (60 frames: 0.34 / 0.06; on time at
 * 30 steps: 0.22 / 0.07; a fight at 20 steps with present jitter 0.05: 0.55 / 0.19).
 *
 * The mouse since the step (lockstep_foot_predict.h, 'live'): drawn per frame only once the counters proved to be the next
 * record's. In the owner's game it never was (judged none 33 of 33: the record held less than 0.8 of the counters at every
 * judged step), so every turn was drawn one step behind the place, between the steps, at the scene's clock. With this module
 * on, the judge also fits each record against the counters (least squares through 0, forgetting) and a steady scale (0.2 to
 * 1.0, at most 20 % unexplained, 8 judged steps) counts: the turn since the step is drawn at that scale. Counters that do not
 * explain the record stay refused, as before.
 *
 * The first live run (wa1, 10 Dec: two X4 on one PC, a 60 Hz display, windowed, vsync off, the game on time) found the eye
 * clock no help there, and the model wrong: the presents' own times are uneven against the display. X4's two pictures of a
 * step came 13-15 and 19-21 ms apart (the midstep's due time is one frame interval after the step's FrameTick, the step's
 * picture is presented 3 to 5 ms into that FrameTick), the eye clock's present estimates were 4 ms rms off (the model: 0.7),
 * and the display shows the newest picture at each refresh: a replay of the real presents on the refresh grid
 * (tools/dev/walk_smooth_screen.py) has 11-14 % of the refreshes repeat a picture and 8-12 % of the pictures never shown,
 * judder 0.24-0.28 steps per refresh even for a perfect clock. A recording of the second run (wa2, 0.68 x real time) had 24.5
 * % of its frames repeated while the view moved (the replay: 22 %). So 'on' also presents evenly: the midstep picture is held
 * until half a step period after the step's own picture as presented (lockstep_render_midstep.h rmid_due_plan,
 * wsm_mid_due), by at most half a display refresh (the latency it adds to that picture only; 8 ms at 60 Hz, 2 ms at 240) and
 * never earlier than planned; 'observe' measures the holds without holding. On wa1's presents: judder 0.26 -> 0.19, pictures
 * never shown 8.7 -> 4.0 %; at 0.68 x real time (fewer pictures than refreshes) it takes off less (0.26 -> 0.24 over wa2,
 * never shown 8.4 -> 5.5 %): there the picture rate itself (two a step at 20 steps a second: 41 for 60 refreshes) shows.
 *
 * Measured: WALK_SMOOTH status (with FOOT_PREDICT's, every stride): the pick, switches, pictures per clock, the clock's resets
 * and holds, the largest offset from the scene and pull, both clocks' evenness (rms x1000 since the start; stalls, jumps), the
 * drawn eye's own evenness while it walks (metres per picture against the even motion: rms x1000, stalls, jumps; since the
 * start and in the window since the last row) and its turn's, shown pictures per step 1/2/3/4/5+, the largest correction
 * the prediction set when a step landed (mm, mrad; window/all), the mouse counters' scale and fit per axis; even= hold or
 * measure / midstep plans / held / left as planned (too close to the next picture) / mean and largest hold us, lag_us= the
 * step's picture after its FrameTick / the midstep's after its due time (moving means). walk=, w_walk=, turn= are centered
 * (wsm_steady: a picture against its two neighbours, only between two that move): the first one took a walk's stop for 60
 * stalls and its start for 20 jumps.
 * native_gate_walk_smooth_rows: one WALK_SMOOTH_ROW per shown picture (the step, the picture's kind, the real interval, both
 * drawn times, the pick, the eye's place and direction in its room, the mouse counters, live), for the live test's
 * per-frame check (no picture that stands still followed by one that jumps). */
#define WSM_MARGIN 0.8
#define WSM_DWELL 600u
#define WSM_GAP_MS 250u
#define WSM_ROWS 2048u
#define WSM_WALK_MPS 0.5      /* the eye's mean speed over this: it walks (its evenness counts) */
#define WSM_TURN_RPS 0.3      /* the view's mean turn over this: it turns */
#define WSM_PLACE_M 1.0       /* more than this between two pictures: a placement, not a walk (no sample) */
enum {WSM_OFF,WSM_ON,WSM_OBSERVE};
typedef struct {uint64_t seq,tick;int pick,pose,live,raw[2],kind,shift_us;double interval_ms,d_scene,d_eye,t[3],yaw,pitch;} wsm_row;
static int wsm_mode,wsm_armed,wsm_rows_on;
static const char *wsm_stage="off";
/* slot 10 (MoveWorker) */
static wsm_clock_state wsm_c;
static int wsm_frame_ok,wsm_frame_pick;static double wsm_frame_d,wsm_frame_e,wsm_frame_shift;static uint64_t wsm_frame_seq;
static uint64_t wsm_frames[2],wsm_corr_seen;static double wsm_corr_m[2],wsm_corr_rad[2];   /* [0] the window, [1] all */
/* the main thread (the present), under rpace_lock */
static volatile LONG wsm_pick=1,wsm_rebase;
static wsm_even wsm_ev_scene,wsm_ev_eye;
static wsm_steady wsm_ev_walk,wsm_ev_walk_w,wsm_ev_turn;
static int wsm_m_have,wsm_m_pose;static int64_t wsm_m_p;static double wsm_m_d,wsm_m_e,wsm_m_t[3],wsm_m_yaw;static uint64_t wsm_m_tick,wsm_m_count;
static uint64_t wsm_per_step[5],wsm_since,wsm_switches;
static wsm_row wsm_ring[WSM_ROWS];static uint64_t wsm_row_seq;
/* Even presenting (lockstep_render_midstep.h rmid_due_plan / rmid_present_mark, 'on' holds, 'observe' only measures): the
 * plans, the holds (would-be holds under 'observe'), those left out because the held picture came too close to the next
 * step's, the hold's sum and largest (us), the lags (us, moving means: the step's picture after its FrameTick's start, the
 * midstep's present after its due time); the last plan's hold for the queue item. */
static uint64_t wsm_even_plans,wsm_even_held,wsm_even_capped,wsm_even_sum_us,wsm_even_max_us;
static volatile LONG64 wsm_even_step_lag,wsm_even_mid_lag,wsm_even_step_present;   /* counter units; the main thread writes */
static volatile LONG wsm_even_shift_us;

/* Slot 10, every frame: n the newest step, s the scene's offset, at the picture's estimated presentation, unit the steps'
 * period. */
static void wsm_clock(uint64_t n,double s,int64_t at,int64_t unit) {
    wsm_frame_ok=0;wsm_frame_pick=0;wsm_frame_shift=0;
    if(!wsm_armed || wsm_mode==WSM_OFF) return;
    const double d=(double)n+s;
    if(InterlockedExchange(&wsm_rebase,0)) wsm_c.valid=0;   /* a switch to the eye: it starts at the scene's drawn time */
    const double e=wsm_clock_next(&wsm_c,n,d,at,unit);
    wsm_frame_d=d;wsm_frame_e=e;wsm_frame_ok=1;++wsm_frame_seq;
    wsm_frame_pick=wsm_mode==WSM_ON && InterlockedCompareExchange(&wsm_pick,0,0)!=0;
    if(wsm_frame_pick) wsm_frame_shift=e-d;
    ++wsm_frames[wsm_frame_pick];
}
static double wsm_shift(void) {return wsm_frame_shift;}
/* Slot 10, under rpace_lock (rpace_drawn_alt): the picture's clock. */
static void wsm_item_open(wsm_item *eye,int kind) {
    memset(eye,0,sizeof(*eye));
    if(!wsm_armed || !wsm_frame_ok) return;
    eye->has=1;eye->seq=wsm_frame_seq;eye->d=wsm_frame_e;eye->pick=wsm_frame_pick;eye->kind=kind;
    eye->shift_us=kind==RPACE_KIND_MID?(int)InterlockedCompareExchange(&wsm_even_shift_us,0,0):0;
}
/* Slot 10, after the own walk's frame (rdisp_enter): the eye it shows, onto the picture's queue item; the step's correction. */
static void wsm_item_pose(void) {
    if(!wsm_armed || !wsm_frame_ok) return;
    if(fpred_step_n!=wsm_corr_seen) {
        wsm_corr_seen=fpred_step_n;
        for(unsigned k=0;k<2;k++) {
            if(fpred_step_cp_m>wsm_corr_m[k]) wsm_corr_m[k]=fpred_step_cp_m;
            if(fpred_step_cr_rad>wsm_corr_rad[k]) wsm_corr_rad[k]=fpred_step_cr_rad;
        }
    }
    if(!fpred_last_valid) return;
    const rdisp_xf *x=&fpred_last_shown;const double up=x->r[7]>1.0?1.0:x->r[7]<-1.0?-1.0:x->r[7];
    AcquireSRWLockExclusive(&rpace_lock);
    if(rpace_count) {
        rpace_item *it=&rpace_queue[(rpace_head+rpace_count-1)%RPACE_QUEUE];
        if(it->eye.has && it->eye.seq==wsm_frame_seq) {
            it->eye.pose=1;memcpy(it->eye.t,x->t,sizeof(it->eye.t));it->eye.yaw=atan2(x->r[6],x->r[8]);it->eye.pitch=asin(up);
            it->eye.live=fpred_live_now;it->eye.raw[0]=fpred_raw[0];it->eye.raw[1]=fpred_raw[1];
        }
    }
    ReleaseSRWLockExclusive(&rpace_lock);
}
/* The main thread, at the present that shows a picture (rpace_present, under rpace_lock): d the scene's drawn time, tick its
 * step, now the present, step a tick in counter units. */
static void wsm_present(const wsm_item *eye,double d,uint64_t tick,int64_t now,int64_t step) {
    if(!wsm_armed || !eye->has || step<=0) {wsm_m_have=0;return;}
    const int64_t f=rf_freq();
    const int ok=wsm_m_have && now>wsm_m_p && (now-wsm_m_p)*1000<=(int64_t)WSM_GAP_MS*f;
    const double i=ok?(double)(now-wsm_m_p)/(double)step:0.0,tick_s=(double)step/(double)f;
    if(ok) {
        const double as=d-wsm_m_d,ae=eye->d-wsm_m_e;
        if(as>=-0.5 && as<=4.0 && ae>=-0.5 && ae<=4.0) {
            wsm_even_add(&wsm_ev_scene,as,i,0.0);wsm_even_add(&wsm_ev_eye,ae,i,0.0);
            if(wsm_mode==WSM_ON) {   /* the pick: the other clock once it scored WSM_MARGIN of the drawn one's, after WSM_DWELL */
                const int pick=InterlockedCompareExchange(&wsm_pick,0,0)!=0,other=!pick;
                const double ms[2]={wsm_ev_scene.ms,wsm_ev_eye.ms};
                if(++wsm_since>=WSM_DWELL && ms[other]<WSM_MARGIN*ms[pick]) {
                    if(other) InterlockedExchange(&wsm_rebase,1);
                    InterlockedExchange(&wsm_pick,other);wsm_since=0;++wsm_switches;
                }
            }
        }
        if(eye->pose && wsm_m_pose) {   /* the drawn eye: its metres and its turn per picture */
            const double dx[3]={eye->t[0]-wsm_m_t[0],eye->t[1]-wsm_m_t[1],eye->t[2]-wsm_m_t[2]},m=sqrt(dx[0]*dx[0]+dx[1]*dx[1]+dx[2]*dx[2]);
            const double walked=m<=WSM_PLACE_M?m:NAN;   /* a placement breaks the chain */
            wsm_steady_add(&wsm_ev_walk,walked,i,WSM_WALK_MPS*tick_s);wsm_steady_add(&wsm_ev_walk_w,walked,i,WSM_WALK_MPS*tick_s);
            double yaw=eye->yaw-wsm_m_yaw;
            while(yaw>3.14159265358979) yaw-=6.28318530717959;
            while(yaw<-3.14159265358979) yaw+=6.28318530717959;
            wsm_steady_add(&wsm_ev_turn,fabs(yaw),i,WSM_TURN_RPS*tick_s);
        } else {wsm_steady_add(&wsm_ev_walk,NAN,0,0);wsm_steady_add(&wsm_ev_walk_w,NAN,0,0);wsm_steady_add(&wsm_ev_turn,NAN,0,0);}
    } else {wsm_steady_add(&wsm_ev_walk,NAN,0,0);wsm_steady_add(&wsm_ev_walk_w,NAN,0,0);wsm_steady_add(&wsm_ev_turn,NAN,0,0);}
    if(!wsm_m_have || tick!=wsm_m_tick) {   /* shown pictures per step */
        if(wsm_m_have && wsm_m_count) ++wsm_per_step[wsm_m_count>5?4:wsm_m_count-1];
        wsm_m_tick=tick;wsm_m_count=0;
    }
    ++wsm_m_count;
    if(wsm_rows_on) {
        wsm_row *r=&wsm_ring[wsm_row_seq%WSM_ROWS];memset(r,0,sizeof(*r));
        r->seq=wsm_row_seq;r->tick=tick;r->pick=eye->pick;r->kind=eye->kind;r->shift_us=eye->shift_us;r->pose=eye->pose;r->live=eye->live;r->raw[0]=eye->raw[0];r->raw[1]=eye->raw[1];
        r->interval_ms=ok?(double)(now-wsm_m_p)*1000.0/(double)f:0.0;r->d_scene=d;r->d_eye=eye->d;
        memcpy(r->t,eye->t,sizeof(r->t));r->yaw=eye->yaw;r->pitch=eye->pitch;
        ++wsm_row_seq;
    }
    wsm_m_have=1;wsm_m_p=now;wsm_m_d=d;wsm_m_e=eye->d;wsm_m_pose=eye->pose;memcpy(wsm_m_t,eye->t,sizeof(wsm_m_t));wsm_m_yaw=eye->yaw;
}

/* ---- arming, status, rows ---- */
static int wsm_mode_of(const char *text,size_t length) {
    if(text && length==2 && !memcmp(text,"on",2)) return WSM_ON;
    if(text && length==7 && !memcmp(text,"observe",7)) return WSM_OBSERVE;
    return WSM_OFF;
}
/* gate.walk_smooth(mode): after gate.foot_predict, before the start; afterwards the same mode only. Reads no engine memory. */
static int wsm_arm(int mode,int started) {
    if(mode!=WSM_ON && mode!=WSM_OBSERVE) return 0;
    if(started) return wsm_armed && wsm_mode==mode;
    if(!fpred_armed) {wsm_stage="refused";return 0;}
    AcquireSRWLockExclusive(&rpace_lock);
    memset(&wsm_c,0,sizeof(wsm_c));wsm_frame_ok=wsm_frame_pick=0;wsm_frame_d=wsm_frame_e=wsm_frame_shift=0;wsm_frame_seq=0;
    memset(wsm_frames,0,sizeof(wsm_frames));wsm_corr_seen=fpred_step_n;memset(wsm_corr_m,0,sizeof(wsm_corr_m));memset(wsm_corr_rad,0,sizeof(wsm_corr_rad));
    InterlockedExchange(&wsm_pick,mode==WSM_ON);InterlockedExchange(&wsm_rebase,0);
    memset(&wsm_ev_scene,0,sizeof(wsm_even));memset(&wsm_ev_eye,0,sizeof(wsm_even));
    memset(&wsm_ev_walk_w,0,sizeof(wsm_steady));memset(&wsm_ev_turn,0,sizeof(wsm_steady));memset(&wsm_ev_walk,0,sizeof(wsm_steady));
    wsm_even_plans=wsm_even_held=wsm_even_capped=wsm_even_sum_us=wsm_even_max_us=0;InterlockedExchange64(&wsm_even_step_lag,0);
    InterlockedExchange64(&wsm_even_mid_lag,0);InterlockedExchange64(&wsm_even_step_present,0);InterlockedExchange(&wsm_even_shift_us,0);
    wsm_m_have=wsm_m_pose=0;wsm_m_p=0;wsm_m_tick=wsm_m_count=0;memset(wsm_per_step,0,sizeof(wsm_per_step));wsm_since=wsm_switches=0;
    wsm_row_seq=0;wsm_rows_on=0;
    wsm_mode=mode;wsm_armed=1;wsm_stage="armed";fpred_raw_scale_on=mode==WSM_ON;
    ReleaseSRWLockExclusive(&rpace_lock);
    return 1;
}
/* gate.walk_smooth_rows(): a WALK_SMOOTH_ROW per shown picture, after gate.walk_smooth. */
static int wsm_rows_arm(int started) {
    if(!wsm_armed) return 0;
    if(started) return wsm_rows_on;
    wsm_rows_on=1;return 1;
}
/* The session's stop: the eye drawn at the scene's clock again (stage 2 puts its bank back). */
static void wsm_restore(void) {
    wsm_frame_shift=0;wsm_frame_pick=0;fpred_shift=0;
    if(wsm_armed) wsm_stage="stopped";
}
static int wsm_row_text(uint64_t seq,char *out,size_t capacity,uint64_t *next) {
    AcquireSRWLockExclusive(&rpace_lock);
    if(seq>=wsm_row_seq) {ReleaseSRWLockExclusive(&rpace_lock);return 0;}
    if(wsm_row_seq-seq>WSM_ROWS) seq=wsm_row_seq-WSM_ROWS;
    const wsm_row r=wsm_ring[seq%WSM_ROWS];
    ReleaseSRWLockExclusive(&rpace_lock);
    const int n=snprintf(out,capacity,"seq=%llu tick=%llu interval_ms=%.2f d=%.4f e=%.4f pick=%d pose=%d x=%.4f y=%.4f z=%.4f yaw=%.5f pitch=%.5f "
        "raw=%d,%d live=%d kind=%d shift_us=%d",(unsigned long long)r.seq,(unsigned long long)r.tick,r.interval_ms,r.d_scene,r.d_eye,r.pick,r.pose,
        r.t[0],r.t[1],r.t[2],r.yaw,r.pitch,r.raw[0],r.raw[1],r.live,r.kind,r.shift_us);
    *next=seq+1;
    return n>0 && (size_t)n<capacity?n:0;
}
static int wsm_even_text(const wsm_even *x,char *out,size_t capacity) {
    return snprintf(out,capacity,"%.0f/%.0f/%llu/%llu",x->n,1000.0*wsm_even_rms(x),(unsigned long long)x->stalls,(unsigned long long)x->jumps);
}
static int wsm_steady_text(const wsm_steady *x,char *out,size_t capacity) {
    return snprintf(out,capacity,"%.0f/%.0f/%llu/%llu",x->n,1000.0*wsm_steady_rms(x),(unsigned long long)x->stalls,(unsigned long long)x->jumps);
}
static int wsm_status(char *out,size_t capacity) {
    char scene[96],eye[96],walk[96],walk_w[96],turn[96];
    AcquireSRWLockExclusive(&rpace_lock);
    wsm_even_text(&wsm_ev_scene,scene,sizeof(scene));wsm_even_text(&wsm_ev_eye,eye,sizeof(eye));wsm_steady_text(&wsm_ev_walk,walk,sizeof(walk));
    wsm_steady_text(&wsm_ev_walk_w,walk_w,sizeof(walk_w));wsm_steady_text(&wsm_ev_turn,turn,sizeof(turn));
    const double score[2]={1000.0*sqrt(wsm_ev_scene.ms>0?wsm_ev_scene.ms:0.0),1000.0*sqrt(wsm_ev_eye.ms>0?wsm_ev_eye.ms:0.0)};
    uint64_t per[5];memcpy(per,wsm_per_step,sizeof(per));
    const uint64_t switches=wsm_switches,rows=wsm_row_seq;
    {const unsigned k=wsm_ev_walk_w.k;const double a[2]={wsm_ev_walk_w.a[0],wsm_ev_walk_w.a[1]},i[2]={wsm_ev_walk_w.i[0],wsm_ev_walk_w.i[1]};
     memset(&wsm_ev_walk_w,0,sizeof(wsm_steady));wsm_ev_walk_w.k=k;memcpy(wsm_ev_walk_w.a,a,sizeof(a));memcpy(wsm_ev_walk_w.i,i,sizeof(i));}   /* the window's counts anew, the chain kept */
    ReleaseSRWLockExclusive(&rpace_lock);
    const fpred_fit *fx=&fpred_raw_fit[0],*fy=&fpred_raw_fit[1];
    const int n=snprintf(out,capacity,
        "mode=%s armed=%d stage=%s pick=%s switches=%llu frames=%llu/%llu resets=%llu holds=%llu/%llu offset_max=%.3f pull_max=%.4f "
        "scene=%s eye=%s score_x1000=%.0f/%.0f walk=%s w_walk=%s turn=%s per_step=%llu/%llu/%llu/%llu/%llu "
        "corr_mm=%.1f/%.1f corr_mrad=%.2f/%.2f scale=%.3f,%.3f fit=%.3f/%.2f/%.1f,%.3f/%.2f/%.1f rows=%llu "
        "even=%s/%llu/%llu/%llu/%llu/%llu lag_us=%lld/%lld",
        wsm_mode==WSM_ON?"on":wsm_mode==WSM_OBSERVE?"observe":"off",wsm_armed,wsm_stage,
        InterlockedCompareExchange(&wsm_pick,0,0)?"eye":"scene",(unsigned long long)switches,(unsigned long long)wsm_frames[1],
        (unsigned long long)wsm_frames[0],(unsigned long long)wsm_c.resets,(unsigned long long)wsm_c.ahead,(unsigned long long)wsm_c.behind,
        wsm_c.offset_max,wsm_c.pull_max,scene,eye,score[0],score[1],walk,walk_w,turn,
        (unsigned long long)per[0],(unsigned long long)per[1],(unsigned long long)per[2],(unsigned long long)per[3],(unsigned long long)per[4],
        1000.0*wsm_corr_m[0],1000.0*wsm_corr_m[1],1000.0*wsm_corr_rad[0],1000.0*wsm_corr_rad[1],fpred_raw_scale(0),fpred_raw_scale(1),
        fpred_fit_gain(fx),fpred_fit_unexplained(fx),fx->n,fpred_fit_gain(fy),fpred_fit_unexplained(fy),fy->n,(unsigned long long)rows,
        wsm_mode==WSM_ON?"hold":"measure",(unsigned long long)wsm_even_plans,(unsigned long long)wsm_even_held,(unsigned long long)wsm_even_capped,
        (unsigned long long)(wsm_even_held?wsm_even_sum_us/wsm_even_held:0),(unsigned long long)wsm_even_max_us,
        (long long)(InterlockedCompareExchange64(&wsm_even_step_lag,0,0)*1000000/rf_freq()),(long long)(InterlockedCompareExchange64(&wsm_even_mid_lag,0,0)*1000000/rf_freq()));
    wsm_corr_m[0]=wsm_corr_rad[0]=0;
    return n>0 && (size_t)n<capacity?n:0;
}
