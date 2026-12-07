/* A client's map and radar ask the simulation for no view-cache publication of their own (native_gate_map_specs, a
 * session default; 'observe' counts only; stop reason 255 when the hook is lost).
 *
 * Seen 30 Nov (#117, take npc2_h4, 3 of 3 runs, first desync 6,026 on slot 2). Client 2's map looked at KMZ-561 (Black
 * Hole Sun V, 250 km) at tick 6,015. At 6,024 the Gravidar scan of Windfall III on client 2 had the player-owned Erlking
 * (0x51060, a live-view source) at (42033, -1849, 172259), on client 1 at (43056, -154, 176992): the same scan, the same
 * units, the same sector schedule, ranges, factors and visibilities on both (diagnostic MLW rows, run 20261130-213755).
 * The Vigor ships around it differed the same way: 0x51919 at (88109, 584, 155792) on client 1, 47 km away, outside
 * the pair bound (range 40 km x factor 1 x (visibility 0 + 1) + both sizes), at (37259, 781, 157949) on client 2, 15 km
 * away (run 20261130-215213). On client 2 the Erlking saw 41 of them; the scan put them in the player's live view
 * (ObjectEnteredLiveView at 6,025, which makes them known to the player), the Vigor fighters saw the Erlking, attacked
 * it on client 2 alone, and the clients parted at 6,026. The census (the simulation's own transforms) is equal: only
 * the published poses differed.
 *
 * What X4 does [F, X4 9.00, static and the rows above]: the Gravidar's sector scan 0x10b34c0 takes every unit's pose
 * from the published view caches (0x3dde10 through the cached parents). A component's cache is published by
 * U::Component::BuildCache 0x3d4a80 (in the simulation frame, every client) when a cache specification of it or of an
 * ancestor is due: the list at +0xd8 (0x20-byte entries: kind, flags, truncation class, interval, last time), added by
 * AddCacheSpecification 0x3d5180(component, kind, &flags, truncation class, interval) and counted up the parent chain
 * (+0x1e8). The simulation adds its own (a sector's kind 2 at an attention change, Sector::vfunc701 0x78d870; zones,
 * gates, highways; the load's one-shot kind 7). The map's behaviours add kind 8 for what they show (RadarBehavior and
 * UniverseMapBehavior slot 144 0xdc3a00 -> 0xdcaa90: flags 9 on the zone of a shown object, flags 2 on its sector;
 * slot 11 -> 0xdc8dd0: flags 9), with interval -1, from the client's frame. So what a client's map shows decides which
 * poses its simulation reads, and a look at a far place republishes poses there on that client alone.
 *
 * Measured (MLW_SPEC rows, run 20261130-215213, 6,014..6,030): the simulation's own calls (kind 7, the one-shot of a new
 * component or a zone change) run outside any client-local scope, alike on both clients; the map's kind 8 calls came from
 * GameRender::Move (0x121c225 -> 0x983382 -> 0xe19901 -> 0xdbc8c7 -> 0xdc8d62 / 0xdcaaf7), in render scope on client 1 and
 * in player 2's presentation scope on client 2, 2 or 3 a tick, on other zones on each (client 2's: 0x510be, the Erlking's,
 * at 6,017); the only other client-local call was a kind 7 of a UI-made local component (UI slot 6).
 * [Corrected 6 Dec, static: the sector's own request is 0xdc8d5d and a highway's 0xdc99da, flags 9; 0xdcaa90's parent of
 * class 0x28 is a docking bay: its two requests are for a docked ship.]
 * Here: AddCacheSpecification's entry (its first instruction, mov [rsp+0x20],r9d, on a trampoline of a private near
 * page, then 0x3d5185). A kind 8 call on the frame thread in a client-local scope (view_ui_scope: the presentation scope,
 * the client's own view calls, the dispatch of presentation ids, render slot 10, UI slot 6, a camera event) does not add
 * the specification: the component's list and counts stay as the simulation keeps them on every client. Every other
 * call is X4's (a call of another kind passes at once: about 60 a tick are the simulation's).
 * What it costs: the map shows a far object at the pose the simulation last published for it (a sector's own
 * specifications publish it while the sector has attention), not refreshed for the map alone. lockstep_map_fresh.h gives
 * the refresh back, on every client alike: the sectors and highways refused here are noted for it (mspec_note).
 * 'observe' counts the same calls and lets them through.
 * Fail closed: the entry is pinned (its 0x2be bytes) and checked at every arm; the hook is checked every gate tick
 * (lost: stop reason 255) and restored at stop.
 * Status MAP_SPECS installed= on= mode= calls= views= (kind 8) local= refused= scopes=present/view/dispatch/render/ui/
 * camera last=tick:scope why=. */
