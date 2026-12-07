/* Gravidar 'shadow' (native_gate_gravidar_overlap = 'shadow', lockstep_gravidar.h): the gated Gravidar pass runs beside the
 * pathing pass, and the pathing pass sees every radar unit as it was when the Gravidar pass was published. That is what the
 * order 'after' gives (the pathing pass, then the Gravidar pass), without either pass waiting for the other.
 *
 * What X4 9.00 does [F, static; the pins below hold it]:
 *   - The pathing pass's one reader of radar units is the avoidance cache refresh 0xeaf660 (perf6's lookup census, 4 Dec:
 *     the only caller of the unit lookup 0x10b2dc0 inside the pathing pass). With the ID's bucket lock held
 *     (worker+0x88+(id&255)*0x28) it looks the unit up (0xeaf85b), skips it unless its slot 2 says active (0x9c980: mov al,1;
 *     a missing unit and a passive one take the same path, 0xeb03c6, which does not use the unit), and under the unit's lock
 *     (+0x18) reads its time +0xa8 and, when that differs from the cache's, copies its contacts +0x68..+0x70 (0x10ac970 reads
 *     nothing else of the unit).
 *   - The Gravidar pass writes those fields through the active unit's slot 7 (0x10acd70, hooked by gravidar_unit: the
 *     contact sets swapped and the times written under the unit's lock). It changes the unit an ID finds in one place: the
 *     sector scan's gather (0x10b37ba) makes a passive unit (0x10b2aa0) for an object whose node holds none or a retired
 *     one (+0x5c set), under the bucket lock, at the maker's create path 0x10b2b93. Nothing else of the pass writes them:
 *     retiring (slot 1 0x10ac3d0, through 0x10b2cd0) is called by game code (0x10b2820, 0x10b2d60), not by Run or the scan;
 *     the list apply's 0x10abc70 writes the unit's +0x10, +0x4c and +0x54 only.
 * So from the publish (the worker lock held over it, so the woken pass waits at Run's first lock until the window is open)
 * to the pathing join:
 *   - before slot 7 writes a unit, the unit's time and contacts are copied (copy on write, gravidar_unit);
 *   - before the gather puts a new unit in a node that holds an active one, that unit is copied and pinned as the ID's unit
 *     (copy on replace, a call at 0x10b2b93);
 *   - the refresh's lookup (0xeaf85b) takes the ID's unit as at the publish (the pinned one, else the node's) and, for an
 *     active one, returns this thread's stand-in unit holding the copy, copied now when the pass has not touched the unit
 *     yet (copy on read). A copy is always taken before the pass's first write to its unit (a writer files its copy before
 *     it writes; a reader keeps a copy filed before its own), so every reader of a window sees the same.
 * The copies live in a side table keyed by (ID, unit), emptied at the next window; the Gravidar pass's own reads are
 * unchanged. A copy that cannot be made stops the gate (gravidar_failures, reason 62). Status: GRAVIDAR_OVERLAP.
 * Watch (diagnostic, counted only): what the statics above rest on, checked live.
 *   - Census: the lookup's entry (0x10b2dc0, all 36 callers) jumps to gshadow_entry_hook, which runs X4's lookup through a
 *     trampoline (its first instruction, then on at +5; the refresh's own calls take the trampoline directly). Inside an
 *     open window, a lookup by any other caller on any thread but the Gravidar thread (told by its TLS slot 0) is counted
 *     by caller (9.00 RVA) and thread class, and whether it found an active unit: foreign= / foreign_active= / callers=.
 *     Such a reader reads a unit live, beside the pass (as 'pass' did). The active vtable is set only by its constructor
 *     0x10ac0c0, called only from 0x10b2820 after a lookup (0x10b2854): a unit made active, or retired (0x10b2820,
 *     0x10b2d60), inside a window shows here with its thread.
 *   - Verify: every GSHADOW_VERIFY_EVERY-th window, after the Gravidar join (both passes over), each unit copied on read
 *     only (no copy on write, before or after the window's close) that is still its ID's unit is read again and compared
 *     with its copy (time +0xa8, contacts): a difference is a writer the hooks miss (missed=, first ID). */
