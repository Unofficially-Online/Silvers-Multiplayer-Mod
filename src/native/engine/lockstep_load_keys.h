/* Every object a save loads draws from a word keyed for that object (native_gate_load_keys = true, a session default;
 * 'observe': X4's words, rowed; false: X4's). Windows gate. Changes the simulation: every player needs it.
 *
 * The class (10 Dec, three of the owner's continued games): during a load the loading thread draws from its own RNG word
 * (TLS slot0 +0x318), which differs between processes. Seen so far: a station's first economy run (lockstep_economy_load.h),
 * a loaded dogfighter's strafe side (lockstep_load_steer.h), and an NPC's next greeting test (this module's case): the NPC's
 * activation in the load (SetAttention 0x3d5660 -> slot 701 0x6bf900 -> 0x6bd830) stamps +0x5b0/+0x5b8/+0x5c0 with the
 * thread's game time (TLS+0x300) and +0x5d8 = max(time,60) + 0.9 + FloatState(TLS+0x318, 0.1), the time of its first
 * greeting test. NPC::Move draws each later one keyed per tick (lockstep_move_rng.h), so a first test on another tick never
 * comes back: in the owner's game (a crewman of his ship, 1 m from player 1) the tests ran at 28, 56, 85, ... on client 1
 * and 30, 59, 88, ... on client 2 (BODY_POSE_ROW site=greet) until the player faced him: the greeting (MD Meet_Greet_Request,
 * its UseCase cues: runtime IDs, his speech) at 1486 on client 2 and 1509 on client 1: the rid part split at 1487.
 * In the atlas some 70 functions that draw from that word are reachable from the load's import entries and some 40 from
 * the activation entries: no sweep of single sites; two choke points instead, one per object:
 *   import     the component import 0x8e2ec0 (UniverseClass::Import 0x8dc5f0, then itself per child): one call per object
 *              of the save, in the save's order. Its saved ID is read inside the call (0x79f720), so the scope is keyed by
 *              the call's ordinal in this load (the save is one file read in one order on every PC); the saved ID it ended
 *              with goes into the row.
 *   attention  SetAttention 0x3d5660(object, level): the load's attention passes activate the objects (the NPC stamps
 *              above): keyed by the object's saved ID (world_identity_lookup of its runtime ID, the save's) and the level;
 *              an object without one (made by the load itself) by its runtime ID (row key=rid:<hex>; the load makes
 *              runtime IDs alike on every PC), one without either by the n-th such call (byorder=; key=unmapped).
 *              Activations before the load's first import (the menu's and loading screen's own objects: kob3, 10 Dec,
 *              233 of them on one PC and 160 on the other) keep X4's word: early=calls:drew.
 * While a session loads (lstr_loading: boot phase < 3; not a hot joiner's load of the join package, join_import_active:
 * there the session's state is carried over, the keys of a fresh load would not be the session's) each call runs with
 *   TLS+0x318 = lockstep_seed(LKEY_DOMAIN, 0, kind, owner, level, ordinal)
 * and the caller's word is put back after it, also when an exception unwinds: a scope inside a scope (a child's import,
 * an activation inside an import) leaves its parent's later draws as they were. The steering factory keeps its own key
 * (lockstep_load_steer.h: also reached from the boot Move's waypoint switch, outside both choke points), and so does the
 * economy schedule; inside a scope they key their own call again.
 * What the scopes do not reach: draws of the loading thread between top-level scopes (outside=: how often its word moved
 * between two of them; per-PC work such as the loading screen draws there too, so a nonzero count is not by itself a
 * split; each is rowed kind=gap key=<the scope before it> caller=<who entered the scope after it>) and draws on other
 * threads. Every row's caller= is the X4 return address of the scope's entry (image RVA, 0: elsewhere).
 * 'observe' keeps X4's words and draws and rows them.
 * Rows (both modes, scopes whose word moved, first LKEY_ROWS): LOAD_KEYS_ROW kind=import|attention key=<saved ID, or
 * unmapped> level= ordinal= word=<the word the scope started from> exit=<its word after> time=<TLS game time at entry>
 * gt=<the game time global 0x6b60e38> depth= thread=load|other (the load's first import's thread or another). Status LOAD_KEYS mode= installed= intact= why= import=calls:drew
 * attention=calls:drew unmapped= outside= rows= dropped= set=<order-free sum over drawing scopes of (kind, key, level,
 * ordinal, exit word): equal on two PCs whose loads drew alike> passed= joiner= failures= other=<calls on another thread>.
 * Patches: each entry's first five bytes (one aligned 16-byte block, one exchange) to a jump to a stub on a private page;
 * the trampolines hold the head instructions (import: mov [rsp+0x20],r9, five bytes; attention: push rbp / push rsi /
 * sub rsp,0x58, seven bytes). Other modules' pins of SetAttention's prologue read X4's bytes (fp_patch_view,
 * view_as_original, view_pins: lkey_unpatch_rva). Pinned: the first 0x20 bytes of the import, the first 0x1d of SetAttention (up to
 * view points' call 0x3d567d); the same on 9.00 and the hotfix image. A refusal says why=pins:<site>+<offset>=<byte found>.
 * 'mode=off' after a refusal: the module stays out (X4's entries); the probe stops the session at its assert. */
