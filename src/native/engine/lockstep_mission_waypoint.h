/* ---- player.activemissionwaypoint from each player's simulation active mission (armed with missions per player) ----
 * Live game of 3 Dec (0.25.1, terran1 factions, run 20261203-121157, split at 5314): player 1 flew on autopilot into
 * player 2's sector (5280); at 5313 client 2 alone ran move.autopilot's navigator handler (event_object_changed_attention
 * of a gate of $gates turning inzone, the condition event.object == player.activemissionwaypoint): its
 * NPCUseCase_NavApproachJumpGate signalled player.entity 'npc_usecase', the use case manager made its instance and found
 * its actors, and client 2 took four shared runtime IDs that client 1 did not (SCRIPT_RNG exec+2 range+2 raise+1, the
 * MPP_NOTICE frames of the nine listeners of player.entity's signal, FindUseCaseActors in the caller rows). The world
 * stayed equal (census 5400); every step digest from 5314 carried the runtime-ID word.
 *
 * Why only client 2 [F, 9.00]: player.activemissionwaypoint (the player case of Scripts::EvaluateKeywordProperty 0xcd5910,
 * the call at 0xcd7f85) asks 0x5ea3c0(mission manager): the active mission's guidance record (missions vector +0x60,
 * entry 0x5d0 bytes at index +0x80, record at +0x420 when its first word is set), whose +0x120 (0xb61d90) is the waypoint's
 * ID; the property finds it in the ID map (0x153100) and answers null for 0 or a gone one.
 * That record is written by the manager's guidance update 0x113cbd0(manager, ...): a copy of the entry's targets
 * (+0x2c0, copy 0x1143850), the route from X4's player to them (0x11461c0, which clears and sets +0x118/+0x120; its
 * galaxy route search 0xa32f80), the result kept in +0x420, the copy freed (0x114acb0). X4 calls it for whatever its
 * active mission is at the moment: the manager's guidance timer (0x113fb10, the timer at manager +0x30), its event
 * listeners (0x113fae0 in eight vtables), SetActiveMission (0x113b920) and more. Between frames X4's active mission is
 * a client's display (lockstep_mission_owners.h, header 'active'): on client 1 player 1's own course (the host's
 * course=b11c1), on every other client slot 1's simulation mission (a1=b0b83). So b0b83's record was refreshed on
 * client 2 and stale on client 1, and inside the autopilot's frame (the a1 rule: X4's active mission is b0b83 on both)
 * the property read a different gate on each client.
 *
 * The rule: inside a script frame (a keyed script scope of lockstep_script_rng.h on the frame thread, outside a
 * presentation scope) player.activemissionwaypoint answers from the simulation, for the frame's player (slot k inside
 * slot k's scope, else slot 1): the waypoint of that player's simulation active mission (mpp_active[k]; slot 1's once
 * learnt), from that player's position. The gate computes it with X4's own update steps into a record of its own, once
 * per AMW_PERIOD ticks at a fixed phase and whenever the slot's active mission changed, in the slots' pass (frame
 * thread, every slot outside a scope; slot k inside its own scope, where X4's player is P_k), the same on every
 * client; the answer is a record of the reader's shape holding that ID. Everything else asks
 * X4's record as before: the HUD and the map show this client's own course. The route searches take the guidance
 * route's local IDs (lockstep_guidance_local.h, rule 'route'). Pinned (the property's call, the record reader, the
 * update's layout, the heads of the copy, the route and the free); else off and the status says so. Status
 * waypoint=installed/answered/native/none/refreshes/refused/why. */