#define GSHADOW_READ_SITE 0xeaf85bu     /* E8 -> 0x10b2dc0 (worker, id), the bucket lock held; returns to 0xeaf860 */
#define GSHADOW_LOOKUP 0x10b2dc0u
#define GSHADOW_CREATE_SITE 0x10b2b93u  /* mov dword [rsp+0x20],0x10 opening the create path: rsi node, r13 worker, r14 object */
#define GSHADOW_ACTIVE_VT 0x2c67610u
#define GSHADOW_ALWAYS_TRUE 0x9c980u     /* the active unit's slot 2 */
#define GSHADOW_PAGE 0x1000u
#define GSHADOW_READ_STUB 0x00u          /* jmp [rip]: gshadow_lookup */
#define GSHADOW_CREATE_STUB 0x40u        /* called from the create site: gshadow_replacing(node's unit, worker, object) */
#define GSHADOW_CREATE_STUB_SIZE 39u
#define GSHADOW_ENTRY_STUB 0x80u         /* jmp [rip]: gshadow_entry_hook (the lookup's entry, the census) */
#define GSHADOW_TRAMPOLINE 0xa0u         /* mov [rsp+8],rbx; jmp [rip]: X4's lookup at +5 */
#define GSHADOW_CODE 0xc0u
#define GSHADOW_CENSUS 64u               /* power of two */
#define GSHADOW_VERIFY_EVERY 4u
#define GSHADOW_BUCKETS 16384u
#define GSHADOW_CHUNK (4u<<20)
#define GSHADOW_IDS_MAX (1u<<20)         /* contacts of one unit beyond this: refused (a damaged vector) */
typedef void *(*gshadow_lookup_fn)(void *,uint64_t);
typedef struct gshadow_entry {
    struct gshadow_entry *next;
    uint64_t id;void *unit;   /* a copy: (ID, unit); a pin: (ID, NULL), the unit in pinned */
    void *pinned;
    uint64_t count;double time[3];
    volatile LONG written;unsigned pad;   /* a copy on write took it, or the pass wrote the unit after the close */
    uint64_t ids[];
} gshadow_entry;
typedef struct {uint32_t gen,pad;gshadow_entry *head;} gshadow_bucket;
typedef struct gshadow_chunk {struct gshadow_chunk *next;size_t used,size,pad;} gshadow_chunk;   /* data from +32 */
_Static_assert(sizeof(gshadow_chunk)==32,"gshadow chunk header");
typedef struct {_Alignas(16) unsigned char unit[0xc0];int ready;} gshadow_standin_t;
static const unsigned char gshadow_create_original[8]={0xc7,0x44,0x24,0x20,0x10,0,0,0};
static const unsigned char gshadow_entry_head[5]={0x48,0x89,0x5c,0x24,0x08};   /* the lookup's first instruction: mov [rsp+8],rbx */
static gshadow_bucket *gshadow_table;
static uint32_t gshadow_gen;
static gshadow_chunk *gshadow_chunks,*gshadow_chunk_now;
static SRWLOCK gshadow_lock=SRWLOCK_INIT;
static volatile LONG gshadow_open,gshadow_active,gshadow_patched;
static int gshadow_installed,gshadow_restored;
static unsigned char *gshadow_page;
static unsigned char *gshadow_read_at,*gshadow_create_at,*gshadow_entry_at;   /* the sites in the running image (set before the first patch) */
static const char *gshadow_stage="off";
static gshadow_lookup_fn gshadow_original;   /* X4's lookup past the census: the trampoline (tests: a stand-in) */
static gshadow_lookup_fn gshadow_entry_next; /* what the census entry runs: the trampoline (tests: a stand-in) */
static void *gshadow_gthread;                /* the Gravidar thread's TLS slot 0 (gravidar_find_slot), NULL: not found */
typedef struct {volatile LONG64 key,calls,active;} gshadow_census_t;   /* key: (rva << 3 | thread class) + 1 */
static gshadow_census_t gshadow_census[GSHADOW_CENSUS];
static volatile LONG64 gshadow_entry_calls,gshadow_own,gshadow_foreign,gshadow_foreign_active,gshadow_census_full;
static uint64_t gshadow_verifies,gshadow_verified,gshadow_missed,gshadow_missed_id,gshadow_verify_us,gshadow_verify_gone;
static void *gshadow_active_vt;              /* X4's active unit vtable (tests: a stand-in) */
static uint64_t gshadow_windows,gshadow_entries,gshadow_ids,gshadow_max_entries,gshadow_max_ids,gshadow_chunk_count;
static volatile LONG64 gshadow_lookups,gshadow_shadowed,gshadow_cors,gshadow_cows,gshadow_replaced,gshadow_pins,gshadow_failures;
static _Thread_local gshadow_standin_t gshadow_standin;
static _Thread_local uint64_t *gshadow_scratch;
static _Thread_local size_t gshadow_scratch_cap;
static unsigned gshadow_slot(uint64_t id) {return (unsigned)((id*0x9e3779b97f4a7c15ULL)>>50);}
_Static_assert(GSHADOW_BUCKETS==1u<<14,"gshadow_slot takes 14 bits");
/* Bump allocation in reused 4 MB chunks (the exclusive lock held); NULL when out of memory. */
static void *gshadow_alloc(size_t bytes) {
    bytes=(bytes+15)&~(size_t)15;
    if(bytes>GSHADOW_CHUNK-sizeof(gshadow_chunk)) return NULL;
    gshadow_chunk *c=gshadow_chunk_now;
    if(!c || c->used+bytes>c->size) {
        gshadow_chunk *next=c?c->next:gshadow_chunks;
        if(!next) {
            next=VirtualAlloc(NULL,GSHADOW_CHUNK,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!next) return NULL;
            next->next=NULL;next->size=GSHADOW_CHUNK-sizeof(gshadow_chunk);
            if(c) c->next=next;else gshadow_chunks=next;
            ++gshadow_chunk_count;
        }
        next->used=0;gshadow_chunk_now=c=next;
    }
    void *p=(unsigned char*)c+sizeof(gshadow_chunk)+c->used;c->used+=bytes;return p;
}
/* Either lock held. */
static gshadow_entry *gshadow_find(uint64_t id,const void *unit) {
    const gshadow_bucket *b=&gshadow_table[gshadow_slot(id)];
    if(b->gen!=gshadow_gen) return NULL;
    for(gshadow_entry *e=b->head;e;e=e->next) if(e->id==id && e->unit==unit) return e;
    return NULL;
}
/* The exclusive lock held. */
static void gshadow_link(gshadow_entry *e) {
    gshadow_bucket *b=&gshadow_table[gshadow_slot(e->id)];
    if(b->gen!=gshadow_gen) {b->gen=gshadow_gen;b->head=NULL;}
    e->next=b->head;b->head=e;++gshadow_entries;
    if(gshadow_entries>gshadow_max_entries) gshadow_max_entries=gshadow_entries;
}
/* The unit's time and contacts, read under its own lock into this thread's scratch; 0 on a damaged vector or no memory. */
static int gshadow_capture(void *unit,double time[3],uint64_t *count) {
    unsigned char *u=unit;CRITICAL_SECTION *lock=(CRITICAL_SECTION*)(u+0x18);
    for(;;) {
        EnterCriticalSection(lock);
        const uint64_t *begin,*end;memcpy(&begin,u+0x68,8);memcpy(&end,u+0x70,8);
        const uintptr_t span=(uintptr_t)end-(uintptr_t)begin;
        if(end<begin || (!begin && end) || (span&7) || span/8>GSHADOW_IDS_MAX) {LeaveCriticalSection(lock);return 0;}
        const size_t n=span/8;
        if(n<=gshadow_scratch_cap) {
            memcpy(time,u+0xa8,24);if(n) memcpy(gshadow_scratch,begin,n*8);
            LeaveCriticalSection(lock);*count=n;return 1;
        }
        LeaveCriticalSection(lock);
        const size_t want=n+n/2+64;
        uint64_t *grown=gshadow_scratch?HeapReAlloc(GetProcessHeap(),0,gshadow_scratch,want*8):HeapAlloc(GetProcessHeap(),0,want*8);
        if(!grown) return 0;
        gshadow_scratch=grown;gshadow_scratch_cap=want;
    }
}
/* The window's copy of (id, unit): the one filed, else one taken now and filed unless another came first. NULL: no copy. */
static const gshadow_entry *gshadow_snap(uint64_t id,void *unit,volatile LONG64 *counter) {
    AcquireSRWLockShared(&gshadow_lock);gshadow_entry *e=gshadow_find(id,unit);ReleaseSRWLockShared(&gshadow_lock);
    if(e) return e;
    double time[3];uint64_t n=0;
    if(!gshadow_capture(unit,time,&n)) return NULL;
    AcquireSRWLockExclusive(&gshadow_lock);
    e=gshadow_find(id,unit);
    if(!e && (e=gshadow_alloc(sizeof(gshadow_entry)+n*8))) {
        e->id=id;e->unit=unit;e->pinned=NULL;e->count=n;memcpy(e->time,time,24);e->written=0;e->pad=0;if(n) memcpy(e->ids,gshadow_scratch,n*8);
        gshadow_link(e);gshadow_ids+=n;if(gshadow_ids>gshadow_max_ids) gshadow_max_ids=gshadow_ids;
        InterlockedIncrement64(counter);
    }
    ReleaseSRWLockExclusive(&gshadow_lock);
    return e;
}
/* The ID's unit at the window's start: kept by the first pin. */
static int gshadow_pin(uint64_t id,void *unit) {
    AcquireSRWLockExclusive(&gshadow_lock);
    gshadow_entry *e=gshadow_find(id,NULL);
    if(!e && (e=gshadow_alloc(sizeof(gshadow_entry)))) {
        e->id=id;e->unit=NULL;e->pinned=unit;e->count=0;memset(e->time,0,sizeof(e->time));e->written=0;e->pad=0;gshadow_link(e);InterlockedIncrement64(&gshadow_pins);
    }
    ReleaseSRWLockExclusive(&gshadow_lock);
    return e!=NULL;
}
/* A hook's way in: 1 inside an open window (the close waits for it to leave). */
static int gshadow_enter(void) {
    if(!*(volatile LONG*)&gshadow_open) return 0;
    InterlockedIncrement(&gshadow_active);
    if(InterlockedCompareExchange(&gshadow_open,0,0)) return 1;
    InterlockedDecrement(&gshadow_active);return 0;
}
static void gshadow_leave(void) {InterlockedDecrement(&gshadow_active);}
static void gshadow_fail(void) {InterlockedIncrement64(&gshadow_failures);InterlockedIncrement64(&gravidar_failures);}
/* The refresh's lookup (0xeaf85b; the bucket lock held by the caller). */
static void *gshadow_lookup(void *worker,uint64_t id) {
    gshadow_lookup_fn original=gshadow_original;
    if(!gshadow_enter()) return original(worker,id);
    InterlockedIncrement64(&gshadow_lookups);
    AcquireSRWLockShared(&gshadow_lock);
    const gshadow_entry *pin=gshadow_find(id,NULL);void *unit=pin?pin->pinned:NULL;
    ReleaseSRWLockShared(&gshadow_lock);
    if(!pin) unit=original(worker,id);
    /* A pinned unit was active when it was pinned and its copy was filed first (gshadow_replacing): it is not read again
     * (the node no longer holds it). */
    void *vt=pin?gshadow_active_vt:NULL;if(unit && !pin) memcpy(&vt,unit,8);
    if(!unit || vt!=gshadow_active_vt) {gshadow_leave();return unit;}   /* none or passive: the same path in the refresh */
    const gshadow_entry *e=gshadow_snap(id,unit,&gshadow_cors);
    if(!e) {gshadow_fail();gshadow_leave();return pin?NULL:unit;}
    gshadow_standin_t *s=&gshadow_standin;
    if(!s->ready) {memset(s->unit,0,sizeof(s->unit));InitializeCriticalSection((CRITICAL_SECTION*)(s->unit+0x18));s->ready=1;}
    const uint64_t *begin=e->ids,*end=e->ids+e->count;
    memcpy(s->unit,&vt,8);memcpy(s->unit+8,&id,8);memcpy(s->unit+0x68,&begin,8);memcpy(s->unit+0x70,&end,8);memcpy(s->unit+0x78,&end,8);
    memcpy(s->unit+0xa8,e->time,24);
    InterlockedIncrement64(&gshadow_shadowed);gshadow_leave();return s->unit;
}
/* The maker's create path (0x10b2b93; the bucket lock held): the node's active unit copied and pinned before it is replaced. */
static void gshadow_replacing(void *old,void *worker,void *object) {
    (void)worker;
    if(!old || !object || !gshadow_enter()) return;
    void *vt=NULL;memcpy(&vt,old,8);
    if(vt==gshadow_active_vt) {
        uint64_t id;memcpy(&id,(const unsigned char*)object+8,8);
        if(!gshadow_snap(id,old,&gshadow_replaced) || !gshadow_pin(id,old)) gshadow_fail();
    }
    gshadow_leave();
}
/* Slot 7 (gravidar_unit), before the unit is written. After the window's close (the pass goes on past the pathing join)
 * a copy of the unit is only marked written, for the verify. */