#define MSPEC_FN 0x3d5180u
#define MSPEC_SIZE 0x2beu
#define MSPEC_SHA "17388f6d9addb32bb2d58a5e8bfd300095e3130a026538c3d99bcd7231d2698a"
#define MSPEC_STOP_REASON 255u
#define MSPEC_KIND_VIEW 8u             /* the map behaviours' kind (and the HUD radar's, a RadarBehavior too) */
#define MSPEC_STUB 0x00u                /* on this module's own near page */
#define MSPEC_TRAMPOLINE 0x40u
enum {MSPEC_OFF=0,MSPEC_BLOCK=1,MSPEC_OBSERVE=2};
typedef void (*mspec_fn)(void *,uint32_t,const uint32_t *,uint32_t,double);
static const unsigned char mspec_head[5]={0x44,0x89,0x4c,0x24,0x20};   /* mov [rsp+0x20],r9d */
static unsigned char mspec_patched[5];
static unsigned char *mspec_page;
static int mspec_installed,mspec_mode;static const char *mspec_why="-";
static volatile LONG64 mspec_calls,mspec_views,mspec_local,mspec_refused,mspec_scope[VIEW_UI_SCOPES];
static volatile LONG64 mspec_last;            /* tick << 8 | scope of the last local kind 8 call */
static mspec_fn mspec_original_test;          /* tests: X4's function */
static unsigned (*mspec_scope_test)(void);    /* tests: the scope */
/* What this client's map and radar asked for (frame thread; lockstep_map_fresh.h sends it). */
#define MSPEC_MAP_FLAGS 9u             /* the cached parent and the pose */
#define MSPEC_MAP_TRUNCATION 0x49u     /* class 'object': nothing below an object */
#define MSPEC_CLASS_SECTOR 0x58u
#define MSPEC_CLASS_HIGHWAY 0x33u
#define MSPEC_WANTS 64u
typedef struct {uint64_t runtime,tick;} mspec_want;
static mspec_want mspec_wants[MSPEC_WANTS];
static volatile LONG64 mspec_asked_sector,mspec_asked_highway,mspec_asked_other,mspec_wants_full;
static unsigned (*mspec_class_test)(const void *component);   /* tests */
static unsigned mspec_class(unsigned char *component) {
    if(mspec_class_test) return mspec_class_test(component);
    return tz_is_class(component,MSPEC_CLASS_SECTOR)?MSPEC_CLASS_SECTOR:tz_is_class(component,MSPEC_CLASS_HIGHWAY)?MSPEC_CLASS_HIGHWAY:0u;
}
static void mspec_note(unsigned char *component,uint32_t flags,uint32_t truncation) {
    uint64_t runtime=0;const unsigned klass=component && flags==MSPEC_MAP_FLAGS && truncation==MSPEC_MAP_TRUNCATION?mspec_class(component):0u;
    InterlockedIncrement64(klass==MSPEC_CLASS_SECTOR?&mspec_asked_sector:klass==MSPEC_CLASS_HIGHWAY?&mspec_asked_highway:&mspec_asked_other);
    if(!klass || !read_local(component+8,&runtime,8) || !runtime) return;
    mspec_want *oldest=&mspec_wants[0];
    for(unsigned i=0;i<MSPEC_WANTS;i++) {
        mspec_want *w=&mspec_wants[i];
        if(w->runtime==runtime) {w->tick=stats.issued;return;}
        if(w->tick<oldest->tick || (!w->runtime && oldest->runtime)) oldest=w;
    }
    if(oldest->runtime && oldest->tick+30u>=stats.issued) {InterlockedIncrement64(&mspec_wants_full);return;}   /* every place is recent */
    oldest->runtime=runtime;oldest->tick=stats.issued;
}
/* 1: the call runs X4's function (the simulation's, another kind, or 'observe'). Only a kind 8 call asks for the scope (a
 * stack walk outside the flagged scopes): the simulation's own calls, about 60 a tick, pass at once. */