#define AMW_SITE 0xcd7f85u            /* call 0x5ea3c0 in player.activemissionwaypoint */
#define AMW_SITE_PIN 0xcd7f7eu        /* mov rcx,[manager]; call; test; je; mov rcx,rax; call 0xb61d90; ... */
#define AMW_SITE_SIZE 0x2bu
#define AMW_SITE_SHA "3ba6568a283b83edb98483b76f9d5070ed76bb9b1d4a0ed49b6ff19a2156bca8"
#define AMW_RECORD_FN 0x5ea3c0u       /* the manager's active mission's guidance record, or NULL */
#define AMW_RECORD_SIZE 0x26u
#define AMW_RECORD_SHA "3e2c4d64296ead9c04a30477814ef7b6904d30ae48a1a81e7d54572214064864"
#define AMW_UPDATE 0x113cbd0u         /* the manager's guidance update: the entry, the copy, the route, the free */
#define AMW_UPDATE_SIZE 0x81u
#define AMW_UPDATE_SHA "e94662cf07045b98efa7999c2568a20e29e71b558eef3b7eeb8e527d5060b435"
#define AMW_COPY 0x1143850u           /* guidance record copy: (destination, source) */
#define AMW_COPY_SIZE 0x29u
#define AMW_COPY_SHA "ac431b089d46e7b9f54282fdef139ac8039777ce62203d4cb6f2bed68f6506dd"
#define AMW_ROUTE 0x11461c0u          /* the route of a record from X4's player: (record) */
#define AMW_ROUTE_SIZE 0x40u
#define AMW_ROUTE_SHA "cbfffa1465ac92a755c53fc80d290614ddf7290cc1a307e4219af35813febde9"
#define AMW_FREE 0x114acb0u           /* guidance record destructor: (record) */
#define AMW_FREE_SIZE 0x20u
#define AMW_FREE_SHA "091e76753da3478608188bf68b395eb840b4dd4e3dacfa053fbb524efb24ca95"
#define AMW_ENTRY_TARGETS 0x2c0u
#define AMW_RECORD_WAYPOINT 0x120u     /* the waypoint's ID (0x11461c0 writes it at 0x11493d6: [component+8]) */
#define AMW_RECORD_BYTES 0x400u       /* the update keeps its copy in a 0x1a0 frame: room to spare */
#define AMW_PERIOD 30u                /* ticks between two refreshes of a slot (X4's own timer: 150) */
#define AMW_PHASE 7u
typedef void *(*amw_record_fn)(void *manager);
typedef void (*amw_copy_fn)(void *destination,const void *source);
typedef void (*amw_record_op)(void *record);
static int amw_installed;
static const char *amw_why="off";
static unsigned char *amw_page;
static unsigned char amw_patched[5],amw_original_call[5];
static uint64_t amw_id[PILOT_SLOTS+1];        /* slot k's waypoint (its runtime ID, as X4's record holds it), 0 none */
static uint64_t amw_mission[PILOT_SLOTS+1];   /* the simulation mission it was computed for */
static int amw_known[PILOT_SLOTS+1];
static unsigned char amw_answer[AMW_RECORD_BYTES] __attribute__((aligned(16)));   /* the record a read returns */
static unsigned char amw_work[AMW_RECORD_BYTES] __attribute__((aligned(16)));     /* the record a refresh computes */
static volatile LONG64 amw_answered,amw_native,amw_none,amw_refreshes,amw_refused;
/* tests */
static amw_record_fn amw_original_test;
static amw_copy_fn amw_copy_test;
static amw_record_op amw_route_test,amw_free_test;
static int amw_frame_test=-1;            /* >= 0: the frame rule's answer */

/* The frame's player: 0 not a simulation script frame (X4's own record), else the slot whose waypoint answers. */
static unsigned amw_frame_slot(void) {
    if(amw_frame_test>=0) return (unsigned)amw_frame_test;
    if(!amw_installed || !mpp_armed || !script_rng_current || pres_open || !pslot_frame_thread()) return 0;
    const unsigned s=pstk_scope_slot>=2 && pstk_scope_slot<=PILOT_SLOTS?pstk_scope_slot:1u;
    return amw_known[s]?s:0;   /* before the slot's first refresh (a session of one player: never) X4's own record */
}
/* The property's call: slot k's simulation waypoint in a record of the reader's shape (first word set, the ID at +0x120;
 * the property finds the component itself and answers null when it is gone). */
static void *amw_dispatch(void *manager) {
    const unsigned s=amw_frame_slot();
    if(!s) {
        InterlockedIncrement64(&amw_native);
        return (amw_original_test?amw_original_test:(amw_record_fn)(void *)(X4P(AMW_RECORD_FN)))(manager);
    }
    InterlockedIncrement64(&amw_answered);
    const uint64_t id=s<=PILOT_SLOTS?amw_id[s]:0;
    if(!id) {InterlockedIncrement64(&amw_none);return NULL;}
    memset(amw_answer,0,AMW_RECORD_BYTES);
    const uint32_t valid=1;memcpy(amw_answer,&valid,4);memcpy(amw_answer+AMW_RECORD_WAYPOINT,&id,8);
    return amw_answer;
}
__attribute__((noinline)) static void *amw_record(void *manager) {return amw_dispatch(manager);}
/* The manager's mission entry with this ID, NULL none. */
static unsigned char *amw_entry(unsigned char *m,uint64_t id) {
    unsigned char *begin=NULL,*end=NULL;
    if(!m || !id || !sample_read(m+UIMIS_MISSIONS,&begin,8) || !sample_read(m+UIMIS_MISSIONS+8,&end,8) || !begin || end<begin) return NULL;
    size_t n=(size_t)(end-begin)/UIMIS_MISSION_SIZE;
    if(n>MPP_MISSIONS_MAX) return NULL;
    for(size_t i=0;i<n;i++) {uint64_t at=0;if(!sample_read(begin+i*UIMIS_MISSION_SIZE,&at,8)) return NULL;if(at==id) return begin+i*UIMIS_MISSION_SIZE;}
    return NULL;
}
/* X4's update steps for one entry, into amw_work, from X4's player as it is now: the waypoint's ID (0 none). */
static uint64_t amw_compute(unsigned char *entry) {
    amw_copy_fn copy=amw_copy_test?amw_copy_test:(amw_copy_fn)(void *)(X4P(AMW_COPY));
    amw_record_op route=amw_route_test?amw_route_test:(amw_record_op)(void *)(X4P(AMW_ROUTE));
    amw_record_op release=amw_free_test?amw_free_test:(amw_record_op)(void *)(X4P(AMW_FREE));
    uint64_t id=0;
    memset(amw_work,0,AMW_RECORD_BYTES);
    copy(amw_work,entry+AMW_ENTRY_TARGETS);
    route(amw_work);
    memcpy(&id,amw_work+AMW_RECORD_WAYPOINT,8);
    release(amw_work);
    return id;
}
/* The slots' pass (frame thread, no scope open): every slot's waypoint at its phase, or when its simulation active
 * mission changed. Slot 1 from X4's own player; slot k inside slot k's scope (X4's player is P_k there). */
