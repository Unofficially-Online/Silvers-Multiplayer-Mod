/* An animation sequence goes on at the time its stages ended, the same on every client (native_gate_anim_clock, a session
 * default; Windows gate; stop 249). Report: docs/PLAYTEST.md "Big battles: animated parts on one clock".
 *
 * Seen 26 Nov, the showcase's observe battle (two clients on one PC, player 2 on a Terran destroyer's bridge, player 1's
 * fighter beside it, each player in X4's target view of another ship): the destroyer's turret 0xa317a shot at 2,264 on
 * client 1 alone, the first difference of the run (WEAPON_FIRE_RNG shots=, one key). At 2,256 X4's weapon-mode update
 * picked a target for it on client 1 and none on client 2. The pick's arc check reads the turret's launch frame through
 * its skeleton (slot 0x1ec8 = 0x81c960 -> 0xe22b70), and that frame was not the same on the two clients with every joint
 * at rest: (-2.28, 5.34, 7.27) on client 1, (-2.28, 2.37, 3.75) on client 2 at 2,200, client 2's moving to client 1's over
 * the next fifty ticks. The turret's part animation ran on two timelines. ANIM_SET_ROW (the set-state watch below
 * lockstep_anim_listeners.h): client 1 drew the destroyer from the start (its exterior, 250 m away) and its render pass
 * had moved the turret's sequence on long before; client 2 (on the bridge) never drew it, and the simulation moved it on
 * at 2,256, inside the arc check itself (0x80bfdd -> 0x81ca57 -> 0xe22f12 -> 0x74c37a -> 0x1165440 -> 0x1165ee0).
 *
 * What X4 does [static, 9.00]. A sequence (0x90 bytes) holds its queued stages from a start +0x08; its stage at time t
 * (0x1165ee0, the cached sample every reader of an animated part goes through: aim and arc frames, the nav mesh's gather
 * of fences and doors, the render pass) walks the stages, each its length (+0xa0, a float) after the one before. When t is
 * past all of them it asks the sequence's control unit for the next state (vtable slot 6, the call at 0x1165f96; the
 * SequenceControlUnit's is 0x1169f40), and that sets the state (0x116a1f0 -> 0x1165930) starting at the thread's game time
 * TLS+0x300: when the last stage is over, the next one starts when somebody first looks, not when the last one ended.
 * A client that draws the object samples it every frame and goes on at once; one that does not goes on when the
 * simulation first reads it, so from there on the part's pose (a turret's deploy, a bay door, a fence) runs later there.
 *
 * Here the five bytes at 0x1165f91 (xor r8d,r8d; mov dl,1: the call's arguments, inside one 16-byte block) become a jump
 * to a stub on a page near the image. The stub hands the unit, its slot 6 and the end of the finished stages (xmm1 there:
 * the start plus every stage's length, as the walk summed them) to animc_advance, entered as X4's call would be (the
 * return address 0x1165f99 pushed, no frame of the stub's own), which sets the thread's game time to
 * that end for the call and puts it back. So every client, and every sampler on it, goes on at the time the last stage
 * ended: the time a sampler that looked at every instant would have taken, within a frame. A sampler ahead of the
 * simulation (the render samples at its display time, a step ahead in a predicted frame) does not move a sequence on
 * before the game time (GAME_RVA, the same on every client) has reached its end: the sample keeps the last stage. The
 * part's pose becomes a function of the simulation's time alone. Every control unit goes through the same call (sequences, engine jets, cargo
 * fill, fog, highway, look-at).
 * A client's own samples (27 Nov, showcase take crisis1, run 20261127-135009: the regenerate of player 2's frigate 0xa214c
 * on client 1 alone at 8,631, the navmesh part of the digest apart from 8,641). The clock above makes WHEN a sequence goes
 * on the same everywhere, but not WHO moves it on: the first sampler does, and with it everything the step does on the
 * spot: the set-state serves the listeners waiting for the new state (0x116a1f0 -> 0x1169a90: an AnimationTickedEvent per
 * listener, posted at once). At 8,617 client 2's cache build (U::Component::BuildCache, the publication its cameras ask
 * for) sampled the frigate's docking-bay fence 0xa2152: the sequence went on there, and the listener rule
 * (lockstep_anim_listeners.h) held the post (held 7th count 2, last=8617:7:f41e19606ad467c9), so the fence's
 * DockingBayFenceStateListener kept waiting for a state client 2 had already reached. At 8,629 the simulation's sample (the
 * fence's physics shape, XPhys::Body_UpdateShape 0xbff80 -> 0xc6580 -> GetNodeTransform 0x74c2d0 -> 0x1165440 -> 0x1165ee0)
 * moved it on on client 1 only, which served the listener (ANIM_SERVED_ROW on client 1 alone, frames 116a2d3 116a03b
 * 1165f99 1165481 74c37a c6609 c2efe bffbc) and its handler 0x116e660 asked for the frigate's rebuild (0x75b440, call
 * 0x116e7e1); client 2 had nothing left to move on.
 * So a SequenceControlUnit (slot 6 0x1169f40) with a listener waiting for the state it goes on to (its next state
 * [unit+0x30] against each waiting listener's slot 0x11b0, the first words as 0x1169a90 compares them; listeners waiting for
 * another state do not count: rooms, 27 Nov, player 2's transporter, moved on by its player's own click, has those) does not
 * go on in what a client draws (the render pass, a camera event, a cache build on the stack;
 * animl_local_context; a player's own presentation scope, UI Move, view calls and dispatch are that player's code, as
 * player 1's runs unscoped: rooms, 27 Nov, player 2's transporter menu did not open while the presentation scope was held
 * too): the sample keeps the last stage (as the clock's ahead rule does) and the simulation's next sample
 * moves it on, at the stages' end, on every client in the same tick, and serves its listeners there (local=). A unit
 * without waiting listeners goes on as before: nothing the simulation hears happens at its step, the clock alone makes
 * its pose a function of the game time, and a part only a client draws (a radar dish's loop) keeps moving.
 * A held sample must not leave its answer in the sequence's cache (+0x60 the stage, +0x68 its time; the sample returns the
 * cached stage for a time within 1e-7 of +0x68 without walking): a simulation sample at the same game time later in the
 * tick (a cache build at the frame's own time, a render a step ahead at the next tick's time) would get the held answer
 * and not go on there while a peer that sampled nothing goes on. Both holds set +0x68 to +infinity: no hit and no store
 * (the sample stores only a time above +0x68) until the next set-state, whose stage queue 0x1165930 puts -1 there.
 * 0x1165ee0 is the only reader of +0x68 (the queue the only other writer). The stub hands the sequence (rdi there) too.
 * Not here: the Linux gate (no twin yet: a mixed session leaves this off).
 * Pins (refuse the arming): the sample function with its original site bytes, the control unit's slot 6, the set-state
 * and the stage queue, the four places that take the time. Installed before the snapshot load (CAS of the five bytes);
 * every gate tick checks the site (stop 249, why site_lost); the stop restores by CAS. Status ANIM_CLOCK. */
