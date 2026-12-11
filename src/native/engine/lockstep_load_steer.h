/* The steering behaviours a save builds, keyed (native_gate_load_steer = true, a session default; 'observe': X4's draws,
 * counted and rowed; false: X4's). Windows gate. Changes the simulation: every player needs it.
 *
 * What X4 does (9.00 and the hotfix, read in the binary, 10 Dec). The save writes a ship's steering model as
 * <flightcontrolmodel type="steering"><behavior type=".."/><defaultbehavior type=".."/>: the loader builds the model and
 * its behaviours anew through the behaviour factory 0xec54b0 (model, type), called from the model's constructor 0xec40c0
 * (0xec466d, the default behaviour), from vfunc9 0xec6ee0 (0xec6f49, the active one, +0x70) and vfunc12 0xec6ff0 (0xec7032,
 * the default one, +0x78). Several constructors draw from the calling thread's RNG word (TLS slot0 +0x318, the PCG step
 * inlined): DogfightBehaviour2 (0x2c4db70) its side +0x80 = +-1, SpiralBehaviour its direction, CrazyIvan two times and a
 * direction, EvasiveRandom, EvasiveSpiral, ParallelPath, FrontalCapitalCombat, Mining (lockstep_join_world.h
 * join_steer_classes lists their fields). Inside a gated step the factory runs in an Agent's update under its keyed stream;
 * during the load it runs on the loading thread with that process's own word, so every PC gave every loaded dogfighter
 * its own side. DogfightBehaviour2's step 0xed20f0 adds cos(t * pi/2) * (+0x80) * radius * 6 to the X lane of the steering
 * target: a fighter whose side differs strafes the other way on the other PC.
 * Seen (10 Dec, the owner's game continued from a save): step 2, Argon S fighter 0x27829 (dogfight2 against a Yaki
 * fighter, 8 km from player 2's ship): its linear velocity apart by 0.46 m/s, wholly along its own X axis; from step 3 its
 * velocity equal again (a new behaviour, built in the step), a 1.1 cm offset kept: the motion part of every later step
 * differed. Two replays of that game: both clients fell the same way (in sync), as the recorded client 2.
 *
 * Here the factory's entry is hooked (its first five bytes, push rbp / rbx / rsi / rdi, copied to a trampoline; the entry
 * is one aligned 16-byte block). While a session is loading (stats.active, boot_mode, boot_phase < 3: before tick 1's
 * admission, the load and its boot passes) the call runs with the word
 *   TLS+0x318 = lockstep_seed(LSTR_DOMAIN, 0, the ship's saved ID, the behaviour type, ordinal, 0)
 * and the loading thread's own word is put back after it. The ship: model +0x10 the Agent, Agent +0xef0 the component,
 * component +8 its runtime ID (the save's, already in the identity map: the component import reads it first), mapped by
 * world_identity_lookup. A model without a readable or saved ship is keyed by the count of such calls (ordinal; counted
 * unmapped=). Every other call (a gated step, no session, the hook off) is X4's. The same ship building the same type twice
 * in the load draws the same: equal on every PC, which is all that matters. A hot joiner's loaded behaviours are keyed too
 * and then carried over from the session (lockstep_join_world.h STEER).
 * The same constructors store a creation time: the pathing pass time *0x6cf21c8 +0x200, which during a load still holds the
 * last pass THIS process ran (the world before it, a session before a resync): per process; their steps read it back
 * (Spiral's weave phase, the evasions' ages, Chase's 45 s limit). In the load each such field that holds exactly what its
 * constructor stored is set to the game time the load has put in place (0x6b60e38, the time every thread copies; Chase: + 45)
 * (lstr_clock_classes; status timed= / untimed=). 10 Dec on1: the fields of the three loaded Dogfight2's
 * differed between the PCs with the draw keyed (suspected: +0x88; the rows' raw= show it).
 * 'observe' leaves X4's word and draws but rows each loading call that drew.
 * Rows also carry pm= (the pass time), tls= (the thread's game time), gt= (the game time) and raw= (the class's fields).
 * Rows (both modes, the load's calls that drew, first LSTR_ROWS): LOAD_STEER_ROW key= type= class=<vtable RVA> word=<the
 * word the call started from> fields=<hash of the class's fields> side=<DogfightBehaviour2 +0x80, else 0>.
 * Status LOAD_STEER mode= installed= intact= why= calls=<loading calls> keyed= unmapped= drew=<calls whose word moved>
 * rows= dropped= set=<order-free sum over drawing calls of (key, type, class, fields): equal on every PC when the load built
 * the same behaviours alike> passed=<calls outside the load> failures=.
 * Pinned (both images the same bytes): the entry's first 0x1e bytes (the prologue, the type's switch head), each caller's
 * call reaching the entry, each creation-time read and store and Chase's 45.0. */
