/* NAV_REFRESH (diagnostic, DEFAULT OFF: native_gate_nav_refresh_watch = {from,to}): which thread runs a
 * NavigationController's refresh first after each pathing bank flip.
 *
 * RefreshFromPathingState 0xea2a20 (rcx the controller) refreshes when the calling thread's game time (TLS+0x300) is
 * past the stamp +0xc0 and the read selector 0x38f4ee4 differs from the cursor +0xc8: it stores that thread's time into
 * +0xc0 and the selector into +0xc8 (0xea2aa6/0xea2ab3), re-parents the ship (0xea35e0) and posts events. Any transform
 * query (GetTransformImpl 0xea5a90) or Move runs it first, on whatever thread asks; path_determinism bit 1 stamps the
 * batched agents on the main thread after the pathing join, the others stay lazy [w1z151/j1-335: Zone::GetSafePos's
 * ship boxes differ in rotation on the joiner without breakpoints, w1z153: equal with them].
 *
 * Entry hook (count and record only, the original runs unchanged): the first five bytes, mov [rsp+0x20],rsi (no rip
 * operand), become jmp rel32 to a stub on our page; the trampoline replays them and jumps to 0xea2a25. Each call counts
 * by thread (the UI thread, others) and, predicted from the same test the original makes, whether it refreshes. A
 * refreshing call while stats.issued lies in [from,to] writes a row: tick, thread, ui, caller (return address less the
 * image), the controller's object runtime id ([+0x28]+8), the selector, the cursor and stamp before (hex bits), the
 * calling thread's time (hex bits; '-' before its TLS block is set up), and won (+0xc8 equals the selector after the
 * original: 0 when another thread stored after it). Rows go to the sink (the crash notes) at each gate tick.
 * native_gate_nav_refresh_watch_owner = runtime ID (hj23, 9 Nov): rows only for that object's controller, each with the
 * stack in the image (frames=, unwind_capture as the runtime IDs' callers): who reads a slot ship's transform
 * on a joiner from H-1 (its PlayerController refreshed every tick there, its stamp still on the session).
 * Pins: the function's 537 bytes (the join's and the world hash's pin) through the view; the entry raw. Installed and
 * restored with every other thread suspended (portable math's freeze) and none in the 5-byte window; armed on the UI
 * thread before the first admitted frame; any change at a gate tick stops the gate with reason 198.
 *
 * NAV_LOCAL_HOLD (native_gate_nav_local_hold, a session default; the same entry hook, installed for either user): a
 * refresh asked by this client's own view does not run. Game 8cbc0e33 (3 Dec, 0.25.2, three players): from tick 18440,
 * two ticks after player 2 came into the sector where player 3 flew with the Terran cadet's wingmate, until tick 21681,
 * the path determinism walk on client 2 found exactly one controller more already current in every frame than on
 * clients 1 and 3 (stamps hash parted from 18440, order hash equal): something on client 2 alone read the wingmate's
 * transform between the bank swap and the walk and refreshed it at its own thread's time. The census timing root of
 * that ship (16663b) differed at 19800 and 21600 (topology, health, motion equal), the relay counted 3,600 mismatched
 * ticks, and the next census (23400) agreed again. Same class as rel16 (the walk's comment, lockstep_path_determinism.h):
 * a client's presentation reading a ship it does not hold in its view cache (the view parent differs from the
 * reference: 0x3e3f0's answer, else GetTransformImpl 0xea5a90, whose first call is this refresh). What the refresh
 * writes is simulation state: the stamp and cursor the census hashes, the ship's re-parent (0xea35e0) and the
 * transition and waypoint events it posts, at the reader's moment instead of the walk's.
 * The hold: on the UI thread inside one of the client's own phases (the UI's slot 6, uirep_ui_depth; the slot 4 dispatch
 * of its presentation ids, uirep_dispatch_depth; an open presentation scope, pres_open; the render's slot 10,
 * render_rng_in_slot; a client-only view call, rid_scope_thread; uirep_local_phase's set), a call that would refresh
 * (the original's own test: time past the stamp, cursor not the read selector) returns at once, as the original does
 * when the cursor is current. The claims' damage inside those phases is the simulation's (hitn_apply_depth): it passes.
 * Nothing is written; the walk refreshes the controller in its order at the step's time on every client. The reader
 * gets the same transform where GetTransformImpl reads the bank by the read selector (0xea3e10: the reference is the
 * bank's parent); otherwise the cached pose (+0x60..+0x9f) of the walk's refresh, one pathing step older, for that
 * read only. Counted (held, ticks, first and last tick:owner, by phase) and, for the first NLH_ROWS new (owner, caller)
 * pairs, a NAV_LOCAL_HOLD row with the stack, logged by the probe (gate.nav_local_hold_rows): which reader it was. */