#define ANIMC_STOP_REASON 249u
#define ANIMC_SAMPLE 0x1165ee0u          /* a sequence's stage at time t (the cached sample) */
#define ANIMC_SAMPLE_SIZE 0x16au
#define ANIMC_SAMPLE_SHA "431c0b83746871eecc329327a4bcb250ef4593ac8e5a79b744b9474304fec8f5"
#define ANIMC_SITE 0x1165f91u            /* xor r8d,r8d; mov dl,1 before call [rax+0x30] at 0x1165f96 */
#define ANIMC_BACK 0x1165f99u            /* after that call: test al,al */
#define ANIMC_PAGE 0x1000u
/* The stub leaves no frame of its own: it pushes the return address X4's own call pushes (0x1165f99, inside the sample
 * function) and jumps to the handler, which returns there. A stack walk from inside the advance (the listeners' serving
 * asks for the scope and the cache build up the stack, lockstep_anim_listeners.h; the view triggers, lockstep_view_points.h)
 * sees exactly X4's frames. bs8 called the handler from the page, and every ANIM_SET_ROW of an advance ended at 0x116a03b;
 * bs9's unwind entry for the page (RtlAddFunctionTable, found by RtlLookupFunctionEntry) did not help
 * RtlCaptureStackBackTrace, which still stopped there (P7, 27 Nov). */
#define ANIMC_STUB_AT 0x20u
static const unsigned char animc_site_original[5]={0x45,0x33,0xc0,0xb2,0x01};
static const struct {unsigned rva,size;const char *sha;} animc_pins_list[]={
    {0x1169f40u,0x11fu,"11c942560e4ed48c37359c5a7ad7a2f1ec93fc2d6e3f84adf0897e0e004626bc"},   /* SequenceControlUnit slot 6 */
    {0x116a1f0u,0xf0u,"da33857741236e436b681519d58ec49f58a6c48f3a9ec4e6b7ff220cf7b9db61"},    /* set-state */
    {0x1165930u,0x130u,"f18898aa0c4f3b552327df91ccb5c146719c394d3c5d1052e9523bde14c5a151"}};  /* the stage queue */
