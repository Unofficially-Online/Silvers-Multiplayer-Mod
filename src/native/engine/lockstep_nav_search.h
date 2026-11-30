/* NAV_SEARCH (native_gate_nav_search = 'steps' | 'observe'; every client of a session alike): X4's nav graph search stops
 * after a count of its own steps, not after an amount of wall-clock time.
 *
 * X4 9.00's nav graph search 0x108cc00 runs its A* loop 0x108f2a0 (the only caller of the loop, one call at 0x108d24a). The
 * loop reads QueryPerformanceCounter once at its start (the call at 0x108f44b, through the import slot 0x1bc1480, into
 * [rsp+0x30] and rbx) and then before every node it takes from the open set (the call at 0x108f4ab, the loop's head
 * 0x108f4a0, the back edge 0x108f89d): when its limit argument ([rbp+0x1c8], a double, loaded at 0x108f47c) is above
 * -0.9999 (0x2cbf088) and (now - start) * [0x31c05a8] (X4's seconds per counter tick) is above the limit, it gives up
 * (0x108f4e2 ja 0x108f9c8): the result is -1.0 (0x2cbf01c), no path, as when the open set runs empty. Every caller passes a
 * limit: the steering model's dock path job 0xecc6f0 (three calls, 0.1 s, radii r, r/2, r/3), the route calculator's
 * 0xebdd10 (from 0xec0cb0; 0.1 s), 0x536530 (two calls, 0.1 s), 0x579520 (two calls, 0.1 s), 0x8b2a90 (0.1 s) and 0xa32ff0
 * (0.01 s). So whether a search finds a path depends on how fast its PC ran it: in the busy wharf take (27 Nov, q1b) 56
 * dock path jobs ran into the limit at all three radii, 300 ms each on the calculator thread inside the phase's drain (one
 * spike a job), and a search that ends near its limit finds a path on one PC and none on another.
 *
 * 'steps': the two counter reads go to functions of ours (the two calls' rel32 displacement, call [rip+disp32], now points
 * at a slot on our page; the instructions keep their length, so a thread inside one returns to X4's code either way). The
 * start resets the thread's step count and sets its budget from the limit: limit * rate steps (rate: steps a second of
 * limit, native_gate_nav_search_rate, default NAVS_RATE); every step counts one and answers "no time passed" while the
 * count is within the budget, "an age past every limit" once it is beyond: X4's own comparison then gives up exactly as at
 * its time limit, after the same number of nodes on every PC. 'observe' keeps X4's clock and counts (the rows' steps at
 * a stock time-out). native_gate_nav_search_watch = {from,to} adds a NAV_SEARCH row per search in the window: the entry of
 * 0x108cc00 (mov rax,rsp; mov [rax+8],rbx: the steering job's and route request's seven bytes) jumps to a wrapper of ours
 * that knows the caller (its return address) and the result. Pins: both functions whole (through the view: the exact
 * reciprocal sites inside them are other modules' patches), every site's bytes, the ten call sites of the six callers and
 * their limit constants, X4's seconds per tick read positive at the arm. Fail closed: any other build arms nothing; a site
 * changed at a gate tick stops the gate (NAVS_STOP_REASON). The page stays after the restore (a thread may be inside). */
#define NAVS_STOP_REASON 252u   /* 250 anim load, 251 present rng */
#define NAVS_SEARCH 0x108cc00u
#define NAVS_SEARCH_SIZE 3396u
#define NAVS_SEARCH_SHA "409a61833dec6d292d2ca6cb1f1209fea563b21c4ed3a9a9b5a5c39e51c8c188"
#define NAVS_RESUME 0x108cc07u
#define NAVS_LOOP 0x108f2a0u
#define NAVS_LOOP_SIZE 2231u
#define NAVS_LOOP_SHA "09f45187e94b066c694889e577a1bb7208193915bd0bc6dda816498b685e262d"
#define NAVS_START_SITE 0x108f44bu   /* ff 15 disp32: call [QueryPerformanceCounter] at the loop's start */
#define NAVS_STEP_SITE 0x108f4abu    /* ff 15 disp32: the same at every step */
#define NAVS_QPC_SLOT 0x1bc1480u
#define NAVS_TICK_SECONDS 0x31c05a8u /* X4's double: seconds per counter tick */
#define NAVS_LIMIT_AT 0x1c8u         /* [rbp+0x1c8]: the limit, rbp the loop's frame */
#define NAVS_UNLIMITED (-0.9999)
/* The budget: 100,000 steps a second of limit, 10,000 for the 0.1 s callers and 1,000 for 0xa32ff0's 0.01 s (27 Nov, runs
 * nw1, nt1, ng1: the busy wharf take, the Terran battle at Mars, the Envoy 22 v 22, two clients each): of 3,485 searches that
 * found a path the largest took 1,044 steps (p99 241 / 314 / 54), 0xa32ff0's largest 31; searches that ran out of graph took
 * up to 43,787 steps (no path either way); X4's 0.1 s clock stopped four searches after 176,131 to 189,583 steps, at about
 * two steps a microsecond, after a different count on each client. So the budget is about ten times the largest successful
 * search and about eighteen times below a stock time-out on this PC: no search that finds a path in stock stops by it, and
 * a search that would not end costs some 5 ms instead of 100. */
