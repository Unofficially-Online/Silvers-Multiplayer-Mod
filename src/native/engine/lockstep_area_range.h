/* The range of the area damage sensors X4 makes from a destructible's part list, exactly rounded: armed with
 * native_gate_exact_reciprocal (gate.exact_reciprocal(), after its windows), its status in that row (area_*).
 *
 * Engine exhausts (and other destructibles with a damage area part) get an AreaDamageSensor whose range (sensor +0x188)
 * is the length of the part's size vector. X4 computes that length once, when it builds the component templates at
 * start-up (the part size parser 0x7af440: x*x + (y*y + z*z), then RSQRTSS and RCPSS at 0x7af533), long before the gate
 * DLL loads and rewrites that pair; the template keeps the CPU's approximation for the whole process. An AMD and an Intel
 * PC hold different bits (L engines 0x42757000 / 0x42758000, XL engines 0x42fe6000 / 0x42fe5000; the exact square roots
 * are 0x42757b9f / 0x42fe6023), so the damage of every hit of an exhaust differs and a hull splits.
 *
 * The path of the value (9.00 RVAs; the same bytes in the Steam hotfix, at the mapped addresses):
 *   Template::Template's part parser 0x884b30 fills a local size block with 0x7af440 (max +0, center +0x10, radius +0x20)
 *   and hands it to 0xf52670, which copies its 48 bytes to the part's shape object X at X+0x40; the destructible's
 *   defaults (0x5267d0) push one 0x70-byte entry per damage area part through 0x5298f0, whose first 48 bytes are a copy
 *   of X+0x40 (0x886790 returns [part+0x10]+0x40); the sensor maker 0x5230d0 (from Destructible::vfunc701, when the
 *   destructible is placed) walks those entries (r12 = entry+0x60) and passes [entry+0x20] as the range
 *   (movss xmm6,[r12-0x40] at 0x5231f3; movaps xmm3,xmm6; call 0x87b860, which stores it at sensor +0x188).
 *
 * The patch: those seven bytes become jmp rel32 (and two int3) to a stub that loads the stored radius as X4 would, then
 * computes the length from the entry's own size vector in X4's order (mulps, y*y + z*z, x*x + that) and takes SQRTSS:
 * correctly rounded on every x86-64 CPU. The guard: only when the stored value lies within 2^-10 of that length
 * (relative; the approximation's bound is 3 x 2^-12) is it replaced; any other entry keeps X4's value and is counted
 * (area_refused, which the watcher reports). Registers the stub writes: xmm0-2, rax and the flags (all dead there: a call
 * before, a call after, lock cmpxchg next), xmm6 as X4 does. Every sensor of a session is made through this site after
 * the arm: the arm comes before the load (fresh start, continue, hot join) and stays over an in-place resync; a loaded
 * sensor's range is made again at placement (live values are the template's, not the saved '127.188').
 *
 * Pins (the code bytes, no address in them; equal in both accepted builds; read through the original-byte view): the
 * site with its neighbours, r12 = entry+0x60, the entry vector at defaults+0x6c8/+0x6d0, the 0x70 stride, the range's
 * way to 0x87b860, the push's 48-byte copy, 0x886790's +0x40 and the parser's formula with radius at +0x20. Any other
 * bytes refuse (area_stage=pins; X4's values stay). Written with every other thread suspended and none inside, restored
 * at the stop; checked every gate tick (a change is counted in area_failures, nothing stops). */
