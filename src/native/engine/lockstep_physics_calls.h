/* Two system calls less per physics job and pair, the simulation unchanged: native_gate_physics_calls = true.
 *
 * In the user's big battle (6 Dec, stack samples of the simulation thread, ms per step) X4's physics step spends:
 *   0.77  Sleep(0). Jolt's jobs all run on the simulation thread, one after the other (XPhys::XJobSystem::XBarrier::Wait 0xc5dc0,
 *         lockstep_physics_trace.h "Threads"), and X4 calls Sleep(0) after each: meant for workers that don't exist. On a busy PC
 *         it also hands the processor to any other ready program for a whole time slice.
 *   0.42  SetEvent in XPhys::IgnoreCollisionMap_Contains 0xb9020 (asked for pairs of bodies): X4's own reader lock {readers +0x90,
 *         CRITICAL_SECTION +0x98, event +0xc0}, whose last reader signals although no writer waits. The same lock and the same
 *         reasoning as lockstep_traffic_signal.h: a writer owns the section before it reads the count and waits, so a free
 *         section (LockCount -1) after the count went to 0 means nobody waits.
 *
 * Both calls (call [import]) get their displacement pointed at a slot near the image: the Sleep goes to `pause; ret` (a spin,
 * should another thread ever run a job), the signal to a stub that leaves it out while the section is free. The stubs use no
 * stack. Checked first (the code in front, that the import holds Sleep or SetEvent), written with every other thread suspended and
 * none inside, put back at the stop; other modules' pins read X4's bytes (fp_patch_view). A site someone else changes is left
 * alone and counted: nothing simulated depends on it, so nothing stops. A client's own choice. */
#define PHYC_SITES 2u
#define PHYC_PAGE 0x1000u              /* the stubs; behind it, on a page of its own, the slots and the counters */
static const struct {unsigned rva,before;unsigned char bytes[25];} phyc_sites[PHYC_SITES]={
    {0xc5eb1u,12,{0x90,0x40,0x84,0xf6,0x0f,0x85,0xb5,0x00,0x00,0x00,0x33,0xc9}},          /* nop; test sil,sil; jne out; xor ecx,ecx */
    {0xb9136u,25,{0xf0,0x0f,0xc1,0x8f,0x90,0x00,0x00,0x00,0x48,0x8b,0x74,0x24,0x20,0x83,0xf9,0x01,0x75,0x0d,0x48,0x8b,0x8f,0xc0,0x00,0x00,0x00}}};