#define NRW_STOP_REASON 198u
#define NRW_ENTRY 0xea2a20u
#define NRW_RESUME 0xea2a25u
#define NRW_SIZE 537u
#define NRW_SHA "d301bea94b279ddce92ced403bafdd17a90ed2eb83c5cc5944cf2ae600fc4a4f"
#define NRW_SELECTOR 0x38f4ee4u
#define NRW_STAMP 0xc0u
#define NRW_CURSOR 0xc8u
#define NRW_OWNER 0x28u
#define NRW_PAGE_ANCHOR 0xea0000u
#define NRW_STUB 0x00u
#define NRW_TRAMP 0x20u
#define NRW_CODE 0x40u
#define NRW_CAP ((size_t)32<<20)
static const unsigned char nrw_original[5]={0x48,0x89,0x74,0x24,0x20};
typedef uint64_t (*nrw_fn)(void *,void *,void *,void *);
static int nrw_installed,nrw_restored;
static unsigned char *nrw_page;
static volatile LONG nrw_any;
static volatile LONG nrw_watching;   /* the watch's window is armed (the hook may be installed for the hold alone) */
static uint64_t nrw_from,nrw_to,nrw_owner_only;
/* The hold's state: on, its counts (UI thread only), the rows' (owner, caller) pairs. */
#define NLH_ROWS 32u
static volatile LONG nlh_on;
static uint64_t nlh_held,nlh_ticks,nlh_tick_last,nlh_first_tick,nlh_first_owner,nlh_last_owner;
static uint64_t nlh_scopes[5];
static uint64_t nlh_pair_owner[NLH_ROWS];static uintptr_t nlh_pair_caller[NLH_ROWS];static unsigned nlh_pairs;
static char nlh_text[NLH_ROWS*640u];static size_t nlh_text_used;   /* the rows the probe logs (gate.nav_local_hold_rows) */
static const char *nlh_stage="idle";
#define NRW_FRAMES 14u
static void (*nrw_sink)(const char *,int);
static SRWLOCK nrw_lock=SRWLOCK_INIT;
static char *nrw_buffer;static size_t nrw_used,nrw_capacity;
static volatile LONG64 nrw_calls_ui,nrw_calls_other,nrw_refresh_ui,nrw_refresh_other,nrw_lost,nrw_rows,nrw_dropped,nrw_failures;
static const char *nrw_stage="idle";

/* The calling thread's game time (the X4 TLS block +0x300 once its +0x10 flag is set); 0 when not yet. */
static int nrw_thread_now(double *now) {
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);   /* direct reads: the original reads the same words next */
    if(!slots || !slots[0] || !((volatile unsigned char*)slots[0])[0x10]) return 0;
    memcpy(now,(const unsigned char*)slots[0]+0x300,8);return 1;
}
typedef struct {int ok,refresh,have_now;double now,stamp;uint32_t sel,cursor;uint64_t owner;} nrw_before;
/* The original's test, read before it runs (0xea2a55..0xea2a75: now > stamp ordered, selector != cursor). */
static void nrw_read_before(const unsigned char *nav,uint32_t sel,int have_now,double now,nrw_before *b) {
    memset(b,0,sizeof(*b));b->sel=sel;b->have_now=have_now;b->now=now;
    unsigned char *owner=NULL;   /* direct reads: the controller's words the original reads next */
    if(!nav) return;
    memcpy(&b->stamp,nav+NRW_STAMP,8);memcpy(&b->cursor,nav+NRW_CURSOR,4);memcpy(&owner,nav+NRW_OWNER,8);
    if(owner) memcpy(&b->owner,owner+8,8);
    b->ok=1;b->refresh=have_now && now>b->stamp && sel!=b->cursor;
}
/* kind: the row's name (NAV_REFRESH, the watch's; NAV_LOCAL_HOLD, the hold's); held: the hold kept the call from running
 * (won is then 0); scope: the hold's phase name (NULL none). */
