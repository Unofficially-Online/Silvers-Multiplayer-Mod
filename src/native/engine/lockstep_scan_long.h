/* Long-range scan for every player (native_gate_scan_long, a session default; needs the stock slots, pilot fire and the
 * UI replay's travel and missiles families; Windows gate; no stop reason of its own). Built 11 Nov, first run 17 Nov
 * (two clients, the mission matrix's lrs type): for player 1 and for player 2 the mode's key set the activity, a 2.1 s
 * hold of the secondary trigger charged to power 1.0, the release sent the scan, event_long_range_scan_sent came on
 * that player and its ship, the ping reached a ship 5 km ahead and X4's own long-range scan library ended for that
 * player; every row equal on both clients.
 *
 * Why: the cadet story's chapter 2 waits for a long-range scan (event_player_changed_activity, then
 * event_long_range_scan_sent and _ping), and in a session nobody can make one. In the stock game the scan mode is an
 * activity (2; md/modes.xml sets it), and while it is on the secondary fire key charges the scan and its release sends
 * it: input state 0x19 in 0x71c640 calls 0x731a50(player) on the press (start time and a drawn duration into two
 * globals, 0x2f4b6c0 and 0x2f4b6ac, the player's +0x8a660 = 1) and 0x731bc0(player) on the release (the scan itself,
 * with the power in the player's +0x8a678). The power is computed every frame in the player's own update
 * (U::Player::vfunc674, 0x712f19): ((now - start) / duration)^2 up to the duration, 1 for 0.2 s more, then the charge is
 * lost (start = -1, power 0). In a session the fire states never reach X4's handler (the triggers ride the stock record
 * and lockstep_pilot_fire.h fires from them), the mode's toggle and activity are refused for players 2..N, and a player
 * 2..N has no per-frame update at all.
 *
 * This module does the three steps for every slot from what the session already agrees on, at the slot's replay of the
 * tick (slot 1 canonical, slot k inside its scope, every client alike):
 *   the mode    action 0x131 is replayed for slots 2..N too and the travel adapter accepts activity 2 for them when X4's
 *               own test 0x731830 says the player can scan (lockstep_pilot_stock.h, lockstep_ui_replay.h);
 *   the charge  the record's secondary trigger goes down while the slot's activity is 2 and 0x731830 agrees: the start
 *               time is this tick's game time, the duration a value between X4's two bounds ([0x6cf1538]+0x4d34 / +0x4d38)
 *               chosen by the tick and the slot (X4 draws it from the thread's generator: not the same on two clients);
 *               slot 1 writes X4's two globals and its own update computes the power, slot k's power is written here
 *               every tick by the same rule;
 *   the send    the trigger goes up: 0x731bc0 with the slot's player. Leaving the mode while charging loses the charge.
 * While a slot's mode is on, its secondary trigger launches no missiles (lockstep_pilot_fire.h asks scl_mode_on).
 * Not done: the charge's sound (0x731730, a sound handle in the player). A hot join while a slot charges: the joiner
 * starts that slot uncharged (the state here is not in the join package).
 *
 * What a player sees and what decides its pulse (7 Dec, the user's game at about 140 ms: the charge indicator did not show
 * when to release, so scans came out weak and short-ranged for player 2; the gate's sends were at power 0.29..0.81
 * mostly, some at 0.002 and 0.11, full rarely).
 *   the indicator  X4 draws the charge ring in the player's render (0x709120, from U::Player vfuncs 693/695) from the
 *                  canonical player object: nothing unless its +0x8a660 (charging) is set, the "uncharged" look while the
 *                  global start 0x2f4b6c0 is -1, else the power +0x8a678. Client k's presentation scope (lockstep_pilot_
 *                  present.h) gives that object slot k's activity, target and controls, but not these three: client 2
 *                  drew slot 1's charge (none while player 1 did not scan), never its own. Now the scope presents slot k's
 *                  charge (scl_present_enter / scl_present_leave): the flag, the start, and the power at the frame's game
 *                  time by the rule below.
 *   the input delay  A press and a release reach the simulation pilot_delay ticks (D seconds of game time) after the
 *                  frame the player saw. The charge's start is therefore its press's capture time (now - D at the apply),
 *                  and the power a release decides is the power at the release's capture time (now - D - start): exactly
 *                  the power that player's screen showed when it let go. Player 1 the same: X4's own per-frame update
 *                  draws from the global start (now the capture time) and the release's power is computed here, not taken
 *                  from X4's last frame.
 *   the full window  X4 keeps full power for SCL_FULL (0.2 s) after the charge time, then loses the charge. Here that
 *                  window is SCL_FULL + D: a release seen at full lands inside it however the delay falls. For player 1,
 *                  X4's update loses the charge after its own 0.2 s, so while the wider window lasts the global start
 *                  is moved along to keep X4's reading at full.
 *   the ring's clock (7 Dec, the user's hand test at 200 ms: the blue ring's effect stuttered). The ring was drawn
 *                  from the game time, which moves once a step (20-30 a second), so it stood still between steps and
 *                  jumped at each. Every drawn frame now reads the ring at the frame's display time: the game time of
 *                  the step the frame's picture is of (the drawing thread's) plus the render's display offset of that
 *                  frame (lockstep_render_display.h, the offset its world is drawn at; 0 outside a render window).
 *                  Client k's presentation scope reads it so for slot k, and for slot 1 the render's slot 10 call gives the canonical player that power for its length
 *                  (scl_ring_enter / scl_ring_leave, client 1 only). Display only: what a release decides is computed at
 *                  the step as before. Status ring=frames/advanced/repeated/backwards, the drawn frames of a charge
 *                  between 0 and full whose power moved on, stood still or went back since the frame before; the same
 *                  for the step clock alone after a '|' (the measurement of the stutter). */