typedef unsigned char (*animc_unit_fn)(void *unit,unsigned char next,void *unused);
#define ANIMC_SEQ_SLOT6 0x1169f40u       /* the SequenceControlUnit's slot 6 (pinned below) */
#define ANIMC_UNIT_WAIT_BEGIN 0x40u      /* a SequenceControlUnit's waiting listeners (lockstep_anim_listeners.h) */
#define ANIMC_UNIT_WAIT_END 0x48u
#define ANIMC_SEQ_CACHED_TIME 0x68u      /* the sequence's cached sample: its time */
#define ANIMC_UNIT_NEXT 0x30u            /* a SequenceControlUnit's next state (slot 6 sets it and clears this) */
#define ANIMC_LISTENER_STATE_SLOT 0x11b0u /* an animation state listener's state (0x1169a90 reads it) */
static unsigned animl_local_context(void);   /* lockstep_anim_listeners.h: what a client draws samples it (render, camera, cache build) */
static int animc_armed,animc_installed;
static const char *animc_why="-",*animc_check_why="-";
static unsigned char *animc_page;
static unsigned char animc_patched[5];
static volatile LONG64 animc_calls,animc_earlier,animc_later,animc_same,animc_native,animc_held,animc_local;
static unsigned (*animc_local_test)(void);   /* tests: the context */
/* ANIM_CLOCK_HOLD_ROW (rows only, nothing changed by them): a held sample of a sequence with listeners waiting, the first of
 * each (unit, end) pair: tick, kind (l: what a client draws, a: ahead of the game time), the context, the owner's runtime ID
 * ([[unit+8]+0x58]), the listeners' count and first four classes, eight X4 frames. 4,096 rows a session at most. */
#define ANIMC_HOLD_RING 4096u
#define ANIMC_HOLD_RECENT 64u
typedef struct {uint64_t tick,owner,end_bits;uint32_t kind,context,count,classes[4],frames[8];} animc_hold_row;
static animc_hold_row *animc_hold_ring;static volatile LONG64 animc_hold_rows;
static struct {void *unit;uint64_t end_bits;} animc_hold_recent[ANIMC_HOLD_RECENT];static unsigned animc_hold_next;
static CRITICAL_SECTION animc_hold_lock;static volatile LONG animc_hold_lock_ready;
static int animc_local_rule=1;               /* 1 ('any', the default): a client's own sample of a unit with waiting listeners is held;
                                                 2 ('next', a comparison): only when one waits for the unit's next state; 0 ('ends'): the clock alone */
/* The thread's game time (TLS+0x300), NULL before X4 set the thread up (its +0x10). Tests replace it. */
static double *animc_now_native(void) {
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    unsigned char *block=tls?(unsigned char*)tls[0]:NULL;
    return block && block[0x10]?(double*)(block+0x300):NULL;
}
static double *(*animc_now)(void)=animc_now_native;
/* The simulation's game time (the timer's, GAME_RVA: the same on every client at a tick, whatever thread asks). Tests replace it. */
static double animc_game_native(void) {return *(volatile double*)(image+GAME_RVA);}
static double (*animc_game)(void)=animc_game_native;
/* A held sample: the sequence's cached answer is not kept (see above). */
static void animc_uncache(unsigned char *sequence) {
    if(!sequence) return;
    const double never=INFINITY;
    memcpy(sequence+ANIMC_SEQ_CACHED_TIME,&never,8);
}
/* Whether a listener waits for the state the unit goes on to: the unit's next state [unit+0x30] (what slot 6 sets, 0x1169f40)
 * against each waiting listener's state (its slot 0x11b0, as 0x1169a90 compares them: the states' first words). */
