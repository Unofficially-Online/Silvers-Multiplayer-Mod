/* Every player's sector in every radar pass. DEFAULT OFF: native_gate_gravidar_players = true (Windows; every client of a
 * session alike; needs native_gate_gravidar_overlap = 'shadow' and the view points).
 *
 * X4's radar pass (Gravidar::Run 0x10ae0e0) scans the sector of the player in every pass and, of its other 152 sectors, a
 * tenth in turn (max(1, count/10), from a cursor). The player's is the entry +0x68d0 of the worker's sector list, which Update
 * 0x10b1810 takes from the one player object (g_Universe +0x230): player 1. A radar unit is due again 0.5 s plus a draw after
 * its last scan and is served by its sector's next scan, so a ship around player 1 looks around as soon as it is due, one
 * around player 2..N only at every tenth step. Read from a running two-player game on both clients (6 Dec, 35 Hz): player 1's
 * sector scanned every 0.029 s, every other sector read every 0.286 s; a unit's contacts (and the event_gravidar_has_scanned that
 * wakes fight scripts) renewed every 1.03-1.06 s around player 1 and every 1.17 s elsewhere, always on that coarse clock.
 *
 * Here each pass scans, after player 1's sector, the sector of every other latched view point (lockstep_view_points.h: the
 * players' ships, the same on every client) in slot order, each sector once, by X4's own block for the player's entry; the turn
 * of the other sectors leaves those out as X4's leaves out player 1's, and its cursor moves as ever.
 *  - gplay_kick (MoveWorker, the publish of 'shadow' just made, the worker's ready lock held, so the woken pass waits; the
 *    sector list in its portable order): X4's own +0x68d0 and the list indices of the others into gplay_state.
 *  - The pass, where it turns from the player's entry to the others (0x10aefd5, a ten-byte constant load): while an index is
 *    left, it becomes +0x68d0 and the block for the player's entry (0x10aef3a) runs again; then X4's index is put back.
 *  - The pass, at each sector of the turn (0x10af001, the test against +0x68d0): the listed indices are left out too.
 *  - gplay_done (MoveWorker, after the radar join): nothing listed. A pass the gate did not kick finds nothing listed.
 * Two jumps into stubs on a private page, without a call (no frame of theirs is ever on the stack). Run pinned; the sites written with every
 * other thread suspended and none inside; their bytes checked at every gate tick (with lockstep_gravidar_shadow.h's: the gate
 * stops when another has them). Status GRAVIDAR_PLAYERS: passes=, extra= (sectors scanned besides player 1's, summed), last= (in
 * the last pass), shared= (view points in a sector already listed or player 1's), nowhere= (a view point in no listed
 * sector), wait_on=/wait_off= (the radar join's wait in us / passes, with extra sectors and without), list= (the hash of the sectors' portable keys, comparable between the clients). */
#define GPLAY_RUN 0x10ae0e0u
#define GPLAY_RUN_SIZE 4686u
#define GPLAY_RUN_SHA "7fdbcc2998badaec41dea9b363938be23b24be94c881eb74c203cfd899be342c"
#define GPLAY_BLOCK 0x10aef3au        /* the player's entry: mov rdx,[r12+0x68d0] .. */
#define GPLAY_MORE 0x10aefd5u         /* after it, ecx = 1: mov rax,0xcccccccccccccccd (10 bytes) */
#define GPLAY_MORE_SIZE 10u
#define GPLAY_TURN 0x10af001u         /* the turn's loop: cmp r15,[r12+0x68d0] (8 bytes); je GPLAY_NEXT (6) */
#define GPLAY_TURN_SIZE 14u
#define GPLAY_NEXT 0x10af101u
#define GPLAY_W_LIST 0x68b8u          /* the worker's sector records {begin, end}, 0x20 bytes, [0] the sector */
#define GPLAY_W_ENTRY 0x68d0u
#define GPLAY_MAX 32u
#define GPLAY_STUB_TURN 0x80u
#define GPLAY_CODE 0x100u
typedef struct {volatile uint32_t count,pos;uint64_t own,index[GPLAY_MAX];} gplay_table;
static gplay_table gplay_state;
static int gplay_installed,gplay_restored;static volatile LONG gplay_any;
static unsigned char *gplay_page,gplay_original[2][GPLAY_TURN_SIZE],gplay_patched[2][GPLAY_TURN_SIZE];
static const struct {uint32_t rva,size;} gplay_sites[2]={{GPLAY_MORE,GPLAY_MORE_SIZE},{GPLAY_TURN,GPLAY_TURN_SIZE}};
static const unsigned char gplay_expect_more[GPLAY_MORE_SIZE]={0x48,0xb8,0xcd,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc};
static const unsigned char gplay_expect_turn[10]={0x4d,0x3b,0xbc,0x24,0xd0,0x68,0x00,0x00,0x0f,0x84};
static uint64_t gplay_passes,gplay_extra,gplay_shared,gplay_nowhere,gplay_failures,gplay_list;static unsigned gplay_last;
static const char *gplay_stage="idle";
static unsigned gplay_every;static uint64_t gplay_wait_us[2],gplay_wait_n[2];   /* test: native_gate_gravidar_players_test */
static void *(*gplay_sector_test)(unsigned point);static unsigned gplay_points_test;   /* tests only: the view points' sectors */
/* ---- the pass's list ---- */
static void *gplay_sector(unsigned point) {
    if(gplay_sector_test) return gplay_sector_test(point);
    uint64_t id=0;void *object=view_points[point];
    return object && read_local((unsigned char*)object+8,&id,8) && id && id==view_ids[point]?rc_ancestor(object,0x58):NULL;
}
/* The list indices of the sectors of players 2..N into out (slot order, each once, player 1's own left out). counts: 1 for the
 * pass itself (the counters and the hash of their keys). */
