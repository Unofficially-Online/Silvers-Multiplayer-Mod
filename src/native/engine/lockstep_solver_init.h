/* Determinism fix, a default (native_gate_solver_init = true): every motion solver starts from zero bytes.
 *
 * A navigation Agent hands the velocities its flight model wants to its motion solver (Agent +0xf80). 0xe95fb0 makes the
 * solver at the Agent's first steering step: 0x14b7140 allocates 0x18f60 bytes (0xe96023) and the constructor 0xd47ac0 builds
 * it (0xe9603c). A PlayerController keeps its own solver in place at controller +0x3b0..+0x1930f, built by the same
 * constructor at 0xd837a5, 0xd83d22 and 0xd84026. The constructor and its seven subobject constructors (JPM motion
 * profiles: PathControl +0x3e0, LinControlA +0x42e8, motion3 +0x6a00, +0xb800, +0x12cd0, +0x105e0, +0x17ad0) write 78,114
 * of the 102,240 bytes (lockstep_join_world.h's SOLVER note, read under an emulator); the rest keeps what the heap or the
 * controller's memory held before, which differs per process. A new solver's first steps read some of it: cap0 (the
 * showcase take, two clients, a third X4 beside them), the fighter 0x74cef launched from the players' carrier at 1,405,
 * and at 1,408 its GenericSteeringBehaviour's arrival helper 0xeca240, with every input equal on both clients, returned
 * another wanted velocity: the per-axis vector it takes from the solver ([[agent+0xf80]+0xa0c8] = the JPM::Omega at
 * solver +0x6a08, vtable slot +0x3a8) came out 0 on one client, 50 or -1.3e-28 on the other. The step's output took one
 * of three exact values on any client (in sync only when both drew the same), the fighter parted by a millimetre at
 * 1,408, touched the carrier's dock area differently at 1,409, docked two ticks apart at 1,453 and the runtime IDs split
 * at 1,612/1,621. Stack fills before the step and zero-filled Steering models left it as it was.
 *
 * Fix: the four constructor calls go through a stub that fills the solver's 0x18f60 bytes with zeros first, then calls the
 * constructor with the same arguments; every client's new solver then holds the same bytes, the unset ones zero. The
 * constructor and the four call sites are pinned (the sites with their argument setup: the Agent's allocation size and
 * the controller's +0x3b0), checked at every gate tick and restored at stop; any change stops the gate with reason 254.
 * Armed before the first frame on the UI thread, the session's clients and a joiner alike (a joiner's SOLVER record
 * overwrites a solver it builds anyway). Counted: Agent solvers and controller solvers filled. */
#define SINIT_CTOR 0xd47ac0u
#define SINIT_CTOR_SIZE 1676u
#define SINIT_CTOR_SHA "b6ca142e4a9713bdd14f9f9676bdc1621b6185186d0aec7572d0cf7e014ca396"
#define SINIT_BYTES 0x18f60u
#define SINIT_SITES 4u
#define SINIT_STOP_REASON 254u
typedef void *(*sinit_ctor_fn)(void *,void *,void *,void *);
/* Each call site (the call's own address) inside its pinned window (start, size, sha256 with the original call). */
static const struct {uint32_t site,window,size;const char *sha;} sinit_sites[SINIT_SITES]={
    {0xe9603cu,0xe9601eu,0x23u,"242f42619f0a8b445d96ae02f44fbf388450d63626b0647c99642a2b11a019e7"},  /* Agent: mov ecx,0x18f60 .. call */
    {0xd837a5u,0xd8379eu,0x0cu,"1300800d368ca58430fc41fefb66c45cdaa5a1a1c8268e4c4b9cc84174d3f3a0"},  /* controller: lea rcx,[rsi+0x3b0]; call */
    {0xd83d22u,0xd83d1bu,0x0cu,"e3716a1279f0dd972b4fd6e8ec5ab81fbfce68849dde7ad6b91e33ce987392fe"},  /* controller: lea rcx,[rdi+0x3b0]; call */
    {0xd84026u,0xd8401fu,0x0cu,"ea77373b6cdee5b81bd7a246523e254816bf200f2a1183bc69da3cf7d221df11"}}; /* controller: lea rcx,[rsi+0x3b0]; call */
