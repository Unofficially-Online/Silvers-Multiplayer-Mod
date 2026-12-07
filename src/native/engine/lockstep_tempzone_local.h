/* A temporary zone is the simulation's (native_gate_tempzone_local, a session default; Windows gate).
 *
 * Report (showcase take map4h, 2 Dec 11:20, 4 clients at 150 ms): each player plotted a course to a point a few km off a
 * station (SetGuidance with an offset) and started X4's autopilot by its key; the clients parted at tick 491, one client
 * having made objects the others had not. Players do this all the time: a right-click on empty space of the map or the
 * HUD, "Plot course", Shift+A.
 *
 * What X4 does [static, 9.00]. A temporary zone (U::Zone, macro tempzone) is made by U::Sector::CreateTempZone 0x787660
 * (sector, &zone, pose): a new zone from the universe's factory (0x95f480, a runtime ID), an AddTempZoneEvent posted on
 * the sector (it joins the sector), and the zone's use stamped in the zone reference table 0x8439d0 (header 0x2f5e400:
 * per zone ID a count and a time, lockstep_join_world.h ZREF). A temporary zone's kill check 0x839de0 keeps an empty zone
 * while that table holds a count for it or a time less than a hold ago. Besides the simulation (ships entering empty
 * space, MD's create actions, the autopilot's and the AI's route searches), the UI asks for zones itself:
 *   GetZoneAt 0x1afb70      the export the map's and the interact menu's plotCourse call for a place in a sector
 *                           (menu.plotCourse: object = GetZoneAt(sector, offset), then SetGuidance(object, offset)):
 *                           FindZoneAt, and CreateTempZone at 0x1afc72 when no zone holds the place;
 *   0x5c97e0 (0x5cae6d)     the galaxy route search, for a path element whose place no zone holds; it is called by
 *                           the map's route display 0xde4310 and the mission manager's objective route 0x11461c0 through
 *                           0xa32f80 (a client's own course: lockstep_guidance_local.h 'route'), as well as by the
 *                           simulation (GetGlobalPathAction, the autopilot's start 0x72bf20, the AI's move);
 *   0xded080 (0xded4fb)     the map's display of a ship's order queue (0xde4a00 walks AI::OrderQueue: per order the zone
 *                           at the order's place, then its route through 0xde4310): a fleet ship's Fly to a place drawn
 *                           on an open map made the zone at that place on that client;
 *   0xe03190 (0xe032e6)     the map's build plot placement (U::BuildPlotPlacementMapBehavior::vfunc61);
 *   0x785ad0 (0x785b4e)     find-or-create a zone at a place; the mission manager's objective route 0x11461c0 calls it
 *                           for the active mission's target place (0x11495bc, create=1, no "made" flag) and uses the
 *                           zone without a test (a course on a sector crashed there: 0x3db8ec, live 2 Dec 13:08);
 *   U::Sector::FindZoneAt 0x7858e0  stamps a found temporary zone's use (its call of 0x8439d0 returns to 0x785abf).
 * A call made for this client's own display (the UI, a presentation scope, a client's own course route) made a zone in
 * the world of one client only, and a lookup there moved one zone's use time on one client only: the next simulation
 * lookup at that place found the zone on one client and made one (shared runtime IDs) on the others, and a kill check
 * kept a zone on one client and removed it on the others.
 *
 * Here: CreateTempZone's and the stamp's entries are ours (each first instruction on a trampoline of this module's near
 * page, as lockstep_undock_screen.h does). A call whose stack is this client's own, by the same rules as the runtime
 * IDs' ui list (lockstep_runtime_ids.h rid_route_of: the presentation scope, a presentation id this client dispatched, a
 * call this client makes alone for its view, the site table's UI frames such as UI::CUIController::Move and the render,
 * the probe's own frame excepted; and the guidance route 0xa32fe3 of lockstep_guidance_local.h), is local:
 *   create, from GetZoneAt    no zone is made: GetZoneAt is handed the sector itself, so it answers the sector with
 *                             the offset as given (in the sector's frame: the transform of a sector to itself). The
 *                             menus then plot the course on the sector with that offset, which X4's guidance takes as a
 *                             place in space (md/guidance.xml FlyToPosition: NearComponent distanceto.[sector, offset]),
 *                             and the autopilot takes the sector and the offset from the course (move.autopilot's sector
 *                             branch: get_safe_pos in the sector). The course is display only; whatever zone the flight
 *                             needs, the simulation makes when the autopilot (replayed on every client) and the ship's
 *                             own pathing ask, at the same tick on every client.
 *   create, the objective route  the sector itself, as for GetZoneAt, in ANY context: MissionObjective::ConvertToHint
 *                             (0x11461c0) turns a target that is a sector with an offset into the zone at that place,
 *                             at the objective's creation and again every few seconds in the simulation's frame, for the
 *                             active mission: this client's own course too. So the hint runs on the sector and the place
 *                             in its frame on every client alike; FindZoneAt's stamp under it is skipped the same way.
 *   create, the order display and the route search  no zone (the zone pointer 0): both test it and go on without one
 *                             (the order without that zone's line, the route's path ends there).
 *   create, the build placement and any other caller  X4's (counted plot= / findmake= / other=): the preview stands in
 *                             the zone it gets, and a caller this module does not know may not test for none (open:
 *                             those zones are this client's alone).
 *   stamp, from FindZoneAt    not stamped: a lookup for this client's display leaves the table as the simulation has it.
 *   found, for a course       GetZoneAt (this client's own) and the objective route's find-or-create (any context) find
 *                             no temporary zone either: FindZoneAt's slot is emptied at its stamp (the only temporary
 *                             zones it answers are the stamped ones), so the caller goes on to its CreateTempZone call,
 *                             which hands it the sector as above (GetZoneAt's call is taken as this client's own by
 *                             hand-over from the find, the same call on the same thread). Counted found=.
 * Why found too (apxtalk, 3 Dec 14:47, 9.00 at 150 ms, players in different clusters): player 2 plotted a course to a
 * place 90 km ahead in Argon Prime where a temporary zone of the simulation's already stood; GetZoneAt found that zone
 * and the course was set on it. X4's guidance holds every temporary zone on its route by the zone's vfuncs 0x1348/0x1350
 * (0x843ac0/0x843af0: the reference table's add 0x843810 and drop 0x843930, a count and a time) from its route copies
 * and their ends (0x1143ab1/0x1143f32 add; 0x113ced4, 0x1144591, 0xe7a031, 0x1129eb1, 0x112d2b6 drop), on the client
 * whose course it is, in the UI and in the simulation's frame alike. The kill check kept the zone on player 2's client
 * and removed it on player 1's; at tick 9375 a new temporary zone in the same sector was in range of it on player 2's
 * client only, the activation walk linked the two (0x83c0d0: two connection objects, two runtime IDs) and every later
 * runtime ID parted. A course on the sector holds no zone: the sector's vfunc 0x1348 adds nothing (not temporary).
 * The simulation's calls are X4's own, on every client. Players keep the stock menus: the menus' only reader of the
 * course's object, GetActiveGuidanceMissionComponent in "Plot course" / "Remove course" (both plotCourse functions and
 * the interact menu's entry), is answered by the probe as for X4's own temporary zone: a course this client plotted to a
 * place is never the clicked sector itself (tools/dev/native_gate_ui_replay_core.lua K.tzl_wrap).
 * Pins: CreateTempZone's first 0x70 bytes (before the solver init's allocation site 0x7876d2), GetZoneAt (its call
 * site), FindZoneAt (its stamp call site; tempzone_order's live pin reads the same bytes, unpatched here) and the
 * stamp, the find-or-create and the objective route's call. Restored on stop. Status installed= intact= on= why=
 * sector=zone_at:N,objective:N refused=map:N,route:N x4=plot:N,findmake:N,other:N stamps= found=zone_at:N,objective:N sim=
 * course= last=<site>@<tick>. */