#define SCL_ACTIVITY 0x6ab4u
#define SCL_SCAN 2
#define SCL_RESOURCE 0x8a648u
#define SCL_CHARGING 0x8a660u
#define SCL_POWER 0x8a678u
#define SCL_CAN 0x731830u
#define SCL_CAN_ARG 0x38f0870u
#define SCL_SEND 0x731bc0u
#define SCL_START 0x2f4b6c0u       /* double, -1 while no charge runs */
#define SCL_DURATION 0x2f4b6acu    /* float */
#define SCL_SETTINGS 0x6cf1538u    /* +0x4d34 / +0x4d38: the duration's bounds */
#define SCL_FULL 0.2               /* seconds at full power before the charge is lost (0x2cbe750); here plus the input delay */
typedef struct {unsigned char charging,held;double start;float duration;} scl_slot_t;
typedef struct {unsigned char (*can)(void *,void *);void (*send)(void *);} scl_fns;
static scl_slot_t scl_slots[PILOT_SLOTS];
static scl_fns scl_fn;
static int scl_pins_checked;
static uint64_t scl_starts,scl_sends,scl_lost,scl_cancelled,scl_refused,scl_no_resource,scl_last_tick;
static float scl_last_power;
static double rdisp_display_offset(void);   /* lockstep_render_display.h: the frame's display offset in steps */
static double (*scl_offset_test)(void);   /* tests */
static volatile LONG64 scl_ring_frames,scl_ring_moved,scl_ring_still,scl_ring_back,scl_ring_step_moved,scl_ring_step_still,scl_ring_step_back;
static float scl_ring_last=-1.0f,scl_ring_step_last=-1.0f;
static const char *scl_why="-";
static int scl_pins(void) {
    if(!scl_pins_checked) {
        const double full=SCL_FULL;double image_full=0;
        int ok=hash_ok(X4P(SCL_CAN),0x90u,"2eb08d5cc47cdc29ad342933f5c47ab21605ab6b31fc2e0c5d9f2248667715ae") &&
            hash_ok(X4P(SCL_SEND),0x93u,"56e1ad500a4beba957d79395ec95dcbaa831def1660062760d16aa367a52936a") &&
            hash_ok(X4P(0x731a50u),0x16du,"045954fd1375cab1b5cfcef9dd0596db36d3ec1e1a3575ad3d7da8f2475189d7") &&   /* the charge's start, as read */
            hash_ok(X4P(0x712f19u),0x106u,"2675997c6a8f5bc14e0209df55657a00eacb1894fbd23048de5a5ab0c50e6d7d") &&   /* the per-frame power */
            read_local(X4P(0x2cbe750u),&image_full,8) && image_full==full;
        scl_pins_checked=ok?1:-1;
    }
    return scl_pins_checked==1;
}
/* X4's own test for "this player can scan now" (in control of the ship it sits in, the ship's scanner). */
static int scl_may_start(unsigned char *player) {
    void *arg=NULL;
    if(!scl_armed || !player || !scl_fn.can || !read_local(X4B(pnat_base,SCL_CAN_ARG),&arg,8)) return 0;
    return scl_fn.can(player,arg)!=0;
}
static int scl_mode_on(unsigned slot) {
    const unsigned char *player=scl_armed && slot>=1 && slot<=PILOT_SLOTS?uirep_slot_player(slot):NULL;int activity=0;
    return player && read_local(player+SCL_ACTIVITY,&activity,4) && activity==SCL_SCAN;
}
/* The duration of a charge: between X4's bounds, by the tick and the slot (the same on every client). */
static float scl_duration(unsigned k,uint64_t tick) {
    unsigned char *settings=NULL;float low=0,high=0;
    if(!read_local(X4B(pnat_base,SCL_SETTINGS),&settings,8) || !settings || !read_local(settings+0x4d34,&low,4) || !read_local(settings+0x4d38,&high,4) ||
       !(low>0.0f) || !(high>=low)) return 0.0f;
    uint64_t h=0xcbf29ce484222325ULL;
    for(unsigned i=0;i<8;i++) {h^=(tick>>(8*i))&0xffu;h*=0x100000001b3ULL;}
    h^=k;h*=0x100000001b3ULL;
    h^=h>>33;h*=0xff51afd7ed558ccdULL;h^=h>>33;h*=0xc4ceb9fe1a85ec53ULL;h^=h>>33;   /* the slot reaches every bit */
    return low+(high-low)*(float)((h>>40)&0xffffffu)/16777216.0f;
}
/* The session's input delay in game seconds (header, the input delay): pilot_delay steps of this step's game time. */
static double scl_delay_test=-1.0;   /* tests */
static double scl_delay(void) {
    if(scl_delay_test>=0.0) return scl_delay_test;
    const double d=(double)pilot_delay*gate_step_dt();
    return isfinite(d) && d>0.0?d:0.0;
}
/* The power t seconds into a charge of that duration: ((t/duration)^2) up to the duration, 1 for the full window after
 * it, then lost (0, *lost set). */