static volatile LONG gshadow_marking;   /* from a window's close to the next open: the verify's marks */
static void gshadow_mark(uint64_t id,void *unit) {
    AcquireSRWLockShared(&gshadow_lock);gshadow_entry *e=gshadow_find(id,unit);if(e) InterlockedExchange(&e->written,1);
    ReleaseSRWLockShared(&gshadow_lock);
}
static void gshadow_cow(void *unit) {
    uint64_t id;memcpy(&id,(const unsigned char*)unit+8,8);
    if(!gshadow_enter()) {if(*(volatile LONG*)&gshadow_marking) gshadow_mark(id,unit);return;}
    const gshadow_entry *e=gshadow_snap(id,unit,&gshadow_cows);
    if(!e) gshadow_fail();else InterlockedExchange(&((gshadow_entry*)e)->written,1);
    gshadow_leave();
}
/* At the publish, the Gravidar thread held at Run's first lock: a new, empty table. */
static void gshadow_window_open(void) {
    if(!gshadow_installed) return;
    InterlockedExchange(&gshadow_marking,0);
    AcquireSRWLockExclusive(&gshadow_lock);
    if(!++gshadow_gen) gshadow_gen=1;
    gshadow_chunk_now=NULL;gshadow_entries=gshadow_ids=0;
    ReleaseSRWLockExclusive(&gshadow_lock);
    ++gshadow_windows;InterlockedExchange(&gshadow_open,1);
}
/* At the pathing join (gravidar_hold_end): no reader is left; the hooks pass through once those inside have left. */
static void gshadow_window_close(void) {
    if(!*(volatile LONG*)&gshadow_open) return;
    InterlockedExchange(&gshadow_marking,1);   /* before the close: a write after it is marked */
    InterlockedExchange(&gshadow_open,0);
    for(unsigned spins=0;InterlockedCompareExchange(&gshadow_active,0,0);spins++) {if(spins<4096) YieldProcessor();else SwitchToThread();}
}
/* The census (an open window): a lookup by another caller than the refresh, on another thread than the Gravidar thread. */
static int gshadow_on_gthread(void) {
    if(!gshadow_gthread) return 0;
    void **slots=(void**)__readgsqword(0x58);
    return slots && slots[0]==gshadow_gthread;
}
static void gshadow_note(uintptr_t caller,const void *unit) {
    InterlockedIncrement64(&gshadow_entry_calls);
    if(gshadow_on_gthread()) {InterlockedIncrement64(&gshadow_own);return;}
    void *vt=NULL;if(unit) memcpy(&vt,unit,8);
    const int active=unit && vt==gshadow_active_vt;
    InterlockedIncrement64(&gshadow_foreign);if(active) InterlockedIncrement64(&gshadow_foreign_active);
    const uint64_t rva=image && caller>=(uintptr_t)image && caller<(uintptr_t)X4P(0x6fa9000u)?(uint64_t)X4R(caller):0xffffffffu;
    const LONG64 key=(LONG64)((rva<<3)|path_thread_class())+1;
    unsigned h=(unsigned)((rva*0x9e3779b1u)>>7)&(GSHADOW_CENSUS-1u);
    for(unsigned probe=0;probe<GSHADOW_CENSUS;probe++,h=(h+1u)&(GSHADOW_CENSUS-1u)) {
        const LONG64 seen=InterlockedCompareExchange64(&gshadow_census[h].key,key,0);
        if(seen==0 || seen==key) {InterlockedIncrement64(&gshadow_census[h].calls);if(active) InterlockedIncrement64(&gshadow_census[h].active);return;}
    }
    InterlockedIncrement64(&gshadow_census_full);
}
/* The lookup's entry (jumped to from 0x10b2dc0: X4's caller's return address is this function's). */
static __attribute__((noinline)) void *gshadow_entry_hook(void *worker,uint64_t id) {
    const uintptr_t caller=(uintptr_t)__builtin_return_address(0);
    void *unit=gshadow_entry_next(worker,id);
    if(*(volatile LONG*)&gshadow_open) gshadow_note(caller,unit);
    return unit;
}
/* After the Gravidar join (MoveWorker; both passes over, the next window not open): each copy on read only whose unit is
 * still its ID's unit, read again and compared. */