#define NAVS_RATE 100000ull
#define NAVS_RATE_MAX 1000000000ull
#define NAVS_PAST 0x4000000000000000ll
#define NAVS_PAGE_ANCHOR 0x108f000u
#define NAVS_SLOT_START 0x00u
#define NAVS_SLOT_STEP 0x08u
#define NAVS_STUB_START 0x10u
#define NAVS_STUB_STEP 0x30u
#define NAVS_ENTRY_STUB 0x50u
#define NAVS_TRAMP 0x70u
#define NAVS_CODE 0x90u
#define NAVS_CAP ((size_t)8<<20)
enum {NAVS_OFF=0,NAVS_OBSERVE=1,NAVS_STEPS=2};
static const unsigned char navs_original[7]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x08};
/* The ten calls of 0x108cc00 (E8 rel32) and the limit each passes (a double constant of .rdata). */
#define NAVS_CALLERS 10u
static const struct {unsigned site,limit;} navs_calls[NAVS_CALLERS]={
    {0x53b8bau,0x2cbe6e8u},{0x53b916u,0x2cbe6e8u},{0x579802u,0x2cbe6e8u},{0x57983au,0x2cbe6e8u},{0x8b2ca8u,0x2cbe6e8u},
    {0xa33a83u,0x2cbe610u},{0xebe0b3u,0x2cbe6e8u},{0xecc808u,0x2cbe6e8u},{0xecc849u,0x2cbe6e8u},{0xecc887u,0x2cbe6e8u}};
typedef float (*navs_fn)(void *,void *,void *,void *,float,void *,unsigned char,double);
static int navs_installed,navs_restored,navs_wrapped,navs_mode;
static unsigned char *navs_page;
static volatile LONG navs_any;
static uint64_t navs_rate=NAVS_RATE,navs_from,navs_to;
static const char *navs_stage="idle";
static volatile LONG64 navs_searches,navs_steps,navs_stops,navs_timeouts,navs_max_steps,navs_max_free,navs_rows,navs_dropped,navs_failures,navs_calls_seen;
static void (*navs_sink)(const char *,int);
static SRWLOCK navs_lock=SRWLOCK_INIT;
static char *navs_buffer;static size_t navs_used,navs_capacity;
/* One thread's search in progress: steps of the loop's current run, its budget and limit, how it stopped ('b' the budget,
 * 't' X4's clock in 'observe', 0 by itself); the wrapper's sum over the loop runs of one 0x108cc00 call. */
typedef struct {uint64_t steps,budget,total,stop_steps;double limit;uint32_t runs;unsigned char stop,open;} navs_thread_t;
static _Thread_local navs_thread_t navs_t;
static double navs_tick_seconds;   /* read at the arm (tests: their own) */
static uint64_t navs_budget(double limit) {
    if(!(limit>NAVS_UNLIMITED) || !isfinite(limit)) return UINT64_MAX;
    const double b=limit*(double)navs_rate+0.5;
    return b<1?1:b>1e18?(uint64_t)1e18:(uint64_t)b;
}
static void navs_max(volatile LONG64 *at,LONG64 v) {LONG64 now=*at;while(v>now) {const LONG64 was=InterlockedCompareExchange64(at,v,now);if(was==now) break;now=was;}}
/* The end of the thread's loop run (at its next start, or the wrapper's return): its nodes (a stopped run: those taken
 * before the stop) into the sums; one that ended by itself (a path, or the open set empty) sets the largest such count. */
