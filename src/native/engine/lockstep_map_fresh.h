/* The places every player's map shows, refreshed on every client alike (native_gate_map_fresh, a session default; needs
 * native_gate_map_specs and the protocol 3 input wire).
 *
 * lockstep_map_specs.h refuses the refreshes a client's map and radar ask X4 for, because the simulation reads what they
 * publish. Alone that leaves the map wrong: away from the players X4 publishes an object's pose when it is attached to a
 * zone and not again before the next zone [F, X4 9.00, static: the zone's every-step specification, kind 3 at 0x844063, is
 * there only at a visible attention; a connect's kind 7 is a one-shot], so a ship that came through a gate stays drawn at
 * the gate (the user's hand test, 6 Dec 2026: the map had a ship where it was not).
 * What the map asks for [F]: one request per sector it draws with something to show (0xdc3a00 at 0xdc8d5d) and per highway
 * (0xdc8dd0 at 0xdc99da), kind 8, flags 9 (the cached parent, the pose), truncation class 0x49: the objects of the zones,
 * nothing below an object; interval -1, which BuildCache takes off after two builds (it adds 0.5 a build: both banks).
 * (0xdcaa90's two requests are for a docked ship: its docking bay, class 0x28, and the children two above it. They stay
 * refused: docking attaches the ship, which publishes it.)
 *
 * Here: a refused request for a sector or a highway is noted with its tick (mspec_note, client-local). The probe sends
 * the places asked for in the last second as input (tools/dev/native_gate_map_fresh_core.lua, section 'mapview'), and on
 * every client the same tick's apply calls X4's AddCacheSpecification with the map's own arguments for every player's
 * places (mfresh_add, through map_specs' trampoline). So the published poses there are fresh, and the same, everywhere.
 * A place travels by its runtime ID, the same on every client, as the UI replay's references do; one without a portable
 * identity (made on this client alone) is not sent, and every client takes an ID only for a sector or a highway.
 * The diagnostic (native_gate_map_fresh_rows = N, every client at the same ticks): MAP_FRESH_ROW, for each of those places
 * how far the published pose of every object there that moves (a controller at +0x200) is from the simulated one
 * (0x3dde10 against 0x3db8a0), sector relative; 'moved' have left the place in the simulation but not in the cache.
 * 0x3db8a0 may refresh a ship's navigation controller, so the rows run on every client alike, never on one. */