#define ARNG_FN 0x5230d0u
#define ARNG_SITE 0x5231f3u
#define ARNG_SIZE 7u
#define ARNG_TOLERANCE 0x3a800000u     /* 2^-10 */
static const unsigned char arng_head[ARNG_SIZE]={0xf3,0x41,0x0f,0x10,0x74,0x24,0xc0};
static const unsigned char arng_pin_vector[14]={0x4c,0x8b,0xb8,0xc8,0x06,0x00,0x00,0x48,0x8b,0x80,0xd0,0x06,0x00,0x00};
static const unsigned char arng_pin_r12[9]={0x4d,0x8d,0x67,0x60,0xbb,0x02,0x00,0x00,0x00};
static const unsigned char arng_pin_site[0x40]={0x48,0x8b,0x16,0x48,0x8b,0xce,0xff,0x92,0x28,0x1d,0x00,0x00,0x8b,0xd8,
    0xf3,0x41,0x0f,0x10,0x74,0x24,0xc0,0x48,0x89,0xb5,0xa0,0x00,0x00,0x00,0xb8,0x01,0x00,0x00,0x00,0xba,0x02,0x00,0x00,0x00,
    0xf0,0x0f,0xb1,0x56,0x44,0xb9,0x01,0x00,0x00,0x00,0xf0,0x0f,0xc1,0x4e,0x40,0x83,0x8d,0x90,0x00,0x00,0x00,0x01,0x48,0x8b,0x4e,0x60};
static const unsigned char arng_pin_call[14]={0x0f,0x28,0xde,0x4c,0x8d,0x85,0xa0,0x00,0x00,0x00,0x49,0x8b,0xce,0xe8};
static const unsigned char arng_pin_stride[8]={0x49,0x83,0xc7,0x70,0x49,0x83,0xc4,0x70};
static const unsigned char arng_pin_push[32]={0x41,0x0f,0x10,0x00,0x48,0x8d,0x4a,0x30,0x0f,0x11,0x02,0x41,0x0f,0x10,0x48,0x10,
    0x0f,0x11,0x4a,0x10,0x41,0x0f,0x10,0x40,0x20,0x0f,0x57,0xc9,0x0f,0x11,0x42,0x20};
static const unsigned char arng_pin_block[14]={0x48,0x8b,0x41,0x10,0x48,0x85,0xc0,0x74,0x05,0x48,0x83,0xc0,0x40,0xc3};
static const unsigned char arng_pin_formula[46]={0x0f,0x10,0x16,0x48,0x8b,0x5c,0x24,0x30,0x0f,0x59,0xd2,0x0f,0x28,0xca,0x0f,0x28,
    0xc2,0x0f,0xc6,0xca,0x02,0x0f,0xc6,0xc2,0x01,0xf3,0x0f,0x58,0xc1,0xf3,0x0f,0x58,0xd0,0xf3,0x0f,0x52,0xd2,0xf3,0x0f,0x53,0xd2,
    0xf3,0x0f,0x11,0x56,0x20};
static const struct {uint32_t rva;unsigned size;const unsigned char *bytes;} arng_pins[]={
    {0x52316cu,sizeof(arng_pin_vector),arng_pin_vector},{0x5231aau,sizeof(arng_pin_r12),arng_pin_r12},
    {0x5231e5u,sizeof(arng_pin_site),arng_pin_site},{0x52324cu,sizeof(arng_pin_call),arng_pin_call},
    {0x52353cu,sizeof(arng_pin_stride),arng_pin_stride},{0x529909u,sizeof(arng_pin_push),arng_pin_push},
    {0x886790u,sizeof(arng_pin_block),arng_pin_block},{0x7af512u,sizeof(arng_pin_formula),arng_pin_formula}};