#define LKEY_STOP_REASON 128u         /* an entry no longer ours, or a failure */
#define LKEY_IMPORT 0x8e2ec0u         /* the component import (UniverseClass::Import 0x8dc5f0 and itself per child) */
#define LKEY_ATTENTION 0x3d5660u      /* U::Component::SetAttention(object, level) */
#define LKEY_PIN 0x20u
#define LKEY_GAME_TIME 0x6b60e38u     /* the game time global (double) */
#define LKEY_DOMAIN 0x58344c4c4f41444bULL    /* "X4LLOADK" */
#define LKEY_UNMAPPED 0x7f4c4b45594e4f4eULL  /* "\x7fLKEYNON" */
#define LKEY_ROWS 131072u    /* kob3 (10 Dec): 59121 drawing imports before the attention passes */
#define LKEY_SITES 2u
enum {LKEY_KIND_IMPORT=0,LKEY_KIND_ATTENTION=1,LKEY_KIND_GAP=2};
enum {LKEY_BY_SAVED=0,LKEY_BY_RUNTIME=1,LKEY_BY_ORDER=2};
static const unsigned lkey_rva[LKEY_SITES]={LKEY_IMPORT,LKEY_ATTENTION};
static const unsigned lkey_head[LKEY_SITES]={5u,7u};
/* SetAttention's pin stops before 0x3d567d: lockstep_view_points.h rewrites that call (ff 90 f8 15 00 00 -> ff 15 <disp>) at
 * the boot, before this module arms (kob1, 10 Dec: both clients refused why=pins with the whole 0x20 pinned). */
static const unsigned lkey_pin_len[LKEY_SITES]={LKEY_PIN,0x1du};
static char lkey_why_text[64];
static const unsigned char lkey_pin[LKEY_SITES][LKEY_PIN]={
    {0x4c,0x89,0x4c,0x24,0x20,0x4c,0x89,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10,0x48,0x89,0x4c,0x24,0x08,0x55,0x53,0x56,0x57,
     0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57},
    {0x40,0x55,0x56,0x48,0x83,0xec,0x58,0x8b,0xea,0x48,0x8b,0xf1,0x83,0xfa,0x01,0x75,0x14,0x80,0xb9,0xd1,0x00,0x00,0x00,0x00,
     0x74,0x0b,0x48,0x8b,0x01,0xff,0x90,0xf8}};
static const char *const lkey_kind_name[3]={"import","attention","gap"};
enum {LKEY_OFF,LKEY_ON,LKEY_OBSERVE};
typedef void *(*lkey_import_fn)(void *a,void *b,void *c,void *d,uint64_t e);
typedef uint64_t (*lkey_attention_fn)(void *object,uint64_t level,void *r8,void *r9);
typedef struct {uint64_t key,word,exit;double time,gt;uint32_t kind,level,ordinal,depth,other,how,caller;} lkey_row;
static int lkey_mode,lkey_installed;
static const char *lkey_why="off";
static unsigned char *lkey_page;
static unsigned char lkey_patched[LKEY_SITES][5];
static volatile LONG64 lkey_calls[LKEY_SITES],lkey_drew[LKEY_SITES],lkey_imports,lkey_unmapped,lkey_outside,lkey_passed,lkey_joiner,
    lkey_failures,lkey_dropped,lkey_other,lkey_byorder,lkey_early,lkey_early_drew;