static float scl_power_at(double t,float duration,double window,int *lost) {
    *lost=0;
    if(!(duration>0.0f) || !(t>0.0)) return 0.0f;
    if(t<=(double)duration) {const float f=(float)t/duration;return f*f;}
    if(t<=(double)duration+window) return 1.0f;
    *lost=1;return 0.0f;
}
/* One slot's step at its replay of the tick: slot 1 canonical, slot k inside its scope. */
static int scl_frame_slot(unsigned k,double now) {
    if(!scl_armed || k<1 || k>PILOT_SLOTS) return 1;
    unsigned char *player=(unsigned char*)uirep_slot_player(k);scl_slot_t *s=&scl_slots[k-1];
    if(!player) {s->charging=s->held=0;return 1;}
    int activity=0;void *resource=NULL;
    const int held=pstk_fire_tick[k-1]==stats.issued && pstk_fire2_on[k-1];
    const int mode=read_local(player+SCL_ACTIVITY,&activity,4) && activity==SCL_SCAN;
    const int pressed=held && !s->held,released=!held && s->held;
    s->held=(unsigned char)held;
    if(!s->charging) {
        if(!pressed || !mode) return 1;
        if(!read_local(player+SCL_RESOURCE,&resource,8) || !resource) {++scl_no_resource;return 1;}
        if(!scl_may_start(player)) {++scl_refused;return 1;}
        const float duration=scl_duration(k,stats.issued);
        if(!(duration>0.0f)) {++scl_refused;scl_why="duration";return 1;}
        const double start=now-scl_delay();   /* the press's capture time (header, the input delay) */
        s->charging=1;s->start=start;s->duration=duration;player[SCL_CHARGING]=1;
        if(k==1) {memcpy(X4B(pnat_base,SCL_START),&start,8);memcpy(X4B(pnat_base,SCL_DURATION),&duration,4);}
        ++scl_starts;scl_last_tick=stats.issued;return 1;
    }
    if(!mode) {   /* the mode left while charging: the charge is gone, nothing is sent */
        const double none=-1.0;const float zero=0.0f;
        s->charging=0;player[SCL_CHARGING]=0;memcpy(player+SCL_POWER,&zero,4);
        if(k==1) memcpy(X4B(pnat_base,SCL_START),&none,8);
        ++scl_cancelled;return 1;
    }
    const double delay=scl_delay(),window=SCL_FULL+delay;
    float power=0.0f;int lost=0;
    if(s->start>-0.9999) {   /* the power a release now decides: at its capture time */
        power=scl_power_at(now-delay-s->start,s->duration,window,&lost);
        if(lost) {s->start=-1.0;++scl_lost;}
    }
    if(k>=2) memcpy(player+SCL_POWER,&power,4);   /* slot 1's own update draws from the two globals */
    else if(s->start>-0.9999) {
        /* X4's update loses the charge SCL_FULL after its time; while the wider window lasts its reading is held at full
         * (the global start moved along), and the screen shows full as long as a release would decide it. */
        double held=s->start;const double t=now-s->start;
        if(t>(double)s->duration+SCL_FULL*0.5 && t<=(double)s->duration+window) held=now-(double)s->duration-SCL_FULL*0.25;
        memcpy(X4B(pnat_base,SCL_START),&held,8);
    }
    if(released) {
        memcpy(player+SCL_POWER,&power,4);   /* the decided power (slot 1: not X4's last frame's) */
        memcpy(&scl_last_power,player+SCL_POWER,4);
        s->charging=0;++scl_sends;scl_last_tick=stats.issued;
        scl_fn.send(player);   /* clears +0x8a660 itself */
    }
    return 1;
}
/* Client k's presentation scope (header, the indicator): the canonical player object shows slot k's charge for the length
 * of the scope; every byte comes back at its exit. now: the frame's game time. */