static int nrw_row_kind(char *out,size_t capacity,const char *kind,uint64_t tick,int ui,uintptr_t caller,const nrw_before *b,int won,
                        int held,const char *scope,const char *frames) {
    uint64_t sb,nb;memcpy(&sb,&b->stamp,8);memcpy(&nb,&b->now,8);char now_text[20];
    if(b->have_now) snprintf(now_text,sizeof(now_text),"%016llx",(unsigned long long)nb);else strcpy(now_text,"-");
    const int n=snprintf(out,capacity,"[X4LAN] NATIVE_GATE %s tick=%llu thread=%lu ui=%d caller=%llx nav=%016llx sel=%u cursor_before=%u t_before=%016llx now=%s won=%d%s%s%s%s%s\r\n",
        kind,(unsigned long long)tick,(unsigned long)GetCurrentThreadId(),ui,(unsigned long long)caller,(unsigned long long)b->owner,
        b->sel,b->cursor,(unsigned long long)sb,now_text,won,held?" held=1":"",scope?" scope=":"",scope?scope:"",frames[0]?" frames=":"",frames);
    return n>0 && (size_t)n<capacity?n:0;
}
static int nrw_row(char *out,size_t capacity,uint64_t tick,int ui,uintptr_t caller,const nrw_before *b,int won,const char *frames) {
    return nrw_row_kind(out,capacity,"NAV_REFRESH",tick,ui,caller,b,won,0,NULL,frames);
}
/* The calling stack's frames in the image, as image offsets (the owner filter's rows). */
static void nrw_frames(char *out,size_t capacity) {
    void *stack[NRW_FRAMES+4];const USHORT got=unwind_capture(1,NRW_FRAMES+4,stack,NULL);
    const uintptr_t low=(uintptr_t)image,high=low+0x6fa9000u;size_t at=0;unsigned n=0;out[0]=0;
    for(USHORT i=0;i<got && n<NRW_FRAMES && at+12<capacity;i++)
        if((uintptr_t)stack[i]>=low && (uintptr_t)stack[i]<high)
            at+=(size_t)snprintf(out+at,capacity-at,"%s%llx",n++?",":"",(unsigned long long)(X4R(stack[i])));
}
static void nrw_append(const char *row,int n) {
    AcquireSRWLockExclusive(&nrw_lock);
    if(nrw_used+(size_t)n>nrw_capacity && nrw_capacity<NRW_CAP) {
        size_t want=nrw_capacity?nrw_capacity*2:(size_t)1<<20;while(want<nrw_used+(size_t)n) want*=2;
        char *grown=(char*)realloc(nrw_buffer,want);if(grown) {nrw_buffer=grown;nrw_capacity=want;}
    }
    if(nrw_used+(size_t)n<=nrw_capacity) {memcpy(nrw_buffer+nrw_used,row,(size_t)n);nrw_used+=(size_t)n;InterlockedIncrement64(&nrw_rows);}
    else InterlockedIncrement64(&nrw_dropped);
    ReleaseSRWLockExclusive(&nrw_lock);
}
static void nrw_flush(void) {
    if(!nrw_sink) return;
    AcquireSRWLockExclusive(&nrw_lock);
    if(nrw_used) {nrw_sink(nrw_buffer,(int)nrw_used);nrw_used=0;}
    ReleaseSRWLockExclusive(&nrw_lock);
}
/* ---- the hold ---- */
enum {NLH_NONE=0,NLH_UI=1,NLH_DISPATCH=2,NLH_PRESENT=3,NLH_RENDER=4,NLH_VIEW=5};
static const char *const nlh_scope_names[6]={"-","ui","dispatch","present","render","view"};
static volatile uint32_t *nrw_selector;   /* the read selector's word in the running build (set at the install) */
/* Which of this client's own phases the calling thread is in: uirep_local_phase's set (read here without its counter) and
 * a client-only view call; NLH_NONE on any other thread, outside them, and inside the claims' damage (the simulation's).
 * Every flag is the UI thread's own: plain reads. */
static unsigned nlh_scope(void) {
    const DWORD me=GetCurrentThreadId();
    if(me!=ui_thread) return NLH_NONE;
    const unsigned scope=pres_open?NLH_PRESENT:render_rng_in_slot?NLH_RENDER:uirep_dispatch_depth>0?NLH_DISPATCH:
                         rid_scope_thread && rid_scope_thread==me?NLH_VIEW:uirep_ui_depth>0?NLH_UI:NLH_NONE;
    return scope && hitn_apply_depth?NLH_NONE:scope;
}
/* 1: the hold keeps this call (in scope, NLH_NONE: not a local phase) from running: the original would refresh (its own
 * test, b). Counted; a new (owner, caller) pair keeps a NAV_LOCAL_HOLD row with the stack for the probe (the first
 * NLH_ROWS); a watch window over the tick writes its NAV_REFRESH row with held=1 to the watch's sink. */
