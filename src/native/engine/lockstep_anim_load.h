/* An animated part's animation file is loaded before the simulation reads it, the same on every client (native_gate_anim_load
 * = 'sync', an opt-in, not a session default: no run needed it, and its loads cost frame hitches; 'observe' rows only; Windows
 * gate; stop 250). Report: docs/PLAYTEST.md "Big battles: an animated
 * part's file loaded before anyone reads it".
 *
 * What X4 does [static, 9.00]. A template part's animation set (MasterAnimatedValue, 0x160 bytes: its name +0x08, the paths
 * +0x28..+0x30 at 0x100 bytes each, loaded flag +0x130, the animation file's asset key +0x134) is made when the first
 * instance of that part initialises its animations (Positional::InitPartAnimations 0x755110 -> 0x880d10 -> 0x1161fe0, cached
 * in the template part). The making asks AssetManager::GetAssetIntern(*0x391bd78, key, 0, 1) for the file (the call at
 * 0x11620a7): resident, the paths are built from it (0x1163c00: keyframes, each path's length from the file) and the set is
 * loaded; not resident, the paths are built without it (0x1163fe0: no keyframes, a path's length (end-start)/30 from its
 * definition) and the set is not loaded. During play GetAssetIntern never loads (lockstep_shape_order.h): the file is queued
 * and NULL comes back. Every reader of an instance's animated value (an animation timeline, 0x90 bytes, its set at +0x48:
 * the skeleton's node and joint frames 0x74c2d0/0x1165440, the weapon frames, the cache's node transforms 0x74c770,
 * 0x116ba40, 0x11653e0, 0x11654e0) first asks 0x1165340 when the set is not loaded; that asks GetAssetIntern again (the
 * call at 0x116536c) and, once the loader thread has finished the file, rebuilds the paths from it
 * (ReconstructAnimationPaths 0x1163e40) and marks the set loaded. Until then a reader gets the part's rest pose (the set's
 * +0x40 matrix, or path frames without keyframes) and sequences timed by the definition's lengths. So when a part's
 * animation goes from rest to its real pose depends on when the loader thread finished a file, and on which reader asked
 * first: a client that draws the ship asks from its render and cache build at once, one that does not asks when the
 * simulation first reads the part (a turret's arc check, a door in the nav mesh), a file's load later. A suspect of the
 * showcase's observe battle split at 2,373 (27 Nov); the watch of the turret that shot alone showed its animation set
 * loaded on both clients from its first tick and the split came from elsewhere (lockstep_ship.h ship_ml_*), but the
 * race is real: in the wharf take 37 sets were made in admitted frames with their file absent (and 132 in the boot
 * frames after X4's own loading), each of which X4 would have made without its file and loaded whenever its loader
 * thread and that client's first reader came (ANIM_LOAD rows of run 20261127-071419, 'sync': all made loaded,
 * no reader ever met an unloaded set). Cost there: 169 synchronous loads, 0.85 s in all, the longest 265 ms.
 *
 * 'sync': three places. The making's GetAssetIntern call (0x11620a7, re-pointed to a stub) and the reader (0x1165340, its
 * entry hooked: its first instruction on a trampoline) load an animation file that is not resident through the engine's
 * own synchronous load first (GetAssetIntern's r8b=1 branch, bounded, as shape_order's 'sync' and character_play do: the
 * key queued with 0x21 under the lock 0x6b60ec0, the wait on the loader's semaphore *0x6b60ee8), then run X4's code, which
 * now finds the file: a set made in play is made loaded, a set read in play is loaded before it is read. And the instance
 * init (InitPartAnimations' call of 0x880d10 at 0x755145, re-pointed): an instance whose part's set is not loaded yet (a
 * set made before X4's own loading, or whose file was absent) loads it through the reader before X4 builds the instance's
 * animated value from it, because that build reads the paths' lengths (the SequenceControlUnit's constructor 0x11691e0
 * starts the first state at the thread's time less a phase of the first stage's length, drawn from the owner's ID). So on
 * every client, whoever reads first, an instance made in play animates from a loaded set from its first tick. Making and
 * reconstruction start no sequence (0x1163e40 and 0x1160c80 sample the paths at local time 0); the sequences' own times
 * are lockstep_anim_clock.h's. On the simulation's thread only (the frame thread, which also runs the render pass and the
 * cache build: those load the same way), in admitted frames, and in the snapshot's boot frames once X4's own loading is
 * over (the asset manager's loading flag +0x104660 clear; while it is set GetAssetIntern loads synchronously itself).
 * Other threads pass through (foreign=, a count). 'observe' keeps the three hooks without loads. Rows (ANIM_LOAD_ROW, in
 * admitted frames): a set made in play (kind=c), a set's first read and the read that loaded it (kind=e, kind=l), an
 * instance initialised from a set that was not loaded (kind=i), with the tick, thread, scope (lockstep_view_points.h
 * view_ui_scope; 7 under a cache build, 0 the simulation's own), residency before (r, a, i), whether the gate loaded it,
 * whether it was loaded after, the set's name (the template's, portable), the reader's owner (its portable key) and the
 * first eight X4 return addresses.
 * Pins (refuse the arming): the reader 0x1165340 with its first instruction, the making 0x1161fe0 with its call,
 * InitPartAnimations and 0x880d10, GetAssetIntern, the load queue, the loader's loop. Installed before the snapshot load
 * (CAS); every gate tick checks the entry and both call sites (stop 250, why entry_lost / init_site_lost / site_lost); a load
 * that does not end within ANIMLD_WAIT_MS, an unreadable asset entry or the loader's lock missing stop it too (why
 * sync_timeout, asset_entry, loader); the stop restores by CAS. Status ANIM_LOAD.
 * Not here: the Linux gate (no twin yet: it needs these three sites in the Linux binary, the Linux engine's synchronous load
 * (its asset queue with the first-taken flag and the loader's semaphore, not found yet) and the anim_clock twin first). */