#define TZL_CREATE 0x787660u             /* U::Sector::CreateTempZone(sector, &zone, pose) */
#define TZL_CREATE_PIN 0x70u
#define TZL_CREATE_SHA "33e567ec0ed1b7f86f9de65358454bd98ce855a3dac07e5de1f3dbe682f30f10"
#define TZL_ZONE_AT 0x1afb70u            /* the GetZoneAt export */
#define TZL_ZONE_AT_SIZE 0x197u
#define TZL_ZONE_AT_SHA "a6a6801cf6c2b20b290f8d043c9339ad5dfaf55d11647b59672cbb2ee2efda51"
#define TZL_ZONE_AT_RET 0x1afc77u        /* its call of CreateTempZone returns here */
#define TZL_ZONE_AT_FIND_RET 0x1afc1du   /* its call of FindZoneAt returns here (then: no zone -> CreateTempZone) */
#define TZL_FIND 0x7858e0u               /* U::Sector::FindZoneAt(sector, &zone, pose): rdi = &zone throughout */
#define TZL_FIND_SLOT 0x7858f3u          /* mov rdi,rdx: the zone's slot */
#define TZL_FIND_STAMP_CALL 0x785ab7u    /* mov rcx,[rdi]; call stamp: the found zone is the slot's */
#define TZL_FIND_SIZE 0x1ebu
#define TZL_FIND_SHA "53cc4c1a65844791e9e04f9fa0f71514601ed48f308fb97d3053141753de17d6"
#define TZL_FIND_STAMP_RET 0x785abfu     /* its call of the stamp returns here */
#define TZL_STAMP 0x8439d0u              /* the zone reference table: a zone's use, time = now */
#define TZL_STAMP_SIZE 0xe5u
#define TZL_STAMP_SHA "beb9456dc0f87efc8dab9374bb0001f5e64ec121b20d15c39b472f2cbddef950"
#define TZL_MAP_RET 0xded500u            /* the map's order display, the route search and the build placement (counted apart) */
#define TZL_ROUTE_RET 0x5cae72u
#define TZL_PLOT_RET 0xe032ebu
#define TZL_FINDMAKE 0x785ad0u           /* find-or-create a zone at a place (FindZoneAt, then CreateTempZone) */
#define TZL_FINDMAKE_SIZE 0xb6u
#define TZL_FINDMAKE_SHA "56214456479bfed5ae7e728d8ad1857fc4ecf0c614c6b63e89b080f3d15aed1f"
#define TZL_FINDMAKE_RET 0x785b53u       /* its call of CreateTempZone returns here */
#define TZL_FINDMAKE_FIND_RET 0x785b02u  /* its call of FindZoneAt returns here (then: no zone and create=1 -> CreateTempZone) */
#define TZL_OBJECTIVE_RET 0x11495c1u     /* the objective route's call of 0x785ad0 returns here (in the caller's stack) */
#define TZL_OBJECTIVE_PIN 0x1149597u     /* that call's chunk: create=1, no flag pointer, the zone used at once */
#define TZL_OBJECTIVE_PIN_SIZE 0x2du
#define TZL_OBJECTIVE_PIN_SHA "0e203a11072b971ab3e45ea16b9e6408bea51db87ebc87b40f65a13b085ba6b6"
#define TZL_PAGE 0x1000u
#define TZL_CREATE_STUB 0x00u            /* jmp [rip] -> tzl_create_hook */
#define TZL_CREATE_TRAMPOLINE 0x20u      /* CreateTempZone's first two instructions, then on at +7 */
#define TZL_STAMP_STUB 0x40u             /* mov rdx,rdi (FindZoneAt's slot, read only from that caller); jmp [rip] -> tzl_stamp_hook */
#define TZL_STAMP_TRAMPOLINE 0x60u
enum {TZL_SITE_ZONE_AT=0,TZL_SITE_MAP,TZL_SITE_ROUTE,TZL_SITE_PLOT,TZL_SITE_OTHER,TZL_SITE_OBJECTIVE,TZL_SITE_FINDMAKE,TZL_SITES};
/* Who called FindZoneAt, by the frame above the stamp's return: GetZoneAt, the find-or-create, another. */
enum {TZL_FINDER_OTHER=0,TZL_FINDER_ZONE_AT,TZL_FINDER_FINDMAKE,TZL_FINDERS};
static const unsigned char tzl_stamp_stub_head[3]={0x48,0x89,0xfa};                   /* mov rdx,rdi */
static const unsigned char tzl_create_head[7]={0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x08};   /* mov r11,rsp; mov [r11+8],rbx */
static const unsigned char tzl_stamp_head[5]={0x48,0x89,0x5c,0x24,0x18};              /* mov [rsp+0x18],rbx */
typedef int64_t *(*tzl_create_fn)(void *sector,int64_t *zone,const void *pose);
typedef uint64_t (*tzl_stamp_fn)(void *zone);
static volatile LONG tzl_on;
static int tzl_installed;
static const char *tzl_why="-";
static unsigned char *tzl_page;
static unsigned char tzl_create_patched[5],tzl_stamp_patched[5];
static volatile LONG64 tzl_local_creates[TZL_SITES],tzl_stamps_skipped,tzl_sim_creates,tzl_last_tick;
static volatile LONG tzl_last_site=-1;
/* Temporary zones found for a course and answered as none (found=zone_at:N,objective:N), and the thread whose GetZoneAt
 * the find did that for: its CreateTempZone call next is this client's own (0: none pending). */