static void navs_close(void) {
    if(!navs_t.open) return;
    const uint64_t nodes=navs_t.stop?navs_t.stop_steps:navs_t.steps;
    InterlockedAdd64(&navs_steps,(LONG64)nodes);navs_max(&navs_max_steps,(LONG64)nodes);
    if(!navs_t.stop) navs_max(&navs_max_free,(LONG64)nodes);
    navs_t.total+=nodes;navs_t.open=0;
}
/* The loop's start: X4's counter read, and the thread's count reset with its budget. frame: the loop's rbp. */
static __attribute__((noinline)) BOOL WINAPI navs_start(LARGE_INTEGER *out,const unsigned char *frame) {
    navs_close();
    double limit=NAVS_UNLIMITED-1;
    if(frame) memcpy(&limit,frame+NAVS_LIMIT_AT,8);
    navs_t.steps=0;navs_t.stop=0;navs_t.stop_steps=0;navs_t.limit=limit;navs_t.budget=navs_budget(limit);navs_t.open=1;navs_t.runs++;
    InterlockedIncrement64(&navs_searches);
    return QueryPerformanceCounter(out);
}
/* A step: 'steps' answers with the start (no time passed) within the budget and with an age past every limit beyond it;
 * 'observe' reads the clock and notes the step at which X4's own comparison gives up. start: the loop's rbx. */
static __attribute__((noinline)) BOOL WINAPI navs_step(LARGE_INTEGER *out,LONGLONG start) {
    const uint64_t s=++navs_t.steps;
    if(navs_mode==NAVS_STEPS) {
        if(s>navs_t.budget) {
            out->QuadPart=start+NAVS_PAST;
            if(!navs_t.stop) {navs_t.stop='b';navs_t.stop_steps=s-1;InterlockedIncrement64(&navs_stops);}
        } else out->QuadPart=start;
        return TRUE;
    }
    const BOOL r=QueryPerformanceCounter(out);
    if(r && navs_t.limit>NAVS_UNLIMITED && !navs_t.stop) {
        const double age=(double)(out->QuadPart-start)*navs_tick_seconds;   /* 0x108f4ca..0x108f4dd */
        if(age>navs_t.limit) {navs_t.stop='t';navs_t.stop_steps=s-1;InterlockedIncrement64(&navs_timeouts);}
    }
    return r;
}
static void navs_append(const char *row,int n) {
    AcquireSRWLockExclusive(&navs_lock);
    if(navs_used+(size_t)n>navs_capacity && navs_capacity<NAVS_CAP) {
        size_t want=navs_capacity?navs_capacity*2:(size_t)1<<20;while(want<navs_used+(size_t)n) want*=2;
        char *grown=(char*)realloc(navs_buffer,want);if(grown) {navs_buffer=grown;navs_capacity=want;}
    }
    if(navs_used+(size_t)n<=navs_capacity) {memcpy(navs_buffer+navs_used,row,(size_t)n);navs_used+=(size_t)n;InterlockedIncrement64(&navs_rows);}
    else InterlockedIncrement64(&navs_dropped);
    ReleaseSRWLockExclusive(&navs_lock);
}
static void navs_flush(void) {
    if(!navs_sink) return;
    AcquireSRWLockExclusive(&navs_lock);
    if(navs_used) {navs_sink(navs_buffer,(int)navs_used);navs_used=0;}
    ReleaseSRWLockExclusive(&navs_lock);
}
/* A NAV_SEARCH row: the tick, the caller (RVA of its return address), the thread (f the frame's, m main, o other), the
 * limit, the steps over the loop's runs and their number, how the last run stopped (-, t X4's clock, b the budget) and at
 * which step count, the result (-1 none: no path), the microseconds. */