static int nlh_hold(const unsigned char *nav,unsigned scope,uint32_t sel,int have_now,double now,uint64_t tick,uintptr_t caller,nrw_before *b) {
    if(!scope || scope>NLH_VIEW) return 0;
    nrw_read_before(nav,sel,have_now,now,b);
    if(!b->ok || !b->refresh) return 0;
    if(!nlh_held++) {nlh_first_tick=tick;nlh_first_owner=b->owner;}
    if(nlh_ticks==0 || tick!=nlh_tick_last) {++nlh_ticks;nlh_tick_last=tick;}
    nlh_last_owner=b->owner;++nlh_scopes[scope-1];
    unsigned i=0;while(i<nlh_pairs && !(nlh_pair_owner[i]==b->owner && nlh_pair_caller[i]==caller)) ++i;
    char frames[NRW_FRAMES*12+4];frames[0]=0;char row[600];
    if(i==nlh_pairs && nlh_pairs<NLH_ROWS) {
        nlh_pair_owner[nlh_pairs]=b->owner;nlh_pair_caller[nlh_pairs]=caller;++nlh_pairs;
        nrw_frames(frames,sizeof(frames));
        static const char prefix[]="[X4LAN] NATIVE_GATE ";
        const int n=nrw_row_kind(row,sizeof(row),"NAV_LOCAL_HOLD",tick,1,caller,b,0,1,nlh_scope_names[scope],frames);
        const size_t body=n>(int)(sizeof(prefix)+1)?(size_t)n-(sizeof(prefix)-1)-2:0;   /* without the prefix and the \r\n */
        if(body && nlh_text_used+body+1<=sizeof(nlh_text)) {
            memcpy(nlh_text+nlh_text_used,row+sizeof(prefix)-1,body);nlh_text_used+=body;nlh_text[nlh_text_used++]='\n';
        }
    }
    if(nrw_watching && nrw_to && tick>=nrw_from && tick<=nrw_to && (!nrw_owner_only || b->owner==nrw_owner_only)) {
        if(nrw_owner_only && !frames[0]) nrw_frames(frames,sizeof(frames));
        const int n=nrw_row_kind(row,sizeof(row),"NAV_REFRESH",tick,1,caller,b,0,1,nlh_scope_names[scope],frames);
        if(n) nrw_append(row,n);else InterlockedIncrement64(&nrw_dropped);
    }
    return 1;
}
/* ---- NAV_STORES and the store owner (diagnostics) ----
 * Game of 4 Dec 17:22 (60 Hz, two players apart): the census of 12600 parted on one ship only, the NPC ShipSmall
 * (saved ID a1885) in sector 0x729, timing root only: the refresh stamp +0xc0, 215.3497 on client 1 and 215.3663 on
 * client 2, one step apart, everything else equal. Was it a thread other than the walk's? NAV_STORES counted it.
 * NAV_STORES (native_gate_nav_stores, diagnostic: true counts, 'batched' also splits by the walk's controller set): each
 * call that would refresh (the original's own test) outside the walk, counted on its thread's slot: the thread's name
 * (GetThreadDescription; X4 names its workers), stored (ran) or held, batched/unbatched (the walk's set) or unknown,
 * the first four callers with their counts, the first and last tick. One writer per slot (its own thread); the probe
 * reads them on the UI thread (a count may lag by a call).
 * Measured [F, three localhw runs from that game's save, 60 and 30 Hz, two clients far apart, 21,641 ticks each]: one
 * thread only, Movement_worker, which is also the gate's UI thread (path_thread_class: ui_thread is the MoveWorker),
 * from GetTransformImpl (0xea5af5) and 0xea786b, the same counts on both clients at every status tick. No pass, job,
 * render or main thread asked for a refresh.
 * The store owner (native_gate_nav_store_owner, diagnostic): any other thread's refresh returns at once as the original
 * does when the cursor is current; before the first walk every refresh is held. It held the load's refreshes (21,888,
 * the same on both clients) and nothing after. What parted 12600 was a refresh before the walk on client 1's own
 * MoveWorker (lockstep_path_determinism.h path_det_restamp). */