#define LSTR_STOP_REASON 127u        /* the entry no longer ours, or a failure */
#define LSTR_ENTRY 0xec54b0u          /* U::Path behaviour factory (model, type) */
#define LSTR_HEAD 5u                  /* push rbp; push rbx; push rsi; push rdi */
#define LSTR_PIN 0x1eu
#define LSTR_STUB 0x00u
#define LSTR_TRAMPOLINE 0x20u
#define LSTR_DOGFIGHT2 0x2c4db70u     /* U::Path::DogfightBehaviour2 */
#define LSTR_SIDE 0x80u
#define LSTR_DOMAIN 0x58344c5354454552ULL    /* "X4LSTEER" */
#define LSTR_UNMAPPED 0x7f4c53545245554eULL  /* "\x7fLSTREUN" */
#define LSTR_ROWS 512u
static const unsigned lstr_callers[3]={0xec466du,0xec6f49u,0xec7032u};   /* call 0xec54b0: the constructor, vfunc9, vfunc12 */
static const unsigned char lstr_pin[LSTR_PIN]={
    0x40,0x55,0x53,0x56,0x57,0x41,0x56,0x48,0x8b,0xec,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x0f,0x29,0x74,0x24,0x70,0x48,0x8b,
    0xf9,0xff,0xca,0x83,0xfa,0x32};
enum {LSTR_OFF,LSTR_ON,LSTR_OBSERVE};
typedef void *(*lstr_fn)(void *model,int type,void *r8,void *r9);   /* r8, r9: whatever the caller left (passed on) */
#define LSTR_RAW 96u                  /* a row's copy of the class's carried fields */
typedef struct {uint64_t key,word,fields,pm_time,tls_time,game_time;uint32_t type,vtable;int32_t side;uint32_t ordinal,raw_n;unsigned char raw[LSTR_RAW];} lstr_row;
static int lstr_mode,lstr_installed;
static const char *lstr_why="off";
static unsigned char *lstr_page;
static unsigned char lstr_patched[5];
static volatile LONG64 lstr_calls,lstr_keyed,lstr_unmapped,lstr_drew,lstr_passed,lstr_failures,lstr_dropped,lstr_timed,lstr_untimed;
static volatile LONG lstr_lock;
static uint64_t lstr_set;
static lstr_row lstr_rows[LSTR_ROWS];
static unsigned lstr_nrows;
static lstr_fn lstr_original_test;     /* tests: in place of the trampoline */
static uint64_t *lstr_word_test;       /* tests: in place of the thread's word */
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
static uint64_t *lstr_word(void) {
    if(lstr_word_test) return lstr_word_test;
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    return tls && tls[0]?(uint64_t*)((unsigned char*)tls[0]+0x318):NULL;
}
static int lstr_loading(void) {return stats.active && boot_mode && boot_phase<3;}
/* The ship's saved ID (0: none or unreadable). */
static uint64_t lstr_ship(const unsigned char *model) {
    unsigned char *agent=NULL,*component=NULL;uint64_t runtime=0;
    if(!model || !read_local(model+0x10,&agent,8) || !agent || !read_local(agent+0xef0,&component,8) || !component ||
       !read_local(component+8,&runtime,8) || !runtime) return 0;
    return world_identity_lookup(runtime);
}
/* The behaviour's class (vtable RVA, 0 unreadable) and the hash of the fields its constructor writes (join_steer_classes;
 * the class alone when unknown). */