static unsigned char scl_present_saved_charging;
static float scl_present_saved_power,scl_present_saved_duration;
static double scl_present_saved_start;
static int scl_present_open;
static volatile LONG64 scl_presented;
/* The drawn frame's game time (header, the ring's clock): the frame's step plus the render's display offset. */
static double scl_display_now(double now) {
    /* now: the drawing thread's game time, the step whose picture this frame draws (a render-only frame's or the midstep's
     * thread time is still that step's: lockstep_render_midstep.h). The last simulated step's time ran ahead of it in the
     * midstep frame and the ring went back at the next frame (live lf2c: 146 of 362 frames back). */
    const double offset=scl_offset_test?scl_offset_test():rdisp_display_offset();
    return now+(isfinite(offset)?offset:0.0)*gate_step_dt();
}
/* One drawn frame's ring (counted while a charge is between 0 and full): did it move on since the frame before, by the
 * display clock and by the step clock. */
static void scl_ring_count(float shown,float stepped) {
    if(!(shown>0.0f && shown<1.0f)) {scl_ring_last=scl_ring_step_last=-1.0f;return;}
    InterlockedIncrement64(&scl_ring_frames);
    if(scl_ring_last>=0.0f) InterlockedIncrement64(shown>scl_ring_last?&scl_ring_moved:shown==scl_ring_last?&scl_ring_still:&scl_ring_back);
    if(scl_ring_step_last>=0.0f) InterlockedIncrement64(stepped>scl_ring_step_last?&scl_ring_step_moved:stepped==scl_ring_step_last?&scl_ring_step_still:&scl_ring_step_back);
    scl_ring_last=shown;scl_ring_step_last=stepped;
}
static void scl_present_enter(unsigned char *p1,unsigned k,double now) {
    if(!scl_armed || scl_present_open || !p1 || k<2 || k>PILOT_SLOTS || !pnat_base) return;
    const double step=now;now=scl_display_now(now);
    const scl_slot_t *s=&scl_slots[k-1];
    scl_present_saved_charging=p1[SCL_CHARGING];memcpy(&scl_present_saved_power,p1+SCL_POWER,4);
    memcpy(&scl_present_saved_start,X4B(pnat_base,SCL_START),8);memcpy(&scl_present_saved_duration,X4B(pnat_base,SCL_DURATION),4);
    scl_present_open=1;
    float power=0.0f;int lost=0;double start=-1.0;
    if(s->charging && s->start>-0.9999) {
        power=scl_power_at(now-s->start,s->duration,SCL_FULL+scl_delay(),&lost);   /* what a release now would decide */
        if(!lost) start=s->start;
        if(render_rng_in_slot) {int l2=0;scl_ring_count(power,scl_power_at(step-s->start,s->duration,SCL_FULL+scl_delay(),&l2));}
    }
    p1[SCL_CHARGING]=s->charging;memcpy(p1+SCL_POWER,&power,4);
    memcpy(X4B(pnat_base,SCL_START),&start,8);memcpy(X4B(pnat_base,SCL_DURATION),&s->duration,4);
    if(s->charging) InterlockedIncrement64(&scl_presented);
}
/* Slot 1's ring on client 1 for one slot 10 call (header, the ring's clock): the canonical player's power at the frame's
 * display time, X4's own value back after the call. 1 when written. */
