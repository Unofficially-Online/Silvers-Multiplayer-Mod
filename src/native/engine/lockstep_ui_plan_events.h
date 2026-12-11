/* ---- The construction map's own UI events, on every client (native_gate_ui_plan_events, a session default; Windows gate) ----
 * X4's station configuration posts two U::UITriggeredEvents itself, natively, not through the Lua AddUITriggeredEvent the
 * events family replays: when the person puts a module into the plan, the plan's append (0xe11a80) posts
 * ("AddFloatingItemsToConstructionPlan", "", the module's macro), and when one is taken out, 0xe0dcb0 (two posts) and
 * 0xe124a0 post ("RemoveMacroFromConstructionPlan", "", the macro), each with PostEventDeferred 0x99a720 on the universe's
 * player (0x3d198f8 +0x230) at the thread's game time. The construction map is one client's own, so the event came on that
 * client only, and MD hears it as event_ui_triggered: the HQ tutorial of the mentor story (x4ep1_mentor_subscription:
 * HQ_Tutorial_Build_Dock_Module_Added, _Storage_Module_Added, _Module_Removed, instantiating cues), the station building
 * tutorial (tutorial_stations_building) and the tutorial scenario listen for them. The owner's two-player game of 10 Dec
 * (16:55): player 1 configured the HQ in the map, chose a dock module (51,812) and placed it (~51,851); on client 1 alone
 * the cue X4Ep1_Mentor_Subscriptions.Phase_Terranborn_Build_Dock_Tutorial.HQ_Tutorial_Build_Dock_Module_Added made an
 * instance (runtime ID 24b25f) and added the macro to its $NewModules (help lines, the mentor's line, and the Confirm cue's
 * $NewModules.count check after it): client 1 one shared ID more from 51,852 for good, the digest part rid.
 * The whole class: every place in X4.exe that builds a U::UITriggeredEvent (its vtable 0x2ba6e90 is written at 0x9cc9cc,
 * 0xb1c932, 0xe0dfed, 0xe0e1f3, 0xe1225f and 0xe126c3, the same six in the hotfix): the Lua binding AddUITriggeredEvent
 * (0xb1c7c0, replayed by the events family), the save's import of a pending event (0x9cc9a0, the load: the same on every
 * client) and these four posts of the construction map. Nothing else makes one.
 * Here the four post sites call stubs on a page of this module's near the image. On the editing client, in the UI's local
 * phase, the event is read (screen, control, its value: a macro by name, or none), dropped as X4 drops an event of a dead
 * source, and sent as an event of the slot (op UIPEV_OP, events family, slot 1, or slot k with personal missions); every
 * client then builds the same event in the native apply (path_release, slot k in its scope) and posts it on the universe's
 * player of that moment at its game time: the cue runs on every client at the same tick. A post outside the local phase,
 * without the events family, of another slot, with a value of another kind or another source is dropped on that client
 * (nothing anywhere: the tutorial misses that step on every client alike) and counted.
 * Pins: each site's block from its vtable store to the post (both images by the build table), the post routine, the value
 * box 0xd19940, the string assign 0x975a0, the macro lookup, the vtable's destructor and GetType. Installed by
 * gate.ui_plan_events(events) after the replay arms (frame thread, before the first tick; sites that cross a 16-byte
 * block are written whole then), restored at stop. Status in UI_REPLAY_STATUS: " plan_events=installed/seen/sent/dropped/
 * applied/stale last=<why>". */
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
#define UIPEV_POST 0x99a720u          /* U::EventSource::PostEventDeferred(source, event, double time) */
#define UIPEV_VTABLE 0x2ba6e90u       /* U::UITriggeredEvent */
#define UIPEV_DESTROY 0x9cc8d0u       /* its slot 0: the destructor (event, 1 = free) */
#define UIPEV_GET_TYPE 0x975220u      /* its slot 1 */
#define UIPEV_ASSIGN 0x975a0u         /* std::string::assign(const char *, size_t) */
#define UIPEV_BOX 0xd19940u           /* a script value on the heap: (out, value) moves it into a new 16-byte box */
#define UIPEV_ALLOCATE 0x14b7140u     /* SMem::Allocate(size, -, -, -, alignment) */
#define UIPEV_MACRO_LOOKUP 0xa2f0d0u  /* MacroDB find: (db, {name, length}*, 0) -> U::Macro or NULL */
#define UIPEV_MACRO_DB 0x6cf1628u
#define UIPEV_MACRO_NAME 0x20u        /* U::Macro: std::string */
#define UIPEV_UNIVERSE 0x3d198f8u
#define UIPEV_PLAYER 0x230u           /* the universe's player: the events' source */
#define UIPEV_EVENT_SIZE 0x60u
#define UIPEV_SCREEN 0x18u            /* std::string */
#define UIPEV_CONTROL 0x38u           /* std::string */
#define UIPEV_VALUE 0x58u             /* the boxed script value or NULL */
#define UIPEV_TYPE_MACRO 0x50u
#define UIPEV_TEXT_MAX 48u
#define UIPEV_MACRO_MAX 60u
#define UIPEV_PAGE 0x1000u
#define UIPEV_STUB 16u
#define UIPEV_SITES 4u
_Static_assert(4u+2u*UIPEV_TEXT_MAX+UIPEV_MACRO_MAX<=UIREP_EVENT_FIT,"an event fits a tick's blob");
typedef struct {uint32_t rva,pin,pin_size;const char *sha;} uipev_site;
static const uipev_site uipev_sites[UIPEV_SITES]={
    {0xe122d4u,0xe1225fu,0x7au,"ae8c2c5575724a54a785a2131aae686a137d972392d4726cf01953c785395fc9"},   /* 0xe11a80: AddFloatingItemsToConstructionPlan */
    {0xe0e05cu,0xe0dfedu,0x74u,"af716e3d58c415340906d41277ce99d848de4ccb01226f55b6a7c6913d180d8d"},   /* 0xe0dcb0: RemoveMacroFromConstructionPlan */
    {0xe0e25cu,0xe0e1f3u,0x6eu,"bdda6a058c3c1592e4c69ea1f654cd62a503689843f0399a377ec91b576148b0"},   /* 0xe0dcb0: RemoveMacroFromConstructionPlan */
    {0xe12735u,0xe126c3u,0x77u,"21e0dc930a19d4b8e8a21a16612e55abd1e7cf1013c1985e98b528688555ed4f"}};  /* 0xe124a0: RemoveMacroFromConstructionPlan */