static uint64_t lstr_fields(const unsigned char *behaviour,uint32_t *vtable,int32_t *side,unsigned char *raw,uint32_t *raw_n) {
    uintptr_t v=0;*vtable=0;*side=0;*raw_n=0;
    if(!behaviour || !read_local(behaviour,&v,8) || !v || v<(uintptr_t)image || v>=(uintptr_t)X4P(0x6fa9000u)) return 0;
    *vtable=(uint32_t)X4R(v);
    uint64_t h=lockstep_mix(0x4c53544649454c44ULL^*vtable);
    const int c=join_steer_class_of(*vtable);
    if(c>=0) {
        unsigned char bytes[0x100];const join_steer_class *k=&join_steer_classes[c];
        const unsigned n=join_steer_bytes(k->r,k->n);
        if(n<=sizeof(bytes) && join_steer_read(behaviour,k->r,k->n,bytes)) {
            for(unsigned i=0;i<n;i++) h=lockstep_mix(h^bytes[i]^((uint64_t)i<<8));
            *raw_n=n<LSTR_RAW?n:LSTR_RAW;memcpy(raw,bytes,*raw_n);
        }
        else h=lockstep_mix(h^1);
    }
    if(*vtable==LSTR_DOGFIGHT2) read_local(behaviour+LSTR_SIDE,side,4);
    return h;
}
/* The two clocks a constructor may read: the pathing manager's pass time (+0x200, what the factory stores as a creation
 * time) and the calling thread's game time (TLS slot0 +0x300). 0: unreadable (tests: no image). */
#define LSTR_GAME_TIME 0x6b60e38u     /* the game time every thread copies into TLS +0x300 (lockstep_gravidar.h) */
static void lstr_clocks(uint64_t *pm,uint64_t *tls_time,uint64_t *game_time) {
    *pm=0;*tls_time=0;*game_time=0;unsigned char *manager=NULL;
    if(image && read_local(X4P(PATH_DET_MANAGER),&manager,8) && manager) read_local(manager+0x200,pm,8);
    if(image) read_local(X4P(LSTR_GAME_TIME),game_time,8);
    if(!lstr_word_test) {void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);if(tls && tls[0]) read_local((unsigned char*)tls[0]+0x300,tls_time,8);}
}
/* The constructors that store the pathing pass time (*0x6cf21c8 +0x200) as a creation time, by class (each store pinned in
 * the native test): during the load that is the time of the last pass THIS process ran (the world before, the menu, a
 * session before a resync): per process. The steps read it back (Spiral's weave phase, EvasiveSpiral's and EvasiveLoop's
 * age, Chase's 45 s limit, ...). In the load such a field is set to the game time the load has put in place
 * (LSTR_GAME_TIME: the save's), the same on every PC; only a field that holds exactly what the constructor stored. */
typedef struct {uint32_t vtable;uint8_t n,plus45;uint16_t at[2];} lstr_clock_class;
static const lstr_clock_class lstr_clock_classes[]={
    {0x2c4db70u,1,0,{0x88,0}},      /* DogfightBehaviour2 (store 0xec5b74) */
    {0x2c4dcf0u,1,0,{0x20,0}},      /* CrazyIvanBehaviour (0xec617d) */
    {0x2c4e3c0u,1,0,{0x20,0}},      /* SpiralBehaviour (0xec628b) */
    {0x2c4e840u,1,1,{0x90,0}},      /* ChaseBehaviour: time + 45 (0xec656a, 0xec6572) */
    {0x2c4d348u,1,0,{0x18,0}},      /* EvasiveLoopBehaviour (0xec692d) */
    {0x2c4d288u,1,0,{0x60,0}},      /* EvasiveSimpleSteeringBehaviour (0xec69c4) */
    {0x2c4d1c8u,1,0,{0x60,0}},      /* EvasiveRandomSteeringBehaviour (0xec6a89) */
    {0x2c4f240u,2,0,{0xb8,0xc0}},   /* DevelopmentSteeringBehaviour (0xec6d5a, 0xec6d68) */
    {0x2c4d048u,1,0,{0x18,0}},      /* EvasiveSpiralSteeringBehaviour (its base constructor 0xed8550: 0xed8596) */
    {0x2c4dab0u,1,0,{0x20,0}}};     /* GainDistanceBehaviour (0xed22e0: 0xed23ef) */