static float scl_ring_saved;
static int scl_ring_enter(void) {
    if(!scl_armed || stats.slot!=1 || !pnat_base) return 0;
    const scl_slot_t *s=&scl_slots[0];unsigned char *p1=(unsigned char *)uirep_slot_player(1);double step=0;
    if(!p1 || !s->charging || !(s->start>-0.9999) || !p1[SCL_CHARGING] || !pnat_fn.time || !pnat_fn.time(&step)) return 0;
    int lost=0,l2=0;const double window=SCL_FULL+scl_delay();
    const float power=scl_power_at(scl_display_now(step)-s->start,s->duration,window,&lost);
    if(lost) return 0;
    memcpy(&scl_ring_saved,p1+SCL_POWER,4);memcpy(p1+SCL_POWER,&power,4);
    scl_ring_count(power,scl_power_at(step-s->start,s->duration,window,&l2));
    return 1;
}
static void scl_ring_leave(int entered) {
    unsigned char *p1=entered?(unsigned char *)uirep_slot_player(1):NULL;
    if(p1) memcpy(p1+SCL_POWER,&scl_ring_saved,4);
}
static void scl_present_leave(unsigned char *p1) {
    if(!scl_present_open) return;
    scl_present_open=0;
    p1[SCL_CHARGING]=scl_present_saved_charging;memcpy(p1+SCL_POWER,&scl_present_saved_power,4);
    memcpy(X4B(pnat_base,SCL_START),&scl_present_saved_start,8);memcpy(X4B(pnat_base,SCL_DURATION),&scl_present_saved_duration,4);
}
/* What this client's player sees of its own charge now (a test's eye on the ring): charging, the power shown (slot 1:
 * X4's own reading of the canonical player; slot k: the presentation's rule at the game time now), and the power a release
 * captured now would decide (the same rule; slot 1 by its capture time too). */