typedef const uint64_t *(*animc_listener_state_fn)(void *listener);
static int animc_waits_for_next(void *unit) {
    const unsigned char *next=NULL;void **begin=NULL,**end=NULL;uint64_t want=0;
    if(!read_local((unsigned char*)unit+ANIMC_UNIT_NEXT,&next,8) || !next || !read_local(next,&want,8)) return 0;
    if(!read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_BEGIN,&begin,8) || !read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_END,&end,8) ||
       begin==end || end<begin || end-begin>256) return 0;
    for(void **at=begin;at<end;at++) {
        void *listener=NULL;unsigned char *vt=NULL;animc_listener_state_fn state_of=NULL;uint64_t has=0;
        if(!read_local(at,&listener,8) || !listener || !read_local(listener,&vt,8) || !vt || !read_local(vt+ANIMC_LISTENER_STATE_SLOT,&state_of,8) ||
           !state_of) continue;
        const uint64_t *state=state_of(listener);
        if(state && read_local(state,&has,8) && has==want) return 1;
    }
    return 0;
}
/* A SequenceControlUnit with listeners waiting, sampled by what a client draws: it does not go on there (rule 'any').
 * Rule 'next' (a comparison only) holds it only when a listener waits for the unit's next state: not enough, a state
 * with an unconditional transition goes on at once in the same set-state (0x116a060 -> 0x1169dd0 -> slot 6), so the
 * listener of the state after it is served in what the client draws (takes cap0 and cap2, 28 Nov, ANIM_LISTENERS held
 * 7th count 4 and 10 on one client, local=0); a transition also posts the state's events (0x999120) and may draw a
 * weighted target (0x4759e0 -> 0x14ddf70). */
static int animc_local_hold(void *unit,uint64_t fn) {
    if(!animc_local_rule || !unit || fn!=(uint64_t)(uintptr_t)(image+ANIMC_SEQ_SLOT6)) return 0;
    if(animc_local_rule==2) {if(!animc_waits_for_next(unit)) return 0;}
    else {
        void *begin=NULL,*end=NULL;
        if(!read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_BEGIN,&begin,8) || !read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_END,&end,8) ||
           begin==end) return 0;
    }
    return (animc_local_test?animc_local_test():animl_local_context())!=0;
}
/* A held sample's row (see ANIM_CLOCK_HOLD_ROW). Listeners are read only when they wait. */
static void animc_hold_note(void *unit,uint64_t fn,uint64_t end_bits,unsigned kind,unsigned context) {
    if(!animc_hold_ring || !unit || fn!=(uint64_t)(uintptr_t)(image+ANIMC_SEQ_SLOT6)) return;
    void **begin=NULL,**end=NULL;
    if(!read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_BEGIN,&begin,8) || !read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_END,&end,8) || begin==end) return;
    if(InterlockedCompareExchange64(&animc_hold_rows,0,0)>=(LONG64)ANIMC_HOLD_RING || !InterlockedCompareExchange(&animc_hold_lock_ready,0,0)) return;
    EnterCriticalSection(&animc_hold_lock);
    for(unsigned i=0;i<ANIMC_HOLD_RECENT;i++) if(animc_hold_recent[i].unit==unit && animc_hold_recent[i].end_bits==end_bits) {LeaveCriticalSection(&animc_hold_lock);return;}
    animc_hold_recent[animc_hold_next].unit=unit;animc_hold_recent[animc_hold_next].end_bits=end_bits;animc_hold_next=(animc_hold_next+1u)%ANIMC_HOLD_RECENT;
    LeaveCriticalSection(&animc_hold_lock);
    animc_hold_row r;memset(&r,0,sizeof(r));
    r.tick=*(volatile uint64_t*)&stats.issued;r.kind=kind;r.context=context;r.end_bits=end_bits;
    unsigned char *timeline=NULL;if(read_local((unsigned char*)unit+8,&timeline,8) && timeline) read_local(timeline+0x58,&r.owner,8);
    r.count=(uint32_t)(end-begin);
    for(unsigned i=0;i<4 && begin+i<end;i++) {
        void *listener=NULL;uintptr_t vt=0;
        if(read_local(begin+i,&listener,8) && listener && read_local(listener,&vt,8) && vt>=(uintptr_t)image && vt<(uintptr_t)image+0x6fa9000u)
            r.classes[i]=(uint32_t)(vt-(uintptr_t)image);
    }
    void *frames[24];const USHORT got=unwind_capture(0,24,frames,NULL);
    for(USHORT i=0,k=0;i<got && k<8;i++) {const uintptr_t f=(uintptr_t)frames[i];if(f>=(uintptr_t)image && f<(uintptr_t)image+0x6fa9000u) r.frames[k++]=(uint32_t)(f-(uintptr_t)image);}
    const LONG64 at=InterlockedIncrement64(&animc_hold_rows)-1;
    if(at<(LONG64)ANIMC_HOLD_RING) animc_hold_ring[at]=r;
}
/* The stub's target, on whatever thread samples: the unit's slot 6 with the thread's game time at the end of the finished
 * stages for the call. Returns the slot's answer in al. sequence: the sampled sequence (the sample's rdi). */