#define ANIMLD_STOP_REASON 250u
#define ANIMLD_READER 0x1165340u          /* the reader's load: GetAssetIntern for [timeline+0x48]+0x134, then 0x1163e40 */
#define ANIMLD_READER_SIZE 0x9du
#define ANIMLD_READER_SHA "be772b2fe24f2dfaddf6db73807c15fa4a18f0b110369e0c3bf1e2180dc005fc"
#define ANIMLD_MAKE 0x1161fe0u            /* the set's making */
#define ANIMLD_MAKE_SIZE 0x147u
#define ANIMLD_MAKE_SHA "6185fda756684ef41a3819c72a48b1cd91d4d58d4d92d5df7e9d7e9dca5b0fc7"
#define ANIMLD_MAKE_CALL 0x11620a7u       /* call GetAssetIntern (mgr, key, 0, 1) */
#define ANIMLD_ASSET 0x14bab90u
#define ANIMLD_INIT_FN 0x755110u          /* Positional::InitPartAnimations */
#define ANIMLD_INIT_SIZE 0x23bu
#define ANIMLD_INIT_SHA "04511ee2d8667dc314d034767c9ea5cb609a7ad28dcbaf3d0f385868aa9a9b8a"
#define ANIMLD_PART_SET 0x880d10u         /* the template part's set (made at its first instance) */
#define ANIMLD_PART_SET_SIZE 0x85u
#define ANIMLD_PART_SET_SHA "d69492159238fcb5c51498e569b6af710cb3f651086d7b7da0339481cb999764"
#define ANIMLD_INIT_CALL 0x755145u        /* InitPartAnimations: call 0x880d10 (rcx = the template part) */
#define ANIMLD_PAGE 0x1000u
#define ANIMLD_READER_STUB 0x20u
#define ANIMLD_TRAMPOLINE 0x40u
#define ANIMLD_MAKE_STUB 0x60u
#define ANIMLD_INIT_STUB 0x80u
#define ANIMLD_WAIT_MS 5000u
#define ANIMLD_SETS 16384u                /* sets seen (first read rows), open addressing */
#define ANIMLD_RING 8192u
#define ANIMLD_FRAMES 32u
#define ANIMLD_NAME 48u
static const unsigned char animld_head[5]={0x48,0x89,0x5c,0x24,0x10};   /* mov [rsp+0x10],rbx */
static const struct {unsigned rva,size;const char *sha;} animld_pins_list[]={
    {0x14bab90u,0x246u,"252b92d6ae56a121c5f2ff3c64296a212541a4b8e647bbbd41450e557a4e4e7d"},  /* GetAssetIntern */
    {0x14bb1d0u,0x158u,"3d8ea0dfd151fa903d557af2356a2483deb04dd2d075de83f51c067733d201c4"},  /* the load queue */
    {0x14dc750u,0x1d0u,"c955b702b116e56312397c65147b13ed9420c56507e809875b0ff523a643b479"}}; /* XLib::AssetLoadThread's loop */