#define LSTR_CLOCK_CLASSES ((unsigned)(sizeof(lstr_clock_classes)/sizeof(*lstr_clock_classes)))
static const lstr_clock_class *lstr_clock_class_of(uint32_t vtable) {
    for(unsigned c=0;c<LSTR_CLOCK_CLASSES;c++) if(lstr_clock_classes[c].vtable==vtable) return &lstr_clock_classes[c];
    return NULL;
}
/* 1 when a time field was set; pm: the pass time read before the call; game: the time to put in. */
static int lstr_retime(unsigned char *behaviour,uint64_t pm,uint64_t game) {
    uintptr_t v=0;
    if(!behaviour || !read_local(behaviour,&v,8) || !v || v<(uintptr_t)image || v>=(uintptr_t)X4P(0x6fa9000u)) return 0;
    const lstr_clock_class *k=lstr_clock_class_of((uint32_t)X4R(v));
    if(!k) return 0;
    double stored,now,want;memcpy(&stored,&pm,8);memcpy(&now,&game,8);
    if(k->plus45) {stored+=45.0;now+=45.0;}
    int done=0;
    for(unsigned i=0;i<k->n;i++) {
        double field;
        if(!read_local(behaviour+k->at[i],&field,8) || memcmp(&field,&stored,8) || !game || !isfinite(now)) {InterlockedIncrement64(&lstr_untimed);continue;}
        want=now;memcpy(behaviour+k->at[i],&want,8);InterlockedIncrement64(&lstr_timed);done=1;
    }
    return done;
}
static void lstr_note(uint64_t key,int type,uint64_t word,uint64_t ordinal,const unsigned char *behaviour) {
    lstr_row r;memset(&r,0,sizeof(r));
    r.key=key;r.type=(uint32_t)type;r.word=word;r.ordinal=(uint32_t)ordinal;r.fields=lstr_fields(behaviour,&r.vtable,&r.side,r.raw,&r.raw_n);
    lstr_clocks(&r.pm_time,&r.tls_time,&r.game_time);
    const uint64_t item=lockstep_mix(lockstep_mix(lockstep_mix(key^(uint64_t)r.type<<32)^r.vtable)^r.fields);
    while(InterlockedCompareExchange(&lstr_lock,1,0)) YieldProcessor();
    lstr_set+=item;
    if(lstr_nrows<LSTR_ROWS) lstr_rows[lstr_nrows++]=r;else InterlockedIncrement64(&lstr_dropped);
    InterlockedExchange(&lstr_lock,0);
}
static void *lstr_dispatch(void *model,int type,void *r8,void *r9) {
    const lstr_fn original=lstr_original_test?lstr_original_test:(lstr_fn)(void *)(lstr_page+LSTR_TRAMPOLINE);
    if(lstr_mode==LSTR_OFF || !lstr_loading()) {
        if(lstr_mode!=LSTR_OFF && stats.active) InterlockedIncrement64(&lstr_passed);
        return original(model,type,r8,r9);
    }
    InterlockedIncrement64(&lstr_calls);
    uint64_t *rng=lstr_word();
    if(!rng) {InterlockedIncrement64(&lstr_failures);lstr_why="word";return original(model,type,r8,r9);}
    const uint64_t saved=lstr_ship((const unsigned char *)model);
    const uint64_t ordinal=saved?0:(uint64_t)InterlockedIncrement64(&lstr_unmapped);
    const uint64_t owner=saved?saved:LSTR_UNMAPPED;
    const uint64_t key=lockstep_seed(LSTR_DOMAIN,0,owner,(uint64_t)(uint32_t)type,ordinal,0);
    const uint64_t natural=*rng,start=lstr_mode==LSTR_ON?key:natural;
    void *result=NULL;uint64_t exit=start,pm=0,tls_time=0,game=0;
    lstr_clocks(&pm,&tls_time,&game);
    DWORD error=GetLastError();
    if(lstr_mode==LSTR_ON) *rng=key;
    SetLastError(error);
    __try {result=original(model,type,r8,r9);exit=*rng;}
    __finally {
        if(lstr_mode==LSTR_ON) {error=GetLastError();*rng=natural;SetLastError(error);}
        if(AbnormalTermination()) {InterlockedIncrement64(&lstr_failures);lstr_why="unwound";}
    }
    int timed=0;
    if(lstr_mode==LSTR_ON) {InterlockedIncrement64(&lstr_keyed);timed=lstr_retime((unsigned char *)result,pm,game);}
    if(exit!=start) InterlockedIncrement64(&lstr_drew);
    if(exit!=start || timed) lstr_note(owner,type,start,ordinal,(const unsigned char *)result);
    return result;
}
__attribute__((noinline)) static void *lstr_entry(void *model,int type,void *r8,void *r9) {return lstr_dispatch(model,type,r8,r9);}
/* The creation-time stores of lstr_clock_classes: each the pass time's read and its store (no RIP-relative bytes). */
typedef struct {uint32_t at;uint8_t len;unsigned char bytes[8];} lstr_code_pin;
static const lstr_code_pin lstr_clock_pins[]={
    {0xec5b6du,7,{0x48,0x8b,0x88,0x00,0x02,0x00,0x00}},{0xec5b74u,7,{0x48,0x89,0x8b,0x88,0x00,0x00,0x00}},
    {0xec6176u,7,{0x48,0x8b,0x88,0x00,0x02,0x00,0x00}},{0xec617du,4,{0x48,0x89,0x4e,0x20}},
    {0xec6284u,7,{0x48,0x8b,0x88,0x00,0x02,0x00,0x00}},{0xec628bu,4,{0x49,0x89,0x49,0x20}},
    {0xec6562u,8,{0xf2,0x0f,0x10,0x80,0x00,0x02,0x00,0x00}},{0xec656au,4,{0xf2,0x0f,0x58,0x05}},
    {0xec6572u,8,{0xf2,0x0f,0x11,0x86,0x90,0x00,0x00,0x00}},
    {0xec6926u,7,{0x48,0x8b,0x88,0x00,0x02,0x00,0x00}},{0xec692du,4,{0x48,0x89,0x4b,0x18}},
    {0xec69bdu,7,{0x48,0x8b,0x88,0x00,0x02,0x00,0x00}},{0xec69c4u,4,{0x48,0x89,0x4b,0x60}},
    {0xec6a82u,7,{0x48,0x8b,0x88,0x00,0x02,0x00,0x00}},{0xec6a89u,4,{0x48,0x89,0x4b,0x60}},
    {0xec6d53u,7,{0x48,0x8b,0x81,0x00,0x02,0x00,0x00}},{0xec6d5au,7,{0x48,0x89,0x82,0xb8,0x00,0x00,0x00}},
    {0xec6d61u,7,{0x48,0x8b,0x81,0x00,0x02,0x00,0x00}},{0xec6d68u,7,{0x48,0x89,0x82,0xc0,0x00,0x00,0x00}},
    {0xed8586u,7,{0x48,0x8b,0x90,0x00,0x02,0x00,0x00}},{0xed8596u,4,{0x48,0x89,0x51,0x18}},
    {0xed23e8u,7,{0x48,0x8b,0x88,0x00,0x02,0x00,0x00}},{0xed23efu,4,{0x48,0x89,0x4f,0x20}}};