typedef void (*uipev_post_fn)(void *,void *,double);
typedef void *(*uipev_alloc_fn)(size_t,uintptr_t,uintptr_t,uintptr_t,unsigned);
typedef void *(*uipev_assign_fn)(void *,const char *,size_t);
typedef void *(*uipev_box_fn)(void *,void *);
typedef void *(*uipev_macro_fn)(void *,const void *,uint64_t);
typedef void *(*uipev_destroy_fn)(void *,unsigned);
static struct {uipev_post_fn post;uipev_alloc_fn alloc;uipev_assign_fn assign;uipev_box_fn box;uipev_macro_fn macro;int (*now)(double *);} uipev_fn;
/* tests: in place of X4's universe player, macro database, game time and the queue */
static void *(*uipev_source_test)(void);
static void *(*uipev_macro_test)(const char *,unsigned);
static int uipev_installed,uipev_pins_checked,uipev_events_on,uipev_apply_ready;
static unsigned char *uipev_page;
static const char *uipev_stage="off",*uipev_last="-";
static volatile LONG64 uipev_seen,uipev_sent,uipev_dropped,uipev_applied,uipev_stale;
static int uipev_pins(void) {
    if(!uipev_pins_checked) {
        int ok=1;
        for(unsigned i=0;i<UIPEV_SITES;i++) if(!hash_ok(X4P(uipev_sites[i].pin),uipev_sites[i].pin_size,uipev_sites[i].sha)) ok=0;
        ok=ok && hash_ok(X4P(UIPEV_POST),0xedu,"58b80a15cd07746aeb8e15c6b91230adeb30b3355fe80f58dc1b93b5c72925c3") &&
           hash_ok(X4P(UIPEV_ASSIGN),266u,"f5bb7819b2592ba6d7f6e097700da97dc4e357ea11ca89567919568d85df3e7d") &&
           hash_ok(X4P(UIPEV_BOX),0x68u,"62f8e31770a0d1f9bc6bb66de4fea792ef54fa0791743c7e96f48bbf50f5e9a6") &&
           hash_ok(X4P(UIPEV_MACRO_LOOKUP),0x200u,"1429334fbb7608289771aab3cc39d865c4db0580738c170af0a96479beeccb0c");
        if(ok) {void *slot0=NULL,*slot1=NULL;ok=read_local(X4P(UIPEV_VTABLE),&slot0,8) && read_local(X4P(UIPEV_VTABLE)+8,&slot1,8) &&
                slot0==(void*)(X4P(UIPEV_DESTROY)) && slot1==(void*)(X4P(UIPEV_GET_TYPE));}
        uipev_pins_checked=ok?1:-1;
    }
    return uipev_pins_checked==1;
}
static void uipev_use_image(void) {
    uipev_fn.post=(uipev_post_fn)(void*)(X4P(UIPEV_POST));uipev_fn.alloc=(uipev_alloc_fn)(void*)(X4P(UIPEV_ALLOCATE));
    uipev_fn.assign=(uipev_assign_fn)(void*)(X4P(UIPEV_ASSIGN));uipev_fn.box=(uipev_box_fn)(void*)(X4P(UIPEV_BOX));
    uipev_fn.macro=(uipev_macro_fn)(void*)(X4P(UIPEV_MACRO_LOOKUP));uipev_fn.now=pnat_time_tls;
}
/* A std::string of X4's (MSVC: 16 bytes of text or its pointer, size +0x10, capacity +0x18): printable ASCII, at most max. */
static int uipev_text(const unsigned char *s,char *out,unsigned max,unsigned *length) {
    uint64_t size=0,capacity=0;const unsigned char *at=s;
    if(!read_local(s+0x10,&size,8) || !read_local(s+0x18,&capacity,8) || size>max || (capacity>15 && !read_local(s,&at,8))) return 0;
    if(size && !read_local(at,out,(size_t)size)) return 0;
    for(uint64_t i=0;i<size;i++) if((unsigned char)out[i]<0x20 || (unsigned char)out[i]>=0x7f) return 0;
    out[size]=0;*length=(unsigned)size;return 1;
}
static void *uipev_source(void) {
    if(uipev_source_test) return uipev_source_test();
    unsigned char *universe=NULL;void *player=NULL;
    return read_local(X4P(UIPEV_UNIVERSE),&universe,8) && universe && read_local(universe+UIPEV_PLAYER,&player,8)?player:NULL;
}
static void *uipev_macro(const char *name,unsigned length) {
    if(uipev_macro_test) return uipev_macro_test(name,length);
    struct {const char *data;uint64_t length;} view={name,length};void *db=NULL;
    return length && read_local(X4P(UIPEV_MACRO_DB),&db,8) && db && uipev_fn.macro?uipev_fn.macro(db,&view,0):NULL;
}
/* The event as it travels: screen length, screen, control length, control, value kind (0 none, 1 macro), macro name length, name. */
static int uipev_read(const unsigned char *event,unsigned char *data,unsigned *n,const char **why) {
    char screen[UIPEV_TEXT_MAX+1],control[UIPEV_TEXT_MAX+1],macro[UIPEV_MACRO_MAX+1];unsigned ls=0,lc=0,lm=0;
    const unsigned char *value=NULL;uint32_t type=0;void *macro_object=NULL;
    if(!uipev_text(event+UIPEV_SCREEN,screen,UIPEV_TEXT_MAX,&ls) || !ls || !uipev_text(event+UIPEV_CONTROL,control,UIPEV_TEXT_MAX,&lc)) {*why="text";return 0;}
    if(!read_local(event+UIPEV_VALUE,&value,8)) {*why="value";return 0;}
    if(value) {
        if(!read_local(value,&type,4) || type!=UIPEV_TYPE_MACRO || !read_local(value+8,&macro_object,8) || !macro_object ||
           !uipev_text((const unsigned char*)macro_object+UIPEV_MACRO_NAME,macro,UIPEV_MACRO_MAX,&lm) || !lm) {*why="value_kind";return 0;}
    }
    unsigned k=0;
    data[k++]=(unsigned char)ls;memcpy(data+k,screen,ls);k+=ls;
    data[k++]=(unsigned char)lc;memcpy(data+k,control,lc);k+=lc;
    data[k++]=value?1u:0u;
    data[k++]=(unsigned char)lm;memcpy(data+k,macro,lm);k+=lm;
    *n=k;return 1;
}
/* The section rule: the lengths add up, the texts are printable, a value of kind 1 names a macro. */
static int uipev_event_ok(unsigned slot,const unsigned char *data,unsigned n,const char **why) {
    if(!(uirep_families&UIREP_FAMILY_EVENTS) || (slot!=1 && !mpp_armed)) {*why="ui_plan_event";return 0;}
    unsigned k=0;
    for(unsigned part=0;part<2;part++) {
        if(k>=n || data[k]>UIPEV_TEXT_MAX || (!part && !data[k]) || k+1u+data[k]>n) {*why="ui_plan_event";return 0;}
        for(unsigned i=0;i<data[k];i++) if(data[k+1+i]<0x20 || data[k+1+i]>=0x7f) {*why="ui_plan_event";return 0;}
        k+=1u+data[k];
    }
    if(k+2u>n || data[k]>1 || data[k+1]>UIPEV_MACRO_MAX || (data[k]==1)!=(data[k+1]!=0) || k+2u+data[k+1]!=n) {*why="ui_plan_event";return 0;}
    for(unsigned i=0;i<data[k+1];i++) if(data[k+2+i]<0x20 || data[k+2+i]>=0x7f) {*why="ui_plan_event";return 0;}
    return 1;
}
/* An event that goes nowhere, freed as X4 frees one of a dead source (0x99a792): no source, its destructor with free. */
static void uipev_free(unsigned char *event) {
    void *vtable=NULL;
    if(!event || !read_local(event,&vtable,8) || !vtable) return;
    memset(event+0x10,0,8);
    ((uipev_destroy_fn)(*(void**)vtable))(event,1);
}
static void uipev_drop(unsigned char *event,const char *why) {InterlockedIncrement64(&uipev_dropped);uipev_last=why;uipev_free(event);}
/* A construction map's post on this client (the stub of site `site`). */
static void uipev_post(unsigned site,unsigned char *source,unsigned char *event,double time) {
    (void)site;(void)time;
    if(!event) return;
    InterlockedIncrement64(&uipev_seen);
    unsigned char data[UIREP_EVENT_FIT];unsigned n=0;const char *why=NULL;
    if(!uipev_events_on) why="no_events";
    else if(!uirep_capture_now() || InterlockedCompareExchange(&rid_probe_frame,0,0)) why="not_local";
    else if(pstk_capture_slot!=1 && !mpp_armed) why="slot";
    else if(source!=uipev_source()) why="source";
    else if(!uipev_read(event,data,&n,&why)) {}
    else if(!uirep_push(UIPEV_OP,data,n)) why="queue";
    if(why) {uipev_drop(event,why);return;}
    InterlockedIncrement64(&uipev_sent);uipev_free(event);   /* this client's comes back with the apply, as everyone's */
}
/* The apply (path_release, slot k in its scope): the same event, built as X4's Lua binding builds one, posted on the
 * universe's player at the game time. A macro this build does not know, or no player: stale, on every client alike. */