enum {ANIMLD_OFF,ANIMLD_OBSERVE,ANIMLD_SYNC};
enum {ANIMLD_ABSENT=0,ANIMLD_RESIDENT=1,ANIMLD_INVALID=2};
typedef int (*animld_reader_fn)(void *timeline);
typedef void *(*animld_asset_fn)(void *manager,uint64_t key,uint64_t a3,uint64_t a4);   /* GetAssetIntern (mgr, key, 0, 1) */
typedef void *(*animld_part_fn)(void *part);
typedef struct {uint64_t tick,owner,set;uint32_t scope,frames[8];uint8_t kind,thread,before,after,boot,loaded;char name[ANIMLD_NAME];} animld_row;
static int animld_mode,animld_installed,animld_reader_on,animld_make_on,animld_init_on;
static unsigned animld_wait_ms=ANIMLD_WAIT_MS;   /* tests shorten it */
static const char *animld_why="-",*animld_check_why="-";
static unsigned char *animld_page;
static unsigned char animld_patched[5];
static volatile LONG64 animld_failures,animld_rows,animld_foreign;
static uint64_t animld_makes,animld_make_absent,animld_make_resident,animld_reads,animld_read_absent,animld_read_inits,animld_sync_loads,
    animld_sync_unloaded,animld_load_us,animld_load_max_us,animld_invalid,animld_native,animld_scopes[8],animld_seen_full,
    animld_inits,animld_init_unloaded,animld_init_loads;
static void *animld_seen[ANIMLD_SETS];
static animld_row animld_ring[ANIMLD_RING];
static int animld_fail(const char *why) {animld_check_why=why;InterlockedIncrement64(&animld_failures);return 0;}
/* Tests replace these: the loader (shape_order's), the scope, the stack, X4's two functions. */
static sorder_loader (*animld_loader_test)(void);
static unsigned (*animld_scope_test)(void);
static USHORT (*animld_capture_test)(void **frames,unsigned capacity);
static animld_reader_fn animld_reader_test;
static animld_asset_fn animld_asset_test;
static animld_part_fn animld_part_test;
/* The simulation's thread in a frame where loads are synchronous: admitted frames, and the boot frames after X4's own loading. */
static int animld_sync_frame(const sorder_loader *loader) {
    if(animld_mode!=ANIMLD_SYNC || !animld_installed || !stats.active || GetCurrentThreadId()!=ui_thread || InterlockedCompareExchange64(&animld_failures,0,0)) return 0;
    if(boot_phase==3) return 1;
    if(!boot_mode || boot_phase!=2) return 0;
    uint8_t loading=0;
    if(!loader->manager || !created_read(loader->manager+SORDER_LOADING,&loading,1)) return 0;
    return !loading;
}
/* Rows only in admitted frames on the simulation's thread (the boot's makings would fill the ring). */
static int animld_rows_live(void) {return animld_installed && stats.active && boot_phase==3 && GetCurrentThreadId()==ui_thread;}
static int animld_residency(const sorder_loader *loader,uint64_t key) {
    unsigned char *entry=loader->manager?sorder_entry(loader,key):NULL;void *asset=NULL;
    if(!entry) return ANIMLD_INVALID;
    if(!created_read(entry,&asset,8)) return -1;
    return asset?ANIMLD_RESIDENT:ANIMLD_ABSENT;
}
/* The engine's synchronous load of key, bounded: 1 resident afterwards, 0 ended without it, -1 failed (stops the gate). */
static int animld_load(const sorder_loader *loader,uint64_t key,unsigned timeout_ms) {
    if(!loader->queue || !loader->lock || !loader->done) return animld_fail("loader")-1;
    LARGE_INTEGER start,now,frequency;QueryPerformanceCounter(&start);QueryPerformanceFrequency(&frequency);
    EnterCriticalSection(loader->lock);
    uint64_t at=key;DWORD waited=WAIT_FAILED;
    if(loader->queue(loader->manager,&at,SORDER_SYNC_FLAGS)&0xffu) waited=WaitForSingleObject(loader->done,timeout_ms);
    LeaveCriticalSection(loader->lock);
    QueryPerformanceCounter(&now);uint64_t us=frequency.QuadPart?(uint64_t)((now.QuadPart-start.QuadPart)*1000000/frequency.QuadPart):0;
    animld_load_us+=us;if(us>animld_load_max_us) animld_load_max_us=us;
    if(waited!=WAIT_OBJECT_0) return animld_fail(waited==WAIT_TIMEOUT?"sync_timeout":"sync_queue")-1;
    const int after=animld_residency(loader,key);
    if(after<0) return animld_fail("asset_entry")-1;
    if(after==ANIMLD_RESIDENT) {++animld_sync_loads;return 1;}
    ++animld_sync_unloaded;return 0;
}
/* Before X4's GetAssetIntern of key: in a synchronous frame a file that is not resident is loaded first. The residency
 * before (ANIMLD_*, -1 unreadable). */
