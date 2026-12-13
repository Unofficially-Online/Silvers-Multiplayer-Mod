/* Determinism fix, DEFAULT OFF: native_gate_body_pose = 'sim' | 'observe' (Windows only).
 *
 * reg-tour21 (tour, 2 clients; reg-tour19wd/20 alike, the values bit-identical per client): client 2's slot ship 176ad5
 * dies at 2465 (U::LinearDecelerationController, start time 89.216333, lockstep_wreck_watch.h) and has no physics body
 * from 2466 (attention 2). At 2492 attention 7 makes its two bodies (records +0x260, +0x268) and of the 683 bodies new
 * in that step only these two have PHYSICS_BODY 'pre' states that differ between the clients, in position and
 * rotation; a bullet's impulse that step (0xd528f0 -> 0x51b050 AddImpulse -> 0xbf230 -> LDC slot 22) turns that into
 * different angular velocities (the WRECK rows' writer; relay mismatch from 2492). Each body sits on the LDC's closed
 * form at a stale game time, not at the frame's 90.149667: client 1 at 89.249667 (start + 1 tick, tick 2465's time),
 * client 2 at 89.316333 (start + 3 ticks, 2467's): rotations 1.7336 and 5.1668 degrees from the start rotation, as
 * |w| (tau - tau^2/2D) gives for those tau, centres of mass within 0.3 mm of one body-fixed offset.
 * The pose comes from U::Destructible::CreateBody 0x51b730 (from CreatePhysicsBodies 0x51bb90, ShipSmall slot 904,
 * e.g. on the attention change 0x51aa10). The matrix it hands XPhys::CreateBodyRecord 0xbe550 is either
 * U::Component::GetTransformRelativeTo 0x3db8a0(component, m, TLS game time +0x300, space, 0) at 0x51b820 (view-cache
 * flag 0x40000 set, or no class-0xf ancestor in the space's cached parent chain), or 0x3dde10(component, m, space, 0)
 * at 0x51b975: the composition from each link's PUBLISHED view-cache pose block (object+0xe0+[0x38f4ee0 on the
 * MoveWorker]*0x80, +0x28; on a miss the link's own transform at the TLS time). For an object that no step moves, that
 * block holds the pose of its last publication, which each client made at another tick, so each client creates the
 * body where its own last publication left the wreck.
 *
 * 'sim': the call at 0x51b975 goes through a stub. On the MoveWorker in an admitted frame it becomes 0x3db8a0(component,
 * m, the MoveWorker's game time TLS+0x300, space, 0): CreateBody's own other branch, the composition up the live parent
 * chain (+0x70) from each link's own transform (slot 0x1440; the LDC's closed form) at the frame's time, the same on
 * every client (diverted=). The native call still runs, into a copy, for the comparison (differs=: the bodies this
 * changes). Native call (counted): outside an admitted frame or the gate (outside=), a flag argument or a == b
 * (trivial=), another thread (other=). 'observe' computes both and keeps the native result.
 * Rows (BODY_POSE_ROW): calls where the two results differ (kind=sim or observe) and every call off the MoveWorker in an
 * admitted frame (kind=other); at most 256 per tick (dropped=). Keys are portable (saved or created ID of the component
 * or its nearest keyed ancestor; the space likewise), ctrl= the component's controller vtable RVA, sim= the result at
 * the frame's time, native= the published-view result.
 * Fail closed: pins of CreateBody (.pdata extent), 0x3dde10 and 0x3db8a0; the site must hold its original rel32; an
 * unreadable or uninitialised TLS time or an exception in the composition counts a failure (that call runs natively).
 * The site is swapped by CAS, other modules' pins see the original bytes (lockstep_gate.c fp_patch_view), owned and
 * failure-free every gate tick (stop reason 181), restored at stop.
 *
 * Second site, an NPC's greeting (5 Dec, a friend's busy save, 2 clients, player 1 walking in its yacht's cockpit among
 * the crew): from 1328 the shared runtime ID word parted, client 1 one cue Meet_Greet_Request (and its UseCase, two
 * MoveWorker IDs) ahead, a greeting on player 1's own client only. What X4 does [F, 9.00]: NPC::Move 0x6bc420 (vfunc
 * 674, on the MoveWorker) runs, each time the NPC's idle timer +0x5d8 is due and its +0x4fa is clear, 0x6c5690 (call at
 * 0x6bc6f9): with an animation state (+0x5a0), X4's own player on foot (Player+0x6ab8 the "none" position) and the NPC's
 * attention +0x1ec at least 10, it asks 0x3dde10(player, m, npc, 0) at 0x6c579d for the player in the NPC's frame and,
 * within a distance and inside the NPC's view cone with the player facing it, posts an U::ObjectSignalledEvent at once
 * (0x9cb6f0, PostEvent 0x99a3f0 at 0x6c5985, immediate: 0x99a4ed -> 0x99c5b0 -> 0x9cb930 -> md: Meet_Greet_Request). The
 * timer, the draws (lockstep_move_rng.h), the attention and the animation plays (lockstep_character_play.h) agree on
 * the clients [F: MOVE_RNG npc calls, ATTENTION_ALL, CHARACTER_PLAY equal]; the pose does not: 0x3dde10 composes each
 * link from the published view cache, which client 1 renders around its own player and client 2 does not, so a test
 * at its threshold answered on one client only. The call at 0x6c579d goes through the same stub logic: on the MoveWorker
 * in an admitted frame the player's transform in the NPC's frame is 0x3db8a0's at the frame's time, the same on every
 * client. Pins: 0x6c5690's head through its first test (0x78 bytes) and the site's window (0x20 bytes from 0x6c5793),
 * both without references across the hotfix's segments (the same bytes in 634655). Status sites=create:D/F,greet:D/F
 * (diverted/differing per site), rows site=.
 *
 * Third site, NPC to NPC (the same save's rerun with the second site, d2pg, 5 Dec: still parted at 1328, the cue's
 * stack the player branch's post 0x6c598a, all 54 greeting tests diverted on both clients). 0x6c5690's other branch
 * [F, 9.00]: the player farther than the greeting distance but within twice the option +0x6100 of [0x6cf1538], the NPC
 * in a room (an ancestor of class 0x54), it walks the room's other NPCs; for each one whose published view cache flags
 * (+0x11c of its bank, 0x10000: connected) are set and whose +0x4fa is clear it asks 0x3dde10(other, m, npc, 0) at
 * 0x6c5c90 and, within 5 m, the other inside the NPC's 30-degree cone and facing it, posts the same event for that
 * other (0x99a3f0 at 0x6c5ea8) and sets the other's idle timer (0x6a0d90). That call goes through the stub too (site
 * npc; pin: the 0x20 bytes from 0x6c5c83, the same in 634655). Rows: a greeting site's call whose answer is within
 * BPOSE_NEAR metres gets a row even when both answers agree (kind=near), so a split's call can be compared between the
 * clients (sim= the answer X4 took).
 *
 * The same branch's view word test (meetpose, 3 Dec, the action test rooms --apart): the other NPC's published flag at
 * 0x6c5c3f (test dword [bank*0x80 + other + 0x11c], 0x10000) is the publish's (0x3d46b0) copy of the live byte +0xd1, in
 * the bank UniverseFrameUpdate rotates once per frame, after the frame's step if it had one: whether a step reads what
 * the step before wrote depends on how this client's frames fell between the steps. 'sim' swaps the test for the live
 * byte: the ten bytes after its opcode (0x6c5c40, one 16-byte block, one CAS) become test dword [rdi+0xd0], 0xff00; nop
 * (the byte +0xd1, the same flags for the je after it). 'observe' leaves the test alone. Status active= (swapped) and
 * active_differs= (npc calls whose other's published bit and live byte disagree; the published one read as the stock
 * code does: TLS+0x314 picks 0x38f4ee0 or 0x38f4eb4).
 *
 * Asteroid mining (12 Dec, step 35398): eight shared MiningNode constructors on the host, seven on the peer.
 * Asteroid::Move calls the node builder 0x36e990. Its surface picker 0x6e6c40 converts the asteroid's candidate
 * point and direction to the physics scene's frame using the published pose at 0x6e6e3f. The scene query at
 * 0x6e6f30 can then miss the asteroid. Only a hit consumes the size draw and contributes a node. Use the same
 * simulation-time transform as CreateBody for this query. Leave the candidate sequence, intersection test,
 * node creation, shared IDs and their digest alone. Pin both the builder's call and the picker's pose call. */