static volatile LONG lkey_load_thread;      /* the thread of the load's first import (0: none yet) */
static volatile LONG lkey_lock;
static uint64_t lkey_set;
static lkey_row lkey_rows[LKEY_ROWS];
static unsigned lkey_nrows;
static __thread unsigned lkey_depth;
static __thread int lkey_have_exit;
static __thread uint64_t lkey_last_exit,lkey_last_key;
static lkey_import_fn lkey_import_test;        /* tests: in place of the trampolines */
static lkey_attention_fn lkey_attention_test;
static int lkey_joiner_test=-1;                /* tests: join_import_active's answer (-1: the real one) */
#define LKEY_PAGE_STUB(i) ((i)*0x40u)
#define LKEY_PAGE_TRAMPOLINE(i) ((i)*0x40u+0x20u)
/* 1 on a thread other than the load's (counted): such a scope's ordinal or unmapped order is the threads' race. */
static int lkey_other_thread(int import) {
    const LONG me=(LONG)GetCurrentThreadId();
    if(import) InterlockedCompareExchange(&lkey_load_thread,me,0);
    const LONG t=lkey_load_thread;
    if(!t || t==me) return 0;
    InterlockedIncrement64(&lkey_other);return 1;
}
static int lkey_joining(void) {return lkey_joiner_test>=0?lkey_joiner_test:join_import_active();}
/* The game time at the scope's entry: TLS+0x300 next to the word (0 in the tests' own word), and the global. */
static double lkey_tls_time(const uint64_t *rng) {
    double t=0;if(!lstr_word_test && rng) memcpy(&t,(const unsigned char *)rng-0x18,8);return t;
}
static double lkey_game_time(void) {double t=0;if(image) read_local(X4P(LKEY_GAME_TIME),&t,8);return t;}
static uint64_t lkey_saved_of(const unsigned char *component) {
    uint64_t runtime=0;
    if(!component || !read_local(component+8,&runtime,8) || !runtime) return 0;
    return world_identity_lookup(runtime);
}
/* The X4 return address as an image RVA (0: none or outside the image). */
static uint32_t lkey_caller_rva(const void *ret) {
    const unsigned char *p=ret;
    if(!p || !image || p<image || p>=X4P(0x6fa9000u)) return 0;
    return (uint32_t)X4R(p);
}
static void lkey_note(unsigned kind,uint64_t key,uint32_t level,uint32_t ordinal,uint64_t word,uint64_t exit,double time,double gt,unsigned depth,int other,
                      unsigned how,uint32_t caller) {
    lkey_row r;memset(&r,0,sizeof(r));
    r.kind=kind;r.key=key;r.level=level;r.ordinal=ordinal;r.word=word;r.exit=exit;r.time=time;r.gt=gt;r.depth=depth;r.other=(uint32_t)other;
    r.how=how;r.caller=caller;
    const uint64_t item=lockstep_mix(lockstep_mix(lockstep_mix(key^(uint64_t)kind<<56^(uint64_t)how<<48)^((uint64_t)level<<32|ordinal))^exit);
    while(InterlockedCompareExchange(&lkey_lock,1,0)) YieldProcessor();
    if(kind!=LKEY_KIND_GAP) lkey_set+=item;   /* a gap's words are the loading thread's own: not in the set */
    if(lkey_nrows<LKEY_ROWS) lkey_rows[lkey_nrows++]=r;else InterlockedIncrement64(&lkey_dropped);
    InterlockedExchange(&lkey_lock,0);
}
/* Whether this call is the load's: counted either way. */
static int lkey_in_load(void) {
    if(lkey_mode==LKEY_OFF || !lstr_loading()) {if(lkey_mode!=LKEY_OFF && stats.active) InterlockedIncrement64(&lkey_passed);return 0;}
    if(lkey_joining()) {InterlockedIncrement64(&lkey_joiner);return 0;}
    return 1;
}
/* A scope's entry: the thread's word (NULL: a failure), the moved-between-scopes count, the key set for 'on'. */
static uint64_t *lkey_enter(uint64_t key,uint64_t *natural,uint64_t *start,double *time,uint32_t caller,int other) {
    uint64_t *rng=lstr_word();
    if(!rng) {InterlockedIncrement64(&lkey_failures);lkey_why="word";return NULL;}
    *natural=*rng;*time=lkey_tls_time(rng);
    if(!lkey_depth && lkey_have_exit && *natural!=lkey_last_exit) {
        const uint64_t gap=(uint64_t)InterlockedIncrement64(&lkey_outside);
        lkey_note(LKEY_KIND_GAP,lkey_last_key,0,(uint32_t)gap,lkey_last_exit,*natural,*time,lkey_game_time(),0,other,0,caller);
    }
    if(!lkey_depth) lkey_last_key=key;
    *start=lkey_mode==LKEY_ON?key:*natural;
    if(lkey_mode==LKEY_ON) {const DWORD error=GetLastError();*rng=key;SetLastError(error);}
    ++lkey_depth;
    return rng;
}
static void lkey_leave(uint64_t *rng,uint64_t natural,int unwound) {
    --lkey_depth;
    if(lkey_mode==LKEY_ON) {const DWORD error=GetLastError();*rng=natural;SetLastError(error);}
    if(unwound) {InterlockedIncrement64(&lkey_failures);lkey_why="unwound";}
    if(!lkey_depth) {lkey_last_exit=*rng;lkey_have_exit=1;}
}
/* ConstructionPlanSequence::Import maps each new saved ID to ++counter (0x4891db,
 * 0xd57960). X4 resets it at 0x9f6254 but uses it before the saved components.
 * The 12 Dec 16:02 resync split at step 1, 0x6771 vs 0x6783. The host's next save
 * has exactly the 18,586 distinct construction entries of the source, renumbered
 * to 7,896..26,481. A different prefix also changes every affected station's base
 * fingerprint. Reserve a low range for that prefix and start the save above it.
 * Never move an ID backwards or change an entry. The full receipt stays on. */