#define NST_THREADS 48u
#define NST_CALLERS 4u
typedef struct {
    volatile LONG tid;char name[40];
    uint64_t stores,held,batched,unbatched,unknown,caller_other,first_tick,last_tick;
    uintptr_t caller[NST_CALLERS];uint64_t caller_n[NST_CALLERS];
} nst_slot;
static nst_slot nst_slots[NST_THREADS];
static volatile LONG nst_counting,nst_owner_on;
static volatile LONG64 nst_full;
static const char *nst_stage="idle";
typedef HRESULT (WINAPI *nst_describe_fn)(HANDLE,PWSTR*);
static nst_describe_fn nst_describe;
static void nst_name(char *out,size_t capacity) {
    PWSTR wide=NULL;size_t n=0;
    if(nst_describe && SUCCEEDED(nst_describe(GetCurrentThread(),&wide)) && wide) {
        for(;wide[n] && n+1<capacity;n++) {const WCHAR c=wide[n];out[n]=(char)(c>32 && c<127?c:'_');}
        LocalFree(wide);
    }
    if(!n && capacity>1) out[n++]='-';
    out[n]=0;
}
static nst_slot *nst_slot_for(DWORD me) {
    for(unsigned i=0;i<NST_THREADS;i++) {
        nst_slot *s=&nst_slots[i];const LONG tid=s->tid;
        if(tid==(LONG)me) return s;
        if(!tid && InterlockedCompareExchange(&s->tid,(LONG)me,0)==0) {nst_name(s->name,sizeof(s->name));return s;}
    }
    InterlockedIncrement64(&nst_full);return NULL;
}
static void nst_note(DWORD me,uintptr_t caller,uintptr_t controller,int held,uint64_t tick) {
    nst_slot *s=nst_slot_for(me);if(!s) return;
    if(held) ++s->held;else ++s->stores;
    const int in=path_det_set_has(controller);
    if(in<0) ++s->unknown;else if(in) ++s->batched;else ++s->unbatched;
    unsigned i=0;while(i<NST_CALLERS && s->caller_n[i] && s->caller[i]!=caller) ++i;
    if(i==NST_CALLERS) ++s->caller_other;else {s->caller[i]=caller;++s->caller_n[i];}
    if(!s->first_tick) s->first_tick=tick?tick:1;
    s->last_tick=tick;
}
/* 1: the call is the walk's own (the MoveWorker inside the walk): it runs, uncounted (the walk counts it). */
static int nst_walk_call(DWORD me) {return path_det_walking && me==path_det_walk_thread;}
/* The store owner's decision for a call that would refresh: hold it unless the thread is the walk's. */
static int nst_holds(DWORD me) {return nst_owner_on && me!=path_det_walk_thread;}
static __attribute__((noinline)) uint64_t nrw_hook(void *nav,void *a2,void *a3,void *a4) {
    const DWORD me=GetCurrentThreadId();const int ui=me==ui_thread;
    if((nst_counting || nst_owner_on) && !nst_walk_call(me)) {
        double now=0.0;nrw_before b;const int have_now=nrw_thread_now(&now);
        nrw_read_before((const unsigned char*)nav,*nrw_selector,have_now,now,&b);
        if(b.ok && b.refresh) {
            const int held=nst_holds(me);const uintptr_t caller=X4R((uintptr_t)__builtin_return_address(0));
            if(nst_counting) nst_note(me,caller,(uintptr_t)nav,held,stats.issued);
            if(held) {
                if(nrw_watching && nrw_to && stats.issued>=nrw_from && stats.issued<=nrw_to && (!nrw_owner_only || b.owner==nrw_owner_only)) {
                    char frames[NRW_FRAMES*12+4];frames[0]=0;if(nrw_owner_only) nrw_frames(frames,sizeof(frames));
                    char row[600];const int n=nrw_row_kind(row,sizeof(row),"NAV_REFRESH",stats.issued,ui,caller,&b,0,1,"owner",frames);
                    if(n) nrw_append(row,n);else InterlockedIncrement64(&nrw_dropped);
                }
                return 0;   /* as the original returns when the cursor is current: nothing written */
            }
        }
    }
    if(ui && nlh_on) {
        const unsigned scope=nlh_scope();
        if(scope) {
            double now=0.0;nrw_before b;const int have_now=nrw_thread_now(&now);
            if(nlh_hold((const unsigned char*)nav,scope,*nrw_selector,have_now,now,stats.issued,X4R((uintptr_t)__builtin_return_address(0)),&b))
                return 0;   /* as the original returns when the cursor is current: nothing written */
        }
    }
    if(!nrw_watching) return ((nrw_fn)(void*)(nrw_page+NRW_TRAMP))(nav,a2,a3,a4);
    InterlockedIncrement64(ui?&nrw_calls_ui:&nrw_calls_other);
    uint32_t sel=0;double now=0.0;nrw_before b;
    const int have_now=nrw_thread_now(&now);sel=*(volatile uint32_t*)(X4P(NRW_SELECTOR));
    nrw_read_before((const unsigned char*)nav,sel,have_now,now,&b);
    const uintptr_t caller=X4R((uintptr_t)__builtin_return_address(0));
    const uint64_t result=((nrw_fn)(void*)(nrw_page+NRW_TRAMP))(nav,a2,a3,a4);
    if(b.ok && b.refresh) {
        InterlockedIncrement64(ui?&nrw_refresh_ui:&nrw_refresh_other);
        const uint32_t after=*(volatile uint32_t*)((unsigned char*)nav+NRW_CURSOR);const int won=after==sel;
        if(!won) InterlockedIncrement64(&nrw_lost);
        const uint64_t tick=stats.issued;
        if(nrw_to && tick>=nrw_from && tick<=nrw_to && (!nrw_owner_only || b.owner==nrw_owner_only)) {
            char frames[NRW_FRAMES*12+4];frames[0]=0;if(nrw_owner_only) nrw_frames(frames,sizeof(frames));
            char row[512];const int n=nrw_row(row,sizeof(row),tick,ui,caller,&b,won,frames);
            if(n) nrw_append(row,n);else InterlockedIncrement64(&nrw_dropped);
        }
    }
    return result;
}
/* The path determinism walk's refresh (lockstep_path_determinism.h path_det_frame, native_gate_path_det_fast): X4's original
 * through the trampoline when the hook would run the walk's calls unchanged: the hook installed (the hold alone), no watch
 * window (which records every call), and the walk's thread in none of the hold's phases (nlh_scope, read once at the walk's
 * start and once at its end). The store counter and owner skip the walk's own calls already (nst_walk_call). NULL: the
 * entry, as before. */