#define BPOSE_CREATE 0x51b730u        /* U::Destructible::CreateBody */
#define BPOSE_CREATE_SIZE 0x45au
#define BPOSE_CREATE_SHA "0bb67cf7e7bcb025d298191a4afef4d16004f33a30ab31b7f0b7dc99225f76dc"
#define BPOSE_SITE 0x51b975u          /* call 0x3dde10(component, m, space, 0): the view-cache branch */
#define BPOSE_GREET 0x6c5690u         /* an NPC's greeting test (from NPC::Move 0x6bc6f9) */
#define BPOSE_GREET_HEAD_SIZE 0x78u   /* its head through the first test (cmp byte [rax+0x371],0) */
#define BPOSE_GREET_HEAD_SHA "76178635458e8ed88717e99ee08a4d402439312a9c2f34beb4779951e5bb7ab9"
#define BPOSE_GREET_SITE 0x6c579du    /* call 0x3dde10(player, m, npc, 0): the player in the NPC's frame */
#define BPOSE_GREET_CALL 0x6c5793u    /* xor r9d,r9d; mov r8,r15; lea rdx,[rbp]; call 0x3dde10; ... */
#define BPOSE_GREET_CALL_SIZE 0x20u
#define BPOSE_GREET_CALL_SHA "31f26726a773b9b8fb655babed9dc49091cc2915d7756f3d7f1d543415dc5b96"
#define BPOSE_NPC_SITE 0x6c5c90u      /* call 0x3dde10(other, m, npc, 0): another NPC of the room in this NPC's frame */
#define BPOSE_NPC_CALL 0x6c5c83u      /* xor r9d,r9d; mov r8,r15; lea rdx,[rbp-0x70]; mov rcx,rdi; call 0x3dde10; ... */
#define BPOSE_NPC_CALL_SIZE 0x20u
#define BPOSE_NPC_CALL_SHA "1d7a38b2d44b6a1c25bacd6f1fcda10174f9d3719cbd4eb287f9d8847cb0bfe0"
#define BPOSE_MINING_SITE 0x6e6e3fu
#define BPOSE_MINING_CALL 0x6e6e2eu
#define BPOSE_MINING_CALL_SIZE 0x16u
#define BPOSE_MINING_CALL_SHA "3f591e277b302b9dd5665a89dde632a8d663e0ab1e7a5da1869d1a2a907267a3"
#define BPOSE_MINING_PICK 0x36eb76u
#define BPOSE_MINING_PICK_SIZE 0x1bu
#define BPOSE_MINING_PICK_SHA "f7d0b74f5d0674392b22314a3de4a40a5d4f3eb1b67a0bdac8893dca430a1318"
#define BPOSE_ACTIVE 0x6c5c40u        /* the view word test's bytes after its opcode (0x6c5c3f: f7) */
#define BPOSE_ACTIVE_SIZE 10u
#define BPOSE_LIVE_ACTIVE 0xd1u       /* the byte the publish copies into the view word's 0x10000 */
#define BPOSE_VIEW_WORD 0x11cu        /* object+0xe0+bank*0x80+0x3c */
#define BPOSE_VIEW_MOVEWORKER 0x38f4ee0u  /* the MoveWorker's bank index (TLS+0x314 set) */
#define BPOSE_VIEW_FRAME 0x38f4eb4u   /* g_ComponentViewCacheIndex (other threads) */
static const unsigned char bpose_active_original[BPOSE_ACTIVE_SIZE]={0x84,0x38,0x1c,0x01,0,0,0,0,0x01,0};   /* [rax+rdi+0x11c], 0x10000 */
static const unsigned char bpose_active_patched[BPOSE_ACTIVE_SIZE]={0x87,0xd0,0,0,0,0,0xff,0,0,0x90};       /* [rdi+0xd0], 0xff00; nop */
#define BPOSE_NEAR 10.0f              /* a greeting site's call within this many metres (either answer) gets a row */
#define BPOSE_SITES 4u
enum {BPOSE_SITE_CREATE=0,BPOSE_SITE_GREET=1,BPOSE_SITE_NPC=2,BPOSE_SITE_MINING=3};
/* Each site: its call's address, name, and the pins that must match before it is swapped (0 size: none). */
static const struct {uint32_t site;const char *name;uint32_t pin[2],pin_size[2];const char *pin_sha[2];} bpose_sites[BPOSE_SITES]={
    {BPOSE_SITE,"create",{BPOSE_CREATE,0},{BPOSE_CREATE_SIZE,0},{BPOSE_CREATE_SHA,NULL}},
    {BPOSE_GREET_SITE,"greet",{BPOSE_GREET,BPOSE_GREET_CALL},{BPOSE_GREET_HEAD_SIZE,BPOSE_GREET_CALL_SIZE},{BPOSE_GREET_HEAD_SHA,BPOSE_GREET_CALL_SHA}},
    {BPOSE_NPC_SITE,"npc",{BPOSE_GREET,BPOSE_NPC_CALL},{BPOSE_GREET_HEAD_SIZE,BPOSE_NPC_CALL_SIZE},{BPOSE_GREET_HEAD_SHA,BPOSE_NPC_CALL_SHA}},
    {BPOSE_MINING_SITE,"mining",{BPOSE_MINING_PICK,BPOSE_MINING_CALL},{BPOSE_MINING_PICK_SIZE,BPOSE_MINING_CALL_SIZE},
        {BPOSE_MINING_PICK_SHA,BPOSE_MINING_CALL_SHA}}};