static volatile LONG64 tzl_found[TZL_FINDERS];
static volatile LONG tzl_handoff;
/* The sector the last GetZoneAt of this client's own was handed, as a runtime ID, and how many such answers so far: the
 * probe reads them (gate.tempzone_local_course) to answer the menus' "is the course this object". */
static volatile LONG64 tzl_course_sector,tzl_course_seq;
static tzl_create_fn tzl_create_test;    /* tests: X4's CreateTempZone */
static tzl_stamp_fn tzl_stamp_test;      /* tests: X4's stamp */
static int (*tzl_local_test)(void);      /* tests: whether the caller is this client's own */
static int tzl_objective_test;           /* tests: whether the objective route's return is on the stack */
static unsigned tzl_finder_test;         /* tests: FindZoneAt's caller */
/* Which caller a return address is (the running build's addresses of the 9.00 RVAs, lockstep_builds.h). */
static unsigned tzl_site(uintptr_t from,uintptr_t base) {
    const unsigned char *b=(const unsigned char*)base;
    return from==(uintptr_t)X4B(b,TZL_ZONE_AT_RET)?TZL_SITE_ZONE_AT:from==(uintptr_t)X4B(b,TZL_MAP_RET)?TZL_SITE_MAP:
           from==(uintptr_t)X4B(b,TZL_ROUTE_RET)?TZL_SITE_ROUTE:from==(uintptr_t)X4B(b,TZL_PLOT_RET)?TZL_SITE_PLOT:
           from==(uintptr_t)X4B(b,TZL_FINDMAKE_RET)?TZL_SITE_FINDMAKE:TZL_SITE_OTHER;
}
#ifndef RID_OWN_PLATFORM
/* FindZoneAt's caller: the frame right above the stamp's return in FindZoneAt (9.00 RVAs). */
static unsigned tzl_finder_of(const uint32_t *frames,unsigned count) {
    for(unsigned i=0;i+1<count;i++) if(frames[i]==TZL_FIND_STAMP_RET)
        return frames[i+1]==TZL_ZONE_AT_FIND_RET?TZL_FINDER_ZONE_AT:frames[i+1]==TZL_FINDMAKE_FIND_RET?TZL_FINDER_FINDMAKE:TZL_FINDER_OTHER;
    return TZL_FINDER_OTHER;
}
/* This client's own call, by the runtime IDs' ui rules (rid_route_of, without its counters); *objective: the objective
 * route's call of the find-or-create is on the stack; *finder (when asked): FindZoneAt's caller under a stamp. */