static unsigned gplay_indices(unsigned char *worker,uint64_t out[GPLAY_MAX],uint64_t *own_index,int counts) {
    unsigned char **begin,**end;uint64_t own;unsigned n=0;uint64_t hash=0xcbf29ce484222325ULL;
    memcpy(&begin,worker+GPLAY_W_LIST,8);memcpy(&end,worker+GPLAY_W_LIST+8,8);memcpy(&own,worker+GPLAY_W_ENTRY,8);
    const uint64_t records=begin && end>begin?(uint64_t)(end-begin)/4u:0;
    const unsigned points=gplay_sector_test?gplay_points_test:view_latched?view_count:0;
    for(unsigned p=0;p<points && p<VIEW_MAX && n<GPLAY_MAX;p++) {
        void *sector=gplay_sector(p);uint64_t at=0;int listed=0;
        while(sector && at<records && begin[at*4u]!=sector) ++at;
        if(!sector || at>=records) {gplay_nowhere+=counts!=0;continue;}
        for(unsigned k=0;k<n;k++) if(out[k]==at) listed=1;
        if(at==own || listed) {gplay_shared+=counts!=0;continue;}
        out[n++]=at;
        if(counts && !gplay_sector_test) {uint64_t id=0;read_local((unsigned char*)sector+8,&id,8);hash=(hash^world_identity_portable(id))*0x100000001b3ULL;}
    }
    if(counts) gplay_list=hash;
    *own_index=own;return n;
}
static void gplay_kick(void *worker_pointer) {
    if(!gplay_installed) return;
    uint64_t own;gplay_state.count=0;
    unsigned n=gplay_indices(worker_pointer,gplay_state.index,&own,1);
    /* native_gate_gravidar_players_test = N (a measurement; every client alike): on for N ticks, off for N. */
    if(gplay_every && (stats.issued/gplay_every)&1u) n=0;
    gplay_state.own=own;gplay_state.pos=0;MemoryBarrier();gplay_state.count=n;
    ++gplay_passes;gplay_extra+=n;gplay_last=n;
}
/* ---- native_gate_gravidar_scanned: the zone sort of the sectors this pass scans alone ----
 * lockstep_gravidar_wide.h puts the zones of every sector in a portable order for the pass and back after it (0.87 ms a step of
 * the MoveWorker in a battle, 6 Dec: cache misses over ~2,500 zones). The pass reads the zone groups in its sector scan
 * 0x10b34c0 alone, which Run calls from two places: for the player's entry +0x68d0 (and, with the module above, the other
 * players'), and for max(1, count/10) entries from the cursor. Both are known at the sort: the list stands in the pass's order,
 * the pass waits for the ready lock, and lockstep_ai_schedule.h has just checked the cursor. The others keep X4's order, which
 * nobody reads meanwhile. Marking too many changes nothing; a step whose cursor is not known sorts every sector (all=). The same
 * simulation, so a client's own choice; GRAVIDAR_WIDE's order= then covers the scanned sectors. */