typedef struct {void *slot[PHYC_SITES];void *set_event;volatile uint64_t yields,spared,signalled;} phyc_data;
static unsigned char *phyc_page;static phyc_data *phyc_live;
static unsigned char phyc_original[PHYC_SITES][6],phyc_patched[PHYC_SITES][6];
static volatile LONG phyc_any;
static int phyc_installed,phyc_restored,phyc_intact;
static unsigned phyc_busy;static uint64_t phyc_failures;
static const char *phyc_stage="idle";
static void *phyc_import_test[PHYC_SITES];   /* tests only: what X4's imports hold */
static int phyc_overlaps(const void *source,size_t bytes) {
    if(!*(volatile LONG*)&phyc_any || !image || !source || !bytes) return 0;
    const unsigned char *p=source;
    for(unsigned i=0;i<PHYC_SITES;i++) {const unsigned char *at=X4P(phyc_sites[i].rva);if(p<at+6 && p+bytes>at) return 1;}
    return 0;
}
static void phyc_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!*(volatile LONG*)&phyc_any || !image || !source || !bytes) return;
    const unsigned char *p=source;
    for(unsigned i=0;i<PHYC_SITES;i++) {
        const unsigned char *at=X4P(phyc_sites[i].rva);
        if(!(p<at+6 && p+bytes>at)) continue;
        const size_t lo=at<p?(size_t)(p-at):0,hi=at+6>p+bytes?(size_t)(p+bytes-at):6;
        unsigned char *c=(unsigned char*)copy+(at+lo-p);
        if(!memcmp(c,phyc_patched[i]+lo,hi-lo)) memcpy(c,phyc_original[i]+lo,hi-lo);
    }
}
static unsigned char *phyc_put32(unsigned char *p,const void *target) {
    const int32_t d=(int32_t)((const unsigned char*)target-(p+4));memcpy(p,&d,4);return p+4;
}
static void phyc_write_stubs(unsigned char *page) {
    memset(page,0xcc,0x80);
    unsigned char *p=page;                  /* inc [yields]; pause; ret */
    *p++=0x48;*p++=0xff;*p++=0x05;p=phyc_put32(p,(const void*)&phyc_live->yields);
    *p++=0xf3;*p++=0x90;*p++=0xc3;
    p=page+0x40;                            /* cmp dword [rdi+0xa0],-1; jne set; inc [spared]; mov eax,1; ret; set: inc [signalled]; jmp [SetEvent] */
    *p++=0x83;*p++=0xbf;*p++=0xa0;*p++=0;*p++=0;*p++=0;*p++=0xff;
    *p++=0x75;*p++=13;
    *p++=0x48;*p++=0xff;*p++=0x05;p=phyc_put32(p,(const void*)&phyc_live->spared);
    *p++=0xb8;*p++=1;*p++=0;*p++=0;*p++=0;*p++=0xc3;
    *p++=0x48;*p++=0xff;*p++=0x05;p=phyc_put32(p,(const void*)&phyc_live->signalled);
    *p++=0xff;*p++=0x25;p=phyc_put32(p,(const void*)&phyc_live->set_event);
}
static unsigned char *phyc_alloc(void) {
    const uintptr_t base=(uintptr_t)(X4P(phyc_sites[0].rva))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?base-distance:base+distance),2*PHYC_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int reachable=1;
            for(unsigned i=0;i<PHYC_SITES;i++) {
                const intptr_t d=(intptr_t)p-(intptr_t)(X4P(phyc_sites[i].rva));
                if(d<=INT32_MIN+0x10000 || d>=INT32_MAX-0x10000) reachable=0;
            }
            if(reachable) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int phyc_switch(unsigned i,const unsigned char *from,const unsigned char *to) {
    unsigned char *at=X4P(phyc_sites[i].rva);
    for(unsigned attempt=0;attempt<200;attempt++) {
        if(!pmath_freeze()) return 0;
        int clear=1;
        for(unsigned t=0;t<pmath_frozen_count;t++) {
            CONTEXT c;memset(&c,0,sizeof(c));c.ContextFlags=CONTEXT_CONTROL;
            if(!GetThreadContext(pmath_frozen[t],&c) || (c.Rip>(uintptr_t)at && c.Rip<(uintptr_t)at+6)) clear=0;
        }
        if(!clear) {pmath_thaw();++phyc_busy;Sleep(1);continue;}
        DWORD old,ignored;int ok=0;
        if(!memcmp(at,from,6) && VirtualProtect(at,6,PAGE_EXECUTE_READWRITE,&old)) {
            memcpy(at,to,6);
            ok=VirtualProtect(at,6,old,&ignored) && FlushInstructionCache(GetCurrentProcess(),at,6);
        }
        pmath_thaw();return ok;
    }
    return 0;
}
/* Every gate tick: a site that is no longer ours is counted once; its calls are whoever's they are. */
static void phyc_check(void) {
    if(!phyc_installed || !phyc_intact) return;
    for(unsigned i=0;i<PHYC_SITES;i++) if(memcmp(X4P(phyc_sites[i].rva),phyc_patched[i],6)) {phyc_intact=0;phyc_stage="site_changed";++phyc_failures;return;}
}
/* The stop: X4's calls back. The pages stay: a thread may stand in a stub, or behind it in SetEvent. */
static void phyc_restore(void) {
    if(!phyc_installed) return;
    int clean=1;
    for(unsigned i=PHYC_SITES;i-->0;) {
        if(!memcmp(X4P(phyc_sites[i].rva),phyc_original[i],6)) continue;
        if(memcmp(X4P(phyc_sites[i].rva),phyc_patched[i],6) || !phyc_switch(i,phyc_patched[i],phyc_original[i])) clean=0;
    }
    if(!clean) {phyc_stage="restore_foreign";phyc_intact=0;return;}
    InterlockedExchange(&phyc_any,0);phyc_installed=0;phyc_restored=1;phyc_stage="restored";
}
static int phyc_site_ok(unsigned i,void *want) {
    const unsigned char *at=X4P(phyc_sites[i].rva);int32_t d;void *held=NULL;
    if(memcmp(at-phyc_sites[i].before,phyc_sites[i].bytes,phyc_sites[i].before) || at[0]!=0xff || at[1]!=0x15) return 0;
    memcpy(&d,at+2,4);
    return read_local(at+6+d,&held,8) && held && held==want;
}
static int phyc_arm(void) {
    if(phyc_installed) return 1;
    if(!stats.active || !image || GetCurrentThreadId()!=ui_thread) {phyc_stage="state";return 0;}
    const HMODULE k=GetModuleHandleW(L"kernel32.dll");
    void *want[PHYC_SITES]={(void*)(uintptr_t)GetProcAddress(k,"Sleep"),(void*)(uintptr_t)GetProcAddress(k,"SetEvent")};
    for(unsigned i=0;i<PHYC_SITES;i++) {
        if(phyc_import_test[i]) want[i]=phyc_import_test[i];
        if(!want[i] || !phyc_site_ok(i,want[i])) {pin_failed_rva=phyc_sites[i].rva;phyc_stage="pins";return 0;}
    }
    if(!phyc_page && !(phyc_page=phyc_alloc())) {phyc_stage="page";return 0;}
    DWORD old;
    phyc_live=(phyc_data*)(phyc_page+PHYC_PAGE);
    if(!VirtualProtect(phyc_page,PHYC_PAGE,PAGE_READWRITE,&old)) {phyc_stage="page";return 0;}
    memset(phyc_live,0,sizeof(*phyc_live));phyc_live->set_event=want[1];
    phyc_write_stubs(phyc_page);
    if(!VirtualProtect(phyc_page,PHYC_PAGE,PAGE_EXECUTE_READ,&old)) {phyc_stage="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),phyc_page,PHYC_PAGE);
    for(unsigned i=0;i<PHYC_SITES;i++) {
        unsigned char *at=X4P(phyc_sites[i].rva);phyc_live->slot[i]=phyc_page+0x40u*i;
        const int32_t d=(int32_t)((unsigned char*)&phyc_live->slot[i]-(at+6));
        memcpy(phyc_original[i],at,6);phyc_patched[i][0]=0xff;phyc_patched[i][1]=0x15;memcpy(phyc_patched[i]+2,&d,4);
    }
    phyc_failures=0;phyc_restored=0;InterlockedExchange(&phyc_any,1);
    for(unsigned i=0;i<PHYC_SITES;i++)
        if(!phyc_switch(i,phyc_original[i],phyc_patched[i])) {
            int left=0;
            for(unsigned k2=i;k2-->0;) if(!phyc_switch(k2,phyc_patched[k2],phyc_original[k2])) left=1;
            if(!left) InterlockedExchange(&phyc_any,0);
            phyc_stage="busy";return 0;
        }
    phyc_installed=phyc_intact=1;phyc_stage="armed";return 1;
}
static int phyc_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d intact=%d stage=%s yields=%llu spared=%llu signalled=%llu failures=%llu busy=%u restored=%d",phyc_installed,
        phyc_intact,phyc_stage,phyc_live?(unsigned long long)phyc_live->yields:0ull,phyc_live?(unsigned long long)phyc_live->spared:0ull,
        phyc_live?(unsigned long long)phyc_live->signalled:0ull,(unsigned long long)phyc_failures,phyc_busy,phyc_restored);
    return n>0 && (size_t)n<capacity?n:0;
}