static int tzl_local_native(int *objective,unsigned *finder) {
    if(!InterlockedCompareExchange(&rid_local_on,0,0) || !rid_sealed) return 0;
    uint32_t frames[RID_STACK];const unsigned count=rid_frames_of(NULL,frames);
    for(unsigned i=0;objective && i<count;i++) if(frames[i]==TZL_OBJECTIVE_RET) *objective=1;
    if(finder) *finder=tzl_finder_of(frames,count);
    const DWORD me=GetCurrentThreadId();
    if(me==ui_thread && InterlockedCompareExchange(&pres_open,0,0)) return 1;
    if(me==ui_thread && InterlockedCompareExchange(&uirep_dispatch_depth,0,0)>0) return 1;
    if(rid_scope_thread && rid_scope_thread==me) return 1;
    if(rid_site_route(frames,count,InterlockedCompareExchange(&rid_probe_frame,0,0)!=0)==RID_ROUTE_UI) return 1;
    if(InterlockedCompareExchange(&glocal_on,0,0)) for(unsigned i=0;i<count;i++) if(frames[i]==GLOCAL_ROUTE_RET) return 1;
    return 0;
}
#else
static int tzl_local_native(int *objective,unsigned *finder) {(void)objective;(void)finder;return 0;}
#endif
static int tzl_local(int *objective,unsigned *finder) {
    if(!tzl_local_test) return tzl_local_native(objective,finder);
    if(objective) *objective=tzl_objective_test;
    if(finder) *finder=tzl_finder_test;
    return tzl_local_test();
}
static void tzl_note(unsigned site) {
    InterlockedIncrement64(&tzl_local_creates[site]);InterlockedExchange(&tzl_last_site,(LONG)site);
    InterlockedExchange64(&tzl_last_tick,(LONG64)stats.issued);
}
/* CreateTempZone through this module: a local caller gets no zone (GetZoneAt: the sector; the build placement and
 * callers not known here: X4's); the objective route's find-or-create gets the sector in any context (it runs for this
 * client's own course in the simulation's frame too, every few seconds); the simulation X4's. GetZoneAt's call right
 * after its find was answered as none here (the hand-over, this thread) is this client's own without asking again. */