#define BPOSE_TLS_INIT 0x10u
#define BPOSE_TLS_TIME 0x300u
#define BPOSE_RING 4096u
#define BPOSE_ROWS_PER_TICK 256u
#define BPOSE_STOP_REASON 181u        /* 180 path transforms */
enum {BPOSE_OFF,BPOSE_SIM,BPOSE_OBSERVE};
enum {BPOSE_ROW_SIM,BPOSE_ROW_OBSERVE,BPOSE_ROW_OTHER,BPOSE_ROW_NEAR};
static ptf_hier_fn bpose_hier_native;    /* tests only: replaces 0x3dde10 */
static ptf_gtr_fn bpose_gtr_native;      /* tests only: replaces 0x3db8a0 */
static unsigned char *bpose_test_tls;    /* tests only: the calling thread's TLS block */
static int bpose_mode,bpose_installed,bpose_restored,bpose_done,bpose_active_done;   /* done: every site swapped (the view covers them); active_done: the view word test too */
static volatile LONG bpose_active;
static unsigned char *bpose_page;          /* site i's stub at +0x10*i */
static const char *bpose_stage="idle";
static volatile LONG64 bpose_calls,bpose_outside,bpose_trivial,bpose_other,bpose_diverted,bpose_differs,bpose_failures,
    bpose_rows,bpose_dropped,bpose_tick_rows,bpose_active_differs;
static volatile LONG64 bpose_site_diverted[BPOSE_SITES],bpose_site_differs[BPOSE_SITES];
static double bpose_last_time;
typedef struct {volatile LONG64 ready;uint64_t tick;unsigned kind,site;ptf_ref_t a,b;uint32_t ctrl_vt;double time;
    float sim[16],native[16];} bpose_row_t;