#define MFRESH_HISTORY 30u              /* ticks a place stays wanted after the map's last request */
#define MFRESH_OBJECTS 2048u            /* a row's objects at most */
#define MFRESH_CONTROLLER 0x200u
#define MFRESH_BANK 0x38f4ee0u          /* the view cache bank the frame thread reads */
static unsigned char *(*mfresh_object_test)(uint64_t runtime);
static volatile LONG64 mfresh_added,mfresh_missing,mfresh_faults;
static unsigned char *join_object(uint64_t runtime);   /* lockstep_join_world.h */
static uint64_t (*mfresh_key_test)(uint64_t runtime);
/* NULL: not here, or no sector or highway. */
static unsigned char *mfresh_resolve(uint64_t runtime) {
    unsigned char *const object=runtime?(mfresh_object_test?mfresh_object_test(runtime):join_object(runtime)):NULL;
    return object && mspec_class(object)?object:NULL;
}
/* X4's own refresh of a place, as its map asks for it: 1 added, 0 no such place here (counted). */
static int mfresh_add(uint64_t id) {
    if(!mspec_original_test && (!mspec_installed || !mspec_page)) return 0;
    unsigned char *object=NULL;int ok=0;
    __try {
        object=mfresh_resolve(id);
        if(object) {
            const uint32_t flags=MSPEC_MAP_FLAGS;
            mspec_fn original=mspec_original_test?mspec_original_test:(mspec_fn)(void *)(mspec_page+MSPEC_TRAMPOLINE);
            original(object,MSPEC_KIND_VIEW,&flags,MSPEC_MAP_TRUNCATION,-1.0);ok=1;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {InterlockedIncrement64(&mfresh_faults);ok=0;}
    InterlockedIncrement64(ok?&mfresh_added:&mfresh_missing);
    return ok;
}
/* 'ref,ref,...' of the places this client's map asked for in the last MFRESH_HISTORY ticks. */
static int mfresh_wants(char *out,size_t capacity) {
    size_t at=0;
    if(!capacity) return 0;
    out[0]=0;
    for(unsigned i=0;i<MSPEC_WANTS;i++) {
        const mspec_want *w=&mspec_wants[i];
        if(!w->runtime || stats.issued>w->tick+MFRESH_HISTORY) continue;
        if(w->runtime>>40 || !(mfresh_key_test?mfresh_key_test(w->runtime):world_identity_portable(w->runtime))) continue;
        const int n=snprintf(out+at,capacity-at,"%s%010llx",at?",":"",(unsigned long long)w->runtime);
        if(n<0 || (size_t)n>=capacity-at) {out[at]=0;break;}
        at+=(size_t)n;
    }
    return 1;
}
typedef struct {unsigned objects,moved,far_off,faults;double worst,sum;uint64_t worst_id;} mfresh_gap;
static int mfresh_children(const unsigned char *component,unsigned bank,unsigned char ***first,size_t *count) {
    uintptr_t v[2]={0,0};
    if(!read_local(component+0xe0+bank*0x80u+0x10,v,16) || v[1]<v[0] || (v[1]-v[0])%8 || (v[1]-v[0])/8>65536) return 0;
    *first=(unsigned char **)v[0];*count=(v[1]-v[0])/8;return 1;
}
static void mfresh_gap_object(unsigned char *object,unsigned char *place,double time,mfresh_gap *g) {
    unsigned char *controller=NULL,*up=object;uint64_t id=0;int under=0;
    if(!read_local(object+MFRESH_CONTROLLER,&controller,8) || !controller) return;
    ++g->objects;
    for(unsigned i=0;i<32 && up && !under;i++) {if(!read_local(up+0x70,&up,8)) up=NULL;under=up==place;}
    if(!under) {++g->moved;return;}
    static const float identity[16]={0,0,0,1, 1,0,0,0, 0,1,0,0, 0,0,1,0};
    __declspec(align(16)) float shown[16],live[16];memcpy(shown,identity,sizeof(shown));memcpy(live,identity,sizeof(live));
    ((ptf_hier_fn)(void *)X4P(PTF_HIER))(object,shown,place,0);
    ((ptf_gtr_fn)(void *)X4P(PTF_GTR))(object,live,time,place,0);
    const double x=(double)shown[0]-live[0],y=(double)shown[1]-live[1],z=(double)shown[2]-live[2],d=sqrt(x*x+y*y+z*z);
    if(!isfinite(d)) {++g->faults;return;}
    g->sum+=d;if(d>1000.0) ++g->far_off;
    if(d>g->worst) {g->worst=d;if(read_local(object+8,&id,8)) g->worst_id=id;}
}
/* A MAP_FRESH_ROW of one place (the diagnostic above). */
static int mfresh_row(uint64_t id,char *out,size_t capacity) {
    static int pins;   /* 0 not asked, 1 fine, -1 refused */
    if(!pins) pins=hash_ok(X4P(PTF_HIER),PTF_HIER_SIZE,PTF_HIER_SHA) && hash_ok(X4P(PTF_GTR),PTF_GTR_SIZE,PTF_GTR_SHA)?1:-1;
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    const unsigned char *tls=slots?(const unsigned char*)slots[0]:NULL;
    double time=0;unsigned char ready=0;uint32_t bank=0;mfresh_gap g;memset(&g,0,sizeof(g));int n;
    if(pins<0) return 0;
    if(!tls || !read_local(tls+BPOSE_TLS_INIT,&ready,1) || !ready || !read_local(tls+BPOSE_TLS_TIME,&time,8) || !isfinite(time) ||
       !read_local(X4P(MFRESH_BANK),&bank,4) || bank>1) return 0;
    unsigned char *place=NULL;
    __try {
        place=mfresh_resolve(id);
        unsigned char **zones=NULL;size_t zone_count=0;
        if(place && mfresh_children(place,bank,&zones,&zone_count)) for(size_t z=0;z<zone_count;z++) {
            unsigned char *zone=zones[z],**objects=NULL;size_t count=0;
            if(!zone) continue;
            if(tz_is_class(zone,MSPEC_MAP_TRUNCATION)) {if(g.objects+g.faults<MFRESH_OBJECTS) mfresh_gap_object(zone,place,time,&g);continue;}
            if(!mfresh_children(zone,bank,&objects,&count)) continue;
            for(size_t i=0;i<count && g.objects+g.faults<MFRESH_OBJECTS;i++)
                if(objects[i] && tz_is_class(objects[i],MSPEC_MAP_TRUNCATION)) mfresh_gap_object(objects[i],place,time,&g);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {++g.faults;InterlockedIncrement64(&mfresh_faults);}
    const unsigned placed=g.objects-g.moved;
    n=snprintf(out,capacity,"place=%010llx here=%d objects=%u moved=%u over_1km=%u mean_m=%.1f worst_m=%.1f worst=%llx faults=%u",
        (unsigned long long)id,place!=NULL,g.objects,g.moved,g.far_off,placed?g.sum/placed:0.0,g.worst,(unsigned long long)g.worst_id,g.faults);
    return n>0 && (size_t)n<capacity?n:0;
}
static int mfresh_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"added=%lld missing=%lld faults=%lld asked=sector:%lld,highway:%lld,other:%lld,full:%lld",(long long)mfresh_added,
        (long long)mfresh_missing,(long long)mfresh_faults,(long long)mspec_asked_sector,(long long)mspec_asked_highway,
        (long long)mspec_asked_other,(long long)mspec_wants_full);
    return n>0 && (size_t)n<capacity?n:0;
}