static int navs_row(char *out,size_t capacity,uint64_t tick,unsigned caller,char thread,double limit,uint64_t steps,unsigned runs,char stop,
                    uint64_t stop_steps,float result,long long us) {
    const int n=snprintf(out,capacity,"[X4LAN] NATIVE_GATE NAV_SEARCH tick=%llu caller=%x thread=%c limit=%.6g steps=%llu runs=%u stop=%c at=%llu "
        "found=%d result=%.9g us=%lld\r\n",(unsigned long long)tick,caller,thread,limit,(unsigned long long)steps,runs,stop?stop:'-',
        (unsigned long long)stop_steps,result>=0.0f,(double)result,us);
    return n>0 && (size_t)n<capacity?n:0;
}
static LONG64 navs_qpc_hz;
static __attribute__((noinline)) float navs_hook(void *a,void *b,void *c,void *d,float radius,void *f,unsigned char g,double limit) {
    const uintptr_t back=(uintptr_t)__builtin_return_address(0);
    navs_close();
    const navs_thread_t saved=navs_t;
    navs_t.total=0;navs_t.runs=0;navs_t.stop=0;navs_t.stop_steps=0;navs_t.open=0;
    LARGE_INTEGER t0,t1;QueryPerformanceCounter(&t0);
    const float result=((navs_fn)(void*)(navs_page+NAVS_TRAMP))(a,b,c,d,radius,f,g,limit);
    QueryPerformanceCounter(&t1);
    navs_close();
    InterlockedIncrement64(&navs_calls_seen);
    const uint64_t tick=stats.issued;
    if(navs_to && tick>=navs_from && tick<=navs_to) {
        const DWORD id=GetCurrentThreadId();const char th=id==ui_thread?'f':id==main_thread?'m':'o';
        const unsigned caller=image && back>(uintptr_t)image && back-(uintptr_t)image<0x7fffffffu?(unsigned)(back-(uintptr_t)image):0;
        char row[300];
        const int n=navs_row(row,sizeof(row),tick,caller,th,limit,navs_t.total,navs_t.runs,(char)navs_t.stop,navs_t.stop_steps,result,
                             navs_qpc_hz?(long long)((t1.QuadPart-t0.QuadPart)*1000000/navs_qpc_hz):-1);
        if(n) navs_append(row,n);else InterlockedIncrement64(&navs_dropped);
    }
    navs_t=saved;navs_t.open=0;
    return result;
}
/* ---- the page and the sites ---- */
static void navs_code(unsigned char out[NAVS_CODE]) {
    memset(out,0xcc,NAVS_CODE);
    const void *start=(const void*)(navs_page+NAVS_STUB_START),*step=(const void*)(navs_page+NAVS_STUB_STEP);
    memcpy(out+NAVS_SLOT_START,&start,8);memcpy(out+NAVS_SLOT_STEP,&step,8);
    static const unsigned char rdx_rbp[3]={0x48,0x89,0xea},rdx_rbx[3]={0x48,0x89,0xda};   /* mov rdx,rbp / mov rdx,rbx */
    memcpy(out+NAVS_STUB_START,rdx_rbp,3);spo_jump_to(out+NAVS_STUB_START+3,(const void*)navs_start);
    memcpy(out+NAVS_STUB_STEP,rdx_rbx,3);spo_jump_to(out+NAVS_STUB_STEP+3,(const void*)navs_step);
    spo_jump_to(out+NAVS_ENTRY_STUB,(const void*)navs_hook);
    memcpy(out+NAVS_TRAMP,navs_original,7);spo_jump_to(out+NAVS_TRAMP+7,(const void*)(image+NAVS_RESUME));
}
static int navs_page_ok(void) {unsigned char want[NAVS_CODE];if(!navs_page) return 0;navs_code(want);return !memcmp(navs_page,want,NAVS_CODE);}
/* A counter site's disp32: X4's (to the import slot) or ours (to our slot). */
static int navs_disp(unsigned site,int ours,int32_t *out) {
    const unsigned char *target=ours?navs_page+(site==NAVS_START_SITE?NAVS_SLOT_START:NAVS_SLOT_STEP):image+NAVS_QPC_SLOT;
    if(ours && !navs_page) return 0;
    const intptr_t d=(intptr_t)target-(intptr_t)(image+site+6);
    if(d<INT32_MIN || d>INT32_MAX) return 0;
    *out=(int32_t)d;return 1;
}
static int navs_site_state(unsigned site) {   /* 0 X4's, 1 ours, -1 other */
    unsigned char now[6];memcpy(now,(const void*)(image+site),6);
    if(now[0]!=0xff || now[1]!=0x15) return -1;
    int32_t d,x;memcpy(&d,now+2,4);
    if(navs_disp(site,0,&x) && d==x) return 0;
    if(navs_page && navs_disp(site,1,&x) && d==x) return 1;
    return -1;
}
static int navs_entry_state(void) {   /* 0 X4's, 1 ours, -1 other */
    unsigned char now[7];memcpy(now,(const void*)(image+NAVS_SEARCH),7);
    if(!memcmp(now,navs_original,7)) return 0;
    if(navs_page) {
        const intptr_t d=(intptr_t)(navs_page+NAVS_ENTRY_STUB)-(intptr_t)(image+NAVS_SEARCH+5);
        unsigned char ours[7]={0xe9,0,0,0,0,0xcc,0xcc};const int32_t r=(int32_t)d;memcpy(ours+1,&r,4);
        if(d>INT32_MIN && d<INT32_MAX && !memcmp(now,ours,7)) return 1;
    }
    return -1;
}
static int navs_entry_bytes(unsigned char out[7]) {
    const intptr_t d=(intptr_t)(navs_page+NAVS_ENTRY_STUB)-(intptr_t)(image+NAVS_SEARCH+5);
    if(!navs_page || d<=INT32_MIN || d>=INT32_MAX) return 0;
    const int32_t r=(int32_t)d;out[0]=0xe9;memcpy(out+1,&r,4);out[5]=out[6]=0xcc;return 1;
}
static int navs_reach(const unsigned char *page) {
    const unsigned sites[3]={NAVS_START_SITE,NAVS_STEP_SITE,NAVS_SEARCH};
    for(unsigned i=0;i<3;i++) {const intptr_t d=(intptr_t)page-(intptr_t)(image+sites[i]);if(d<INT32_MIN+0x10000 || d>INT32_MAX-0x10000) return 0;}
    return 1;
}
static unsigned char *navs_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(image+NAVS_PAGE_ANCHOR)&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            const uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            if(navs_reach(p)) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int navs_write_page(void) {
    DWORD old,ignored;
    if(!VirtualProtect(navs_page,0x1000,PAGE_READWRITE,&old)) return 0;
    memset(navs_page,0xcc,0x1000);navs_code(navs_page);
    if(!VirtualProtect(navs_page,0x1000,PAGE_EXECUTE_READ,&ignored)) return 0;
    FlushInstructionCache(GetCurrentProcess(),navs_page,0x1000);return 1;
}
/* The view: X4's bytes at the sites while ours are in. */
static int navs_overlaps(const void *source,size_t bytes) {
    if(!*(volatile LONG*)&navs_any || !image || !source || !bytes) return 0;
    const uintptr_t a=(uintptr_t)source;
    const unsigned sites[2]={NAVS_START_SITE,NAVS_STEP_SITE};
    for(unsigned k=0;k<2;k++) {const uintptr_t s=(uintptr_t)(image+sites[k]+2);if(a<s+4 && a+bytes>s) return 1;}
    if(navs_wrapped) {const uintptr_t lo=(uintptr_t)(image+NAVS_SEARCH);if(a<lo+7 && a+bytes>lo) return 1;}
    return 0;
}
static void navs_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!navs_overlaps(source,bytes)) return;
    const uintptr_t a=(uintptr_t)source;
    const unsigned sites[2]={NAVS_START_SITE,NAVS_STEP_SITE};
    for(unsigned k=0;k<2;k++) {
        int32_t d;if(!navs_disp(sites[k],0,&d)) continue;unsigned char o[4];memcpy(o,&d,4);
        const uintptr_t s=(uintptr_t)(image+sites[k]+2);
        for(unsigned i=0;i<4;i++) if(s+i>=a && s+i<a+bytes) ((unsigned char*)copy)[s+i-a]=o[i];
    }
    if(navs_wrapped) {
        const uintptr_t lo=(uintptr_t)(image+NAVS_SEARCH);
        for(unsigned i=0;i<7;i++) if(lo+i>=a && lo+i<a+bytes) ((unsigned char*)copy)[lo+i-a]=navs_original[i];
    }
}
/* The pins (through the view: hash_ok applies it). */
static int navs_call_pins(void) {
    for(unsigned i=0;i<NAVS_CALLERS;i++) {
        unsigned char c[5];int32_t r;double limit=0;
        if(!read_local(image+navs_calls[i].site,c,5) || c[0]!=0xe8) return 0;
        memcpy(&r,c+1,4);if(navs_calls[i].site+5u+(uint32_t)r!=NAVS_SEARCH) return 0;
        if(!read_local(image+navs_calls[i].limit,&limit,8) || !(limit==0.1 || limit==0.01)) return 0;
    }
    return 1;
}
static int navs_pins(void) {
    unsigned char a[9],b[8];int32_t d;
    if(!hash_ok(image+NAVS_LOOP,NAVS_LOOP_SIZE,NAVS_LOOP_SHA) || !hash_ok(image+NAVS_SEARCH,NAVS_SEARCH_SIZE,NAVS_SEARCH_SHA)) return 0;
    /* the limit's load, the seconds per tick and the result of a give-up (inside the hashed loop: read for the record) */
    if(!read_local(image+0x108f47c,a,9) || memcmp(a,"\xf2\x44\x0f\x10\x8d\xc8\x01\x00\x00",9)) return 0;
    if(!read_local(image+0x108f4d5,b,8) || memcmp(b,"\xf2\x0f\x59\x05",4)) return 0;
    memcpy(&d,b+4,4);if(0x108f4ddu+(uint32_t)d!=NAVS_TICK_SECONDS) return 0;
    return navs_call_pins();
}
static int navs_switch_sites(int install) {
    const unsigned sites[2]={NAVS_START_SITE,NAVS_STEP_SITE};
    for(unsigned attempt=0;attempt<200;attempt++) {
        if(!pmath_freeze()) break;
        unsigned done=0;int ok=1;
        for(unsigned k=0;k<2 && ok;k++) {
            int32_t from,to;if(!navs_disp(sites[k],!install,&from) || !navs_disp(sites[k],install,&to)) {ok=0;break;}
            if(view_cas_bytes(sites[k]+2,(const unsigned char*)&from,(const unsigned char*)&to,4)) done|=1u<<k;else ok=0;
        }
        if(!ok) for(unsigned k=0;k<2;k++) if(done&(1u<<k)) {
            int32_t from,to;navs_disp(sites[k],!install,&from);navs_disp(sites[k],install,&to);view_cas_bytes(sites[k]+2,(const unsigned char*)&to,(const unsigned char*)&from,4);
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}
static int navs_entry_window_clear(void) {
    for(unsigned i=0;i<pmath_frozen_count;i++) {
        CONTEXT c;memset(&c,0,sizeof(c));c.ContextFlags=CONTEXT_CONTROL;
        if(!GetThreadContext(pmath_frozen[i],&c)) return 0;
        const uintptr_t e=(uintptr_t)(image+NAVS_SEARCH);if(c.Rip>e && c.Rip<e+7) return 0;
    }
    return 1;
}
static int navs_switch_entry(int install) {
    unsigned char ours[7];if(!navs_entry_bytes(ours)) return 0;
    for(unsigned attempt=0;attempt<200;attempt++) {
        if(!pmath_freeze()) break;
        if(!navs_entry_window_clear()) {pmath_thaw();Sleep(1);continue;}
        const int ok=view_cas_bytes(NAVS_SEARCH,install?navs_original:ours,install?ours:navs_original,7);
        pmath_thaw();
        return ok;
    }
    return 0;
}
static int navs_owned(void) {
    if(!navs_installed) return 1;
    if(navs_site_state(NAVS_START_SITE)!=1 || navs_site_state(NAVS_STEP_SITE)!=1 || !navs_page_ok()) return 0;
    return !navs_wrapped || navs_entry_state()==1;
}
/* gate.nav_search(mode[, rate]): 'steps' or 'observe', UI thread before the first admitted frame; the setup's repeat
 * accepts the same again. */
static int navs_arm(const char *mode,double rate) {
    const int m=mode && !strcmp(mode,"steps")?NAVS_STEPS:mode && !strcmp(mode,"observe")?NAVS_OBSERVE:NAVS_OFF;
    if(!m) {navs_stage="mode";return 0;}
    if(!(rate==0 || (isfinite(rate) && floor(rate)==rate && rate>=1 && rate<=(double)NAVS_RATE_MAX))) {navs_stage="rate";return 0;}
    if(navs_installed) return navs_mode==m && (rate==0?navs_rate==NAVS_RATE:navs_rate==(uint64_t)rate) && navs_owned();
    if(!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId()!=ui_thread) {navs_stage="state";return 0;}
    if(!navs_pins()) {navs_stage="pins";return 0;}
    if(navs_site_state(NAVS_START_SITE)!=0 || navs_site_state(NAVS_STEP_SITE)!=0 || navs_entry_state()!=0) {navs_stage="site";return 0;}
    double seconds=0;
    if(!read_local(image+NAVS_TICK_SECONDS,&seconds,8) || !isfinite(seconds) || !(seconds>0)) {navs_stage="tick_seconds";return 0;}
    navs_tick_seconds=seconds;
    {LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);navs_qpc_hz=hz.QuadPart;}
    if(!navs_page) navs_page=navs_alloc_page();
    if(!navs_page || !navs_write_page() || !navs_page_ok()) {navs_stage="page";return 0;}
    navs_rate=rate==0?NAVS_RATE:(uint64_t)rate;navs_mode=m;
    navs_searches=navs_steps=navs_stops=navs_timeouts=navs_max_steps=navs_max_free=navs_failures=navs_calls_seen=0;navs_restored=0;
    InterlockedExchange(&navs_any,1);
    if(!navs_switch_sites(1)) {InterlockedExchange(&navs_any,0);navs_mode=NAVS_OFF;navs_stage="busy";return 0;}
    navs_installed=1;navs_stage="armed";return 1;
}
/* gate.nav_search_watch(from,to): NAV_SEARCH rows in [from,to] through the entry wrapper (after the arm). */
static int navs_watch_arm(double from,double to) {
    if(!isfinite(from) || !isfinite(to) || floor(from)!=from || floor(to)!=to || from<1 || to<from || to>1e9) {navs_stage="window";return 0;}
    if(navs_to) return (uint64_t)from==navs_from && (uint64_t)to==navs_to && navs_owned();
    if(!navs_installed || stats.issued || GetCurrentThreadId()!=ui_thread) {navs_stage="watch_state";return 0;}
    navs_wrapped=1;   /* before the switch: the view hides the entry from the first byte written */
    if(!navs_switch_entry(1)) {navs_wrapped=0;navs_stage="entry_busy";return 0;}
    navs_rows=navs_dropped=0;navs_from=(uint64_t)from;navs_to=(uint64_t)to;return 1;
}
static int navs_check(void) {
    navs_flush();
    if(InterlockedCompareExchange64(&navs_failures,0,0)) return 0;
    if(!navs_owned()) {navs_stage="site_changed";InterlockedIncrement64(&navs_failures);return 0;}
    return 1;
}
static void navs_restore(void) {
    if(!navs_installed) return;
    if(navs_wrapped) {
        if(navs_entry_state()!=1) {navs_stage="restore_foreign";return;}
        if(!navs_switch_entry(0)) {navs_stage="restore_busy";return;}
        navs_wrapped=0;
    }
    if(navs_site_state(NAVS_START_SITE)!=1 || navs_site_state(NAVS_STEP_SITE)!=1) {navs_stage="restore_foreign";return;}
    if(!navs_switch_sites(0)) {navs_stage="restore_busy";return;}
    navs_installed=0;navs_restored=1;navs_stage="restored";navs_flush();
    InterlockedExchange(&navs_any,0);
    navs_mode=NAVS_OFF;   /* a thread still inside a step answers X4's clock from now on */
}
static int navs_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d restored=%d mode=%s stage=%s rate=%llu searches=%lld steps=%lld stops=%lld timeouts=%lld "
        "max_steps=%lld max_free=%lld calls=%lld window=%llu:%llu wrapped=%d rows=%lld dropped=%lld failures=%lld",
        navs_installed,navs_restored,navs_mode==NAVS_STEPS?"steps":navs_mode==NAVS_OBSERVE?"observe":"off",navs_stage,(unsigned long long)navs_rate,
        (long long)navs_searches,(long long)navs_steps,(long long)navs_stops,(long long)navs_timeouts,(long long)navs_max_steps,
        (long long)navs_max_free,(long long)navs_calls_seen,(unsigned long long)navs_from,(unsigned long long)navs_to,navs_wrapped,
        (long long)navs_rows,(long long)navs_dropped,(long long)navs_failures);
    return n>0 && (size_t)n<capacity?n:0;
}