static unsigned char *sinit_page;
static int sinit_installed[SINIT_SITES],sinit_armed,sinit_restored;
static const char *sinit_stage="idle";
static volatile LONG64 sinit_agents,sinit_controllers,sinit_failures;
static sinit_ctor_fn sinit_original;   /* tests replace it (NULL: the image's constructor) */
static void *sinit_fill(unsigned which,void *self,void *a,void *b,void *c) {
    if(self) {memset(self,0,SINIT_BYTES);InterlockedIncrement64(which?&sinit_controllers:&sinit_agents);}
    return (sinit_original?sinit_original:(sinit_ctor_fn)(void *)(image+SINIT_CTOR))(self,a,b,c);
}
static void *sinit_agent(void *self,void *a,void *b,void *c) {return sinit_fill(0,self,a,b,c);}
static void *sinit_controller(void *self,void *a,void *b,void *c) {return sinit_fill(1,self,a,b,c);}
static int32_t sinit_rel(unsigned i,const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(image+sinit_sites[i].site+5));}
static unsigned char *sinit_stub(unsigned i) {return sinit_page?sinit_page+0x20*(i?1u:0u):NULL;}
/* 0 the original call, 1 ours, -1 anything else. The bytes as they are (read_local shows other modules the original ones). */
static unsigned char *sinit_test_image;   /* tests only: the image the call sites are read from */
static int sinit_call_state(unsigned i) {
    unsigned char now[5];int32_t d;
    memcpy(now,(sinit_test_image?sinit_test_image:image)+sinit_sites[i].site,5);
    if(now[0]!=0xe8) return -1;
    memcpy(&d,now+1,4);
    if(d==sinit_rel(i,image+SINIT_CTOR)) return 0;
    return sinit_page && d==sinit_rel(i,sinit_stub(i))?1:-1;
}
static int sinit_pins_ok(void) {
    static unsigned char copy[0x40];
    if(!hash_ok(image+SINIT_CTOR,SINIT_CTOR_SIZE,SINIT_CTOR_SHA)) return 0;
    for(unsigned i=0;i<SINIT_SITES;i++) {
        const uint32_t at=sinit_sites[i].window,size=sinit_sites[i].size;
        if(size>sizeof(copy) || !read_local(image+at,copy,size) || sinit_call_state(i)<0) return 0;
        const int32_t d=sinit_rel(i,image+SINIT_CTOR);memcpy(copy+(sinit_sites[i].site-at)+1,&d,4);
        if(!hash_ok(copy,size,sinit_sites[i].sha)) return 0;
    }
    return 1;
}
static unsigned char *sinit_alloc_near(void) {
    const uintptr_t at=(uintptr_t)(image+0xe00000u)&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void *)(sign<0?at-distance:at+distance),4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int reach=1;
            for(unsigned i=0;i<SINIT_SITES;i++) {
                const intptr_t lo=(intptr_t)p-(intptr_t)(image+sinit_sites[i].site+5),hi=(intptr_t)(p+64)-(intptr_t)(image+sinit_sites[i].site+5);
                if(lo<INT32_MIN || hi>INT32_MAX) reach=0;
            }
            if(reach) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int sinit_page_owned(void) {
    void *t[2]={NULL,NULL};
    if(!sinit_page || !read_local(sinit_page+6,&t[0],8) || !read_local(sinit_page+0x26,&t[1],8)) return 0;
    return sinit_page[0]==0xff && sinit_page[1]==0x25 && t[0]==(void *)sinit_agent && t[1]==(void *)sinit_controller;
}
static int sinit_swap(unsigned i,const void *from,const void *to) {
    unsigned char e[4],v[4];const int32_t a=sinit_rel(i,from),b=sinit_rel(i,to);memcpy(e,&a,4);memcpy(v,&b,4);
    return view_cas_bytes(sinit_sites[i].site+1,e,v,4);
}
static void sinit_restore(void) {
    for(unsigned i=0;i<SINIT_SITES;i++)
        if(sinit_installed[i] && sinit_call_state(i)==1 && sinit_swap(i,sinit_stub(i),image+SINIT_CTOR)) sinit_installed[i]=0;
    if(sinit_armed) {sinit_armed=0;sinit_restored=1;}
}
static int sinit_arm(void) {
    if(sinit_armed) return stats.active;   /* identical rerun after a loading-UI reload */
    if(!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId()!=ui_thread) return 0;
    for(unsigned i=0;i<SINIT_SITES;i++) if(sinit_call_state(i)!=0) {sinit_stage="site";return 0;}
    if(!sinit_pins_ok()) {sinit_stage="pins";return 0;}
    if(!sinit_page) sinit_page=sinit_alloc_near();
    if(!sinit_page) {sinit_stage="memory";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(sinit_page,4096,PAGE_READWRITE,&old)) {sinit_stage="page";return 0;}
    {static const unsigned char jump[6]={0xff,0x25,0,0,0,0};void *a=(void *)sinit_agent,*c=(void *)sinit_controller;
     memset(sinit_page,0xcc,0x40);memcpy(sinit_page,jump,6);memcpy(sinit_page+6,&a,8);memcpy(sinit_page+0x20,jump,6);memcpy(sinit_page+0x26,&c,8);}
    if(!VirtualProtect(sinit_page,4096,PAGE_EXECUTE_READ,&ignored)) {sinit_stage="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),sinit_page,0x40);
    sinit_agents=sinit_controllers=sinit_failures=0;
    for(unsigned i=0;i<SINIT_SITES;i++) {
        if(!sinit_swap(i,image+SINIT_CTOR,sinit_stub(i))) {sinit_restore();sinit_stage="cas";return 0;}
        sinit_installed[i]=1;
    }
    sinit_armed=1;sinit_restored=0;sinit_stage="armed";return 1;
}
static int sinit_owned(void) {
    if(!sinit_armed) return 1;
    for(unsigned i=0;i<SINIT_SITES;i++) if(sinit_call_state(i)!=1) return 0;
    return sinit_page_owned();
}
/* Main-thread tick check; any failure stops the gate with reason 254. */
static int sinit_check(void) {
    const char *why=!sinit_owned()?"site_changed":!sinit_pins_ok()?"block_changed":NULL;
    if(why) {sinit_stage=why;InterlockedIncrement64(&sinit_failures);return 0;}
    return 1;
}
/* The original-byte view for other modules' pins and read_local (lockstep_gate.c fp_patch_view). */
static int sinit_overlaps(const void *source,size_t bytes) {
    const unsigned char *s=source;
    for(unsigned i=0;i<SINIT_SITES;i++) if(sinit_installed[i] && s<image+sinit_sites[i].site+5 && s+bytes>image+sinit_sites[i].site+1) return 1;
    return 0;
}
static void sinit_unpatch_copy(const void *source,void *copy,size_t bytes) {
    const unsigned char *s=source;
    for(unsigned i=0;i<SINIT_SITES;i++) {
        if(!sinit_installed[i]) continue;
        unsigned char orig[4];const int32_t d=sinit_rel(i,image+SINIT_CTOR);memcpy(orig,&d,4);
        for(unsigned k=0;k<4;k++) {const unsigned char *at=image+sinit_sites[i].site+1+k;if(at>=s && at<s+bytes) ((unsigned char *)copy)[at-s]=orig[k];}
    }
}
static int sinit_status(char *out,size_t cap) {
    const int n=snprintf(out,cap,"armed=%d sites=%d%d%d%d agents=%lld controllers=%lld restored=%d stage=%s failures=%lld",sinit_armed,
        sinit_installed[0],sinit_installed[1],sinit_installed[2],sinit_installed[3],(long long)sinit_agents,(long long)sinit_controllers,
        sinit_restored,sinit_stage,(long long)sinit_failures);
    return n>0 && (size_t)n<cap?n:0;
}