static int uipev_run(unsigned slot,const unsigned char *data,const char **why) {
    (void)slot;
    if(!uipev_apply_ready) {*why="ui_plan_event_pins";return 0;}
    char screen[UIPEV_TEXT_MAX+1],control[UIPEV_TEXT_MAX+1],macro[UIPEV_MACRO_MAX+1];
    unsigned k=0;const unsigned ls=data[k++];memcpy(screen,data+k,ls);screen[ls]=0;k+=ls;
    const unsigned lc=data[k++];memcpy(control,data+k,lc);control[lc]=0;k+=lc;
    const unsigned kind=data[k++],lm=data[k++];memcpy(macro,data+k,lm);macro[lm]=0;
    void *source=uipev_source(),*macro_object=kind?uipev_macro(macro,lm):NULL;double now=0;
    if(!source || (kind && !macro_object)) {InterlockedIncrement64(&uipev_stale);InterlockedIncrement64(&uirep_stale);return 1;}
    if(!uipev_fn.now(&now)) {*why="ui_plan_event_time";return 0;}
    unsigned char *event=uipev_fn.alloc(UIPEV_EVENT_SIZE,0,0,0,0x10);
    if(!event) {*why="ui_plan_event_alloc";return 0;}
    void *vtable=X4P(UIPEV_VTABLE),*box=NULL;const uint64_t sso=0xf;
    memset(event,0,UIPEV_EVENT_SIZE);memcpy(event,&vtable,8);
    memcpy(event+UIPEV_SCREEN+0x18,&sso,8);memcpy(event+UIPEV_CONTROL+0x18,&sso,8);
    uipev_fn.assign(event+UIPEV_SCREEN,screen,ls);uipev_fn.assign(event+UIPEV_CONTROL,control,lc);
    if(kind) {
        struct {uint32_t type,pad;void *object;} value={UIPEV_TYPE_MACRO,0,macro_object};
        uipev_fn.box(&box,&value);
        if(!box) {uipev_free(event);*why="ui_plan_event_alloc";return 0;}
    }
    memcpy(event+UIPEV_VALUE,&box,8);
    uipev_fn.post(source,event,now);
    InterlockedIncrement64(&uipev_applied);return 1;
}
#define UIPEV_P(i) static void uipev_p##i(unsigned char *s,unsigned char *e,double t) {uipev_post(i,s,e,t);}
UIPEV_P(0) UIPEV_P(1) UIPEV_P(2) UIPEV_P(3)
#undef UIPEV_P
static void *const uipev_targets[UIPEV_SITES]={(void*)uipev_p0,(void*)uipev_p1,(void*)uipev_p2,(void*)uipev_p3};
static int uipev_crossing(unsigned i) {const unsigned rva=uipev_sites[i].rva;return ((rva+4u)&~15u)!=(rva&~15u);}
/* A site's bytes: X4's call of the post (0) or the call of its stub (1). */
static void uipev_site_bytes(unsigned i,int ours,unsigned char out[5]) {
    const unsigned rva=uipev_sites[i].rva;
    const unsigned char *const to=ours?uipev_page+UIPEV_STUB*i:X4P(UIPEV_POST);
    const int32_t rel=(int32_t)((intptr_t)to-(intptr_t)(X4P(rva)+5));
    out[0]=0xe8;memcpy(out+1,&rel,4);
}
/* 0 every site X4's, 1 every site ours, -1 anything else. */
static int uipev_state(void) {
    unsigned char now[5],want[5];int all[2]={1,1};
    for(unsigned i=0;i<UIPEV_SITES;i++) {
        memcpy(now,X4P(uipev_sites[i].rva),5);
        for(int ours=0;ours<=1;ours++) {
            if(ours && !uipev_page) {all[1]=0;continue;}
            uipev_site_bytes(i,ours,want);if(memcmp(now,want,5)) all[ours]=0;
        }
    }
    return all[0]?0:all[1]?1:-1;
}
static unsigned char *uipev_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(uipev_sites[0].rva))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *const p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),UIPEV_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int reach=1;
            for(unsigned i=0;i<UIPEV_SITES;i++) {
                const intptr_t d=(intptr_t)p-(intptr_t)(X4P(uipev_sites[i].rva)+5);
                if(!(d>INT32_MIN+0x1000 && d<INT32_MAX-0x1000)) reach=0;
            }
            if(reach) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static void uipev_write_stubs(unsigned char *p) {
    static const unsigned char jump[6]={0xff,0x25,0,0,0,0};
    memset(p,0xcc,UIPEV_STUB*UIPEV_SITES);
    for(unsigned i=0;i<UIPEV_SITES;i++) {memcpy(p+UIPEV_STUB*i,jump,6);memcpy(p+UIPEV_STUB*i+6,&uipev_targets[i],8);}
}
static int uipev_stubs_intact(void) {
    unsigned char want[UIPEV_STUB*UIPEV_SITES];
    if(!uipev_page) return 0;
    uipev_write_stubs(want);return !memcmp(uipev_page,want,sizeof(want));
}
static int uipev_write_whole(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n) {
    unsigned char *const at=X4P(rva);DWORD old,ignored;
    if(memcmp(at,expected,n) || !VirtualProtect(at,n,PAGE_EXECUTE_READWRITE,&old)) return 0;
    memcpy(at,value,n);VirtualProtect(at,n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),at,n);return 1;
}
static int uipev_site_swap(unsigned i,int ours) {
    unsigned char from[5],to[5];
    uipev_site_bytes(i,!ours,from);uipev_site_bytes(i,ours,to);
    return uipev_crossing(i)?uipev_write_whole(uipev_sites[i].rva,from,to,5):view_cas_bytes(uipev_sites[i].rva,from,to,5);
}
static int uipev_swap(int ours) {
    if(ours) {
        unsigned done=0;
        for(;done<UIPEV_SITES;done++) if(!uipev_site_swap(done,1)) break;
        if(done==UIPEV_SITES) return 1;
        while(done--) (void)uipev_site_swap(done,0);
        return 0;
    }
    int ok=1;
    for(unsigned i=0;i<UIPEV_SITES;i++) if(!uipev_site_swap(i,0)) ok=0;
    return ok;
}
/* gate.ui_plan_events(events): after gate.ui_replay (frame thread, before the first tick). events: the events family is
 * armed (else every such post is dropped on the client that made it, nothing is sent). */