static void amw_pass(uint64_t tick) {
    unsigned char *m;
    if(!amw_installed || !mpp_armed || pstk_scope_slot || mpp_active_open || pres_open || mpp_a1_open || !pslot_frame_thread() ||
       !(m=uimis_manager(UIMIS_MISSION_MANAGER))) return;
    for(unsigned k=1;k<=PILOT_SLOTS;k++) {
        if((k>=2 && !pslots[k].player) || (k==1 && !mpp_a1_known)) continue;   /* slot 1's once the first frame learnt it */
        const uint64_t mission=k==1?mpp_active[1]:mpp_active[k];
        if(amw_known[k] && mission==amw_mission[k] && tick%AMW_PERIOD!=AMW_PHASE) continue;
        unsigned char *entry=amw_entry(m,mission);
        if(!entry) {amw_id[k]=0;amw_mission[k]=mission;amw_known[k]=1;continue;}
        if(k>=2 && !pslot_enter(k)) {InterlockedIncrement64(&amw_refused);continue;}
        const uint64_t id=amw_compute(entry);
        if(k>=2) pslot_leave(k);
        amw_id[k]=id;amw_mission[k]=mission;amw_known[k]=1;
        InterlockedIncrement64(&amw_refreshes);
    }
}
static int amw_pins(void) {
    if(!image || !hash_ok(X4P(AMW_SITE_PIN),AMW_SITE_SIZE,AMW_SITE_SHA) || !hash_ok(X4P(AMW_RECORD_FN),AMW_RECORD_SIZE,AMW_RECORD_SHA) ||
       !hash_ok(X4P(AMW_UPDATE),AMW_UPDATE_SIZE,AMW_UPDATE_SHA) || !hash_ok(X4P(AMW_COPY),AMW_COPY_SIZE,AMW_COPY_SHA) ||
       !hash_ok(X4P(AMW_ROUTE),AMW_ROUTE_SIZE,AMW_ROUTE_SHA) || !hash_ok(X4P(AMW_FREE),AMW_FREE_SIZE,AMW_FREE_SHA)) return 0;
    int32_t rel=0;
    if(X4P(AMW_SITE)[0]!=0xe8) return 0;
    memcpy(&rel,X4P(AMW_SITE)+1,4);
    return X4REL(AMW_SITE+5u,rel)==AMW_RECORD_FN;
}
static unsigned char *amw_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(AMW_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            intptr_t d=(intptr_t)p-(intptr_t)(X4P(AMW_SITE));
            if(d>INT32_MIN/2 && d<INT32_MAX/2) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
/* With missions per player (mpp_arm, before the first tick). 1: the property's call is ours. */
static int amw_install(void) {
    if(amw_installed) return 1;
    if(!amw_pins()) {amw_why="pins";return 0;}
    if(!amw_page && !(amw_page=amw_alloc_page())) {amw_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(amw_page,0x1000,PAGE_READWRITE,&old)) {amw_why="page";return 0;}
    memset(amw_page,0xcc,0x1000);
    const void *target=(const void *)amw_record;
    amw_page[0]=0x48;amw_page[1]=0xb8;memcpy(amw_page+2,&target,8);amw_page[10]=0xff;amw_page[11]=0xe0;   /* mov rax,amw_record; jmp rax */
    if(!VirtualProtect(amw_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {amw_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),amw_page,0x1000);
    memcpy(amw_original_call,X4P(AMW_SITE),5);
    const int32_t rel=(int32_t)((intptr_t)amw_page-(intptr_t)(X4P(AMW_SITE)+5));
    amw_patched[0]=0xe8;memcpy(amw_patched+1,&rel,4);
    memset(amw_id,0,sizeof(amw_id));memset(amw_mission,0,sizeof(amw_mission));memset(amw_known,0,sizeof(amw_known));
    amw_answered=amw_native=amw_none=amw_refreshes=amw_refused=0;
    if(!view_cas_bytes(AMW_SITE,amw_original_call,amw_patched,5)) {amw_why="site";return 0;}
    amw_installed=1;amw_why="-";return 1;
}
static void amw_restore(void) {
    if(amw_installed && view_cas_bytes(AMW_SITE,amw_patched,amw_original_call,5)) {amw_installed=0;amw_why="off";}
    else if(amw_installed) amw_why="restore";
}
static int amw_status(char *out,size_t cap) {
    return snprintf(out,cap," waypoint=%d/%lld/%lld/%lld/%lld/%lld/%s",amw_installed,(long long)amw_answered,(long long)amw_native,
                    (long long)amw_none,(long long)amw_refreshes,(long long)amw_refused,amw_why);
}