static void *nrw_walk_refresh(void) {
    if(!nrw_installed || !nrw_page || nrw_watching) return NULL;
    if(nlh_on && nlh_scope()!=NLH_NONE) return NULL;
    return nrw_page+NRW_TRAMP;
}
/* ---- the page and the entry (lockstep_safe_pos_order.h's scheme) ---- */
static void nrw_code(unsigned char out[NRW_CODE]) {
    memset(out,0xcc,NRW_CODE);
    spo_jump_to(out+NRW_STUB,(const void*)nrw_hook);
    memcpy(out+NRW_TRAMP,nrw_original,5);spo_jump_to(out+NRW_TRAMP+5,(const void*)(X4P(NRW_RESUME)));
}
static int nrw_reach(const unsigned char *page) {
    const intptr_t d=(intptr_t)(page+NRW_STUB)-(intptr_t)(X4P(NRW_ENTRY)+5);
    return d>INT32_MIN+0x2000 && d<INT32_MAX-0x2000;
}
static unsigned char *nrw_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(NRW_PAGE_ANCHOR))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            const uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            if(nrw_reach(p)) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int nrw_write_page(void) {
    DWORD old,ignored;
    if(!VirtualProtect(nrw_page,0x1000,PAGE_READWRITE,&old)) return 0;
    memset(nrw_page,0xcc,0x1000);nrw_code(nrw_page);
    if(!VirtualProtect(nrw_page,0x1000,PAGE_EXECUTE_READ,&ignored)) return 0;
    FlushInstructionCache(GetCurrentProcess(),nrw_page,0x1000);return 1;
}
static int nrw_page_ok(void) {unsigned char want[NRW_CODE];if(!nrw_page) return 0;nrw_code(want);return !memcmp(nrw_page,want,NRW_CODE);}
static void nrw_patch_bytes(unsigned char out[5]) {
    const int32_t rel=(int32_t)((intptr_t)(nrw_page+NRW_STUB)-(intptr_t)(X4P(NRW_ENTRY)+5));out[0]=0xe9;memcpy(out+1,&rel,4);
}
static int nrw_state(void) {
    unsigned char now[5],ours[5];memcpy(now,(const void*)(X4P(NRW_ENTRY)),5);
    if(!memcmp(now,nrw_original,5)) return 0;
    if(nrw_page && nrw_reach(nrw_page)) {nrw_patch_bytes(ours);if(!memcmp(now,ours,5)) return 1;}
    return -1;
}
static int nrw_pins(void) {
    static unsigned char body[NRW_SIZE];
    return read_local(X4P(NRW_ENTRY),body,NRW_SIZE) && hash_ok(body,NRW_SIZE,NRW_SHA) && !memcmp(body,nrw_original,5);
}
static int nrw_overlaps(const void *source,size_t bytes) {
    if(!*(volatile LONG*)&nrw_any || !image || !source || !bytes) return 0;
    const uintptr_t a=(uintptr_t)source,lo=(uintptr_t)(X4P(NRW_ENTRY)),hi=lo+5;
    return a<hi && a+bytes>lo;
}
static void nrw_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!nrw_overlaps(source,bytes)) return;
    const uintptr_t a=(uintptr_t)source,lo=(uintptr_t)(X4P(NRW_ENTRY));
    for(unsigned i=0;i<5;i++) if(lo+i>=a && lo+i<a+bytes) ((unsigned char*)copy)[lo+i-a]=nrw_original[i];
}
static int nrw_window_clear(void) {
    const uintptr_t entry=(uintptr_t)(X4P(NRW_ENTRY));
    for(unsigned i=0;i<pmath_frozen_count;i++) {
        CONTEXT c;memset(&c,0,sizeof(c));c.ContextFlags=CONTEXT_CONTROL;
        if(!GetThreadContext(pmath_frozen[i],&c)) return 0;
        if(c.Rip>entry && c.Rip<entry+5) return 0;
    }
    return 1;
}
static int nrw_switch(int install) {
    unsigned char ours[5];nrw_patch_bytes(ours);
    if(install) InterlockedExchange(&nrw_any,1);
    for(unsigned attempt=0;attempt<200;attempt++) {
        if(!pmath_freeze()) break;
        if(!nrw_window_clear()) {pmath_thaw();Sleep(1);continue;}
        const int ok=view_cas_bytes(NRW_ENTRY,install?nrw_original:ours,install?ours:nrw_original,5);
        pmath_thaw();
        if(ok!=install) InterlockedExchange(&nrw_any,0);
        return ok;
    }
    if(install) InterlockedExchange(&nrw_any,0);
    return 0;
}
/* The entry hook for either user (the watch, the hold): UI thread, before the first admitted frame; once. */
static int nrw_install(void) {
    if(nrw_installed) return 1;
    if(!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId()!=ui_thread) {nrw_stage="state";return 0;}
    if(!nrw_pins()) {nrw_stage="pins";return 0;}
    if(nrw_state()!=0) {nrw_stage="entry";return 0;}
    if(!nrw_page) nrw_page=nrw_alloc_page();
    if(!nrw_page || !nrw_write_page() || !nrw_page_ok()) {nrw_stage="page";return 0;}
    nrw_selector=(volatile uint32_t*)(X4P(NRW_SELECTOR));nrw_restored=0;
    if(!nrw_switch(1)) {nrw_stage="busy";return 0;}
    nrw_installed=1;nrw_stage="armed";return 1;
}
/* gate.nav_refresh_watch(from,to): UI thread, before the first admitted frame. Armed again with the same window (the
 * probe's arming block runs twice, hj16 9 Nov: x4ls play refused at 0.00) it answers 1 and changes nothing; another window is
 * refused. The hook may be in place already for the hold (nlh_arm): the watch then only opens its window. */
