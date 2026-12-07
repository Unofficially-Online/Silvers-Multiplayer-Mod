/* A ship keeps its engine-parameter refresh when its controls change hands (native_gate_engine_event, a session default;
 * needs native_gate_engine_refresh_rng).
 *
 * The bug (6 Dec 2026): the fighter player 2 had flown crossed a gate under its NPC pilot and crawled on at 153 m/s with
 * its travel drive on and 300 km to go. It had no pending U::UpdateEngineParametersEvent (type 0x20f); with that one event
 * put back into the save it flew 1.4 to 1.8 km/s.
 *
 * What X4 does [pinned 9.00]. A ship far from every player takes its engines' parameters (the travel drive's factor among
 * them) only from that event: the controller's listener 0xea1d70 refreshes and posts the next one 8 to 10 s on, a chain
 * that stays broken once broken (near a player the controller's upkeep 0xea77f0 refreshes too). The chain starts where a
 * controller binds to a ship (0xea8cf0) and ends where one lets go (ClearOwner 0xea9230: 0x99a870 removes the event).
 * At a take or a release of the controls (0x4500a0, 0x450380) the ship already has a controller: the new one is built from
 * it (0xea4c00: it takes over the ship, the pathing agent and the listening, and clears the old one's +0x58, "owns the
 * agent"; nothing posted). The ship's set-controller 0x745e00 then tells the OLD one it has no owner: ClearOwner sees by
 * +0x58 that the pathing agent is no longer its own and leaves it, but removes the event that is the new one's. The new
 * one is told its owner, which it has already: no bind, no post. So X4 itself loses the chain at every stand-up in space
 * and at every seat taken from an AI, for player 1 too. Plain X4 mends it whenever a map shows the ship (0xdcaa00 posts
 * one due now), which in a session is blocked, because it happens on one client only (lockstep_ui_lazy.h, the target
 * "map"): here a lost chain stays lost until the ship docks.
 *
 * Here:
 *   keep    ClearOwner's removal (the call 0xea9267) goes through a stub (mov r9,rdi: the controller; jmp) to eev_clear:
 *           a controller that handed its agent on (+0x58 clear) removes nothing. Every other ClearOwner as before.
 *   repair  at EEV_REPAIR_AFTER ticks into the window and every EEV_PERIOD ticks from there, on every client (a session's
 *           window is every client's, a joiner's too): each ship with a pathing agent (the manager's tree,
 *           *0x6cf21c8 +0x130: node left +8, right +0x10, ship's ID +0x20, agent +0x28, whose ship +0xef0) whose ship's
 *           controller (class 0x2e, its owner +0x28 the ship) is bound and that has no such event pending gets one, due
 *           one second on. X4's own rule: in a save of 6 Dec all 9,691 other ships with such a controller had one. The map's
 *           mending was every ship's, so is this, whatever lost the event. A joiner takes over the session's events
 *           (lockstep_join_world.h EVQT) and checks at the same ticks. Read only for a ship that has its event.
 * Pins: ClearOwner, the transfer constructor, the removal, the post. The site is checked every gate tick with the other
 * sites. Status (with the engine refresh's): event=installed/kept/removed repair=ships/missing/posted/tick (the last pass), all=passes/posted,
 * us=the slowest pass's, why. */
#define EEV_SITE 0xea9267u            /* call 0x99a870 in NavigationController ClearOwner */
#define EEV_CLEAR_OWNER 0xea9230u
#define EEV_TRANSFER 0xea4c00u
#define EEV_REMOVE 0x99a870u          /* (source, int type, double before; -1: all) */
#define EEV_POST 0x99a3f0u            /* EventSource::PostEvent(source, event, time, immediate) */
#define EEV_EVENT 0x2baf650u          /* U::UpdateEngineParametersEvent's vtable; 0x18 bytes */
#define EEV_MANAGER 0x6cf21c8u        /* the pathing manager */
#define EEV_TREE 0x130u
#define EEV_AGENT_SHIP 0xef0u
#define EEV_CONTROLLER_CLASS 0x2e     /* a NavigationController, a PlayerController too */
#define EEV_OWNS_AGENT 0x58u
#define EEV_REPAIR_AFTER 30u          /* ticks behind the window's take */
#define EEV_PERIOD 9000u              /* ticks between two passes (5 min at 30 a second) */
#define EEV_DUE 1.0                   /* seconds */
#define EEV_NODES_MAX 200000u
#define EEV_EVENTS_MAX 4096u
#define EEV_STUB 17u
typedef void (*eev_remove_fn)(void *source,int type,double before);
static unsigned char *eev_page;
static unsigned char eev_original[5],eev_patched[5];
static int eev_installed;
static const char *eev_why="off";
static volatile LONG64 eev_kept,eev_removed;
static uint64_t eev_ships,eev_missing,eev_posted,eev_repair_tick,eev_passes,eev_all,eev_us;
static eev_remove_fn eev_remove_test;                                   /* tests: in place of X4's removal */
static void *(*join_flight_alloc)(size_t);                              /* lockstep_join_world.h: X4's allocator */
static void (*join_evqt_post)(void *,void *,double,char);               /* lockstep_join_world.h: PostEvent */

