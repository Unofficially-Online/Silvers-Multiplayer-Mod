/* Code pages keep the right to run while the gate writes them (gate.code_protect_status; the probe's CODE_PROTECT_STOP).
 *
 * The gate's installers make pages writable while other threads may run code there: X4's code pages (sites written by
 * CAS) and the gate's own stub pages, where a new stub is written next to stubs that threads already run (pslot_page:
 * 26 writers in 12 files). A thread that enters a page while it cannot run code takes an execute fault.
 * (The 4 Dec u4b teardown crash, called from 0x108793c, was not one: its target lay outside the image, the torn split
 * call that lockstep_nav_mesh.h's nmesh_split_cas now rewrites behind a jump to itself.)
 *
 * Two ways to get there, both closed here:
 *   - a writer asks for PAGE_READWRITE on a page that runs code: the page cannot run until the writer puts the old
 *     protection back, and any thread that enters it meanwhile faults;
 *   - two writers on one page, each "make it writable, write, put back what was there": the first to finish puts back
 *     the protection it saw while the other one still writes (a write fault), and the second puts back the protection
 *     it saw, which was the first one's temporary one (the page stays as the first writer left it: for good, if that
 *     was PAGE_READWRITE).
 *
 * Every VirtualProtect written in the gate's sources goes through code_protect() (the macro at the end, defined after
 * the system headers like lockstep_mem_count.h's, so calls and the function's value both reach it). One lock for the
 * process; for each page of the range that can run code (its protection has an execute right, or a writer holds it):
 *   - nothing takes the right to run away: PAGE_READWRITE becomes PAGE_EXECUTE_READWRITE, PAGE_WRITECOPY
 *     PAGE_EXECUTE_WRITECOPY, PAGE_READONLY PAGE_EXECUTE_READ (raised=, the first pages and callers kept);
 *   - writers are counted per page: the first one records the page's protection and makes the page writable, a later
 *     one finds it writable and is told the recorded protection as its old one, and only the last one to leave puts a
 *     protection back (theirs, with the right to run). A request without a write right is a writer leaving; if the
 *     system refuses the last one's, the page is no longer counted (still writable and runnable), so the writer's
 *     retries (world values, rotation: open again, then put back) find it as it is and are not counted twice.
 * A page that cannot run code (a vtable in .rdata, a stub page still being filled, a data page) and the deliberate traps
 * (PAGE_NOACCESS, PAGE_GUARD) get the call as written. pmath_freeze takes the lock before it suspends the other threads
 * (and pmath_thaw leaves it), so no suspended thread holds it while the freezer writes; the lock is the owner's again
 * (counted) inside. */
#ifndef LOCKSTEP_CODE_PROTECT_H
#define LOCKSTEP_CODE_PROTECT_H

#define CPROT_PAGES 4096u     /* pages held by writers at once (the coverage window keeps up to 2048 open) */
#define CPROT_KEPT 4u         /* raised requests remembered */
#define CPROT_RUN (PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)
#define CPROT_WRITE (PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)
typedef struct {uintptr_t page;DWORD original;unsigned writers;} cprot_page;
static cprot_page cprot_pages[CPROT_PAGES];
static unsigned cprot_count,cprot_max_writers;
static SRWLOCK cprot_lock=SRWLOCK_INIT;
static volatile DWORD cprot_owner;
static unsigned cprot_depth;
static volatile LONG64 cprot_calls,cprot_passed,cprot_opened,cprot_joined,cprot_left,cprot_closed,cprot_raised,cprot_untracked,
    cprot_failed;
static uintptr_t cprot_raised_page[CPROT_KEPT],cprot_raised_by[CPROT_KEPT];