static void gshadow_verify(void *worker) {
    if(!gshadow_installed || !worker || !gshadow_windows || gshadow_windows%GSHADOW_VERIFY_EVERY || *(volatile LONG*)&gshadow_open) return;
    LARGE_INTEGER a,b,f;QueryPerformanceCounter(&a);++gshadow_verifies;
    AcquireSRWLockShared(&gshadow_lock);
    for(unsigned i=0;i<GSHADOW_BUCKETS;i++) {
        const gshadow_bucket *bucket=&gshadow_table[i];if(bucket->gen!=gshadow_gen) continue;
        for(const gshadow_entry *e=bucket->head;e;e=e->next) {
            if(!e->unit || e->written || gshadow_find(e->id,NULL)) continue;   /* written, or replaced (pinned) */
            if(gshadow_original(worker,e->id)!=e->unit) {++gshadow_verify_gone;continue;}
            double time[3];uint64_t n=0;
            if(!gshadow_capture(e->unit,time,&n)) {++gshadow_missed;if(!gshadow_missed_id) gshadow_missed_id=e->id;continue;}
            ++gshadow_verified;
            if(n!=e->count || memcmp(time,e->time,8) || (n && memcmp(gshadow_scratch,e->ids,n*8))) {++gshadow_missed;if(!gshadow_missed_id) gshadow_missed_id=e->id;}
        }
    }
    ReleaseSRWLockShared(&gshadow_lock);
    QueryPerformanceCounter(&b);QueryPerformanceFrequency(&f);
    if(f.QuadPart) gshadow_verify_us+=(uint64_t)((b.QuadPart-a.QuadPart)*1000000/f.QuadPart);
}
/* The stub page: the lookup's jump, the create path's call (its frame described for the unwinder). */
static void gshadow_code(unsigned char *out) {
    memset(out,0xcc,GSHADOW_CODE);
    static const unsigned char jump[6]={0xff,0x25,0,0,0,0};
    void *read=(void*)gshadow_lookup,*replacing=(void*)gshadow_replacing;
    memcpy(out+GSHADOW_READ_STUB,jump,6);memcpy(out+GSHADOW_READ_STUB+6,&read,8);
    /* sub rsp,0x28; mov rcx,[rsi+0x28]; mov rdx,r13; mov r8,r14; mov rax,imm64 */
    static const unsigned char head[16]={0x48,0x83,0xec,0x28,0x48,0x8b,0x4e,0x28,0x4c,0x89,0xea,0x4d,0x89,0xf0,0x48,0xb8};
    /* call rax; add rsp,0x28; mov dword [rsp+0x28],0x10 (the displaced instruction, in the maker's frame); ret */
    static const unsigned char tail[15]={0xff,0xd0,0x48,0x83,0xc4,0x28,0xc7,0x44,0x24,0x28,0x10,0,0,0,0xc3};
    unsigned char *c=out+GSHADOW_CREATE_STUB;memcpy(c,head,16);memcpy(c+16,&replacing,8);memcpy(c+24,tail,15);
    void *entry=(void*)gshadow_entry_hook,*back=X4P(GSHADOW_LOOKUP)+5;
    memcpy(out+GSHADOW_ENTRY_STUB,jump,6);memcpy(out+GSHADOW_ENTRY_STUB+6,&entry,8);
    memcpy(out+GSHADOW_TRAMPOLINE,gshadow_entry_head,5);memcpy(out+GSHADOW_TRAMPOLINE+5,jump,6);memcpy(out+GSHADOW_TRAMPOLINE+11,&back,8);
}
_Static_assert(GSHADOW_CREATE_STUB+16+8+15==GSHADOW_CREATE_STUB+GSHADOW_CREATE_STUB_SIZE && GSHADOW_CREATE_STUB+GSHADOW_CREATE_STUB_SIZE<=GSHADOW_ENTRY_STUB &&
    GSHADOW_ENTRY_STUB+14<=GSHADOW_TRAMPOLINE && GSHADOW_TRAMPOLINE+19<=GSHADOW_CODE,"gshadow stub layout");