static int64_t *tzl_create_impl(tzl_create_fn original,uintptr_t from,void *sector,int64_t *zone,const void *pose) {
    int objective=0;
    const int on=InterlockedCompareExchange(&tzl_on,0,0)!=0;
    const unsigned site0=on?tzl_site(from,(uintptr_t)image):TZL_SITE_OTHER;
    const LONG me=(LONG)GetCurrentThreadId();
    const int handed=on && site0==TZL_SITE_ZONE_AT && InterlockedCompareExchange(&tzl_handoff,0,me)==me;
    const int local=on && zone && (handed || tzl_local(&objective,NULL));
    if(on && zone && (local || (objective && site0==TZL_SITE_FINDMAKE))) {
        unsigned site=site0;
        if(site==TZL_SITE_FINDMAKE && objective) site=TZL_SITE_OBJECTIVE;
        tzl_note(site);
        if(site==TZL_SITE_PLOT || site==TZL_SITE_OTHER || site==TZL_SITE_FINDMAKE || !sector) return original(sector,zone,pose);   /* X4's, counted */
        if(site==TZL_SITE_ZONE_AT || site==TZL_SITE_OBJECTIVE) {
            uint64_t id=0;
            if(site==TZL_SITE_ZONE_AT && read_local((unsigned char*)sector+8,&id,8)) {InterlockedExchange64(&tzl_course_sector,(LONG64)id);InterlockedIncrement64(&tzl_course_seq);}
            *zone=(int64_t)(uintptr_t)sector;
        } else *zone=0;
        return zone;
    }
    if(InterlockedCompareExchange(&tzl_on,0,0)) InterlockedIncrement64(&tzl_sim_creates);
    return original(sector,zone,pose);
}
static __attribute__((noinline)) int64_t *tzl_create_hook(void *sector,int64_t *zone,const void *pose) {
    return tzl_create_impl(tzl_create_test?tzl_create_test:(tzl_create_fn)(void*)(tzl_page+TZL_CREATE_TRAMPOLINE),
                           (uintptr_t)__builtin_return_address(0),sector,zone,pose);
}
/* The stamp through this module: FindZoneAt's lookup for this client's display leaves the table alone. A temporary zone
 * it found for a course (this client's GetZoneAt, the objective route's find-or-create) is answered as none: `slot` is
 * FindZoneAt's (its rdi, handed over by the stub; read only when FindZoneAt is the caller and it still holds this zone). */