static uint64_t animc_advance(void *unit,unsigned char *sequence,uint64_t fn,uint64_t end_bits) {
    const animc_unit_fn next=(animc_unit_fn)(uintptr_t)fn;
    double end;memcpy(&end,&end_bits,8);
    double *now=animc_installed?animc_now():NULL;
    InterlockedIncrement64(&animc_calls);
    if(!now || !isfinite(end)) {InterlockedIncrement64(&animc_native);return next(unit,1,NULL);}
    /* A sampler ahead of the simulation (the render's display time, a prediction): the sequence is not over yet for the
     * simulation, so it does not go on; the sample shows its last stage, and the first sample once the game time has
     * reached the end goes on, at the end. */
    const double game=animc_game();
    if(isfinite(game) && end>game) {InterlockedIncrement64(&animc_held);animc_uncache(sequence);animc_hold_note(unit,fn,end_bits,'a',0);return 0;}
    /* Listeners wait on it and this is a client's own sample: the simulation's sample goes on, on every client. */
    if(animc_local_hold(unit,fn)) {
        InterlockedIncrement64(&animc_local);animc_uncache(sequence);
        if(animc_hold_ring) animc_hold_note(unit,fn,end_bits,'l',animc_local_test?animc_local_test():animl_local_context());
        return 0;
    }
    const double saved=*now;
    if(end==saved) {InterlockedIncrement64(&animc_same);return next(unit,1,NULL);}
    InterlockedIncrement64(end<saved?&animc_earlier:&animc_later);
    unsigned char r=0;
    __try {*now=end;r=next(unit,1,NULL);}
    __finally {*now=saved;}
    return r;
}
/* movq r9,xmm1; mov r8,[rax+0x30]; mov rdx,rdi; mov r10,back; push r10; mov rax,animc_advance; jmp rax (36 bytes, no frame) */
static unsigned animc_write_stub(unsigned char *p,const void *handler,const void *back) {
    static const unsigned char head[12]={0x66,0x49,0x0f,0x7e,0xc9, 0x4c,0x8b,0x40,0x30, 0x48,0x89,0xfa};
    unsigned n=0;
    memcpy(p+n,head,sizeof(head));n+=sizeof(head);
    p[n++]=0x49;p[n++]=0xba;memcpy(p+n,&back,8);n+=8;
    p[n++]=0x41;p[n++]=0x52;
    p[n++]=0x48;p[n++]=0xb8;memcpy(p+n,&handler,8);n+=8;
    p[n++]=0xff;p[n++]=0xe0;
    return n;
}
static int animc_pins(void) {
    unsigned char copy[ANIMC_SAMPLE_SIZE];
    if(!read_local(image+ANIMC_SAMPLE,copy,sizeof(copy))) {pin_failed_rva=ANIMC_SAMPLE;return 0;}
    if(memcmp(copy+(ANIMC_SITE-ANIMC_SAMPLE),animc_site_original,sizeof(animc_site_original))) {pin_failed_rva=ANIMC_SITE;return 0;}
    if(!hash_ok(copy,sizeof(copy),ANIMC_SAMPLE_SHA)) {pin_failed_rva=ANIMC_SAMPLE;return 0;}
    for(unsigned i=0;i<sizeof(animc_pins_list)/sizeof(*animc_pins_list);i++)
        if(!hash_ok(image+animc_pins_list[i].rva,animc_pins_list[i].size,animc_pins_list[i].sha)) {pin_failed_rva=animc_pins_list[i].rva;return 0;}
    /* the five bytes and the call after them lie in one 16-byte block */
    if(((ANIMC_SITE+4u)&~15u)!=(ANIMC_SITE&~15u)) {pin_failed_rva=ANIMC_SITE;return 0;}
    return 1;
}
static unsigned char *animc_alloc_page(void) {
    uintptr_t at=(uintptr_t)(image+ANIMC_SITE)&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),ANIMC_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(image+ANIMC_SITE+5);
            if(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* The stub and the site (CAS of the five bytes). 0 refused, nothing written at the site. */
static int animc_install(void) {
    if(animc_installed) return 1;
    if(!animc_page) animc_page=animc_alloc_page();
    if(!animc_page) {animc_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(animc_page,ANIMC_PAGE,PAGE_READWRITE,&old)) {animc_why="page";return 0;}
    memset(animc_page,0xcc,0x200);animc_write_stub(animc_page+ANIMC_STUB_AT,(const void*)animc_advance,image+ANIMC_BACK);
    if(!VirtualProtect(animc_page,ANIMC_PAGE,PAGE_EXECUTE_READ,&ignored)) {animc_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),animc_page,ANIMC_PAGE);
    const int32_t rel=(int32_t)((intptr_t)(animc_page+ANIMC_STUB_AT)-(intptr_t)(image+ANIMC_SITE+5));
    animc_patched[0]=0xe9;memcpy(animc_patched+1,&rel,4);
    animc_installed=1;   /* before the site: a sample that reaches the stub already takes the end */
    if(!view_cas_bytes(ANIMC_SITE,animc_site_original,animc_patched,5)) {animc_installed=0;animc_why="site";return 0;}
    return 1;
}
static void animc_uninstall(void) {
    if(!animc_installed) return;
    if(!view_cas_bytes(ANIMC_SITE,animc_patched,animc_site_original,5)) {animc_why="restore";return;}
    animc_installed=0;   /* the stub stays on its page: a thread inside it finishes there */
}
/* Every gate tick (lockstep_gate.c, stop 249). */
static int animc_check(void) {
    if(!animc_installed) return 1;
    unsigned char now[5];
    if(read_local(image+ANIMC_SITE,now,5) && !memcmp(now,animc_patched,5)) return 1;
    if(!strcmp(animc_check_why,"-")) animc_check_why="site_lost";
    return 0;
}
/* gate.anim_clock([rule]): before the snapshot load and the first admitted frame, on the UI thread; 1 armed. local_rule 1 (the
 * default, 'any') holds a client's own sample of a unit with waiting listeners, 2 ('next') only of one with a listener
 * waiting for its next state, 0 ('ends', for a comparison) the clock alone. */