static int mspec_decide(uint32_t kind) {
    InterlockedIncrement64(&mspec_calls);
    if(mspec_mode==MSPEC_OFF || kind!=MSPEC_KIND_VIEW) return 1;
    InterlockedIncrement64(&mspec_views);
    const unsigned scope=mspec_scope_test?mspec_scope_test():view_ui_scope();
    if(scope==VIEW_UI_NONE || scope>=VIEW_UI_SCOPES) return 1;
    InterlockedIncrement64(&mspec_local);InterlockedIncrement64(&mspec_scope[scope]);
    InterlockedExchange64(&mspec_last,(LONG64)((stats.issued<<8)|scope));
    if(mspec_mode==MSPEC_OBSERVE) return 1;
    InterlockedIncrement64(&mspec_refused);
    return 0;
}
static __attribute__((noinline)) void mspec_add(void *component,uint32_t kind,const uint32_t *flags,uint32_t truncation,double interval) {
    if(!mspec_decide(kind)) {mspec_note(component,flags?*flags:0u,truncation);return;}
    mspec_fn original=mspec_original_test?mspec_original_test:(mspec_fn)(void *)(mspec_page+MSPEC_TRAMPOLINE);
    original(component,kind,flags,truncation,interval);
}
/* gate.map_specs(1) block, (2) observe: before the first tick, on the frame thread. */
static int mspec_arm(int mode) {
    DWORD old,ignored;int32_t rel;
    if(mspec_installed) {if(mode==MSPEC_BLOCK || mode==MSPEC_OBSERVE) mspec_mode=mode;return mspec_mode==mode;}
    if(mode!=MSPEC_BLOCK && mode!=MSPEC_OBSERVE) {mspec_why="mode";return 0;}
    if(stats.issued || !pnat_base) {mspec_why=stats.issued?"late":"no_image";return 0;}
    if(!hash_ok(X4B(pnat_base,MSPEC_FN),MSPEC_SIZE,MSPEC_SHA) || memcmp(X4B(pnat_base,MSPEC_FN),mspec_head,sizeof(mspec_head))) {mspec_why="pins";return 0;}
    if(!mspec_page && !(mspec_page=pslot_alloc_page())) {mspec_why="page";return 0;}
    if(!VirtualProtect(mspec_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {mspec_why="protect";return 0;}
    pview_abs_jump(mspec_page+MSPEC_STUB,(void*)mspec_add);
    memcpy(mspec_page+MSPEC_TRAMPOLINE,mspec_head,sizeof(mspec_head));
    pview_abs_jump(mspec_page+MSPEC_TRAMPOLINE+sizeof(mspec_head),X4B(pnat_base,MSPEC_FN)+sizeof(mspec_head));
    if(!VirtualProtect(mspec_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {mspec_why="protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),mspec_page,PVIEW_PAGE);
    rel=(int32_t)((intptr_t)(mspec_page+MSPEC_STUB)-(intptr_t)(X4B(pnat_base,MSPEC_FN)+5));
    mspec_patched[0]=0xe9;memcpy(mspec_patched+1,&rel,4);
    mspec_mode=mode;
    if(!pview_cas(MSPEC_FN,mspec_head,mspec_patched,5)) {mspec_mode=MSPEC_OFF;mspec_why="entry";return 0;}
    mspec_installed=1;mspec_why="-";return 1;
}
/* Every gate tick: the entry still jumps to us (0: lost, stop 255). */
static int mspec_intact(void) {return !mspec_installed || !memcmp(X4B(pnat_base,MSPEC_FN),mspec_patched,5);}
static void mspec_restore(void) {
    if(mspec_installed && pview_cas(MSPEC_FN,mspec_patched,mspec_head,5)) mspec_installed=0;
    mspec_mode=MSPEC_OFF;
}
static int mspec_status(char *out,size_t capacity) {
    const uint64_t last=(uint64_t)mspec_last;
    const int n=snprintf(out,capacity,"installed=%d on=%d mode=%s calls=%lld views=%lld local=%lld refused=%lld "
        "scopes=%lld/%lld/%lld/%lld/%lld/%lld last=%llu:%u why=%s",mspec_installed,mspec_mode!=MSPEC_OFF,
        mspec_mode==MSPEC_BLOCK?"block":mspec_mode==MSPEC_OBSERVE?"observe":"off",(long long)mspec_calls,(long long)mspec_views,
        (long long)mspec_local,(long long)mspec_refused,
        (long long)mspec_scope[VIEW_UI_PRESENT],(long long)mspec_scope[VIEW_UI_VIEW],(long long)mspec_scope[VIEW_UI_DISPATCH],
        (long long)mspec_scope[VIEW_UI_RENDER],(long long)mspec_scope[VIEW_UI_SLOT6],(long long)mspec_scope[VIEW_UI_CAMERA],
        (unsigned long long)(last>>8),(unsigned)(last&0xffu),mspec_why);
    return n>0 && (size_t)n<capacity?n:0;
}