#define LSTR_CLOCK_PINS ((unsigned)(sizeof(lstr_clock_pins)/sizeof(*lstr_clock_pins)))
#define LSTR_CHASE_ADD 0xec656au      /* addsd xmm0,[rip+d]: d reaches 45.0 */
static int lstr_clock_pinned(void) {
    for(unsigned i=0;i<LSTR_CLOCK_PINS;i++) if(memcmp(X4P(lstr_clock_pins[i].at),lstr_clock_pins[i].bytes,lstr_clock_pins[i].len)) return 0;
    int32_t rel=0;memcpy(&rel,X4P(LSTR_CHASE_ADD+4u),4);
    double add=0;memcpy(&add,X4P(LSTR_CHASE_ADD)+8+rel,8);   /* this build's own constant (an unnamed .rdata RVA has no 9.00 map) */
    return add==45.0;
}
static int lstr_pins(void) {
    if(!image || memcmp(X4P(LSTR_ENTRY),lstr_pin,LSTR_PIN) || !lstr_clock_pinned()) return 0;
    for(unsigned i=0;i<3;i++) {
        int32_t rel=0;const unsigned at=lstr_callers[i];
        if(X4P(at)[0]!=0xe8) return 0;
        memcpy(&rel,X4P(at+1u),4);
        if(X4REL(at+5u,rel)!=LSTR_ENTRY) return 0;
    }
    return 1;
}
static unsigned char *lstr_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(LSTR_ENTRY))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            intptr_t d=(intptr_t)p-(intptr_t)(X4P(LSTR_ENTRY));
            if(d>INT32_MIN/2 && d<INT32_MAX/2) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static void lstr_abs_jump(unsigned char *p,const void *target) {p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}
/* gate.load_steer(mode): 1 on, 2 observe, 0 off. Before the snapshot load, on the frame thread (the entry is one aligned
 * 16-byte block: one exchange). 1: as asked. */