static int nrw_arm(double from,double to) {
    if(!isfinite(from) || !isfinite(to) || floor(from)!=from || floor(to)!=to || from<1 || to<from || to>1e9) {if(!nrw_watching) nrw_stage="window";return 0;}
    if(nrw_watching) return stats.active && (uint64_t)from==nrw_from && (uint64_t)to==nrw_to;
    if(!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId()!=ui_thread) {nrw_stage="state";return 0;}
    nrw_calls_ui=nrw_calls_other=nrw_refresh_ui=nrw_refresh_other=nrw_lost=nrw_rows=nrw_dropped=nrw_failures=0;
    nrw_from=(uint64_t)from;nrw_to=(uint64_t)to;
    InterlockedExchange(&nrw_watching,1);
    if(!nrw_install()) {InterlockedExchange(&nrw_watching,0);nrw_from=nrw_to=0;return 0;}
    return 1;
}
/* gate.nav_local_hold(): the hold on (UI thread, before the first admitted frame; again: 1, nothing changes). */
static int nlh_arm(void) {
    if(nlh_on) return 1;
    if(!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId()!=ui_thread) {nlh_stage="state";return 0;}
    nlh_held=nlh_ticks=nlh_tick_last=nlh_first_tick=nlh_first_owner=nlh_last_owner=0;nlh_pairs=0;memset(nlh_scopes,0,sizeof(nlh_scopes));
    if(!nrw_install()) {nlh_stage=nrw_stage;return 0;}
    InterlockedExchange(&nlh_on,1);nlh_stage="armed";return 1;
}
/* The hold's rows since the last call, one a line (the probe logs them), and cleared; 0 none. */
static size_t nlh_take_rows(char *out,size_t capacity) {
    const size_t n=nlh_text_used<=capacity?nlh_text_used:0;
    if(n) memcpy(out,nlh_text,n);
    nlh_text_used=0;return n;
}
static int nlh_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"on=%d stage=%s installed=%d held=%llu ticks=%llu first=%llu:%llx last=%llu:%llx ui=%llu dispatch=%llu present=%llu render=%llu view=%llu pairs=%u",
        (int)nlh_on,nlh_stage,nrw_installed,(unsigned long long)nlh_held,(unsigned long long)nlh_ticks,(unsigned long long)nlh_first_tick,
        (unsigned long long)nlh_first_owner,(unsigned long long)nlh_tick_last,(unsigned long long)nlh_last_owner,
        (unsigned long long)nlh_scopes[0],(unsigned long long)nlh_scopes[1],(unsigned long long)nlh_scopes[2],(unsigned long long)nlh_scopes[3],
        (unsigned long long)nlh_scopes[4],nlh_pairs);
    return n>0 && (size_t)n<capacity?n:0;
}
/* gate.nav_stores(mask): 1 count, 2 also the batched split (the walk's set), 4 the store owner; UI thread, before the
 * first admitted frame, with the hook (nrw_install). Again with the same mask: 1; another: refused. */
static LONG nst_mask;
static int nst_arm(unsigned mask) {
    if(!mask || mask>7 || ((mask&2) && !(mask&1))) {nst_stage="mask";return 0;}
    if(nst_mask) return (unsigned)nst_mask==mask;
    if(!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId()!=ui_thread) {nst_stage="state";return 0;}
    if((mask&2) && !path_det_armed) {nst_stage="no_walk";return 0;}
    if((mask&4) && !(path_det_armed && (path_det_mask&PATH_DET_REFRESH_BIT))) {nst_stage="no_walk";return 0;}
    if(!nst_describe) {
        HMODULE k=GetModuleHandleA("kernelbase.dll");if(!k) k=GetModuleHandleA("kernel32.dll");
        if(k) nst_describe=(nst_describe_fn)(void*)GetProcAddress(k,"GetThreadDescription");
    }
    memset(nst_slots,0,sizeof(nst_slots));nst_full=0;
    if(!nrw_install()) {nst_stage=nrw_stage;return 0;}
    if(mask&2) InterlockedExchange(&path_det_set_on,1);
    nst_mask=(LONG)mask;
    if(mask&1) InterlockedExchange(&nst_counting,1);
    if(mask&4) InterlockedExchange(&nst_owner_on,1);
    nst_stage="armed";return 1;
}
static int nst_status(char *out,size_t capacity) {
    uint64_t stores=0,held=0,unbatched=0;unsigned threads=0;
    for(unsigned i=0;i<NST_THREADS;i++) if(nst_slots[i].tid) {++threads;stores+=nst_slots[i].stores;held+=nst_slots[i].held;unbatched+=nst_slots[i].unbatched;}
    const int n=snprintf(out,capacity,"mask=%ld stage=%s walk_thread=%lu threads=%u full=%lld stores=%llu held=%llu unbatched=%llu",
        (long)nst_mask,nst_stage,(unsigned long)path_det_walk_thread,threads,(long long)nst_full,(unsigned long long)stores,
        (unsigned long long)held,(unsigned long long)unbatched);
    return n>0 && (size_t)n<capacity?n:0;
}
/* One line per thread that asked (NAV_STORES_THREAD rows for the probe): its id, name, role (walk: the MoveWorker, ui), the
 * counts, its first four callers (image offsets) with their counts. */