static int gshadow_page_ok(void) {unsigned char want[GSHADOW_CODE];if(!gshadow_page) return 0;gshadow_code(want);return !memcmp(gshadow_page,want,GSHADOW_CODE);}
static int gshadow_reach(const unsigned char *page) {
    const intptr_t a=(intptr_t)page-(intptr_t)(X4P(GSHADOW_READ_SITE)+5),b=(intptr_t)page-(intptr_t)(X4P(GSHADOW_CREATE_SITE)+5),
        c=(intptr_t)page-(intptr_t)(X4P(GSHADOW_LOOKUP)+5);
    return a>INT32_MIN+0x2000 && a<INT32_MAX-0x2000 && b>INT32_MIN+0x2000 && b<INT32_MAX-0x2000 && c>INT32_MIN+0x2000 && c<INT32_MAX-0x2000;
}
static unsigned char *gshadow_alloc_near(void) {
    const uintptr_t at=(uintptr_t)(X4P(GSHADOW_READ_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),GSHADOW_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            if(gshadow_reach(p)) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int gshadow_write_page(void) {
    DWORD old,ignored;
    if(!VirtualProtect(gshadow_page,GSHADOW_PAGE,PAGE_READWRITE,&old)) return 0;
    memset(gshadow_page,0xcc,GSHADOW_PAGE);gshadow_code(gshadow_page);
    if(!VirtualProtect(gshadow_page,GSHADOW_PAGE,PAGE_EXECUTE_READ,&ignored)) return 0;
    FlushInstructionCache(GetCurrentProcess(),gshadow_page,GSHADOW_PAGE);return 1;
}
static int gshadow_unwind_added;
static int gshadow_unwind(void) {
    if(gshadow_unwind_added) return 1;
    static const unwind_op_t ops[]={UNWIND_ALLOC(4,0x28)};
    if(!unwind_stub_add("gravidar_shadow create",gshadow_page+GSHADOW_CREATE_STUB,GSHADOW_CREATE_STUB_SIZE,0,ops,1)) return 0;
    gshadow_unwind_added=1;return 1;
}
static void gshadow_read_bytes(int ours,unsigned char out[4]) {
    const int32_t d=ours?(int32_t)((intptr_t)(gshadow_page+GSHADOW_READ_STUB)-(intptr_t)(X4P(GSHADOW_READ_SITE)+5)):X4D(GSHADOW_LOOKUP,GSHADOW_READ_SITE+5);
    memcpy(out,&d,4);
}
static void gshadow_create_bytes(int ours,unsigned char out[8]) {
    if(!ours) {memcpy(out,gshadow_create_original,8);return;}
    const int32_t d=(int32_t)((intptr_t)(gshadow_page+GSHADOW_CREATE_STUB)-(intptr_t)(X4P(GSHADOW_CREATE_SITE)+5));
    out[0]=0xe8;memcpy(out+1,&d,4);out[5]=0x0f;out[6]=0x1f;out[7]=0x00;   /* call; nop dword [rax] */
}
static void gshadow_entry_bytes(int ours,unsigned char out[5]) {
    if(!ours) {memcpy(out,gshadow_entry_head,5);return;}
    const int32_t d=(int32_t)((intptr_t)(gshadow_page+GSHADOW_ENTRY_STUB)-(intptr_t)(X4P(GSHADOW_LOOKUP)+5));
    out[0]=0xe9;memcpy(out+1,&d,4);   /* jmp */
}
/* 0: X4's bytes at the three sites; 1: ours at all three; -1: anything else. */
static int gshadow_sites_state(void) {
    unsigned char r[5],c[8],e[5],want_r[4],want_c[8],want_e[5];
    memcpy(r,X4P(GSHADOW_READ_SITE),5);memcpy(c,X4P(GSHADOW_CREATE_SITE),8);memcpy(e,X4P(GSHADOW_LOOKUP),5);
    if(r[0]!=0xe8) return -1;
    gshadow_read_bytes(0,want_r);gshadow_create_bytes(0,want_c);gshadow_entry_bytes(0,want_e);
    if(!memcmp(r+1,want_r,4) && !memcmp(c,want_c,8) && !memcmp(e,want_e,5)) return 0;
    if(!gshadow_page || !gshadow_reach(gshadow_page)) return -1;
    gshadow_read_bytes(1,want_r);gshadow_create_bytes(1,want_c);gshadow_entry_bytes(1,want_e);
    return !memcmp(r+1,want_r,4) && !memcmp(c,want_c,8) && !memcmp(e,want_e,5)?1:-1;
}
/* hash_ok and read_local see X4's bytes at the two sites (the refresh's pin 0xeaf660 and the maker's 0x10b2aa0 hold them). */
static int gshadow_overlaps(const void *source,size_t bytes) {
    if(!*(volatile LONG*)&gshadow_patched || !source || !bytes) return 0;
    const unsigned char *s=source;
    return (gshadow_read_at+1<s+bytes && gshadow_read_at+5>s) || (gshadow_create_at<s+bytes && gshadow_create_at+8>s) ||
        (gshadow_entry_at<s+bytes && gshadow_entry_at+5>s);
}
static void gshadow_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!gshadow_overlaps(source,bytes)) return;
    unsigned char r[4],c[8],e[5];gshadow_read_bytes(0,r);gshadow_create_bytes(0,c);gshadow_entry_bytes(0,e);
    const unsigned char *s=source;
    for(unsigned j=0;j<4;j++) {const unsigned char *p=gshadow_read_at+1+j;if(p>=s && p<s+bytes) ((unsigned char*)copy)[p-s]=r[j];}
    for(unsigned j=0;j<8;j++) {const unsigned char *p=gshadow_create_at+j;if(p>=s && p<s+bytes) ((unsigned char*)copy)[p-s]=c[j];}
    for(unsigned j=0;j<5;j++) {const unsigned char *p=gshadow_entry_at+j;if(p>=s && p<s+bytes) ((unsigned char*)copy)[p-s]=e[j];}
}
/* The code the copies stand on: the refresh (its lookup, slot 2 call, unit lock and reads), its contacts copy, the lookup,
 * the maker, the list apply's flag writer, and the scan with its list apply (gwide_pinned). Run, PublishResults and slot 7
 * are pinned by gravidar_install. */