static int uipev_arm(int events) {
    if(uipev_installed) {uipev_events_on=events && (uirep_families&UIREP_FAMILY_EVENTS);return 1;}
    if(!image || !uirep_armed) {uipev_stage="replay";return 0;}
    if(!uipev_pins() || uipev_state()!=0) {uipev_stage="pins";return 0;}
    uipev_use_image();uipev_apply_ready=1;
    if(!uipev_page) uipev_page=uipev_alloc_page();
    DWORD old,ignored;
    if(!uipev_page || !VirtualProtect(uipev_page,UIPEV_PAGE,PAGE_READWRITE,&old)) {uipev_stage="page";return 0;}
    uipev_write_stubs(uipev_page);
    if(!VirtualProtect(uipev_page,UIPEV_PAGE,PAGE_EXECUTE_READ,&ignored) || !uipev_stubs_intact()) {uipev_stage="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),uipev_page,UIPEV_PAGE);
    uipev_seen=uipev_sent=uipev_dropped=uipev_applied=uipev_stale=0;uipev_last="-";
    uipev_events_on=events && (uirep_families&UIREP_FAMILY_EVENTS);
    if(!uipev_swap(1)) {uipev_stage="sites";return 0;}
    uipev_installed=1;uipev_stage="armed";return 1;
}
/* At stop: every site back (a foreign value is left); the page stays, so a call already past a site returns. */
static void uipev_restore(void) {
    if(!uipev_installed) return;
    if(uipev_state()==1 && uipev_swap(0)) {uipev_installed=0;uipev_stage="restored";}
}
/* While the sites are ours, another module's pin over one reads X4's own bytes (fp_patch_view in lockstep_gate.c). */
static int uipev_overlaps(const void *source,size_t bytes) {
    const unsigned char *s=source;
    if(!uipev_installed || !image || s+bytes<=image || s>=X4P(0x6fa9000u)) return 0;
    for(unsigned i=0;i<UIPEV_SITES;i++) {const unsigned char *p=X4P(uipev_sites[i].rva);if(p<s+bytes && p+5>s) return 1;}
    return 0;
}
static void uipev_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!uipev_overlaps(source,bytes)) return;
    const unsigned char *s=source;unsigned char was[5];
    for(unsigned i=0;i<UIPEV_SITES;i++) {
        const unsigned char *p=X4P(uipev_sites[i].rva);
        if(!(p<s+bytes && p+5>s)) continue;
        uipev_site_bytes(i,0,was);
        for(unsigned j=0;j<5;j++) if(p+j>=s && p+j<s+bytes) ((unsigned char*)copy)[p+j-s]=was[j];
    }
}
static int uipev_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity," plan_events=%d/%lld/%lld/%lld/%lld/%lld last=%s",uipev_installed?(uipev_events_on?1:2):0,
                         (long long)uipev_seen,(long long)uipev_sent,(long long)uipev_dropped,(long long)uipev_applied,(long long)uipev_stale,uipev_last);
    return n>0 && (size_t)n<capacity?n:0;
}