static size_t nst_rows(char *out,size_t capacity,uint64_t tick) {
    size_t at=0;
    for(unsigned i=0;i<NST_THREADS;i++) {
        const nst_slot *s=&nst_slots[i];if(!s->tid) continue;
        char callers[NST_CALLERS*28];size_t c=0;callers[0]=0;
        for(unsigned j=0;j<NST_CALLERS && s->caller_n[j];j++)
            c+=(size_t)snprintf(callers+c,sizeof(callers)-c,"%s%llx:%llu",j?",":"",(unsigned long long)s->caller[j],(unsigned long long)s->caller_n[j]);
        const DWORD tid=(DWORD)s->tid;
        const int n=snprintf(out+at,capacity-at,"NAV_STORES_THREAD tick=%llu thread=%lu name=%s role=%s stores=%llu held=%llu batched=%llu "
            "unbatched=%llu unknown=%llu first=%llu last=%llu callers=%s other=%llu\n",(unsigned long long)tick,(unsigned long)tid,s->name,
            tid==path_det_walk_thread?"walk":tid==ui_thread?"ui":"-",(unsigned long long)s->stores,(unsigned long long)s->held,
            (unsigned long long)s->batched,(unsigned long long)s->unbatched,(unsigned long long)s->unknown,(unsigned long long)s->first_tick,
            (unsigned long long)s->last_tick,c?callers:"-",(unsigned long long)s->caller_other);
        if(n<=0 || (size_t)n>=capacity-at) break;
        at+=(size_t)n;
    }
    return at;
}
/* gate.nav_refresh_watch_window(from,to): another window for an installed watch (native_gate_nav_refresh_watch_handover: the
 * probe's handover callback, the same tick on every client, sets H-N..H+N once H is known). */
static int nrw_window(double from,double to) {
    if(!nrw_watching || !isfinite(from) || !isfinite(to) || floor(from)!=from || floor(to)!=to || from<1 || to<from || to>1e9) return 0;
    nrw_from=(uint64_t)from;nrw_to=(uint64_t)to;return 1;
}
static int nrw_owned(void) {return !nrw_installed || (nrw_state()==1 && nrw_page_ok());}
static int nrw_check(void) {
    nrw_flush();
    if(InterlockedCompareExchange64(&nrw_failures,0,0)) return 0;
    if(!nrw_owned()) {nrw_stage="site_changed";InterlockedIncrement64(&nrw_failures);return 0;}
    return 1;
}
static void nrw_restore(void) {
    InterlockedExchange(&nlh_on,0);   /* the hold ends with the gate: every call runs as X4's own from here */
    InterlockedExchange(&nst_owner_on,0);InterlockedExchange(&nst_counting,0);
    if(!nrw_installed) return;
    if(nrw_state()!=1) {nrw_stage="restore_foreign";return;}
    if(nrw_switch(0)) {nrw_installed=0;nrw_restored=1;InterlockedExchange(&nrw_watching,0);nrw_stage="restored";if(nlh_stage[0]=='a') nlh_stage="restored";nrw_flush();}
    else nrw_stage="restore_busy";
}
static int nrw_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d restored=%d stage=%s window=%llu:%llu owner=%llx calls_ui=%lld calls_other=%lld refresh_ui=%lld refresh_other=%lld lost=%lld rows=%lld dropped=%lld failures=%lld",
        nrw_installed,nrw_restored,nrw_stage,(unsigned long long)nrw_from,(unsigned long long)nrw_to,(unsigned long long)nrw_owner_only,
        (long long)nrw_calls_ui,(long long)nrw_calls_other,
        (long long)nrw_refresh_ui,(long long)nrw_refresh_other,(long long)nrw_lost,(long long)nrw_rows,(long long)nrw_dropped,(long long)nrw_failures);
    return n>0 && (size_t)n<capacity?n:0;
}