static void cprot_enter(void) {
    const DWORD self=GetCurrentThreadId();
    if(cprot_owner==self) {++cprot_depth;return;}
    AcquireSRWLockExclusive(&cprot_lock);cprot_owner=self;cprot_depth=1;
}
static void cprot_leave(void) {
    if(--cprot_depth) return;
    cprot_owner=0;ReleaseSRWLockExclusive(&cprot_lock);
}
static DWORD cprot_runs(DWORD protect) {return protect&CPROT_RUN;}
static DWORD cprot_writes(DWORD protect) {return protect&CPROT_WRITE;}
/* The same access with the right to run (the modifier bits kept). */
static DWORD cprot_with_run(DWORD protect) {
    const DWORD access=protect&0xffu,rest=protect&~0xffu;
    return rest|(access==PAGE_READWRITE?PAGE_EXECUTE_READWRITE:access==PAGE_WRITECOPY?PAGE_EXECUTE_WRITECOPY:
                 access==PAGE_READONLY?PAGE_EXECUTE_READ:access);
}
static cprot_page *cprot_find(uintptr_t page) {
    for(unsigned i=0;i<cprot_count;i++) if(cprot_pages[i].page==page) return &cprot_pages[i];
    return NULL;
}
static void cprot_drop(cprot_page *e) {*e=cprot_pages[--cprot_count];}
/* 1 when a page of [first, last] can run code or is held by a writer; 0 none; -1 a page is not committed. */
static int cprot_any_runs(uintptr_t first,uintptr_t last) {
    for(uintptr_t page=first;;) {
        MEMORY_BASIC_INFORMATION m;
        if(VirtualQuery((const void*)page,&m,sizeof(m))!=sizeof(m) || m.State!=MEM_COMMIT) return -1;
        if(cprot_runs(m.Protect)) return 1;
        const uintptr_t end=(uintptr_t)m.BaseAddress+m.RegionSize;
        for(uintptr_t p=page;p<end && p<=last;p+=0x1000) if(cprot_find(p)) return 1;
        if(end>last || end<=page) return 0;
        page=end;
    }
}
static BOOL cprot_set(uintptr_t page,DWORD protect) {DWORD ignored;return (VirtualProtect)((void*)page,1,protect,&ignored);}
static BOOL WINAPI code_protect(LPVOID address,SIZE_T size,DWORD protect,PDWORD old) {
    InterlockedIncrement64(&cprot_calls);
    if(!address || !size || !old || (protect&0xffu)==PAGE_NOACCESS || (protect&PAGE_GUARD) || (uintptr_t)address+size<(uintptr_t)address) {
        InterlockedIncrement64(&cprot_passed);return (VirtualProtect)(address,size,protect,old);
    }
    const uintptr_t first=(uintptr_t)address&~(uintptr_t)0xfff,last=((uintptr_t)address+size-1)&~(uintptr_t)0xfff;
    cprot_enter();
    if(cprot_any_runs(first,last)!=1) {   /* nothing here runs code (or the call fails as written) */
        InterlockedIncrement64(&cprot_passed);
        const BOOL ok=(VirtualProtect)(address,size,protect,old);cprot_leave();return ok;
    }
    const int writing=cprot_writes(protect)!=0;
    DWORD told=0;BOOL ok=TRUE;
    for(uintptr_t page=first;;page+=0x1000) {
        MEMORY_BASIC_INFORMATION m;
        if(VirtualQuery((const void*)page,&m,sizeof(m))!=sizeof(m) || m.State!=MEM_COMMIT) {SetLastError(ERROR_INVALID_ADDRESS);ok=FALSE;break;}
        const DWORD was=m.Protect;DWORD this_old=was;
        cprot_page *e=cprot_find(page);
        const int runs=e || cprot_runs(was);
        if(runs && !cprot_runs(protect) && (protect&0xffu)!=PAGE_EXECUTE) {
            const LONG64 n=InterlockedIncrement64(&cprot_raised);
            if(n<=CPROT_KEPT) {cprot_raised_page[n-1]=page;cprot_raised_by[n-1]=(uintptr_t)__builtin_return_address(0);}
        }
        if(!runs) {
            if(!cprot_set(page,protect)) {ok=FALSE;break;}
        } else if(writing) {
            if(e) {                                    /* another writer holds the page: it stays writable */
                if((!cprot_writes(was) || !cprot_runs(was)) && !cprot_set(page,cprot_with_run(protect))) {ok=FALSE;break;}
                this_old=e->original;++e->writers;InterlockedIncrement64(&cprot_joined);
                if(e->writers>cprot_max_writers) cprot_max_writers=e->writers;
            } else if(cprot_writes(was) || cprot_count>=CPROT_PAGES) {   /* writable already, or no room: not counted */
                if(!cprot_set(page,cprot_with_run(protect))) {ok=FALSE;break;}
                InterlockedIncrement64(&cprot_untracked);
            } else {                                   /* the first writer */
                if(!cprot_set(page,cprot_with_run(protect))) {ok=FALSE;break;}
                e=&cprot_pages[cprot_count++];e->page=page;e->original=was;e->writers=1;
                InterlockedIncrement64(&cprot_opened);if(!cprot_max_writers) cprot_max_writers=1;
            }
        } else if(e && e->writers>1) {                 /* a writer leaves, another still writes */
            --e->writers;InterlockedIncrement64(&cprot_left);
        } else {                                       /* the last writer leaves (or none held it) */
            const BOOL set=cprot_set(page,cprot_with_run(protect));
            if(e) {cprot_drop(e);InterlockedIncrement64(&cprot_closed);}   /* refused too: its retry finds the page writable */
            if(!set) {ok=FALSE;break;}
        }
        if(page==first) told=this_old;
        if(page==last) break;
    }
    if(ok) *old=told;else InterlockedIncrement64(&cprot_failed);
    cprot_leave();return ok;
}
/* A module-relative address: "X4.exe+rva", "<dll>+offset" or the raw value. */
static int cprot_where(char *out,size_t capacity,uintptr_t address) {
    HMODULE module=NULL;char path[MAX_PATH];
    if(address && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                     (LPCSTR)(void*)address,&module) && module) {
        const DWORD n=GetModuleFileNameA(module,path,MAX_PATH);const char *name=n && n<MAX_PATH?path:"?";
        for(DWORD i=0;i<n && i<MAX_PATH;i++) if(path[i]==(char)0x5c || path[i]=='/') name=path+i+1;   /* 0x5c: backslash */
        return snprintf(out,capacity,"%s+%llx",name,(unsigned long long)(address-(uintptr_t)module));
    }
    return snprintf(out,capacity,"%llx",(unsigned long long)address);
}
static int code_protect_status(char *out,size_t capacity) {
    cprot_enter();
    const unsigned open=cprot_count,max_writers=cprot_max_writers;unsigned held=0;
    for(unsigned i=0;i<cprot_count;i++) held+=cprot_pages[i].writers;
    uintptr_t pages[CPROT_KEPT],by[CPROT_KEPT];memcpy(pages,cprot_raised_page,sizeof(pages));memcpy(by,cprot_raised_by,sizeof(by));
    cprot_leave();
    const LONG64 raised=cprot_raised;
    int n=snprintf(out,capacity,"calls=%lld passed=%lld opened=%lld joined=%lld left=%lld closed=%lld open=%u held=%u max_writers=%u raised=%lld untracked=%lld failed=%lld first_raised=",
        (long long)cprot_calls,(long long)cprot_passed,(long long)cprot_opened,(long long)cprot_joined,(long long)cprot_left,
        (long long)cprot_closed,open,held,max_writers,(long long)raised,(long long)cprot_untracked,(long long)cprot_failed);
    if(n<0 || (size_t)n>=capacity) return 0;
    if(!raised) {int m=snprintf(out+n,capacity-(size_t)n,"-");return m>0 && (size_t)(n+m)<capacity?n+m:0;}
    for(unsigned i=0;i<CPROT_KEPT && (LONG64)i<raised;i++) {
        char page[96],caller[96];cprot_where(page,sizeof(page),pages[i]);cprot_where(caller,sizeof(caller),by[i]);
        int m=snprintf(out+n,capacity-(size_t)n,"%s%s@%s",i?",":"",page,caller);
        if(m<0 || (size_t)(n+m)>=capacity) return 0;
        n+=m;
    }
    return n;
}
/* A test's own VirtualProtect hook (a macro defined before the gate's source) stays under the wrapper: the calls above
 * reached it, and the gate's calls below reach the wrapper. */
#undef VirtualProtect
#define VirtualProtect code_protect
#endif