#define ARNG_PINS ((unsigned)(sizeof(arng_pins)/sizeof(*arng_pins)))
#define ARNG_CALL_END 0x52325eu        /* the end of call 0x87b860 (its rel32 before) */
#define ARNG_SENSOR 0x87b860u
#define ARNG_PUSH_CALL 0x529135u       /* call 0x5298f0 (the push) */
#define ARNG_PUSH 0x5298f0u
#define ARNG_PAGE 0x1000u
typedef struct {
    uint32_t absmask[4];               /* andps operand: 16-byte aligned (the data page's start) */
    uint32_t tolerance,pad[3];
    volatile uint64_t calls,applied,changed,refused;
    void *back;
} arng_data;
static unsigned char *arng_page;static arng_data *arng_live;
static unsigned char arng_patched[ARNG_SIZE];
static volatile LONG arng_any;
static int arng_installed,arng_restored,arng_intact;
static unsigned arng_busy,arng_code_size;static uint64_t arng_failures;static const char *arng_stage="idle";
static int arng_overlaps(const void *source,size_t bytes) {
    if(!*(volatile LONG*)&arng_any || !image || !source || !bytes) return 0;
    const unsigned char *p=source,*at=X4P(ARNG_SITE);
    return p<at+ARNG_SIZE && p+bytes>at;
}
static void arng_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!arng_overlaps(source,bytes)) return;
    const unsigned char *p=source,*at=X4P(ARNG_SITE);
    const size_t lo=at<p?(size_t)(p-at):0,hi=at+ARNG_SIZE>p+bytes?(size_t)(p+bytes-at):ARNG_SIZE;
    unsigned char *c=(unsigned char*)copy+(at+lo-p);
    if(!memcmp(c,arng_patched+lo,hi-lo)) memcpy(c,arng_head+lo,hi-lo);
}
/* rel32 of a RIP-relative operand at p, `tail` bytes of the instruction after it. */
static unsigned char *arng_rel(unsigned char *p,const void *target,unsigned tail) {
    const int32_t d=(int32_t)((intptr_t)target-(intptr_t)(p+4+tail));memcpy(p,&d,4);return p+4;
}
static unsigned char *arng_put(unsigned char *p,const char *bytes,unsigned n) {memcpy(p,bytes,n);return p+n;}
static unsigned char *arng_inc(unsigned char *p,volatile uint64_t *counter) {p=arng_put(p,"\xf0\x48\xff\x05",4);return arng_rel(p,(const void*)counter,0);}
static void arng_land(unsigned char *jump,const unsigned char *here) {*jump=(unsigned char)(here-(jump+1));}
/* The stub at code (r12 = entry+0x60), its data at d; returns its size. */
static unsigned arng_write(unsigned char *code,arng_data *d) {
    unsigned char *p=code,*refuse,*same;
    p=arng_put(p,(const char*)arng_head,ARNG_SIZE);                       /* movss xmm6,[r12-0x40]: X4's value */
    p=arng_put(p,"\x41\x0f\x10\x44\x24\xa0",6);                           /* movups xmm0,[r12-0x60]: the size max */
    p=arng_put(p,"\x0f\x59\xc0",3);                                       /* mulps xmm0,xmm0 */
    p=arng_put(p,"\x0f\x28\xc8\x0f\xc6\xc8\x02",7);                       /* xmm1 = z*z */
    p=arng_put(p,"\x0f\x28\xd0\x0f\xc6\xd0\x01",7);                       /* xmm2 = y*y */
    p=arng_put(p,"\xf3\x0f\x58\xd1",4);                                   /* addss xmm2,xmm1: y*y + z*z */
    p=arng_put(p,"\xf3\x0f\x58\xc2",4);                                   /* addss xmm0,xmm2: x*x + (y*y + z*z) */
    p=arng_put(p,"\xf3\x0f\x51\xc0",4);                                   /* sqrtss xmm0,xmm0 */
    p=arng_inc(p,&d->calls);
    p=arng_put(p,"\x0f\x28\xce\xf3\x0f\x5c\xc8",7);                   /* xmm1 = stored - exact */
    p=arng_put(p,"\x0f\x54\x0d",3);p=arng_rel(p,d->absmask,0);         /* andps xmm1,[absmask] */
    p=arng_put(p,"\x0f\x28\xd0",3);                                   /* xmm2 = exact */
    p=arng_put(p,"\xf3\x0f\x59\x15",4);p=arng_rel(p,&d->tolerance,0);  /* mulss xmm2,[2^-10] */
    p=arng_put(p,"\x0f\x2f\xd1\x72",4);refuse=p++;                   /* comiss xmm2,xmm1; jb (or unordered): refuse */
    p=arng_put(p,"\x0f\x2e\xf0\x74",4);same=p++;                     /* ucomiss xmm6,xmm0; je */
    p=arng_put(p,"\xf3\x0f\x10\xf0",4);                               /* movss xmm6,xmm0 */
    p=arng_inc(p,&d->changed);
    arng_land(same,p);
    p=arng_inc(p,&d->applied);
    p=arng_put(p,"\xff\x25",2);p=arng_rel(p,&d->back,0);
    arng_land(refuse,p);
    p=arng_inc(p,&d->refused);
    p=arng_put(p,"\xff\x25",2);p=arng_rel(p,&d->back,0);
    return (unsigned)(p-code);
}
static unsigned char *arng_alloc(void) {
    const uintptr_t base=(uintptr_t)(X4P(ARNG_FN))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?base-distance:base+distance),2*ARNG_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(ARNG_FN));
            if(d>INT32_MIN+0x20000 && d<INT32_MAX-0x20000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* 1 when every pin holds X4's bytes (through the original-byte view) at the running build's addresses, the call goes to
 * the sensor maker and the push is the copy pinned. */
static int arng_pins_ok(void) {
    for(unsigned i=0;i<ARNG_PINS;i++) {
        unsigned char now[0x40];
        if(!read_local(X4P(arng_pins[i].rva),now,arng_pins[i].size) || memcmp(now,arng_pins[i].bytes,arng_pins[i].size)) {pin_failed_rva=arng_pins[i].rva;return 0;}
        if(X4P(arng_pins[i].rva)+arng_pins[i].size-1u!=X4P(arng_pins[i].rva+arng_pins[i].size-1u)) {pin_failed_rva=arng_pins[i].rva;return 0;}
    }
    int32_t d;unsigned char call[5];
    if(X4P(ARNG_SITE)!=X4P(0x5231e5u)+0xe) {pin_failed_rva=ARNG_SITE;return 0;}
    if(!read_local(X4P(ARNG_CALL_END-4u),&d,4) || X4REL(ARNG_CALL_END,d)!=ARNG_SENSOR) {pin_failed_rva=ARNG_CALL_END;return 0;}
    if(!read_local(X4P(ARNG_PUSH_CALL),call,5) || call[0]!=0xe8) {pin_failed_rva=ARNG_PUSH_CALL;return 0;}
    memcpy(&d,call+1,4);
    if(X4REL(ARNG_PUSH_CALL+5u,d)!=ARNG_PUSH || X4P(ARNG_PUSH)+0x19!=X4P(0x529909u)) {pin_failed_rva=ARNG_PUSH_CALL;return 0;}
    /* no other module's patch over the site: the raw bytes are what the view shows */
    return !memcmp(X4P(ARNG_SITE),arng_head,ARNG_SIZE) || (pin_failed_rva=ARNG_SITE,0);
}
static int arng_switch(const unsigned char *from,const unsigned char *to) {
    for(unsigned attempt=0;attempt<200;attempt++) {
        if(!pmath_freeze()) return 0;
        unsigned char *at=X4P(ARNG_SITE);int clear=1;
        for(unsigned t=0;t<pmath_frozen_count && clear;t++) {
            CONTEXT c;memset(&c,0,sizeof(c));c.ContextFlags=CONTEXT_CONTROL;
            clear=GetThreadContext(pmath_frozen[t],&c) && !(c.Rip>(uintptr_t)at && c.Rip<(uintptr_t)at+ARNG_SIZE);
        }
        if(!clear) {pmath_thaw();++arng_busy;Sleep(1);continue;}
        DWORD old,ignored;int ok=0;
        if(!memcmp(at,from,ARNG_SIZE) && VirtualProtect(at,ARNG_SIZE,PAGE_EXECUTE_READWRITE,&old)) {
            memcpy(at,to,ARNG_SIZE);
            ok=VirtualProtect(at,ARNG_SIZE,old,&ignored) && FlushInstructionCache(GetCurrentProcess(),at,ARNG_SIZE);
        }
        pmath_thaw();return ok;
    }
    return 0;
}
/* After xrcp_arm (UI thread, before the first admitted frame); a rerun is accepted. A refusal is counted in
 * area_failures (the watcher's DEGRADED row) and leaves X4's values: nothing else stops. */
static int arng_arm(void) {
    if(arng_installed) return 1;
    if(!stats.active || !image || GetCurrentThreadId()!=ui_thread) {arng_stage="state";return 0;}
    if(!arng_pins_ok()) {arng_stage="pins";++arng_failures;return 0;}
    DWORD old;
    if(!arng_page && !(arng_page=arng_alloc())) {arng_stage="page";++arng_failures;return 0;}
    _Static_assert(sizeof(arng_data)<=ARNG_PAGE,"the data fits its page");
    arng_live=(arng_data*)(arng_page+ARNG_PAGE);
    for(unsigned i=0;i<4;i++) arng_live->absmask[i]=0x7fffffffu;
    arng_live->tolerance=ARNG_TOLERANCE;arng_live->calls=arng_live->applied=arng_live->changed=arng_live->refused=0;
    arng_live->back=X4P(ARNG_SITE+ARNG_SIZE);
    if(!VirtualProtect(arng_page,ARNG_PAGE,PAGE_READWRITE,&old)) {arng_stage="page";++arng_failures;return 0;}
    memset(arng_page,0xcc,0x200);arng_code_size=arng_write(arng_page,arng_live);
    if(arng_code_size>0x200 || !VirtualProtect(arng_page,ARNG_PAGE,PAGE_EXECUTE_READ,&old)) {arng_stage="page";++arng_failures;return 0;}
    FlushInstructionCache(GetCurrentProcess(),arng_page,0x200);
    memset(arng_patched,0xcc,ARNG_SIZE);arng_patched[0]=0xe9;
    {const int32_t d=(int32_t)((intptr_t)arng_page-(intptr_t)(X4P(ARNG_SITE)+5));memcpy(arng_patched+1,&d,4);}
    arng_restored=0;InterlockedExchange(&arng_any,1);
    if(!arng_switch(arng_head,arng_patched)) {
        if(!memcmp(X4P(ARNG_SITE),arng_head,ARNG_SIZE)) InterlockedExchange(&arng_any,0);
        arng_stage="busy";++arng_failures;return 0;
    }
    arng_installed=arng_intact=1;arng_stage="armed";return 1;
}
static void arng_check(void) {
    if(!arng_installed || !arng_intact) return;
    if(memcmp(X4P(ARNG_SITE),arng_patched,ARNG_SIZE)) {arng_intact=0;arng_stage="site_changed";++arng_failures;}
}
/* The stop: X4's code back; the page stays (a thread may be in the stub). */
static void arng_restore(void) {
    if(!arng_installed) return;
    if(memcmp(X4P(ARNG_SITE),arng_head,ARNG_SIZE) && !arng_switch(arng_patched,arng_head)) {arng_stage="restore_foreign";arng_intact=0;return;}
    InterlockedExchange(&arng_any,0);arng_installed=0;arng_restored=1;arng_stage="restored";
}
/* Appended to the EXACT_RECIPROCAL status row. */
static int arng_status(char *out,size_t capacity) {
    const arng_data *d=arng_live;
    const int n=snprintf(out,capacity," area_installed=%d area_stage=%s area_calls=%llu area_applied=%llu area_changed=%llu area_refused=%llu area_failures=%llu area_busy=%u area_restored=%d",
        arng_installed,arng_stage,d?(unsigned long long)d->calls:0ull,d?(unsigned long long)d->applied:0ull,
        d?(unsigned long long)d->changed:0ull,d?(unsigned long long)d->refused:0ull,(unsigned long long)arng_failures,arng_busy,arng_restored);
    return n>0 && (size_t)n<capacity?n:0;
}