static int gshadow_pinned(void) {
    return hash_ok(X4P(0xeaf660),3671,"36298ef739653940d9d234e26cd1250fac0fc0a700b5c85ca955ba685a3ba54b") &&
        hash_ok(X4P(0x10ac970),391,"ffcdf95f78eb05d0a4930ededcb31daa737ea807ca02d4cc57026c16a1f94f45") &&
        hash_ok(X4P(0x10b2dc0),181,"43ced4fa9f55c0b96d47b6f3252a10fe3fcf3c7d6b9d95042f242ff9d9671840") &&
        hash_ok(X4P(0x10b2aa0),555,"3a4635c46f9ca1a6aeb62d46cd02ceed6e7a9fa05b437e7cb80b3768928d3248") &&
        hash_ok(X4P(0x10abc70),1093,"500a4debc45a6fca1121f2ba69393931aa2e397f17955d278ecf0038da5b82d8") &&
        gwide_pinned();
}
/* The active unit's slot 2 (what the refresh calls on the stand-in): mov al,1; ret. */
static int gshadow_vtable_ok(void) {
    const unsigned char *slot2=NULL;memcpy(&slot2,X4P(GSHADOW_ACTIVE_VT)+0x10,8);
    return slot2==X4P(GSHADOW_ALWAYS_TRUE) && !memcmp(slot2,"\xb0\x01\xc3",3);
}
/* In: the census entry, the refresh's call, the create path; out in the reverse order. */
static int gshadow_patch(int ours) {
    unsigned char r0[4],r1[4],c0[8],c1[8],e0[5],e1[5];
    gshadow_read_bytes(0,r0);gshadow_read_bytes(1,r1);gshadow_create_bytes(0,c0);gshadow_create_bytes(1,c1);gshadow_entry_bytes(0,e0);gshadow_entry_bytes(1,e1);
    if(ours) {
        if(!view_cas_bytes(GSHADOW_LOOKUP,e0,e1,5)) return 0;
        if(!view_cas_bytes(GSHADOW_READ_SITE+1,r0,r1,4)) {view_cas_bytes(GSHADOW_LOOKUP,e1,e0,5);return 0;}
        if(!view_cas_bytes(GSHADOW_CREATE_SITE,c0,c1,8)) {view_cas_bytes(GSHADOW_READ_SITE+1,r1,r0,4);view_cas_bytes(GSHADOW_LOOKUP,e1,e0,5);return 0;}
        return 1;
    }
    return view_cas_bytes(GSHADOW_CREATE_SITE,c1,c0,8) && view_cas_bytes(GSHADOW_READ_SITE+1,r1,r0,4) && view_cas_bytes(GSHADOW_LOOKUP,e1,e0,5);
}
/* gravidar_overlap_arm('shadow'): before the first admitted frame, on the frame thread, with the Gravidar hooks in. */
static int gshadow_install(void) {
    if(gshadow_installed) return 1;
    if(!stats.active || stats.issued || GetCurrentThreadId()!=ui_thread) {gshadow_stage="late_or_thread";return 0;}
    if(!gravidar_unit_installed) {gshadow_stage="needs_gravidar";return 0;}
    if(gshadow_sites_state()!=0) {gshadow_stage="site";return 0;}
    if(!gshadow_pinned() || !gshadow_vtable_ok()) {gshadow_stage="pins";return 0;}
    if(!gshadow_table) gshadow_table=VirtualAlloc(NULL,GSHADOW_BUCKETS*sizeof(gshadow_bucket),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!gshadow_page) gshadow_page=gshadow_alloc_near();
    if(!gshadow_table || !gshadow_page) {gshadow_stage="memory";return 0;}
    if(!gshadow_write_page() || !gshadow_unwind()) {gshadow_stage="stub";return 0;}
    gshadow_original=gshadow_entry_next=(gshadow_lookup_fn)(void*)(gshadow_page+GSHADOW_TRAMPOLINE);gshadow_active_vt=X4P(GSHADOW_ACTIVE_VT);
    gshadow_read_at=X4P(GSHADOW_READ_SITE);gshadow_create_at=X4P(GSHADOW_CREATE_SITE);gshadow_entry_at=X4P(GSHADOW_LOOKUP);
    if(!gshadow_gthread) gshadow_gthread=gravidar_thread_slot?gravidar_thread_slot:gravidar_find_slot();   /* NULL: the Gravidar thread's own lookups count as foreign (gthread=0) */
    InterlockedExchange(&gshadow_patched,1);
    if(!gshadow_patch(1)) {InterlockedExchange(&gshadow_patched,0);gshadow_stage="cas";return 0;}
    gshadow_installed=1;gshadow_restored=0;gshadow_stage="armed";return 1;
}
static void gshadow_restore(void) {
    if(!gshadow_installed) return;
    gshadow_window_close();
    if(gshadow_sites_state()==1 && gshadow_patch(0)) {gshadow_installed=0;gshadow_restored=1;InterlockedExchange(&gshadow_patched,0);gshadow_stage="restored";}
}
static int gshadow_owned(void) {return !gshadow_installed || (gshadow_sites_state()==1 && gshadow_page_ok());}
static int gshadow_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity," shadow=%d windows=%llu lookups=%lld shadowed=%lld cors=%lld cows=%lld replaced=%lld pins=%lld "
        "max_entries=%llu max_ids=%llu chunks=%llu shadow_failures=%lld stage=%s entry_calls=%lld own=%lld gthread=%d foreign=%lld "
        "foreign_active=%lld census_full=%lld verifies=%llu verified=%llu gone=%llu missed=%llu missed_id=%llx verify_us=%llu callers=",
        gshadow_installed,(unsigned long long)gshadow_windows,
        (long long)gshadow_lookups,(long long)gshadow_shadowed,(long long)gshadow_cors,(long long)gshadow_cows,(long long)gshadow_replaced,
        (long long)gshadow_pins,(unsigned long long)gshadow_max_entries,(unsigned long long)gshadow_max_ids,(unsigned long long)gshadow_chunk_count,
        (long long)gshadow_failures,gshadow_stage,(long long)gshadow_entry_calls,(long long)gshadow_own,gshadow_gthread!=NULL,(long long)gshadow_foreign,
        (long long)gshadow_foreign_active,(long long)gshadow_census_full,(unsigned long long)gshadow_verifies,(unsigned long long)gshadow_verified,
        (unsigned long long)gshadow_verify_gone,(unsigned long long)gshadow_missed,(unsigned long long)gshadow_missed_id,(unsigned long long)gshadow_verify_us);
    if(n<=0 || (size_t)n>=capacity) return 0;
    /* the census: caller (9.00 RVA):thread class:calls:active, up to the room left */
    unsigned shown=0;
    for(unsigned i=0;i<GSHADOW_CENSUS;i++) {
        const LONG64 key=InterlockedCompareExchange64(&gshadow_census[i].key,0,0);if(!key) continue;
        const uint64_t k=(uint64_t)key-1;
        const int m=snprintf(out+n,capacity-(size_t)n,"%s%llx:%s:%lld:%lld",shown?",":"",(unsigned long long)(k>>3),path_thread_name((unsigned)(k&7)),
            (long long)gshadow_census[i].calls,(long long)gshadow_census[i].active);
        if(m<=0 || (size_t)m>=capacity-(size_t)n-1) break;
        n+=m;++shown;
    }
    if(!shown && (size_t)n+1<capacity) {out[n++]='-';out[n]=0;}
    return n;
}