static bpose_row_t *bpose_ring;
static int bpose_on(void) {return InterlockedCompareExchange(&bpose_active,0,0)!=0;}
/* A medium freighter coming off a dock (12 Dec, first unequal motion sample at 82). The two clients
 * completed the same undock at 30 with identical poses, orders and engine data. At that step the
 * ship's local list of dock contacts (+0xbb8) had either zero or one entry. Its flight parameters
 * then got either the unrestricted 150.289 m/s or the dock's 50 m/s, on all three agent copies.
 * Motion differed from 32. The limit is decided by 0x7dae80 for the whole parameter build (0x7daf30).
 * While constructing navigation, 0x6e0160 still has the old UndockMovementController on the ship.
 * Use that shared state as evidence the ship is in the dock area. Keep the list, every real contact,
 * X4's boost / travel exceptions and the configured limit. The first navigation upkeep refreshes
 * the two pathing slots one step later (30 -> 31), and the working copy follows at 32. Bridge
 * that step until the steering model has taken the order. On subsequent refreshes (88 in a
 * paired replay) use its active UndockPathBehaviour. Ordinary navigation keeps the stock test.
 * Scope this to the observed attention and hull class, outside the player slots. */
#define BPOSE_DOCK_TEST 0x7dae86u
#define BPOSE_DOCK_SIZE 11u
#define BPOSE_DOCK_HEAD_SHA "89d7b73fc521ca0cb988dc932d43dd1b8e3c17f7c5a30eacc69948e09be87b6f"
#define BPOSE_DOCK_STUB BPOSE_SITES
#define BPOSE_CODE_SIZE (0x10u*(BPOSE_SITES+1u))
static const unsigned char bpose_dock_original[BPOSE_DOCK_SIZE]={0x48,0x83,0xb9,0xb8,0x0b,0,0,0,0x48,0x8b,0xd9};
static unsigned char bpose_dock_patched[BPOSE_DOCK_SIZE];
static int bpose_dock_done;
static volatile LONG64 bpose_undocks,bpose_undock_changes;
/* MoveWorker only. Keep both ticks so a different ship's departure cannot evict this one.
 * No pointers are retained. The runtime ID is only compared with itself on this client. */
typedef struct {uint64_t tick;unsigned count;uint64_t ids[256];} bpose_departures;
static bpose_departures bpose_departed[2];
static int bpose_departing(uint64_t id,uint64_t tick,int undock) {
    if(!id) return 0;
    for(unsigned age=0;age<=(undock?0u:1u) && age<=tick;age++) {
        bpose_departures *d=&bpose_departed[(tick-age)&1u];
        if(d->tick==tick-age) for(unsigned i=0;i<d->count;i++) if(d->ids[i]==id) return 1;
    }
    if(!undock) return 0;
    bpose_departures *d=&bpose_departed[tick&1u];
    if(d->tick!=tick) {d->tick=tick;d->count=0;}
    if(d->count>=sizeof(d->ids)/sizeof(d->ids[0])) {
        bpose_stage="departures";InterlockedIncrement64(&bpose_failures);return 0;
    }
    d->ids[d->count++]=id;return 1;
}
/* Use the steering model and behaviour layout shared with the dock path scheduler. A queued
 * manoeuvre, a default behaviour or a normal docking approach must not limit the current leg. */