static void gturn_restore(void);   /* lockstep_gravidar_turn.h */
static int gscan_on;static uint64_t gscan_steps,gscan_sorted,gscan_all;
static int gscan_marks(unsigned char *worker,unsigned count,unsigned char *marks) {
    uint64_t cursor=0,own,others[GPLAY_MAX];unsigned sorted=0;
    if(!gscan_on) return 0;
    if(!count || !ai_sched_armed || !ai_sched_admitted || !ai_sched_pending || !(ai_sched_mask&AI_SCHED_GRAVIDAR) || worker!=ai_sched_worker ||
       ai_sched_sample_tick!=stats.issued || !ai_sched_slot || !read_local((const void*)ai_sched_slot,&cursor,8) || cursor!=ai_sched_cursor) {++gscan_all;return 0;}
    memset(marks,0,count);
    for(uint64_t left=ai_sched_step(count);left;left--) {   /* Run's turn 0x10af001..0x10af113: an entry past the list is skipped */
        if(cursor<count) marks[cursor]=1;
        cursor=cursor+1<count?cursor+1:0;
    }
    const unsigned n=gplay_installed?gplay_indices(worker,others,&own,0):0;
    memcpy(&own,worker+GPLAY_W_ENTRY,8);if(own<count) marks[own]=1;
    for(unsigned k=0;k<n;k++) if(others[k]<count) marks[others[k]]=1;
    for(unsigned i=0;i<count;i++) sorted+=marks[i];
    ++gscan_steps;gscan_sorted+=sorted;return 1;
}
/* gate.gravidar_scanned(): the UI thread before the first admitted frame. */
static int gscan_arm(void) {
    if(!stats.active || stats.issued || GetCurrentThreadId()!=ui_thread || !hash_ok(X4P(GPLAY_RUN),GPLAY_RUN_SIZE,GPLAY_RUN_SHA)) return 0;
    gscan_on=1;gwide_scan_marks=gscan_marks;return 1;
}
static int gscan_status(char *out,size_t capacity) {   /* the tail of GRAVIDAR_OVERLAP */
    if(!gscan_on && !ai_sched_turn) return 0;
    const int n=snprintf(out,capacity," scanned=%llu/%llu/%llu turn=%llu",(unsigned long long)gscan_steps,(unsigned long long)gscan_sorted,(unsigned long long)gscan_all,(unsigned long long)ai_sched_divisor);
    return n>0 && (size_t)n<capacity?n:-1;
}
static void gplay_done(void) {   /* after the radar join: its wait, by whether the pass had extra sectors */
    const unsigned on=gplay_state.count!=0;gplay_wait_us[on]+=gravidar_overlap_wait_us;++gplay_wait_n[on];gplay_state.count=0;
}
/* ---- the stubs ---- */
static unsigned gplay_put(unsigned char *out,unsigned at,const void *bytes,unsigned n) {memcpy(out+at,bytes,n);return at+n;}
static unsigned gplay_jump(unsigned char *out,unsigned at,const void *target) {
    static const unsigned char jump[6]={0xff,0x25,0,0,0,0};at=gplay_put(out,at,jump,6);return gplay_put(out,at,&target,8);
}
static void gplay_code(unsigned char out[GPLAY_CODE]) {
    static const unsigned char entry_store[8]={0x49,0x89,0x94,0x24,0xd0,0x68,0x00,0x00};   /* mov [r12+0x68d0],rdx */
    static const unsigned char state_load[2]={0x48,0xb8};                                  /* mov rax,imm64 */
    const gplay_table *state=&gplay_state;unsigned a,b,fix;
    memset(out,0xcc,GPLAY_CODE);
    /* GPLAY_MORE: rax, rcx, rdx are free here (X4 loads rax now, ecx before it, rdx by the mul after it). */
    a=gplay_put(out,0,state_load,2);a=gplay_put(out,a,&state,8);
    a=gplay_put(out,a,"\x8b\x48\x04",3);                  /* mov ecx,[rax+4]: pos */
    a=gplay_put(out,a,"\x3b\x08",2);                      /* cmp ecx,[rax]: count */
    a=gplay_put(out,a,"\x73\x00",2);fix=a;                 /* jae done */
    a=gplay_put(out,a,"\xff\x40\x04",3);                  /* inc dword [rax+4] */
    a=gplay_put(out,a,"\x48\x8b\x54\xc8\x10",5);          /* mov rdx,[rax+rcx*8+0x10]: index[pos] */
    a=gplay_put(out,a,entry_store,8);
    a=gplay_jump(out,a,X4P(GPLAY_BLOCK));
    out[fix-1]=(unsigned char)(a-fix);                       /* done: */
    a=gplay_put(out,a,"\x83\x38\x00",3);                  /* cmp dword [rax],0: nothing was listed, +0x68d0 is X4's */
    a=gplay_put(out,a,"\x74\x0c",2);                      /* je over the two moves */
    a=gplay_put(out,a,"\x48\x8b\x50\x08",4);              /* mov rdx,[rax+8]: own */
    a=gplay_put(out,a,entry_store,8);
    a=gplay_put(out,a,"\xb9\x01\x00\x00\x00",5);          /* mov ecx,1 */
    a=gplay_put(out,a,gplay_expect_more,GPLAY_MORE_SIZE);    /* X4's load */
    a=gplay_jump(out,a,X4P(GPLAY_MORE)+GPLAY_MORE_SIZE);
    /* GPLAY_TURN: rax, rcx are free (the scan's arguments are loaded after it). */
    b=GPLAY_STUB_TURN;
    b=gplay_put(out,b,gplay_expect_turn,8);                  /* cmp r15,[r12+0x68d0] */
    b=gplay_put(out,b,"\x74\x00",2);const unsigned own=b;  /* je next */
    b=gplay_put(out,b,state_load,2);b=gplay_put(out,b,&state,8);
    b=gplay_put(out,b,"\x8b\x08",2);                      /* mov ecx,[rax] */
    const unsigned loop=b;
    b=gplay_put(out,b,"\x85\xc9",2);                      /* test ecx,ecx */
    b=gplay_put(out,b,"\x74\x00",2);const unsigned scan=b; /* je scan */
    b=gplay_put(out,b,"\xff\xc9",2);                      /* dec ecx */
    b=gplay_put(out,b,"\x4c\x3b\x7c\xc8\x10",5);          /* cmp r15,[rax+rcx*8+0x10] */
    b=gplay_put(out,b,"\x75\x00",2);out[b-1]=(unsigned char)(loop-b);   /* jne loop */
    out[own-1]=(unsigned char)(b-own);                       /* next: */
    b=gplay_jump(out,b,X4P(GPLAY_NEXT));
    out[scan-1]=(unsigned char)(b-scan);                     /* scan: */
    b=gplay_jump(out,b,X4P(GPLAY_TURN)+GPLAY_TURN_SIZE);
    (void)a;
}
static unsigned char *gplay_page_near(void) {
    const uintptr_t at=(uintptr_t)(X4P(GPLAY_MORE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(GPLAY_MORE));DWORD old;
            if(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000) {
                memset(p,0xcc,0x1000);gplay_code(p);
                if(VirtualProtect(p,0x1000,PAGE_EXECUTE_READ,&old) && FlushInstructionCache(GetCurrentProcess(),p,0x1000)) return p;
            }
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* ---- the sites ---- */
static int gplay_prepare(void) {
    for(unsigned s=0;s<2;s++) {
        unsigned char *at=X4P(gplay_sites[s].rva);const unsigned n=gplay_sites[s].size;
        memcpy(gplay_original[s],at,n);memset(gplay_patched[s],0x90,sizeof(gplay_patched[s]));
        const int32_t rel=(int32_t)((intptr_t)(gplay_page+(s?GPLAY_STUB_TURN:0))-(intptr_t)(at+5));
        gplay_patched[s][0]=0xe9;memcpy(gplay_patched[s]+1,&rel,4);
    }
    int32_t next;memcpy(&next,gplay_original[1]+10,4);
    return !memcmp(gplay_original[0],gplay_expect_more,GPLAY_MORE_SIZE) && !memcmp(gplay_original[1],gplay_expect_turn,10) &&
        X4P(GPLAY_TURN)+GPLAY_TURN_SIZE+next==X4P(GPLAY_NEXT);
}
static int gplay_switch(unsigned char from[2][GPLAY_TURN_SIZE],unsigned char to[2][GPLAY_TURN_SIZE]) {
    for(unsigned attempt=0;attempt<200;attempt++) {
        if(!pmath_freeze()) return 0;
        int clear=1,ok=1;
        for(unsigned t=0;t<pmath_frozen_count && clear;t++) {
            CONTEXT c;memset(&c,0,sizeof(c));c.ContextFlags=CONTEXT_CONTROL;
            if(!GetThreadContext(pmath_frozen[t],&c)) {clear=0;break;}
            for(unsigned s=0;s<2;s++) {
                const uintptr_t at=(uintptr_t)(X4P(gplay_sites[s].rva));
                if(c.Rip>at && c.Rip<at+gplay_sites[s].size) clear=0;
            }
            if(gplay_page && c.Rip>=(uintptr_t)gplay_page && c.Rip<(uintptr_t)gplay_page+GPLAY_CODE) clear=0;
        }
        if(!clear) {pmath_thaw();Sleep(1);continue;}
        for(unsigned s=0;s<2;s++) if(memcmp(X4P(gplay_sites[s].rva),from[s],gplay_sites[s].size)) ok=0;
        for(unsigned s=0;s<2 && ok;s++) {
            unsigned char *at=X4P(gplay_sites[s].rva);const unsigned n=gplay_sites[s].size;DWORD old,ignored;
            if(!VirtualProtect(at,n,PAGE_EXECUTE_READWRITE,&old)) {ok=0;break;}
            memcpy(at,to[s],n);VirtualProtect(at,n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),at,n);
        }
        pmath_thaw();return ok;
    }
    return 0;
}
static int gplay_overlaps(const void *source,size_t bytes) {
    if(!*(volatile LONG*)&gplay_any || !image || !source || !bytes) return 0;
    const unsigned char *p=source;
    for(unsigned s=0;s<2;s++) {const unsigned char *at=X4P(gplay_sites[s].rva);if(p<at+gplay_sites[s].size && p+bytes>at) return 1;}
    return 0;
}
static void gplay_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!*(volatile LONG*)&gplay_any || !image || !source || !bytes) return;
    const unsigned char *p=source;
    for(unsigned s=0;s<2;s++) {
        const unsigned char *at=X4P(gplay_sites[s].rva);const unsigned n=gplay_sites[s].size;
        if(p>=at+n || p+bytes<=at) continue;
        const size_t lo=at<p?(size_t)(p-at):0,hi=at+n>p+bytes?(size_t)(p+bytes-at):n;unsigned char *c=(unsigned char*)copy+(at+lo-p);
        if(!memcmp(c,gplay_patched[s]+lo,hi-lo)) memcpy(c,gplay_original[s]+lo,hi-lo);
    }
}
static int gplay_owned(void) {
    if(!gplay_installed) return 1;
    for(unsigned s=0;s<2;s++) if(memcmp(X4P(gplay_sites[s].rva),gplay_patched[s],gplay_sites[s].size)) return 0;
    return 1;
}
static void gplay_restore(void) {
    gscan_on=0;gwide_scan_marks=NULL;gturn_restore();
    if(!gplay_installed) return;
    gplay_state.count=0;
    if(!gplay_owned() || !gplay_switch(gplay_patched,gplay_original)) {gplay_stage="stuck";return;}
    InterlockedExchange(&gplay_any,0);gplay_installed=0;gplay_restored=1;gplay_stage="restored";
}
/* gate.gravidar_players(): the UI thread before the first admitted frame, after the radar pass's overlap is armed. */
static int gplay_arm(unsigned every) {
    if(gplay_installed) return stats.active && every==gplay_every;
    if(!stats.active || stats.issued || GetCurrentThreadId()!=ui_thread ||
       InterlockedCompareExchange(&gravidar_overlap,0,0)!=GRAVIDAR_OVERLAP_SHADOW) {gplay_stage="state";return 0;}
    if(!hash_ok(X4P(GPLAY_RUN),GPLAY_RUN_SIZE,GPLAY_RUN_SHA)) {gplay_stage="pins";return 0;}
    if(!gplay_page) gplay_page=gplay_page_near();
    if(!gplay_page || !gplay_prepare()) {gplay_stage="sites";return 0;}
    gplay_state.count=0;InterlockedExchange(&gplay_any,1);
    if(!gplay_switch(gplay_original,gplay_patched)) {InterlockedExchange(&gplay_any,0);gplay_stage="busy";return 0;}
    gplay_every=every;gplay_installed=1;gplay_restored=0;gplay_stage="armed";return 1;
}
static int gplay_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d passes=%llu extra=%llu last=%u shared=%llu nowhere=%llu list=%016llx wait_on=%llu/%llu wait_off=%llu/%llu restored=%d stage=%s failures=%llu",
        gplay_installed,(unsigned long long)gplay_passes,(unsigned long long)gplay_extra,gplay_last,(unsigned long long)gplay_shared,
        (unsigned long long)gplay_nowhere,(unsigned long long)gplay_list,
        (unsigned long long)gplay_wait_us[1],(unsigned long long)gplay_wait_n[1],(unsigned long long)gplay_wait_us[0],(unsigned long long)gplay_wait_n[0],gplay_restored,gplay_stage,(unsigned long long)gplay_failures);
    return n>0 && (size_t)n<capacity?n:0;
}