static uint64_t tzl_stamp_impl(tzl_stamp_fn original,uintptr_t from,void *zone,int64_t *slot) {
    int objective=0;unsigned finder=TZL_FINDER_OTHER;
    if(InterlockedCompareExchange(&tzl_on,0,0) && from==(uintptr_t)X4P(TZL_FIND_STAMP_RET)) {
        const int local=tzl_local(&objective,&finder);
        if(local || objective) {
            InterlockedIncrement64(&tzl_stamps_skipped);
            if(slot && zone && *slot==(int64_t)(uintptr_t)zone &&
               ((local && finder==TZL_FINDER_ZONE_AT) || (objective && finder==TZL_FINDER_FINDMAKE))) {
                *slot=0;InterlockedIncrement64(&tzl_found[finder]);
                if(finder==TZL_FINDER_ZONE_AT) InterlockedExchange(&tzl_handoff,(LONG)GetCurrentThreadId());
            }
            return 0;
        }
    }
    return original(zone);
}
static __attribute__((noinline)) uint64_t tzl_stamp_hook(void *zone,int64_t *slot) {
    return tzl_stamp_impl(tzl_stamp_test?tzl_stamp_test:(tzl_stamp_fn)(void*)(tzl_page+TZL_STAMP_TRAMPOLINE),
                          (uintptr_t)__builtin_return_address(0),zone,slot);
}
/* FindZoneAt's slot as the stamp stub reads it: rdi = &zone from its entry, the stamp's zone loaded from [rdi]. */
static const unsigned char tzl_find_slot[3]={0x48,0x8b,0xfa},tzl_find_stamp_load[3]={0x48,0x8b,0x0f};   /* mov rdi,rdx; mov rcx,[rdi] */
/* The image as this module believes it: the four functions, the four call sites, the two heads and FindZoneAt's slot. */
static int tzl_pins(const unsigned char *base) {
    int32_t a=0,b=0,c=0,d=0;memcpy(&a,X4B(base,TZL_ZONE_AT_RET-4u),4);memcpy(&b,X4B(base,TZL_FIND_STAMP_RET-4u),4);
    memcpy(&c,X4B(base,TZL_ZONE_AT_FIND_RET-4u),4);memcpy(&d,X4B(base,TZL_FINDMAKE_FIND_RET-4u),4);
    return hash_ok(X4B(base,TZL_CREATE),TZL_CREATE_PIN,TZL_CREATE_SHA) && !memcmp(X4B(base,TZL_CREATE),tzl_create_head,sizeof(tzl_create_head)) &&
           hash_ok(X4B(base,TZL_ZONE_AT),TZL_ZONE_AT_SIZE,TZL_ZONE_AT_SHA) && hash_ok(X4B(base,TZL_FIND),TZL_FIND_SIZE,TZL_FIND_SHA) &&
           hash_ok(X4B(base,TZL_STAMP),TZL_STAMP_SIZE,TZL_STAMP_SHA) && !memcmp(X4B(base,TZL_STAMP),tzl_stamp_head,sizeof(tzl_stamp_head)) &&
           X4B(base,TZL_ZONE_AT_RET-5u)[0]==0xe8 && X4REL(TZL_ZONE_AT_RET,a)==TZL_CREATE &&
           X4B(base,TZL_FIND_STAMP_RET-5u)[0]==0xe8 && X4REL(TZL_FIND_STAMP_RET,b)==TZL_STAMP &&
           X4B(base,TZL_ZONE_AT_FIND_RET-5u)[0]==0xe8 && X4REL(TZL_ZONE_AT_FIND_RET,c)==TZL_FIND &&
           X4B(base,TZL_FINDMAKE_FIND_RET-5u)[0]==0xe8 && X4REL(TZL_FINDMAKE_FIND_RET,d)==TZL_FIND &&
           !memcmp(X4B(base,TZL_FIND_SLOT),tzl_find_slot,sizeof(tzl_find_slot)) &&
           !memcmp(X4B(base,TZL_FIND_STAMP_CALL),tzl_find_stamp_load,sizeof(tzl_find_stamp_load)) && TZL_FIND_STAMP_CALL+8u==TZL_FIND_STAMP_RET &&
           hash_ok(X4B(base,TZL_FINDMAKE),TZL_FINDMAKE_SIZE,TZL_FINDMAKE_SHA) &&
           hash_ok(X4B(base,TZL_OBJECTIVE_PIN),TZL_OBJECTIVE_PIN_SIZE,TZL_OBJECTIVE_PIN_SHA);
}
/* One 16-byte CAS of n bytes at image+rva (pview_cas on this module's image: the arming comes before the pilot modules'). */
static int tzl_cas(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n) {
    unsigned char *block=X4P((rva&~15u));DWORD old,ignored;
    if(((rva+n-1)&~15u)!=(rva&~15u) || !VirtualProtect(block,16,PAGE_EXECUTE_READWRITE,&old)) return 0;
    unsigned __int128 current,desired;memcpy(&current,(const void*)block,16);desired=current;
    int ok=!memcmp((unsigned char*)&current+(rva&15u),expected,n);
    if(ok) {memcpy((unsigned char*)&desired+(rva&15u),value,n);ok=__sync_val_compare_and_swap((unsigned __int128*)block,current,desired)==current;}
    VirtualProtect(block,16,old,&ignored);FlushInstructionCache(GetCurrentProcess(),block,16);
    return ok;
}
static unsigned char *tzl_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(TZL_CREATE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),TZL_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t lo=(intptr_t)p-(intptr_t)(X4P(TZL_ZONE_AT)),hi=(intptr_t)p-(intptr_t)(X4P(TZL_STAMP));
            if(lo>INT32_MIN+0x1000000 && lo<INT32_MAX-0x1000000 && hi>INT32_MIN+0x1000000 && hi<INT32_MAX-0x1000000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* gate.tempzone_local(1): with the runtime IDs' local lists (UI thread, before the load). 1: both entries are ours. */
static int tzl_arm(void) {
    DWORD old,ignored;int32_t rel;
    if(tzl_installed) {InterlockedExchange(&tzl_on,1);return 1;}
    if(!image) {tzl_why="no_image";return 0;}
    if(GetCurrentThreadId()!=ui_thread) {tzl_why="thread";return 0;}
    if(!InterlockedCompareExchange(&rid_local_on,0,0)) {tzl_why="needs_runtime_ids_local";return 0;}
    if(!tzl_pins(image)) {tzl_why="pins";return 0;}
    if(((TZL_CREATE+4u)&~15u)!=(TZL_CREATE&~15u) || ((TZL_STAMP+4u)&~15u)!=(TZL_STAMP&~15u)) {tzl_why="blocks";return 0;}
    if(!tzl_page && !(tzl_page=tzl_alloc_page())) {tzl_why="page";return 0;}
    if(!VirtualProtect(tzl_page,TZL_PAGE,PAGE_READWRITE,&old)) {tzl_why="protect";return 0;}
    memset(tzl_page,0xcc,0x80);
    pview_abs_jump(tzl_page+TZL_CREATE_STUB,(void*)tzl_create_hook);
    memcpy(tzl_page+TZL_CREATE_TRAMPOLINE,tzl_create_head,sizeof(tzl_create_head));
    pview_abs_jump(tzl_page+TZL_CREATE_TRAMPOLINE+sizeof(tzl_create_head),X4P(TZL_CREATE)+sizeof(tzl_create_head));
    memcpy(tzl_page+TZL_STAMP_STUB,tzl_stamp_stub_head,sizeof(tzl_stamp_stub_head));
    pview_abs_jump(tzl_page+TZL_STAMP_STUB+sizeof(tzl_stamp_stub_head),(void*)tzl_stamp_hook);
    memcpy(tzl_page+TZL_STAMP_TRAMPOLINE,tzl_stamp_head,sizeof(tzl_stamp_head));
    pview_abs_jump(tzl_page+TZL_STAMP_TRAMPOLINE+sizeof(tzl_stamp_head),X4P(TZL_STAMP)+sizeof(tzl_stamp_head));
    if(!VirtualProtect(tzl_page,TZL_PAGE,PAGE_EXECUTE_READ,&ignored)) {tzl_why="protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),tzl_page,TZL_PAGE);
    rel=(int32_t)((intptr_t)(tzl_page+TZL_CREATE_STUB)-(intptr_t)(X4P(TZL_CREATE)+5));
    tzl_create_patched[0]=0xe9;memcpy(tzl_create_patched+1,&rel,4);
    rel=(int32_t)((intptr_t)(tzl_page+TZL_STAMP_STUB)-(intptr_t)(X4P(TZL_STAMP)+5));
    tzl_stamp_patched[0]=0xe9;memcpy(tzl_stamp_patched+1,&rel,4);
    if(!tzl_cas(TZL_STAMP,tzl_stamp_head,tzl_stamp_patched,5)) {tzl_why="stamp_entry";return 0;}
    if(!tzl_cas(TZL_CREATE,tzl_create_head,tzl_create_patched,5)) {(void)tzl_cas(TZL_STAMP,tzl_stamp_patched,tzl_stamp_head,5);tzl_why="create_entry";return 0;}
    tzl_installed=1;tzl_why="-";InterlockedExchange(&tzl_on,1);return 1;
}
/* Every gate boundary: both entries still ours (another writer would bring X4's zones back to one client). */
static int tzl_intact(void) {
    if(!tzl_installed) return 1;
    return !memcmp(X4P(TZL_CREATE),tzl_create_patched,5) && !memcmp(X4P(TZL_STAMP),tzl_stamp_patched,5);
}
static void tzl_restore(void) {
    InterlockedExchange(&tzl_on,0);
    if(!tzl_installed) return;
    const int a=tzl_cas(TZL_CREATE,tzl_create_patched,tzl_create_head,5),b=tzl_cas(TZL_STAMP,tzl_stamp_patched,tzl_stamp_head,5);
    if(a && b) tzl_installed=0;
}
static int tzl_status(char *out,size_t capacity) {
    const LONG site=InterlockedCompareExchange(&tzl_last_site,0,0);
    static const char *const names[TZL_SITES]={"zone_at","map","route","plot","other","objective","findmake"};
    const int n=snprintf(out,capacity,"installed=%d intact=%d on=%ld why=%s sector=zone_at:%lld,objective:%lld refused=map:%lld,route:%lld x4=plot:%lld,findmake:%lld,other:%lld stamps=%lld found=zone_at:%lld,objective:%lld sim=%lld course=%llx/%lld last=%s@%lld",
        tzl_installed,tzl_intact(),(long)InterlockedCompareExchange(&tzl_on,0,0),tzl_why,(long long)tzl_local_creates[TZL_SITE_ZONE_AT],
        (long long)tzl_local_creates[TZL_SITE_OBJECTIVE],(long long)tzl_local_creates[TZL_SITE_MAP],(long long)tzl_local_creates[TZL_SITE_ROUTE],
        (long long)tzl_local_creates[TZL_SITE_PLOT],(long long)tzl_local_creates[TZL_SITE_FINDMAKE],(long long)tzl_local_creates[TZL_SITE_OTHER],(long long)tzl_stamps_skipped,
        (long long)tzl_found[TZL_FINDER_ZONE_AT],(long long)tzl_found[TZL_FINDER_FINDMAKE],(long long)tzl_sim_creates,
        (unsigned long long)tzl_course_sector,(long long)tzl_course_seq,site>=0 && site<TZL_SITES?names[site]:"-",(long long)tzl_last_tick);
    return n>0 && (size_t)n<capacity?n:0;
}