static int bpose_undock_path(const unsigned char *ship,const unsigned char *ctrl) {
    const unsigned char *agent=NULL,*owner=NULL,*beh=NULL;uintptr_t vt=0;
    if(!read_local(ctrl+0x40,&agent,8) || !agent || !read_local(agent+0xef0,&owner,8) || owner!=ship) return 0;
    const unsigned char *model=pdock_model(agent);
    return model && read_local(model+PDOCK_ACTIVE,&beh,8) && beh && read_local(beh,&vt,8) && vt==(uintptr_t)X4P(pdock_classes[0]);
}
static int bpose_dock_contact(const unsigned char *ship) {
    const int contact=*(const uint64_t*)(ship+0xbb8)!=0;
    if(!bpose_on() || bpose_mode!=BPOSE_SIM || !stats.active || boot_phase!=3 || GetCurrentThreadId()!=ui_thread ||
       *(void *const*)ship!=X4P(0x2b82440u) || *(const int*)(ship+0x1ec)!=7) return contact;
    const unsigned char *ctrl=*(const unsigned char *const*)(ship+0x200);
    if(!ctrl) return contact;
    const int undock=*(void *const*)ctrl==X4P(UNDOCK_CONTROLLER_VTABLE);
    if((!undock && *(void *const*)ctrl!=X4P(0x2c51158u)) ||
       *(const unsigned char *const*)(ctrl+(undock?0x70:0x28))!=ship) return contact;
    for(unsigned i=0;i<pilot_slot_count;i++) if(pilot_slots[i].object==ship) return contact;
    if(!bpose_departing(*(const uint64_t*)(ship+8),stats.issued,undock) && (undock || !bpose_undock_path(ship,ctrl))) return contact;
    InterlockedIncrement64(&bpose_undocks);
    if(!contact) InterlockedIncrement64(&bpose_undock_changes);
    return 1;
}
static uint32_t bpose_ctrl_vt(const unsigned char *component) {
    unsigned char *controller=NULL;uintptr_t vt=0;
    if(!component || !read_local(component+PTF_CONTROLLER,&controller,8) || !controller || !read_local(controller,&vt,8)) return 0;
    const unsigned char *v=(const unsigned char*)pslot_canonical_vtable(vt);
    return v>=image && v<X4P(0x6fa9000)?(uint32_t)(X4R(v)):0xffffffffu;
}
static void bpose_row(unsigned site,unsigned kind,const unsigned char *a,const unsigned char *b,double time,const float *sim,const float *native) {
    if(!bpose_ring) return;
    if(InterlockedIncrement64(&bpose_tick_rows)>(LONG64)BPOSE_ROWS_PER_TICK) {InterlockedIncrement64(&bpose_dropped);return;}
    LONG64 index=InterlockedIncrement64(&bpose_rows)-1;
    bpose_row_t *r=&bpose_ring[(uint64_t)index%BPOSE_RING];
    InterlockedExchange64(&r->ready,0);
    r->tick=stats.issued;r->kind=kind;r->site=site;r->a=ptf_ref(a);r->b=ptf_ref(b);r->ctrl_vt=bpose_ctrl_vt(a);r->time=time;
    if(sim) memcpy(r->sim,sim,sizeof(r->sim));else memset(r->sim,0,sizeof(r->sim));
    memcpy(r->native,native,sizeof(r->native));
    InterlockedExchange64(&r->ready,index+1);
}
/* A greeting site's answer within BPOSE_NEAR (the translation row): its call gets a row with both answers. */
static int bpose_near(const float *m) {return m[0]*m[0]+m[1]*m[1]+m[2]*m[2]<BPOSE_NEAR*BPOSE_NEAR;}
/* The npc site: the other's published active bit (the bank the stock test reads) against its live byte; 1 they disagree. */
static int bpose_active_disagree(const unsigned char *other,const unsigned char *tls) {
    uint32_t moveworker=0,bank=0,word=0;unsigned char live=0;
    if(!other || !tls || !read_local(tls+PTF_TLS_VIEW,&moveworker,4) ||
       !read_local(X4P(moveworker?BPOSE_VIEW_MOVEWORKER:BPOSE_VIEW_FRAME),&bank,4) || bank>1u ||
       !read_local(other+BPOSE_VIEW_WORD+(size_t)bank*0x80u,&word,4) || !read_local(other+BPOSE_LIVE_ACTIVE,&live,1)) return 0;
    return !(word&0x10000u)!=!live;
}
/* One call of site `site`: moveworker whether this thread is the MoveWorker, tls its TLS block. */
static void *bpose_call_using(unsigned site,void *a,float *out,void *b,uint64_t flag,int moveworker,const unsigned char *tls,
                              ptf_hier_fn native,ptf_gtr_fn gtr) {
    InterlockedIncrement64(&bpose_calls);
    if(site>=BPOSE_SITES) site=BPOSE_SITE_CREATE;
    if(!bpose_on() || !stats.active || boot_phase!=3) {InterlockedIncrement64(&bpose_outside);return native(a,out,b,flag);}
    if((flag&0xff) || !a || !b || a==b || !out) {InterlockedIncrement64(&bpose_trivial);return native(a,out,b,flag);}
    if(!moveworker) {
        InterlockedIncrement64(&bpose_other);
        void *result=native(a,out,b,flag);
        bpose_row(site,BPOSE_ROW_OTHER,a,b,0,NULL,out);
        return result;
    }
    double time=0;unsigned char ready=0;
    if(!tls || !read_local(tls+BPOSE_TLS_INIT,&ready,1) || !ready || !read_local(tls+BPOSE_TLS_TIME,&time,8) || !isfinite(time)) {
        bpose_stage="tls_time";InterlockedIncrement64(&bpose_failures);return native(a,out,b,flag);
    }
    __declspec(align(16)) float sim[16];memcpy(sim,out,sizeof(sim));
    int ok=1;
    __try {gtr(a,sim,time,b,0);} __except(EXCEPTION_EXECUTE_HANDLER) {ok=0;}
    if(!ok) {bpose_stage="compose";InterlockedIncrement64(&bpose_failures);return native(a,out,b,flag);}
    bpose_last_time=time;
    if(site==BPOSE_SITE_NPC && bpose_active_disagree(a,tls)) InterlockedIncrement64(&bpose_active_differs);
    const int greeting=site==BPOSE_SITE_GREET || site==BPOSE_SITE_NPC;
    if(bpose_mode==BPOSE_OBSERVE) {
        void *result=native(a,out,b,flag);
        if(memcmp(sim,out,sizeof(sim))) {
            InterlockedIncrement64(&bpose_differs);InterlockedIncrement64(&bpose_site_differs[site]);
            bpose_row(site,BPOSE_ROW_OBSERVE,a,b,time,sim,out);
        } else if(greeting && bpose_near(sim)) bpose_row(site,BPOSE_ROW_NEAR,a,b,time,sim,out);
        return result;
    }
    __declspec(align(16)) float stock[16];memcpy(stock,out,sizeof(stock));
    native(a,stock,b,flag);
    InterlockedIncrement64(&bpose_diverted);InterlockedIncrement64(&bpose_site_diverted[site]);
    memcpy(out,sim,sizeof(sim));
    if(memcmp(sim,stock,sizeof(sim))) {
        InterlockedIncrement64(&bpose_differs);InterlockedIncrement64(&bpose_site_differs[site]);
        bpose_row(site,BPOSE_ROW_SIM,a,b,time,sim,stock);
    } else if(greeting && bpose_near(sim)) bpose_row(site,BPOSE_ROW_NEAR,a,b,time,sim,stock);
    return out;
}
static void *bpose_hook_at(unsigned site,void *a,float *out,void *b,uint64_t flag) {
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    const unsigned char *tls=bpose_test_tls?bpose_test_tls:slots?(const unsigned char*)slots[0]:NULL;
    return bpose_call_using(site,a,out,b,flag,GetCurrentThreadId()==ui_thread,tls,
        bpose_hier_native?bpose_hier_native:(ptf_hier_fn)(void*)(X4P(PTF_HIER)),bpose_gtr_native?bpose_gtr_native:(ptf_gtr_fn)(void*)(X4P(PTF_GTR)));
}
static void *bpose_hook(void *a,float *out,void *b,uint64_t flag) {return bpose_hook_at(BPOSE_SITE_CREATE,a,out,b,flag);}
static void *bpose_hook_greet(void *a,float *out,void *b,uint64_t flag) {return bpose_hook_at(BPOSE_SITE_GREET,a,out,b,flag);}
static void *bpose_hook_npc(void *a,float *out,void *b,uint64_t flag) {return bpose_hook_at(BPOSE_SITE_NPC,a,out,b,flag);}
static void *bpose_hook_mining(void *a,float *out,void *b,uint64_t flag) {return bpose_hook_at(BPOSE_SITE_MINING,a,out,b,flag);}
/* The stubs, site i's at page+0x10*i: jmp [rip] -> its hook (the caller's return address stays the caller's). */
static void bpose_write_code(unsigned char *p) {
    static const unsigned char jump[6]={0xff,0x25,0,0,0,0};
    void *const hooks[BPOSE_SITES+1]={(void*)bpose_hook,(void*)bpose_hook_greet,(void*)bpose_hook_npc,(void*)bpose_hook_mining,(void*)bpose_dock_contact};
    memset(p,0xcc,BPOSE_CODE_SIZE);
    for(unsigned i=0;i<BPOSE_SITES+1;i++) {memcpy(p+0x10*i,jump,6);memcpy(p+0x10*i+6,&hooks[i],8);}
}
static unsigned char *bpose_stub(unsigned i) {return bpose_page?bpose_page+0x10*i:NULL;}
/* X4 has saved rbx and reserved 0x30 bytes of stack. Move its mov rbx,rcx in front of the
 * call, then test al for its je. The intervening movaps [rsp+0x20],xmm6 preserves the flags. */