static int animld_before(const sorder_loader *loader,uint64_t key,int *loaded) {
    *loaded=0;
    if(!loader->manager) return ANIMLD_INVALID;
    const int state=animld_residency(loader,key);
    if(state<0) {animld_fail("asset_entry");return -1;}
    if(state==ANIMLD_INVALID) ++animld_invalid;
    if(state==ANIMLD_ABSENT && animld_sync_frame(loader)) *loaded=animld_load(loader,key,animld_wait_ms)>0;
    return state;
}
/* The set's name (a std::string at +0x08), portable: the template's. */
static void animld_name(const unsigned char *set,char out[ANIMLD_NAME]) {
    uint64_t size=0,capacity=0;const unsigned char *data=set+8;
    out[0]=0;
    if(!set || !created_read(set+0x18,&size,8) || !created_read(set+0x20,&capacity,8)) return;
    if(capacity>15 && !created_read(set+8,&data,8)) return;
    if(size>ANIMLD_NAME-1) size=ANIMLD_NAME-1;
    if(!data || !created_read(data,out,(size_t)size)) {out[0]=0;return;}
    out[size]=0;
    for(uint64_t i=0;i<size;i++) if((unsigned char)out[i]<=' ' || (unsigned char)out[i]>=0x7f) out[i]='_';
}
/* 1 the first time this set is seen (the table full: never). */
static int animld_first(void *set) {
    uint64_t h=(uint64_t)(uintptr_t)set*0x9e3779b97f4a7c15ull;
    for(unsigned probe=0;probe<ANIMLD_SETS;probe++) {
        const unsigned at=(unsigned)((h>>40)+probe)%ANIMLD_SETS;
        if(animld_seen[at]==set) return 0;
        if(!animld_seen[at]) {animld_seen[at]=set;return 1;}
    }
    ++animld_seen_full;return 0;
}
static void animld_note(char kind,unsigned char *set,uint64_t owner,int before,int after,int loaded) {
    animld_row r;memset(&r,0,sizeof(r));
    r.tick=stats.issued;r.kind=(uint8_t)kind;r.owner=owner;r.set=(uint64_t)(uintptr_t)set;r.thread=GetCurrentThreadId()==ui_thread?'m':'o';
    r.before=(uint8_t)(before<0?3:before);r.after=(uint8_t)(after!=0);r.loaded=(uint8_t)loaded;r.boot=(uint8_t)boot_phase;
    animld_name(set,r.name);
    void *frames[ANIMLD_FRAMES];
    const USHORT got=animld_capture_test?animld_capture_test(frames,ANIMLD_FRAMES):RtlCaptureStackBackTrace(0,ANIMLD_FRAMES,frames,NULL);
    const unsigned scope=animld_scope_test?animld_scope_test():view_ui_scope();
    r.scope=scope!=VIEW_UI_NONE?scope:animl_under_cache(frames,got)?7u:0u;
    ++animld_scopes[r.scope&7u];
    for(USHORT i=0,k=0;i<got && k<8;i++) {
        const uintptr_t f=(uintptr_t)frames[i];
        if(f>=(uintptr_t)image && f<(uintptr_t)image+0x6fa9000u) r.frames[k++]=(uint32_t)(f-(uintptr_t)image);
    }
    const LONG64 n=InterlockedIncrement64(&animld_rows)-1;animld_ring[(uint64_t)n%ANIMLD_RING]=r;
}
static sorder_loader animld_loader(void) {return animld_loader_test?animld_loader_test():sorder_native_loader();}
/* The making's GetAssetIntern call (0x11620a7): the key's file loaded first in a synchronous frame. X4 passes (manager, key,
 * 0, 1) (the pinned making: xor r8d,r8d; mov r9d,ebp with ebp=1); the stub hands the set being made (the making's rdi) in r9
 * instead, and the handler passes X4's 1 on. */