#define LKEY_CID_BASE 0x10000ull
static uint64_t lkey_cid_before,lkey_cid_after;
static void lkey_construction_start(void) {
    if(lkey_mode!=LKEY_ON || stats.issued || !uicons_cid_on || !uicons_ready || !uibuild_armed || !pnat_base || pnat_base!=image) return;
    CRITICAL_SECTION *lock=uicons_cid_lock();
    if(!lock->LockCount && !lock->DebugInfo && !lock->SpinCount) return;
    const DWORD error=GetLastError();
    EnterCriticalSection(lock);
    lkey_cid_before=*uicons_cid_counter();
    if(lkey_cid_before<LKEY_CID_BASE) *uicons_cid_counter()=LKEY_CID_BASE;
    lkey_cid_after=*uicons_cid_counter();
    LeaveCriticalSection(lock);
    SetLastError(error);
}
static void *lkey_import_dispatch(void *a,void *b,void *c,void *d,uint64_t e,uint32_t caller) {
    const lkey_import_fn original=lkey_import_test?lkey_import_test:(lkey_import_fn)(void *)(lkey_page+LKEY_PAGE_TRAMPOLINE(0));
    if(!lkey_in_load()) return original(a,b,c,d,e);
    InterlockedIncrement64(&lkey_calls[LKEY_KIND_IMPORT]);
    const int other=lkey_other_thread(1);
    const uint64_t ordinal=(uint64_t)InterlockedIncrement64(&lkey_imports);
    if(ordinal==1) lkey_construction_start();   /* before the first component, never a hot join */
    const uint64_t key=lockstep_seed(LKEY_DOMAIN,0,LKEY_KIND_IMPORT,0,0,ordinal);
    uint64_t natural=0,start=0;double time=0;const double gt=lkey_game_time();
    uint64_t *rng=lkey_enter(key,&natural,&start,&time,caller,other);
    if(!rng) return original(a,b,c,d,e);
    const unsigned depth=lkey_depth;
    void *result=NULL;uint64_t exit=start;
    __try {result=original(a,b,c,d,e);exit=*rng;}
    __finally {lkey_leave(rng,natural,AbnormalTermination());}
    if(exit!=start) {
        unsigned char *component=NULL;uint64_t saved=0;
        if(b && read_local(b,&component,8)) saved=lkey_saved_of(component);
        InterlockedIncrement64(&lkey_drew[LKEY_KIND_IMPORT]);
        lkey_note(LKEY_KIND_IMPORT,saved,0,(uint32_t)ordinal,start,exit,time,gt,depth,other,LKEY_BY_SAVED,caller);
    }
    return result;
}
static uint64_t lkey_runtime_of(const unsigned char *component) {
    uint64_t runtime=0;if(!component || !read_local(component+8,&runtime,8)) return 0;return runtime;
}
static uint64_t lkey_attention_dispatch(void *object,uint64_t level,void *r8,void *r9,uint32_t caller) {
    const lkey_attention_fn original=lkey_attention_test?lkey_attention_test:(lkey_attention_fn)(void *)(lkey_page+LKEY_PAGE_TRAMPOLINE(1));
    if(!lkey_in_load()) return original(object,level,r8,r9);
    if(!lkey_load_thread) {   /* before the load's first import: the menu's own objects, X4's word (counted, draws too) */
        InterlockedIncrement64(&lkey_early);
        uint64_t *const w=lstr_word();const uint64_t before=w?*w:0;
        const uint64_t result=original(object,level,r8,r9);
        if(w && *w!=before) InterlockedIncrement64(&lkey_early_drew);
        return result;
    }
    InterlockedIncrement64(&lkey_calls[LKEY_KIND_ATTENTION]);
    const int other=lkey_other_thread(0);
    const uint64_t saved=lkey_saved_of((const unsigned char *)object);
    const uint64_t runtime=saved?0:lkey_runtime_of((const unsigned char *)object);
    if(!saved) InterlockedIncrement64(&lkey_unmapped);
    const unsigned how=saved?LKEY_BY_SAVED:runtime?LKEY_BY_RUNTIME:LKEY_BY_ORDER;
    const uint64_t ordinal=how==LKEY_BY_ORDER?(uint64_t)InterlockedIncrement64(&lkey_byorder):how==LKEY_BY_RUNTIME?runtime:0;
    const uint64_t owner=saved?saved:LKEY_UNMAPPED;
    const uint32_t lvl=(uint32_t)level;
    const uint64_t key=lockstep_seed(LKEY_DOMAIN,0,LKEY_KIND_ATTENTION,owner,lvl,ordinal);
    uint64_t natural=0,start=0;double time=0;const double gt=lkey_game_time();
    uint64_t *rng=lkey_enter(key,&natural,&start,&time,caller,other);
    if(!rng) return original(object,level,r8,r9);
    const unsigned depth=lkey_depth;
    uint64_t result=0,exit=start;
    __try {result=original(object,level,r8,r9);exit=*rng;}
    __finally {lkey_leave(rng,natural,AbnormalTermination());}
    if(exit!=start) {
        InterlockedIncrement64(&lkey_drew[LKEY_KIND_ATTENTION]);
        lkey_note(LKEY_KIND_ATTENTION,how==LKEY_BY_RUNTIME?runtime:owner,lvl,how==LKEY_BY_ORDER?(uint32_t)ordinal:0,start,exit,time,gt,depth,other,how,caller);
    }
    return result;
}
/* Reached by a jump from X4's entry (stub, no call): the return address is X4's caller. */
__attribute__((noinline)) static void *lkey_import_entry(void *a,void *b,void *c,void *d,uint64_t e) {
    return lkey_import_dispatch(a,b,c,d,e,lkey_caller_rva(__builtin_return_address(0)));
}
__attribute__((noinline)) static uint64_t lkey_attention_entry(void *object,uint64_t level,void *r8,void *r9) {
    return lkey_attention_dispatch(object,level,r8,r9,lkey_caller_rva(__builtin_return_address(0)));
}
static int lkey_pins(void) {
    if(!image) {snprintf(lkey_why_text,sizeof(lkey_why_text),"pins:image");return 0;}
    for(unsigned i=0;i<LKEY_SITES;i++)
        for(unsigned k=0;k<lkey_pin_len[i];k++)
            if(X4P(lkey_rva[i])[k]!=lkey_pin[i][k]) {   /* the refusal names the site, the offset and the byte found */
                snprintf(lkey_why_text,sizeof(lkey_why_text),"pins:%s+%x=%02x",lkey_kind_name[i],k,X4P(lkey_rva[i])[k]);
                return 0;
            }
    return 1;
}
/* Other modules' pins: X4's bytes of [rva, rva+size) in copy, where copy holds exactly this module's patch of a site. */
static void lkey_unpatch_rva(unsigned rva,unsigned char *copy,size_t size) {
    if(!lkey_installed) return;
    for(unsigned i=0;i<LKEY_SITES;i++) {
        const unsigned at=lkey_rva[i];
        if(at>=rva+size || at+5u<=rva) continue;
        const unsigned lo=at<rva?rva-at:0,hi=at+5u>rva+size?(unsigned)(rva+size-at):5u;
        unsigned char *c=copy+(at+lo-rva);
        if(!memcmp(c,lkey_patched[i]+lo,hi-lo)) memcpy(c,lkey_pin[i]+lo,hi-lo);
    }
}
static int lkey_overlaps(const void *source,size_t bytes) {
    if(!lkey_installed || !image) return 0;
    const unsigned char *p=source;
    for(unsigned i=0;i<LKEY_SITES;i++) {const unsigned char *at=X4P(lkey_rva[i]);if(p<at+5 && p+bytes>at) return 1;}
    return 0;
}
/* The same by address (fp_patch_view's copies): no image offset, which on 9.00 is not the canonical RVA. */
static void lkey_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!lkey_overlaps(source,bytes)) return;
    const unsigned char *p=source;
    for(unsigned i=0;i<LKEY_SITES;i++) {
        const unsigned char *at=X4P(lkey_rva[i]);
        if(!(p<at+5 && p+bytes>at)) continue;
        const size_t lo=at<p?(size_t)(p-at):0,hi=at+5>p+bytes?(size_t)(p+bytes-at):5;
        unsigned char *c=(unsigned char *)copy+(at+lo-p);
        if(!memcmp(c,lkey_patched[i]+lo,hi-lo)) memcpy(c,lkey_pin[i]+lo,hi-lo);
    }
}
static unsigned char *lkey_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(LKEY_IMPORT))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int close_by=1;
            for(unsigned i=0;i<LKEY_SITES;i++) {
                const intptr_t d=(intptr_t)p-(intptr_t)(X4P(lkey_rva[i]));
                if(d<=INT32_MIN/2 || d>=INT32_MAX/2) close_by=0;
            }
            if(close_by) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* gate.load_keys(mode): 1 on, 2 observe, 0 off. Before the snapshot load, on the frame thread (each entry one aligned
 * 16-byte block: one exchange each). 1: as asked. */