static int lstr_arm(int mode) {
    if(mode==LSTR_OFF) {
        if(lstr_installed && view_cas_bytes(LSTR_ENTRY,lstr_patched,lstr_pin,5)) lstr_installed=0;
        if(lstr_installed) {lstr_why="restore";return 0;}
        lstr_why="off";lstr_mode=LSTR_OFF;return 1;
    }
    lstr_mode=mode==LSTR_OBSERVE?LSTR_OBSERVE:LSTR_ON;
    if(lstr_installed) return 1;
    /* a new install is a new session's load: its own counts and rows */
    lstr_calls=lstr_keyed=lstr_unmapped=lstr_drew=lstr_passed=lstr_failures=lstr_dropped=lstr_timed=lstr_untimed=0;lstr_set=0;lstr_nrows=0;
    if(!lstr_pins()) {lstr_why="pins";lstr_mode=LSTR_OFF;return 0;}
    if(!lstr_page && !(lstr_page=lstr_alloc_page())) {lstr_why="page";lstr_mode=LSTR_OFF;return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(lstr_page,0x1000,PAGE_READWRITE,&old)) {lstr_why="page";lstr_mode=LSTR_OFF;return 0;}
    memset(lstr_page,0xcc,0x1000);
    lstr_abs_jump(lstr_page+LSTR_STUB,(const void *)lstr_entry);
    memcpy(lstr_page+LSTR_TRAMPOLINE,lstr_pin,LSTR_HEAD);
    lstr_abs_jump(lstr_page+LSTR_TRAMPOLINE+LSTR_HEAD,X4P(LSTR_ENTRY)+LSTR_HEAD);
    if(!VirtualProtect(lstr_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {lstr_why="page";lstr_mode=LSTR_OFF;return 0;}
    FlushInstructionCache(GetCurrentProcess(),lstr_page,0x1000);
    const int32_t rel=(int32_t)((intptr_t)(lstr_page+LSTR_STUB)-(intptr_t)(X4P(LSTR_ENTRY)+5));
    lstr_patched[0]=0xe9;memcpy(lstr_patched+1,&rel,4);
    if(!view_cas_bytes(LSTR_ENTRY,lstr_pin,lstr_patched,5)) {lstr_why="entry";lstr_mode=LSTR_OFF;return 0;}
    lstr_installed=1;lstr_why="-";return 1;
}
/* At the gate's stop: X4's entry back (the counts stay for the stop's status). */
static void lstr_restore(void) {if(lstr_installed) {const int mode=lstr_mode;lstr_arm(LSTR_OFF);if(lstr_installed) lstr_mode=mode;}}
/* 1 while the entry is ours (or the hook is off). */
static int lstr_intact(void) {return !lstr_installed || !memcmp(X4P(LSTR_ENTRY),lstr_patched,5);}
/* Every gated tick: a failure or a lost entry stops the gate (the probe's status check). */
static int lstr_check(void) {return !InterlockedCompareExchange64(&lstr_failures,0,0) && lstr_intact();}
static int lstr_row_text(unsigned i,char *out,size_t capacity) {
    if(i>=lstr_nrows) return 0;
    const lstr_row *r=&lstr_rows[i];
    int n=snprintf(out,capacity,"key=%016llx type=%u ordinal=%u class=%x word=%016llx fields=%016llx side=%d pm=%016llx tls=%016llx gt=%016llx raw=",
        (unsigned long long)r->key,r->type,r->ordinal,r->vtable,(unsigned long long)r->word,(unsigned long long)r->fields,r->side,
        (unsigned long long)r->pm_time,(unsigned long long)r->tls_time,(unsigned long long)r->game_time);
    for(unsigned k=0;k<r->raw_n && n>0 && (size_t)n+3<capacity;k++) n+=snprintf(out+n,capacity-(size_t)n,"%02x",r->raw[k]);
    if(!r->raw_n && n>0 && (size_t)n+2<capacity) {out[n++]='-';out[n]=0;}
    return n>0 && (size_t)n<capacity?n:0;
}
static int lstr_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"mode=%s installed=%d intact=%d why=%s calls=%lld keyed=%lld unmapped=%lld drew=%lld rows=%u dropped=%lld "
        "set=%016llx timed=%lld untimed=%lld passed=%lld failures=%lld",
        lstr_mode==LSTR_ON?"on":lstr_mode==LSTR_OBSERVE?"observe":"off",lstr_installed,lstr_intact(),lstr_why,(long long)lstr_calls,
        (long long)lstr_keyed,(long long)lstr_unmapped,(long long)lstr_drew,lstr_nrows,(long long)lstr_dropped,
        (unsigned long long)lstr_set,(long long)lstr_timed,(long long)lstr_untimed,(long long)lstr_passed,(long long)lstr_failures);
    return n>0 && (size_t)n<capacity?n:0;
}