static void *animld_make_with(animld_asset_fn original,void *manager,uint64_t key,uint64_t a3,unsigned char *set) {
    if(GetCurrentThreadId()!=ui_thread) {InterlockedIncrement64(&animld_foreign);return original(manager,key,a3,1);}
    const sorder_loader loader=animld_loader();int loaded=0;
    const int before=animld_before(&loader,key,&loaded);
    void *asset=original(manager,key,a3,1);
    ++animld_makes;if(asset) ++animld_make_resident;else ++animld_make_absent;
    if(animld_rows_live()) {if(set) animld_first(set);animld_note('c',set,0,before,asset!=NULL,loaded);}
    return asset;
}
static void *animld_make(void *manager,uint64_t key,uint64_t a3,void *set) {
    return animld_make_with(animld_asset_test?animld_asset_test:(animld_asset_fn)(void*)(image+ANIMLD_ASSET),manager,key,a3,(unsigned char*)set);
}
/* The reader's load (0x1165340, entered for a timeline whose set is not loaded). rows: 0 when the instance init asks. */
static int animld_read_core(animld_reader_fn original,unsigned char *timeline,int rows) {
    unsigned char *set=NULL;uint64_t key=0,owner=0;uint8_t was=0,now=0;
    if(GetCurrentThreadId()!=ui_thread) {InterlockedIncrement64(&animld_foreign);return original(timeline);}
    ++animld_reads;
    if(!timeline || !created_read(timeline+0x48,&set,8) || !set || !created_read(set+0x134,&key,8) || !created_read(set+0x130,&was,1)) {
        ++animld_native;return original(timeline);
    }
    created_read(timeline+0x58,&owner,8);
    const sorder_loader loader=animld_loader();int loaded=0;
    const int before=animld_before(&loader,key,&loaded);
    if(before==ANIMLD_ABSENT) ++animld_read_absent;
    const int result=original(timeline);
    created_read(set+0x130,&now,1);
    if(!was && now) ++animld_read_inits;
    if(rows && animld_rows_live()) {
        const int first=animld_first(set);
        if(first || (!was && now)) animld_note(!was && now?'l':'e',set,owner,before,now,loaded);
    }
    return result;
}
static int animld_read_with(animld_reader_fn original,unsigned char *timeline) {return animld_read_core(original,timeline,1);}
/* InitPartAnimations' call of the template part's set (0x755145): an instance initialised in play builds its animated value
 * (its control unit's first state and random phase read the paths' lengths) from a loaded set. A set not loaded yet (made
 * before X4's own loading, or with its file absent) is loaded here first, through the reader with a stand-in timeline that
 * holds only the set (the reader reads +0x48 alone). Rows: kind=i for an instance initialised with a set not loaded. */