__attribute__((noinline)) static void eev_clear(void *source,int type,double before,const unsigned char *controller) {
    unsigned char owns=1;
    if(controller && read_local(controller+EEV_OWNS_AGENT,&owns,1) && !owns) {InterlockedIncrement64(&eev_kept);return;}
    InterlockedIncrement64(&eev_removed);
    (eev_remove_test?eev_remove_test:(eev_remove_fn)(void *)(X4P(EEV_REMOVE)))(source,type,before);
}
/* X4's tree node after this one (parent +0, left +8, right +0x10; the root is the header's left); NULL unreadable. */
static unsigned char *eev_next(unsigned char *node) {
    unsigned char *next=NULL,*left=NULL;
    if(!read_local(node+0x10,&next,8)) return NULL;
    if(next) {
        for(unsigned depth=0;depth<128u;depth++) {
            if(!read_local(next+8,&left,8)) return NULL;
            if(!left) return next;
            next=left;
        }
        return NULL;
    }
    for(unsigned depth=0;depth<128u;depth++) {
        if(!read_local(node,&next,8) || !next || !read_local(next+8,&left,8)) return NULL;
        if(left==node) return next;
        node=next;
    }
    return NULL;
}
/* An engine-parameter refresh pending on this ship: 1 yes, 0 no, -1 unreadable. */
static int eev_pending(const unsigned char *ship) {
    unsigned char *queue=NULL,*node=NULL,*event=NULL;uint64_t count=0;void *vtable=NULL;
    if(!read_local(ship+0x20,&queue,8)) return -1;
    if(!queue) return 0;
    if(!read_local(queue+0x28,&count,8) || count>EEV_EVENTS_MAX || (count && !read_local(queue+0x20,&node,8))) return -1;
    for(uint64_t i=0;i<count;i++) {
        if(!node || node==queue || !read_local(node+0x28,&event,8) || !event || !read_local(event,&vtable,8)) return -1;
        if(vtable==(void *)(X4P(EEV_EVENT))) return 1;
        if(i+1u<count) node=eev_next(node);
    }
    return 0;
}
/* The ship's bound controller of the class that listens for the event (the chain the take and the release walk). */
static int eev_bound(unsigned char *ship) {
    unsigned char *c=NULL,*owner=NULL;
    if(!read_local(ship+0x200,&c,8)) return 0;
    for(unsigned steps=0;c && steps<16u;steps++) {
        void **vtable=NULL;
        if(!read_local(c,&vtable,8) || !vtable) return 0;
        if(((unsigned char(*)(void*,int))vtable[3])(c,EEV_CONTROLLER_CLASS)) return read_local(c+0x28,&owner,8) && owner==ship;
        c=((void*(*)(void*))vtable[20])(c);
    }
    return 0;
}
static void eev_repair(uint64_t tick,double now) {
    unsigned char *manager=NULL,*node=NULL,*left=NULL;
    eev_ships=eev_missing=eev_posted=0;eev_repair_tick=tick;
    if(!read_local(X4P(EEV_MANAGER),&manager,8) || !manager) {eev_why="manager";return;}
    unsigned char *const head=manager+EEV_TREE;
    if(!read_local(head+8,&node,8)) {eev_why="tree";return;}
    if(!node) return;
    for(unsigned depth=0;depth<128u && read_local(node+8,&left,8) && left;depth++) node=left;
    for(unsigned n=0;node!=head;n++) {
        unsigned char *agent=NULL,*ship=NULL;uint64_t key=0,id=0;
        if(!node || n>=EEV_NODES_MAX || !read_local(node+0x20,&key,8) || !read_local(node+0x28,&agent,8)) {eev_why="tree";return;}
        if(agent && read_local(agent+EEV_AGENT_SHIP,&ship,8) && ship && read_local(ship+8,&id,8) && id==key) {
            ++eev_ships;
            if(!eev_pending(ship) && eev_bound(ship)) {
                ++eev_missing;
                uint64_t *event=(uint64_t *)join_flight_alloc(0x18);
                if(event) {
                    event[0]=(uint64_t)(uintptr_t)(X4P(EEV_EVENT));event[1]=0;event[2]=0;
                    join_evqt_post(ship,event,now+EEV_DUE,1);++eev_posted;++eev_all;
                }
            }
        }
        node=eev_next(node);
    }
}
/* The slots' pass (frame thread, no scope open, every tick of the window). */
static void eev_pass(uint64_t tick,uint64_t take) {
    double now=0;LARGE_INTEGER a,b,hz;
    if(!eev_installed || tick<take+EEV_REPAIR_AFTER || (tick-take-EEV_REPAIR_AFTER)%EEV_PERIOD || pstk_scope_slot) return;
    if(!pnat_fn.time(&now)) {eev_why="time";return;}
    QueryPerformanceCounter(&a);
    eev_repair(tick,now);
    QueryPerformanceCounter(&b);QueryPerformanceFrequency(&hz);
    const uint64_t us=hz.QuadPart>0?(uint64_t)((b.QuadPart-a.QuadPart)*1000000/hz.QuadPart):0;
    if(us>eev_us) eev_us=us;
    ++eev_passes;
}
static int eev_pins(void) {
    return image && hash_ok(X4P(EEV_CLEAR_OWNER),364,"a4e5a29a47b9256cd0ca82b0426acef96db4341c8186ed913d9f70deb4553b4f") &&
           hash_ok(X4P(EEV_TRANSFER),654,"5094ca3adf5fe63c6a9f6cd6e98020e405c4ed5f461469ce935973fd7a9afaf1") &&
           hash_ok(X4P(EEV_REMOVE),543,"89f7a46ec199ad14ddf041c5b9ceefba36518a2e87fd3b1565c9f93efcde51b6") &&
           hash_ok(X4P(EEV_POST),807,"5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d");
}
/* mov r9,rdi (ClearOwner's controller); jmp [rip]; abs64 eev_clear */
static void eev_write_stub(unsigned char *p) {
    static const unsigned char code[9]={0x4c,0x8b,0xcf,0xff,0x25,0,0,0,0};const void *target=(const void *)eev_clear;
    memcpy(p,code,9);memcpy(p+9,&target,8);
}
static unsigned char *eev_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(EEV_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(EEV_SITE)+5);
            if(d>INT32_MIN+0x1000 && d<INT32_MAX-0x1000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int eev_install(void) {
    if(eev_installed) return 1;
    if(!eev_pins()) {eev_why="pins";return 0;}
    if(!eev_page && !(eev_page=eev_alloc_page())) {eev_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(eev_page,0x1000,PAGE_READWRITE,&old)) {eev_why="page";return 0;}
    eev_write_stub(eev_page);
    if(!VirtualProtect(eev_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {eev_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),eev_page,0x1000);
    const int32_t rel=(int32_t)((intptr_t)eev_page-(intptr_t)(X4P(EEV_SITE)+5));
    memcpy(eev_original,X4P(EEV_SITE),5);eev_patched[0]=0xe8;memcpy(eev_patched+1,&rel,4);
    eev_kept=eev_removed=0;eev_ships=eev_missing=eev_posted=eev_repair_tick=eev_passes=eev_all=eev_us=0;
    if(eev_original[0]!=0xe8 || !view_cas_bytes(EEV_SITE,eev_original,eev_patched,5)) {eev_why="site";return 0;}
    eev_installed=1;eev_why="-";return 1;
}
static int eev_owned(void) {
    unsigned char want[EEV_STUB];
    if(!eev_installed) return 1;
    eev_write_stub(want);
    return !memcmp(X4P(EEV_SITE),eev_patched,5) && !memcmp(eev_page,want,EEV_STUB);
}
static void eev_restore(void) {
    if(!eev_installed) return;
    if(view_cas_bytes(EEV_SITE,eev_patched,eev_original,5)) {eev_installed=0;eev_why="off";}
    else eev_why="restore";
}
static int eev_status(char *out,size_t cap) {
    const int n=snprintf(out,cap," event=%d/%lld/%lld repair=%llu/%llu/%llu/%llu all=%llu/%llu us=%llu %s",eev_installed,(long long)eev_kept,(long long)eev_removed,
                         (unsigned long long)eev_ships,(unsigned long long)eev_missing,(unsigned long long)eev_posted,
                         (unsigned long long)eev_repair_tick,(unsigned long long)eev_passes,(unsigned long long)eev_all,
                         (unsigned long long)eev_us,eev_why);
    return n>0 && (size_t)n<cap?n:0;
}