static int lkey_arm(int mode) {
    if(mode==LKEY_OFF) {
        if(lkey_installed) {
            int back=1;
            for(unsigned i=LKEY_SITES;i-->0;)
                if(memcmp(X4P(lkey_rva[i]),lkey_pin[i],5) && !view_cas_bytes(lkey_rva[i],lkey_patched[i],lkey_pin[i],5)) back=0;
            if(!back) {lkey_why="restore";return 0;}
            lkey_installed=0;
        }
        lkey_why="off";lkey_mode=LKEY_OFF;return 1;
    }
    lkey_mode=mode==LKEY_OBSERVE?LKEY_OBSERVE:LKEY_ON;
    if(lkey_installed) return 1;
    /* a new install is a new session's load: its own counts and rows */
    lkey_cid_before=lkey_cid_after=0;
    for(unsigned i=0;i<LKEY_SITES;i++) lkey_calls[i]=lkey_drew[i]=0;
    lkey_imports=lkey_unmapped=lkey_outside=lkey_passed=lkey_joiner=lkey_failures=lkey_dropped=lkey_other=lkey_byorder=lkey_early=lkey_early_drew=0;lkey_load_thread=0;lkey_set=0;lkey_nrows=0;
    if(!lkey_pins()) {lkey_why=lkey_why_text;lkey_mode=LKEY_OFF;return 0;}
    if(!lkey_page && !(lkey_page=lkey_alloc_page())) {lkey_why="page";lkey_mode=LKEY_OFF;return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(lkey_page,0x1000,PAGE_READWRITE,&old)) {lkey_why="page";lkey_mode=LKEY_OFF;return 0;}
    memset(lkey_page,0xcc,0x1000);
    const void *const entries[LKEY_SITES]={(const void *)lkey_import_entry,(const void *)lkey_attention_entry};
    for(unsigned i=0;i<LKEY_SITES;i++) {
        lstr_abs_jump(lkey_page+LKEY_PAGE_STUB(i),entries[i]);
        memcpy(lkey_page+LKEY_PAGE_TRAMPOLINE(i),lkey_pin[i],lkey_head[i]);
        lstr_abs_jump(lkey_page+LKEY_PAGE_TRAMPOLINE(i)+lkey_head[i],X4P(lkey_rva[i])+lkey_head[i]);
        const int32_t rel=(int32_t)((intptr_t)(lkey_page+LKEY_PAGE_STUB(i))-(intptr_t)(X4P(lkey_rva[i])+5));
        lkey_patched[i][0]=0xe9;memcpy(lkey_patched[i]+1,&rel,4);
    }
    if(!VirtualProtect(lkey_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {lkey_why="page";lkey_mode=LKEY_OFF;return 0;}
    FlushInstructionCache(GetCurrentProcess(),lkey_page,0x1000);
    /* installed before the exchanges: another module's pin read meanwhile sees X4's bytes either way */
    lkey_installed=1;
    for(unsigned i=0;i<LKEY_SITES;i++)
        if(!view_cas_bytes(lkey_rva[i],lkey_pin[i],lkey_patched[i],5)) {
            for(unsigned j=0;j<i;j++) view_cas_bytes(lkey_rva[j],lkey_patched[j],lkey_pin[j],5);
            lkey_installed=0;lkey_why="entry";lkey_mode=LKEY_OFF;return 0;
        }
    lkey_why="-";return 1;
}
/* At the gate's stop: X4's entries back (the counts stay for the stop's status). */
static void lkey_restore(void) {if(lkey_installed) {const int mode=lkey_mode;lkey_arm(LKEY_OFF);if(lkey_installed) lkey_mode=mode;}}
/* 1 while both entries are ours (or the hook is off). */
static int lkey_intact(void) {
    if(!lkey_installed) return 1;
    for(unsigned i=0;i<LKEY_SITES;i++) if(memcmp(X4P(lkey_rva[i]),lkey_patched[i],5)) return 0;
    return 1;
}
/* Every gated tick: a failure or a lost entry stops the gate (the probe's status check). */
static int lkey_check(void) {return !InterlockedCompareExchange64(&lkey_failures,0,0) && lkey_intact();}
static int lkey_row_text(unsigned i,char *out,size_t capacity) {
    if(i>=lkey_nrows) return 0;
    const lkey_row *r=&lkey_rows[i];
    char key[32];
    if(r->kind==LKEY_KIND_ATTENTION && r->how==LKEY_BY_ORDER) snprintf(key,sizeof(key),"unmapped");
    else if(r->kind==LKEY_KIND_ATTENTION && r->how==LKEY_BY_RUNTIME) snprintf(key,sizeof(key),"rid:%llx",(unsigned long long)r->key);
    else snprintf(key,sizeof(key),"%016llx",(unsigned long long)r->key);
    const int n=snprintf(out,capacity,"kind=%s key=%s level=%u ordinal=%u word=%016llx exit=%016llx time=%.6f gt=%.6f depth=%u thread=%s caller=%x",
        lkey_kind_name[r->kind<3u?r->kind:2u],key,r->level,r->ordinal,(unsigned long long)r->word,(unsigned long long)r->exit,r->time,r->gt,r->depth,
        r->other?"other":"load",r->caller);
    return n>0 && (size_t)n<capacity?n:0;
}
static int lkey_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"mode=%s installed=%d intact=%d why=%s import=%lld:%lld attention=%lld:%lld unmapped=%lld "
        "outside=%lld rows=%u dropped=%lld set=%016llx passed=%lld joiner=%lld failures=%lld other=%lld byorder=%lld early=%lld:%lld cid=%llu:%llu",
        lkey_mode==LKEY_ON?"on":lkey_mode==LKEY_OBSERVE?"observe":"off",lkey_installed,lkey_intact(),lkey_why,
        (long long)lkey_calls[0],(long long)lkey_drew[0],(long long)lkey_calls[1],(long long)lkey_drew[1],(long long)lkey_unmapped,
        (long long)lkey_outside,lkey_nrows,(long long)lkey_dropped,(unsigned long long)lkey_set,(long long)lkey_passed,
        (long long)lkey_joiner,(long long)lkey_failures,(long long)lkey_other,(long long)lkey_byorder,(long long)lkey_early,(long long)lkey_early_drew,
        (unsigned long long)lkey_cid_before,(unsigned long long)lkey_cid_after);
    return n>0 && (size_t)n<capacity?n:0;
}