static int bpose_dock_code(void) {
    const unsigned char code[BPOSE_DOCK_SIZE]={0x48,0x8b,0xd9,0xe8,0,0,0,0,0x84,0xc0,0x90};
    const intptr_t delta=(intptr_t)bpose_stub(BPOSE_DOCK_STUB)-(intptr_t)(X4P(BPOSE_DOCK_TEST)+8);
    if(delta<INT32_MIN || delta>INT32_MAX) return 0;
    const int32_t rel=(int32_t)delta;
    memcpy(bpose_dock_patched,code,sizeof(code));memcpy(bpose_dock_patched+4,&rel,4);return 1;
}
static int bpose_dock_state(void) {
    const void *p=X4P(BPOSE_DOCK_TEST);
    if(!memcmp(p,bpose_dock_original,BPOSE_DOCK_SIZE)) return 0;
    return bpose_dock_done && !memcmp(p,bpose_dock_patched,BPOSE_DOCK_SIZE)?1:-1;
}
static int32_t bpose_rel_at(unsigned i,const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(X4P(bpose_sites[i].site)+5));}
/* Site i: 0 original, 1 ours, -1 anything else. Read raw: read_local would show the view. */
static int bpose_site_state_at(unsigned i) {
    unsigned char now[5];int32_t d;
    memcpy(now,(const void*)(X4P(bpose_sites[i].site)),5);
    if(now[0]!=0xe8) return -1;
    memcpy(&d,now+1,4);
    if(d==bpose_rel_at(i,X4P(PTF_HIER))) return 0;
    if(bpose_page && d==bpose_rel_at(i,bpose_stub(i))) return 1;
    return -1;
}
/* Every site alike: 0 all original, 1 all ours, -1 anything else (a mix included). */
static int bpose_site_state(void) {
    const int s=bpose_site_state_at(0);
    for(unsigned i=1;i<BPOSE_SITES;i++) if(bpose_site_state_at(i)!=s) return -1;
    return s;
}
/* The view word test: 0 original, 1 the live byte's, -1 anything else (raw). */
static int bpose_active_state(void) {
    unsigned char now[BPOSE_ACTIVE_SIZE+1];memcpy(now,(const void*)(X4P(BPOSE_ACTIVE)-1),sizeof(now));
    if(now[0]!=0xf7) return -1;
    if(!memcmp(now+1,bpose_active_original,BPOSE_ACTIVE_SIZE)) return 0;
    if(!memcmp(now+1,bpose_active_patched,BPOSE_ACTIVE_SIZE)) return 1;
    return -1;
}
/* A page within rel32 of every site. */
static unsigned char *bpose_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(BPOSE_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int reach=1;
            for(unsigned i=0;i<BPOSE_SITES;i++) {
                intptr_t d=(intptr_t)p-(intptr_t)(X4P(bpose_sites[i].site)+5);
                if(!(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000)) reach=0;
            }
            if(reach) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int bpose_site_cas(unsigned i,const void *expected,const void *value) {
    const int32_t e=bpose_rel_at(i,expected),v=bpose_rel_at(i,value);unsigned char eb[4],vb[4];memcpy(eb,&e,4);memcpy(vb,&v,4);
    return view_cas_bytes(bpose_sites[i].site+1,eb,vb,4);
}
/* ---- original-byte view (lockstep_gate.c fp_patch_view) ---- */
static int bpose_overlaps(const void *source,size_t bytes) {
    if(!*(volatile int*)&bpose_done || !image || !source) return 0;
    const uintptr_t a=(uintptr_t)source,b=a+bytes;
    for(unsigned i=0;i<BPOSE_SITES;i++) {const uintptr_t s=(uintptr_t)(X4P(bpose_sites[i].site)+1);if(s<b && s+4>a) return 1;}
    if(*(volatile int*)&bpose_active_done) {const uintptr_t s=(uintptr_t)X4P(BPOSE_ACTIVE);if(s<b && s+BPOSE_ACTIVE_SIZE>a) return 1;}
    if(*(volatile int*)&bpose_dock_done) {const uintptr_t s=(uintptr_t)X4P(BPOSE_DOCK_TEST);if(s<b && s+BPOSE_DOCK_SIZE>a) return 1;}
    return 0;
}
static void bpose_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!bpose_overlaps(source,bytes)) return;
    const uintptr_t a=(uintptr_t)source;
    for(unsigned i=0;i<BPOSE_SITES;i++) {
        const int32_t d=bpose_rel_at(i,X4P(PTF_HIER));unsigned char rel[4];memcpy(rel,&d,4);
        const uintptr_t s=(uintptr_t)(X4P(bpose_sites[i].site)+1);
        for(unsigned k=0;k<4;k++) if(s+k>=a && s+k<a+bytes) ((unsigned char*)copy)[s+k-a]=rel[k];
    }
    if(*(volatile int*)&bpose_active_done) {
        const uintptr_t s=(uintptr_t)X4P(BPOSE_ACTIVE);
        for(unsigned k=0;k<BPOSE_ACTIVE_SIZE;k++) if(s+k>=a && s+k<a+bytes) ((unsigned char*)copy)[s+k-a]=bpose_active_original[k];
    }
    if(*(volatile int*)&bpose_dock_done) {
        const uintptr_t s=(uintptr_t)X4P(BPOSE_DOCK_TEST);
        for(unsigned k=0;k<BPOSE_DOCK_SIZE;k++) if(s+k>=a && s+k<a+bytes) ((unsigned char*)copy)[s+k-a]=bpose_dock_original[k];
    }
}
static int bpose_pinned(void) {
    for(unsigned i=0;i<BPOSE_SITES;i++)
        for(unsigned p=0;p<2;p++) if(bpose_sites[i].pin_size[p] && !hash_ok(X4P(bpose_sites[i].pin[p]),bpose_sites[i].pin_size[p],bpose_sites[i].pin_sha[p])) return 0;
    return hash_ok(X4P(BPOSE_DOCK_TEST)-6,24,BPOSE_DOCK_HEAD_SHA) &&
           hash_ok(X4P(PTF_HIER),PTF_HIER_SIZE,PTF_HIER_SHA) && hash_ok(X4P(PTF_GTR),PTF_GTR_SIZE,PTF_GTR_SHA);
}
/* Every site of ours back to X4's call; a site someone else changed is left (restore_foreign, the rest restored). */
static void bpose_restore(void) {
    if(!bpose_installed) return;
    InterlockedExchange(&bpose_active,0);
    int all=1;
    for(unsigned i=0;i<BPOSE_SITES;i++) {
        const int s=bpose_site_state_at(i);
        if(s==1) {if(!bpose_site_cas(i,bpose_stub(i),X4P(PTF_HIER))) all=0;}
        else if(s!=0) all=0;
    }
    if(bpose_active_done) {
        const int s=bpose_active_state();
        if(s==0 || (s==1 && view_cas_bytes(BPOSE_ACTIVE,bpose_active_patched,bpose_active_original,BPOSE_ACTIVE_SIZE))) bpose_active_done=0;
        else all=0;
    }
    if(bpose_dock_done) {
        const int s=bpose_dock_state();
        if(s==0 || (s==1 && view_cas_bytes(BPOSE_DOCK_TEST,bpose_dock_patched,bpose_dock_original,BPOSE_DOCK_SIZE))) bpose_dock_done=0;
        else all=0;
    }
    if(all) {bpose_done=0;bpose_installed=0;bpose_restored=1;bpose_stage="restored";}
    else bpose_stage="restore_foreign";
}
/* gate.body_pose(mode): the UI thread (MoveWorker), before the first admitted frame; every site or none. */
static int bpose_arm(int mode) {
    if(bpose_installed) return stats.active && mode==bpose_mode; /* an identical rerun after a loading-UI reload */
    if((mode!=BPOSE_SIM && mode!=BPOSE_OBSERVE) || !stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {
        bpose_stage="state";return 0;
    }
    if(bpose_site_state()!=0 || bpose_active_state()!=0 || bpose_dock_state()!=0) {bpose_stage="site";return 0;}
    if(!bpose_pinned()) {bpose_stage="pins";return 0;}
    if(!bpose_ring) bpose_ring=VirtualAlloc(NULL,sizeof(bpose_row_t)*BPOSE_RING,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!bpose_ring) {bpose_stage="ring";return 0;}
    if(!bpose_page) bpose_page=bpose_alloc_page();
    if(!bpose_page || !bpose_dock_code()) {bpose_stage="page";return 0;}
    DWORD old,ignored;if(!VirtualProtect(bpose_page,0x1000,PAGE_READWRITE,&old)) {bpose_stage="page";return 0;}
    bpose_write_code(bpose_page);
    if(!VirtualProtect(bpose_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {bpose_stage="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),bpose_page,0x1000);
    memset(bpose_departed,0,sizeof(bpose_departed));bpose_undocks=bpose_undock_changes=0;
    bpose_mode=mode;bpose_installed=1;bpose_restored=0;bpose_done=bpose_active_done=0;InterlockedExchange(&bpose_active,1);
    for(unsigned i=0;i<BPOSE_SITES;i++) if(!bpose_site_cas(i,X4P(PTF_HIER),bpose_stub(i))) {bpose_restore();bpose_stage="cas";return 0;}
    bpose_done=1;
    if(mode==BPOSE_SIM) {
        bpose_active_done=1;   /* first: the view shows the original bytes from the swap on */
        if(!view_cas_bytes(BPOSE_ACTIVE,bpose_active_original,bpose_active_patched,BPOSE_ACTIVE_SIZE)) {
            bpose_active_done=0;bpose_restore();bpose_stage="cas";return 0;
        }
        bpose_dock_done=1;
        if(!view_cas_bytes(BPOSE_DOCK_TEST,bpose_dock_original,bpose_dock_patched,BPOSE_DOCK_SIZE)) {
            bpose_dock_done=0;bpose_restore();bpose_stage="dock_cas";return 0;
        }
    }
    bpose_stage="armed";return 1;
}
static int bpose_owned(void) {
    if(!bpose_installed) return 1;
    if(bpose_site_state()!=1 || (bpose_mode==BPOSE_SIM && (bpose_active_state()!=1 || bpose_dock_state()!=1))) return 0;
    unsigned char want[BPOSE_CODE_SIZE];bpose_write_code(want);
    return bpose_page && !memcmp(bpose_page,want,sizeof(want));
}
/* Gate tick (main thread, no frame running): any failure or a changed site stops the gate with reason 181. */
static int bpose_check(void) {
    InterlockedExchange64(&bpose_tick_rows,0);
    if(InterlockedCompareExchange64(&bpose_failures,0,0)) return 0;
    if(!bpose_owned()) {bpose_stage="site_changed";InterlockedIncrement64(&bpose_failures);return 0;}
    return 1;
}
static int bpose_row_text(uint64_t index,char *out,size_t cap) {
    LONG64 count=InterlockedCompareExchange64(&bpose_rows,0,0);int n;
    if(!bpose_ring || (LONG64)index>=count) return 0;
    if(count>(LONG64)BPOSE_RING && index<(uint64_t)(count-(LONG64)BPOSE_RING))
        return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const bpose_row_t *r=&bpose_ring[index%BPOSE_RING];
    if(InterlockedCompareExchange64((volatile LONG64*)&r->ready,0,0)!=(LONG64)index+1) return 0;
    static const char *const kinds[4]={"sim","observe","other","near"};
    char a[40],b[40],sim[129],native[129];uint64_t time;memcpy(&time,&r->time,8);
    ptf_ref_text(a,r->a);ptf_ref_text(b,r->b);
    motion_watch_hex(sim,(const unsigned char*)r->sim,64);motion_watch_hex(native,(const unsigned char*)r->native,64);
    n=snprintf(out,cap,"index=%llu tick=%llu kind=%s a=%s b=%s ctrl=%08x time=%016llx sim=%s native=%s site=%s",
        (unsigned long long)index,(unsigned long long)r->tick,kinds[r->kind<4?r->kind:0],a,b,r->ctrl_vt,(unsigned long long)time,
        r->kind==BPOSE_ROW_OTHER?"-":sim,native,bpose_sites[r->site<BPOSE_SITES?r->site:0].name);
    return n>0 && (size_t)n<cap?n:0;
}
static int bpose_status(char *out,size_t cap) {
    uint64_t time;memcpy(&time,&bpose_last_time,8);
    int n=snprintf(out,cap,"mode=%s installed=%d restored=%d stage=%s calls=%lld outside=%lld trivial=%lld other=%lld diverted=%lld "
        "differs=%lld rows=%lld dropped=%lld failures=%lld time=%016llx sites=%s:%lld/%lld,%s:%lld/%lld,%s:%lld/%lld,%s:%lld/%lld active=%d active_differs=%lld undock=%lld/%lld",
        bpose_mode==BPOSE_SIM?"sim":bpose_mode==BPOSE_OBSERVE?"observe":"off",bpose_installed,bpose_restored,bpose_stage,
        (long long)bpose_calls,(long long)bpose_outside,(long long)bpose_trivial,(long long)bpose_other,(long long)bpose_diverted,
        (long long)bpose_differs,(long long)bpose_rows,(long long)bpose_dropped,(long long)bpose_failures,(unsigned long long)time,
        bpose_sites[0].name,(long long)bpose_site_diverted[0],(long long)bpose_site_differs[0],
        bpose_sites[1].name,(long long)bpose_site_diverted[1],(long long)bpose_site_differs[1],
        bpose_sites[2].name,(long long)bpose_site_diverted[2],(long long)bpose_site_differs[2],
        bpose_sites[3].name,(long long)bpose_site_diverted[3],(long long)bpose_site_differs[3],
        bpose_active_done,(long long)bpose_active_differs,(long long)bpose_undocks,(long long)bpose_undock_changes);
    return n>0 && (size_t)n<cap?n:0;
}