static void *animld_init_with(animld_part_fn original,animld_reader_fn reader,void *part) {
    unsigned char *set=original(part);uint8_t was=1,now=1;
    if(!set || GetCurrentThreadId()!=ui_thread) return set;
    ++animld_inits;
    if(!created_read(set+0x130,&was,1) || was) return set;
    ++animld_init_unloaded;
    uint64_t key=0;int before=-1;const sorder_loader loader=animld_loader();
    if(created_read(set+0x134,&key,8)) before=loader.manager?animld_residency(&loader,key):ANIMLD_INVALID;
    if(animld_sync_frame(&loader)) {
        __attribute__((aligned(16))) unsigned char stand_in[0x90];memset(stand_in,0,sizeof(stand_in));memcpy(stand_in+0x48,&set,8);
        animld_read_core(reader,stand_in,0);
    }
    created_read(set+0x130,&now,1);
    if(now) ++animld_init_loads;
    if(animld_rows_live()) {animld_first(set);animld_note('i',set,0,before,now,now && !was);}
    return set;
}
static void *animld_init(void *part) {
    return animld_init_with(animld_part_test?animld_part_test:(animld_part_fn)(void*)(image+ANIMLD_PART_SET),
                            animld_reader_test?animld_reader_test:(animld_reader_fn)(void*)(animld_page+ANIMLD_TRAMPOLINE),part);
}
static int animld_read(void *timeline) {
    return animld_read_with(animld_reader_test?animld_reader_test:(animld_reader_fn)(void*)(animld_page+ANIMLD_TRAMPOLINE),(unsigned char*)timeline);
}
static int animld_pins(void) {
    unsigned char reader[ANIMLD_READER_SIZE],make[ANIMLD_MAKE_SIZE];
    if(!read_local(image+ANIMLD_READER,reader,sizeof(reader)) || memcmp(reader,animld_head,sizeof(animld_head)) ||
       !hash_ok(reader,sizeof(reader),ANIMLD_READER_SHA)) {pin_failed_rva=ANIMLD_READER;return 0;}
    if(!read_local(image+ANIMLD_MAKE,make,sizeof(make)) || !hash_ok(make,sizeof(make),ANIMLD_MAKE_SHA)) {pin_failed_rva=ANIMLD_MAKE;return 0;}
    if(!hash_ok(image+ANIMLD_INIT_FN,ANIMLD_INIT_SIZE,ANIMLD_INIT_SHA)) {pin_failed_rva=ANIMLD_INIT_FN;return 0;}
    if(!hash_ok(image+ANIMLD_PART_SET,ANIMLD_PART_SET_SIZE,ANIMLD_PART_SET_SHA)) {pin_failed_rva=ANIMLD_PART_SET;return 0;}
    for(unsigned i=0;i<sizeof(animld_pins_list)/sizeof(*animld_pins_list);i++)
        if(!hash_ok(image+animld_pins_list[i].rva,animld_pins_list[i].size,animld_pins_list[i].sha)) {pin_failed_rva=animld_pins_list[i].rva;return 0;}
    /* the entry's five bytes and the call's displacement each lie in one 16-byte block */
    if(((ANIMLD_READER+4u)&~15u)!=(ANIMLD_READER&~15u) || ((ANIMLD_MAKE_CALL+4u)&~15u)!=((ANIMLD_MAKE_CALL+1u)&~15u) ||
       ((ANIMLD_INIT_CALL+4u)&~15u)!=((ANIMLD_INIT_CALL+1u)&~15u)) {pin_failed_rva=ANIMLD_MAKE_CALL;return 0;}
    return 1;
}
static unsigned char *animld_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(image+ANIMLD_READER)&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),ANIMLD_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d1=(intptr_t)p-(intptr_t)(image+ANIMLD_READER+5),d2=(intptr_t)p-(intptr_t)(image+ANIMLD_MAKE_CALL+5),
                           d3=(intptr_t)p-(intptr_t)(image+ANIMLD_INIT_CALL+5);
            if(d1>INT32_MIN+0x10000 && d1<INT32_MAX-0x10000 && d2>INT32_MIN+0x10000 && d2<INT32_MAX-0x10000 &&
               d3>INT32_MIN+0x10000 && d3<INT32_MAX-0x10000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* mov rax,imm64; jmp rax (12 bytes) */
static void animld_abs_jump(unsigned char *p,const void *target) {p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}
/* mov r9,rdi (the set being made); mov rax,imm64; jmp rax (15 bytes) */
static void animld_make_stub(unsigned char *p,const void *target) {p[0]=0x49;p[1]=0x89;p[2]=0xf9;animld_abs_jump(p+3,target);}
static int32_t animld_rel(unsigned from_rva,const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(image+from_rva+5));}
/* A re-pointed call: 0 original, 1 ours (its stub), -1 anything else. */
static int animld_site_state(unsigned call,unsigned target,unsigned stub) {
    unsigned char now[5];int32_t d;if(!read_local(image+call,now,5) || now[0]!=0xe8) return -1;
    memcpy(&d,now+1,4);
    if(d==animld_rel(call,image+target)) return 0;
    return animld_page && d==animld_rel(call,animld_page+stub)?1:-1;
}
static int animld_call_state(void) {return animld_site_state(ANIMLD_MAKE_CALL,ANIMLD_ASSET,ANIMLD_MAKE_STUB);}
static int animld_init_state(void) {return animld_site_state(ANIMLD_INIT_CALL,ANIMLD_PART_SET,ANIMLD_INIT_STUB);}
static int animld_repoint(unsigned call,unsigned target,unsigned stub,int on) {
    const int32_t from=animld_rel(call,image+target),to=animld_rel(call,animld_page+stub);
    return on?view_cas_bytes(call+1u,(const unsigned char*)&from,(const unsigned char*)&to,4):view_cas_bytes(call+1u,(const unsigned char*)&to,(const unsigned char*)&from,4);
}
static int animld_install(void) {
    if(animld_installed) return 1;
    if(!animld_page) animld_page=animld_alloc_page();
    if(!animld_page) {animld_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(animld_page,ANIMLD_PAGE,PAGE_READWRITE,&old)) {animld_why="page";return 0;}
    memset(animld_page,0xcc,0x100);
    animld_abs_jump(animld_page+ANIMLD_READER_STUB,(const void*)animld_read);
    memcpy(animld_page+ANIMLD_TRAMPOLINE,animld_head,sizeof(animld_head));
    {   /* jmp [rip+0]; dq reader+5 */
        unsigned char *t=animld_page+ANIMLD_TRAMPOLINE+sizeof(animld_head);const void *back=image+ANIMLD_READER+sizeof(animld_head);
        t[0]=0xff;t[1]=0x25;memset(t+2,0,4);memcpy(t+6,&back,8);
    }
    animld_make_stub(animld_page+ANIMLD_MAKE_STUB,(const void*)animld_make);
    animld_abs_jump(animld_page+ANIMLD_INIT_STUB,(const void*)animld_init);
    if(!VirtualProtect(animld_page,ANIMLD_PAGE,PAGE_EXECUTE_READ,&ignored)) {animld_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),animld_page,ANIMLD_PAGE);
    animld_installed=1;   /* before the sites: a call that reaches a stub already counts */
    const int32_t rel=animld_rel(ANIMLD_READER,animld_page+ANIMLD_READER_STUB);
    animld_patched[0]=0xe9;memcpy(animld_patched+1,&rel,4);
    /* the reader first (its trampoline is ready), then the instance init and the making */
    if(view_cas_bytes(ANIMLD_READER,animld_head,animld_patched,5)) animld_reader_on=1;
    if(animld_reader_on && animld_repoint(ANIMLD_INIT_CALL,ANIMLD_PART_SET,ANIMLD_INIT_STUB,1)) animld_init_on=1;
    if(animld_init_on && animld_repoint(ANIMLD_MAKE_CALL,ANIMLD_ASSET,ANIMLD_MAKE_STUB,1)) animld_make_on=1;
    if(animld_reader_on && animld_init_on && animld_make_on) return 1;
    animld_why=!animld_reader_on?"entry":!animld_init_on?"init_site":"site";
    if(animld_init_on && animld_repoint(ANIMLD_INIT_CALL,ANIMLD_PART_SET,ANIMLD_INIT_STUB,0)) animld_init_on=0;
    if(animld_reader_on && view_cas_bytes(ANIMLD_READER,animld_patched,animld_head,5)) animld_reader_on=0;
    animld_installed=animld_reader_on||animld_init_on||animld_make_on;
    return 0;
}
static void animld_uninstall(void) {
    if(!animld_installed) return;
    if(animld_make_on && animld_repoint(ANIMLD_MAKE_CALL,ANIMLD_ASSET,ANIMLD_MAKE_STUB,0)) animld_make_on=0;
    if(animld_init_on && animld_repoint(ANIMLD_INIT_CALL,ANIMLD_PART_SET,ANIMLD_INIT_STUB,0)) animld_init_on=0;
    if(animld_reader_on && view_cas_bytes(ANIMLD_READER,animld_patched,animld_head,5)) animld_reader_on=0;
    if(!animld_reader_on && !animld_make_on && !animld_init_on) animld_installed=0;   /* the stubs stay on their page: a thread inside one finishes there */
    else animld_why="restore";
}
/* Every gate tick (lockstep_gate.c, stop 250). */
static int animld_check(void) {
    if(!animld_installed) return 1;
    if(InterlockedCompareExchange64(&animld_failures,0,0)) return 0;
    unsigned char now[5];
    if(!read_local(image+ANIMLD_READER,now,5) || memcmp(now,animld_patched,5)) return animld_fail("entry_lost");
    if(animld_call_state()!=1) return animld_fail("site_lost");
    if(animld_init_state()!=1) return animld_fail("init_site_lost");
    return 1;
}
/* gate.anim_load(mode): before the snapshot load and the first admitted frame, on the UI thread; 1 armed. */
static int animld_arm(int mode) {
    if(animld_installed) return stats.active && animld_mode==mode;
    if((mode!=ANIMLD_OBSERVE && mode!=ANIMLD_SYNC) || !stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {
        animld_why="late";return 0;
    }
    if(!animld_pins()) {animld_why="pins";return 0;}
    if(animld_call_state()!=0 || animld_init_state()!=0) {animld_why="site";return 0;}
    animld_failures=animld_rows=animld_foreign=0;
    animld_makes=animld_make_absent=animld_make_resident=animld_reads=animld_read_absent=animld_read_inits=animld_sync_loads=0;
    animld_sync_unloaded=animld_load_us=animld_load_max_us=animld_invalid=animld_native=animld_seen_full=0;
    animld_inits=animld_init_unloaded=animld_init_loads=0;
    memset(animld_scopes,0,sizeof(animld_scopes));memset(animld_seen,0,sizeof(animld_seen));
    animld_mode=mode;animld_check_why="-";
    if(!animld_install()) {animld_mode=ANIMLD_OFF;return 0;}
    return 1;
}
static const char *animld_mode_name(void) {return animld_mode==ANIMLD_SYNC?"sync":animld_mode==ANIMLD_OBSERVE?"observe":"off";}
static int animld_row_text(uint64_t index,char *out,size_t cap) {
    const LONG64 count=InterlockedCompareExchange64(&animld_rows,0,0);int n;
    if((LONG64)index>=count) return 0;
    if(count>(LONG64)ANIMLD_RING && index<(uint64_t)(count-(LONG64)ANIMLD_RING))
        return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const animld_row r=animld_ring[index%ANIMLD_RING];
    static const char state[4]={'a','r','i','?'};
    unsigned klass=WORLD_KEY_NONE;const uint64_t key=r.kind!='c' && r.owner?world_identity_key(r.owner,&klass):0;
    n=snprintf(out,cap,"index=%llu tick=%llu kind=%c thread=%c scope=%u boot=%u before=%c loaded=%u after=%u owner=%016llx name=%s "
               "frames=%x,%x,%x,%x,%x,%x,%x,%x",(unsigned long long)index,(unsigned long long)r.tick,r.kind,r.thread,r.scope,r.boot,
               state[r.before&3u],r.loaded,r.after,(unsigned long long)key,r.name[0]?r.name:"-",r.frames[0],r.frames[1],r.frames[2],
               r.frames[3],r.frames[4],r.frames[5],r.frames[6],r.frames[7]);
    return n>0 && (size_t)n<cap?n:0;
}
static int animld_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"mode=%s installed=%d frame=%llu makes=%llu make_absent=%llu make_resident=%llu reads=%llu read_absent=%llu "
        "read_inits=%llu sync_loads=%llu sync_unloaded=%llu load_us=%llu max_load_us=%llu invalid=%llu native=%llu foreign=%lld "
        "scopes=%llu/%llu/%llu/%llu/%llu/%llu/%llu/%llu rows=%lld seen_full=%llu failures=%lld why=%s check=%s inits=%llu/%llu/%llu",animld_mode_name(),
        animld_installed,(unsigned long long)stats.issued,(unsigned long long)animld_makes,(unsigned long long)animld_make_absent,
        (unsigned long long)animld_make_resident,(unsigned long long)animld_reads,(unsigned long long)animld_read_absent,
        (unsigned long long)animld_read_inits,(unsigned long long)animld_sync_loads,(unsigned long long)animld_sync_unloaded,
        (unsigned long long)animld_load_us,(unsigned long long)animld_load_max_us,(unsigned long long)animld_invalid,
        (unsigned long long)animld_native,(long long)animld_foreign,(unsigned long long)animld_scopes[0],(unsigned long long)animld_scopes[1],
        (unsigned long long)animld_scopes[2],(unsigned long long)animld_scopes[3],(unsigned long long)animld_scopes[4],
        (unsigned long long)animld_scopes[5],(unsigned long long)animld_scopes[6],(unsigned long long)animld_scopes[7],
        (long long)animld_rows,(unsigned long long)animld_seen_full,(long long)animld_failures,animld_why,animld_check_why,
        (unsigned long long)animld_inits,(unsigned long long)animld_init_unloaded,(unsigned long long)animld_init_loads);
    return n>0 && (size_t)n<capacity?n:0;
}