static int scl_look(char *out,size_t capacity,unsigned k,double now) {
    if(!scl_armed || k<1 || k>PILOT_SLOTS) return snprintf(out,capacity,"lrs armed=%d",scl_armed);
    const scl_slot_t *s=&scl_slots[k-1];float shown=0.0f,decided=0.0f;int lost=0;
    if(s->charging && s->start>-0.9999) decided=scl_power_at(now-s->start,s->duration,SCL_FULL+scl_delay(),&lost);
    if(k==1) {const unsigned char *p1=uirep_slot_player(1);if(p1) memcpy(&shown,p1+SCL_POWER,4);} else shown=decided;
    return snprintf(out,capacity,"lrs charging=%d shown=%.4f decided=%.4f t=%.3f duration=%.3f window=%.3f",s->charging,(double)shown,(double)decided,
                    s->charging && s->start>-0.9999?now-s->start:-1.0,(double)s->duration,SCL_FULL+scl_delay());
}
/* gate.scan_long(1): after the stock slots and the UI replay, before the first tick. */
static int scl_arm(void) {
    if(scl_armed) return stats.active!=0;   /* an identical re-arm after a loading-UI reload */
    if(!stats.active || stats.issued || GetCurrentThreadId()!=ui_thread) {scl_why="late_or_thread";return 0;}
    if(!pnat_armed || pnat_mode!=PNAT_MODE_STOCK || !uirep_armed || !(uirep_families&UIREP_FAMILY_TRAVEL)) {scl_why="needs_stock_and_travel";return 0;}
    if(!scl_pins()) {scl_why="pins";return 0;}
    memset(scl_slots,0,sizeof(scl_slots));
    scl_starts=scl_sends=scl_lost=scl_cancelled=scl_refused=scl_no_resource=scl_last_tick=0;scl_last_power=0.0f;
    scl_fn.can=(unsigned char(*)(void*,void*))(X4P(SCL_CAN));scl_fn.send=(void(*)(void*))(X4P(SCL_SEND));
    scl_armed=1;scl_why="-";return 1;
}
static void scl_stop(void) {scl_armed=0;memset(scl_slots,0,sizeof(scl_slots));}
static int scl_status(char *out,size_t capacity) {
    char slots[PILOT_SLOTS*48+2]="-";int k=0;   /* a slot's text at its format's widest is 45 bytes; the append never passes the end */
    for(unsigned i=0;i<PILOT_SLOTS && i<pilot_slot_count && (size_t)k+48<=sizeof(slots);i++)
        k+=snprintf(slots+k,sizeof(slots)-(size_t)k,"%s%u:%d%d%d",i?",":"",i+1,scl_mode_on(i+1),scl_slots[i].held,scl_slots[i].charging);
    int n=snprintf(out,capacity,"armed=%d slots=%s starts=%llu sends=%llu lost=%llu cancelled=%llu refused=%llu no_resource=%llu last=%llu/%.4f why=%s delay=%.3f presented=%lld ring=%lld/%lld/%lld/%lld|%lld/%lld",
        scl_armed,slots,(unsigned long long)scl_starts,(unsigned long long)scl_sends,(unsigned long long)scl_lost,(unsigned long long)scl_cancelled,
        (unsigned long long)scl_refused,(unsigned long long)scl_no_resource,(unsigned long long)scl_last_tick,(double)scl_last_power,scl_why,
        scl_delay(),(long long)scl_presented,(long long)scl_ring_frames,(long long)scl_ring_moved,(long long)scl_ring_still,(long long)scl_ring_back,
        (long long)scl_ring_step_moved,(long long)scl_ring_step_still);
    return n>0 && (size_t)n<capacity?n:0;
}