static int animc_arm(int local_rule) {
    if(local_rule<0 || local_rule>2) {animc_why="rule";return 0;}
    if(animc_installed) return stats.active!=0 && animc_local_rule==local_rule;
    animc_local_rule=local_rule;
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {animc_why="late";return 0;}
    if(!animc_pins()) {animc_why="pins";return 0;}
    if(!InterlockedCompareExchange(&animc_hold_lock_ready,0,0)) {InitializeCriticalSection(&animc_hold_lock);InterlockedExchange(&animc_hold_lock_ready,1);}
    if(!animc_hold_ring) animc_hold_ring=calloc(ANIMC_HOLD_RING,sizeof(*animc_hold_ring));
    if(!animc_install()) return 0;
    animc_armed=1;return 1;
}
static int animc_hold_row_text(uint64_t index,char *out,size_t cap) {
    const LONG64 count=InterlockedCompareExchange64(&animc_hold_rows,0,0);
    if(!animc_hold_ring || index>=(uint64_t)(count<(LONG64)ANIMC_HOLD_RING?count:(LONG64)ANIMC_HOLD_RING)) return 0;
    const animc_hold_row r=animc_hold_ring[index];unsigned klass=WORLD_KEY_NONE;const uint64_t key=r.owner?world_identity_key(r.owner,&klass):0;
    double end;memcpy(&end,&r.end_bits,8);
    const int n=snprintf(out,cap,"index=%llu tick=%llu kind=%c context=%u key=%016llx klass=%u end=%.4f listeners=%u classes=%x,%x,%x,%x frames=%x,%x,%x,%x,%x,%x,%x,%x",
                         (unsigned long long)index,(unsigned long long)r.tick,(char)r.kind,r.context,(unsigned long long)key,klass,end,r.count,
                         r.classes[0],r.classes[1],r.classes[2],r.classes[3],r.frames[0],r.frames[1],r.frames[2],r.frames[3],r.frames[4],r.frames[5],
                         r.frames[6],r.frames[7]);
    return n>0 && (size_t)n<cap?n:0;
}
static int animc_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d calls=%lld earlier=%lld later=%lld same=%lld native=%lld held=%lld local=%lld rule=%s why=%s check=%s",
                         animc_installed,(long long)animc_calls,(long long)animc_earlier,(long long)animc_later,(long long)animc_same,
                         (long long)animc_native,(long long)animc_held,(long long)animc_local,animc_local_rule==2?"next":animc_local_rule?"any":"ends",animc_why,animc_check_why);
    return n>0 && (size_t)n<capacity?n:0;
}
