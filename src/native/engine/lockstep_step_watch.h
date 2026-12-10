/* Step watch, ON BY DEFAULT in sessions (native_gate_step_watch = threshold in ms, 2000; false: off). A diagnostic that
 * says why a client stopped reporting: when the main thread is busy for the threshold or longer in one stretch while the
 * gate is active, the watch writes STEP_HANG lines into the crash note (x4lan-crash.txt, which every report carries, and the
 * X4 log beside it): both threads' stacks, the process's memory, I/O and CPU, and the wall clock (UTC, the form of the
 * relay's STALL/DROP at=). 3 Dec: a friend's X4 froze about 26 s inside step 8161 and the relay dropped that player; nothing on
 * that player's side said where it hung, because the gate's own log rows come from the Lua UI, which runs on the hung threads.
 *
 * What counts. gate_tick (X4's frame function, on the main thread), gate_original_once and the gate's blocking relay
 * receives mark where the main thread is: inside X4's frame (gate_original_once's call of the original: the step, a
 * render-only frame, the frame that tears the world down: where=frame), in X4's main loop between two calls of the frame
 * function (where=loop), in the gate's own code (where=gate: its periodic or join save, its joins of X4's passes), or
 * waiting for the relay (not counted: waiting for the others is the relay's STALL, not this client's hang; with render
 * frames the wait is render-only frames, each its own short stretch), or, between two steps, waiting for X4's own
 * mass-traffic / region pass to park before a render-only frame may run (where=pass, counted: a pass runs for ms;
 * 10 Dec, a test client stopped at step 4915 and its log said nothing; that wait was counted as the relay's until then,
 * so a pass that never parks would have left no line). Each mark starts a new stretch. A stretch of the
 * threshold or longer is a hang: STEP_HANG lines at 1, 2, 4, 8, 16 and 32 times the threshold (sample=1..6), then a
 * STEP_HANG_END line when the next stretch began (ended=frame|loop|gate), the gate waits (ended=wait) or stopped
 * (ended=stopped). Not counted: before the first admitted step and a hot joiner's boot (its load).
 *
 * A line: tick= (the step), ms= (so far), sample=, at= (UTC), where=frame|loop|gate|pass, loading=, teardown= (X4's world
 * teardown flag, lockstep_mass_traffic.h), held= (mass traffic / region passes held: bit 0 / bit 1), the process's
 * ws_mb= peak_mb= commit_mb= faults=+ (page faults since the base), the machine's avail_mb= load= (percent), io_read_kb=+
 * io_write_kb=+ io_other_kb=+ io_ops=+reads/+writes, cpu_ms=+kernel/+user (the process), main_cpu_ms=+ frame_cpu_ms=+
 * (each thread's CPU: a thread that waits adds none), base_ms= (how long before the line the base of the + figures
 * was taken: the last poll before the stretch grew), then main= and frame= (the main thread's and the UI/MoveWorker
 * thread's stacks, innermost first, '>' between frames: an X4 9.00 RVA, module+offset, or @address).
 *
 * How, and why it cannot make a hang worse: a thread of its own polls every SWATCH_PERIOD_MS. For a stack it suspends
 * the thread only for GetThreadContext (two system calls; nothing that takes a user-mode lock runs while it is
 * suspended), resumes it, then walks the stack under SEH with the stack bounds from the thread's TEB. A hung thread's
 * stack stands still; a thread that runs may make the walk's upper frames stale, never the process unsafe (a walk that
 * faults on a stale frame ends there: '>fault' closes that stack, faults= counts them, and the crash note writes no
 * first-chance line for it: crash_note_quiet). Module names
 * come from the watch's own table (taken at the arm and at each gate start), so naming takes no loader lock either.
 * Reads only: no game memory is written, no code is patched, nothing simulated can change. Lines: at most SWATCH_HANGS
 * hangs per process are written (more are counted: hangs=). Status gate.step_watch_status(). */
#include <psapi.h>
#define SWATCH_PERIOD_MS 250u
#define SWATCH_SAMPLES 6u
#define SWATCH_HANGS 64u   /* a periodic save (about 3 s) is one; a session of hours has dozens */
#define SWATCH_DEPTH 24u
#define SWATCH_MODULES 384u
#define SWATCH_FRAME 1   /* X4's frame function (the original) */
#define SWATCH_LOOP 2    /* X4's main loop, between two of the gate's frames */
#define SWATCH_GATE 3    /* the gate's own code, not its relay wait */
#define SWATCH_PASS 4    /* between two steps: waiting for X4's own traffic / region pass to park (it runs for ms) */
static const char *const swatch_names[]={"wait","frame","loop","gate","pass"};
/* The main thread's stretch: 0 while the gate waits for the relay, else the performance counter when it began. */
static volatile LONG64 swatch_since;
static volatile LONG swatch_where,swatch_loading;
static __attribute__((unused)) void swatch_mark(LONG where,unsigned char loading) {
    LARGE_INTEGER now;QueryPerformanceCounter(&now);
    InterlockedExchange(&swatch_where,where);InterlockedExchange(&swatch_loading,loading);InterlockedExchange64(&swatch_since,now.QuadPart);
}
/* Around a blocking receive of the relay's (the main thread's waits for permits). */
static __attribute__((unused)) void swatch_wait(void) {InterlockedExchange64(&swatch_since,0);}
static __attribute__((unused)) void swatch_waited(void) {swatch_mark(SWATCH_GATE,(unsigned char)InterlockedCompareExchange(&swatch_loading,0,0));}
static const char *swatch_name(LONG where) {return where>=0 && where<=SWATCH_PASS?swatch_names[where]:"?";}
typedef struct {uintptr_t base,end;char name[40];} swatch_module;
typedef struct {DWORD id;HANDLE handle;unsigned char *teb;} swatch_thread;
typedef struct {
    uint64_t ws,peak_ws,commit,faults,avail_phys,load;
    uint64_t io_read,io_write,io_other,io_reads,io_writes;
    uint64_t kernel,user,main_cpu,frame_cpu;   /* 100 ns */
    int64_t at;                                /* performance counter */
} swatch_figures;
static swatch_module swatch_modules[SWATCH_MODULES];
static unsigned swatch_module_count;
static swatch_thread swatch_threads[2];          /* 0 main, 1 the UI thread (X4's MoveWorker) */
static unsigned swatch_threshold_ms;
static int swatch_armed;
static const char *swatch_stage="off";
static HANDLE swatch_handle,swatch_stop_event;
static volatile LONG64 swatch_hangs,swatch_logged,swatch_lines,swatch_longest_ms,swatch_samples,swatch_failed,swatch_faults,swatch_polls;
/* The watch thread's own state. */
static int swatch_was_active,swatch_have_base,swatch_open;
static int64_t swatch_open_since;
static uint64_t swatch_open_tick,swatch_open_ms;
static unsigned swatch_open_samples,swatch_open_next;
static swatch_figures swatch_base;
static CONTEXT swatch_context;   /* 16-byte aligned by its type */
static uintptr_t swatch_pcs[SWATCH_DEPTH];
static char swatch_line[4096];
typedef BOOL (WINAPI *swatch_enum_fn)(HANDLE,HMODULE *,DWORD,LPDWORD);
typedef DWORD (WINAPI *swatch_name_fn)(HANDLE,HMODULE,LPSTR,DWORD);
typedef BOOL (WINAPI *swatch_memory_fn)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);
typedef LONG (NTAPI *swatch_query_fn)(HANDLE,int,PVOID,ULONG,PULONG);
static swatch_memory_fn swatch_memory;
static swatch_query_fn swatch_query;
static int swatch_module_order(const void *a,const void *b) {
    const swatch_module *x=a,*y=b;return x->base<y->base?-1:x->base>y->base;
}
/* The modules loaded now: base, end (SizeOfImage from its own headers) and name. Nothing is suspended. */
static void swatch_modules_take(void) {
    static HMODULE handles[SWATCH_MODULES];DWORD bytes=0;HMODULE kernel=GetModuleHandleW(L"kernel32.dll");
    swatch_enum_fn enumerate=(swatch_enum_fn)(void *)GetProcAddress(kernel,"K32EnumProcessModules");
    swatch_name_fn name=(swatch_name_fn)(void *)GetProcAddress(kernel,"K32GetModuleBaseNameA");
    if(!enumerate || !name || !enumerate(GetCurrentProcess(),handles,sizeof(handles),&bytes)) {++swatch_failed;return;}
    unsigned n=0;InterlockedExchange(&crash_note_quiet,(LONG)GetCurrentThreadId());   /* a module unloaded meanwhile */
    for(DWORD i=0;i<bytes/sizeof(HMODULE) && i<SWATCH_MODULES;i++) {
        const unsigned char *base=(const unsigned char *)handles[i];IMAGE_DOS_HEADER dos;IMAGE_NT_HEADERS64 nt;
        if(!read_local(base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<=0 || dos.e_lfanew>4096 ||
           !read_local(base+dos.e_lfanew,&nt,sizeof(nt)) || nt.Signature!=IMAGE_NT_SIGNATURE) continue;
        swatch_module *m=&swatch_modules[n];m->base=(uintptr_t)base;m->end=m->base+nt.OptionalHeader.SizeOfImage;
        if(!name(GetCurrentProcess(),handles[i],m->name,(DWORD)sizeof(m->name))) snprintf(m->name,sizeof(m->name),"m%llx",(unsigned long long)m->base);
        ++n;
    }
    InterlockedExchange(&crash_note_quiet,0);
    qsort(swatch_modules,n,sizeof(*swatch_modules),swatch_module_order);
    swatch_module_count=n;
}
/* One frame's text: an X4 9.00 RVA, module+offset, or @address. */
static int swatch_where_text(uintptr_t pc,char *out,size_t capacity) {
    const uintptr_t base=(uintptr_t)image;
    if(base && pc>=base && X4RB(base,pc)<VPL_IMAGE_SPAN) return snprintf(out,capacity,"%llx",(unsigned long long)X4RB(base,pc));
    unsigned lo=0,hi=swatch_module_count;
    while(lo<hi) {unsigned mid=(lo+hi)/2;if(swatch_modules[mid].base<=pc) lo=mid+1;else hi=mid;}
    if(lo && pc<swatch_modules[lo-1].end) return snprintf(out,capacity,"%s+%llx",swatch_modules[lo-1].name,(unsigned long long)(pc-swatch_modules[lo-1].base));
    return snprintf(out,capacity,"@%llx",(unsigned long long)pc);
}
/* A handle and the TEB of thread id (the main or the UI thread; both are set by the gate). */
static int swatch_follow(swatch_thread *t,DWORD id) {
    if(!id) return 0;
    if(t->id==id && t->handle) return 1;
    if(t->handle) CloseHandle(t->handle);
    memset(t,0,sizeof(*t));
    HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,id);
    if(!h) {++swatch_failed;return 0;}
    struct {LONG exit_status;PVOID teb;PVOID process,thread;ULONG_PTR affinity;LONG priority,base_priority;} info;memset(&info,0,sizeof(info));
    if(swatch_query && swatch_query(h,0,&info,sizeof(info),NULL)>=0) t->teb=(unsigned char *)info.teb;
    t->id=id;t->handle=h;return 1;
}
/* Unwind a context (modified) over the thread's own stack: the thread runs again by now. */
static unsigned swatch_walk(CONTEXT *c,uintptr_t lo,uintptr_t hi,uintptr_t *pcs,unsigned capacity,int *faulted) {
    unsigned n=0;*faulted=0;
    __try {
        while(n<capacity && c->Rip) {
            const DWORD64 pc=c->Rip;pcs[n++]=(uintptr_t)pc;
            if(!lo || c->Rsp<lo || c->Rsp+8>hi) break;
            DWORD64 module=0;PRUNTIME_FUNCTION fn=RtlLookupFunctionEntry(n>1?pc-1:pc,&module,NULL);  /* a return address: its call */
            if(fn) {PVOID handler=NULL;DWORD64 frame=0;RtlVirtualUnwind(UNW_FLAG_NHANDLER,module,pc,fn,c,&handler,&frame,NULL);}
            else {DWORD64 back=0;if(!read_local((const void*)(uintptr_t)c->Rsp,&back,8)) break;c->Rip=back;c->Rsp+=8;}
            if(c->Rip && (c->Rsp<lo || c->Rsp>hi)) break;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {InterlockedIncrement64(&swatch_faults);*faulted=1;}
    return n;
}
/* One thread's stack as text into out (",>"-joined frames); 0 chars when it could not be taken. */
static int swatch_stack(swatch_thread *t,char *out,size_t capacity) {
    if(!capacity) return 0;
    out[0]=0;
    if(!t->handle) return snprintf(out,capacity,"none");
    if(t->id==GetCurrentThreadId()) return snprintf(out,capacity,"self");   /* never suspend the watch itself */
    if(SuspendThread(t->handle)==(DWORD)-1) {InterlockedIncrement64(&swatch_failed);return snprintf(out,capacity,"unsuspended");}
    memset(&swatch_context,0,sizeof(swatch_context));swatch_context.ContextFlags=CONTEXT_CONTROL|CONTEXT_INTEGER;
    const BOOL got=GetThreadContext(t->handle,&swatch_context);
    ResumeThread(t->handle);
    if(!got) {InterlockedIncrement64(&swatch_failed);return snprintf(out,capacity,"nocontext");}
    uintptr_t lo=0,hi=0;int faulted=0;
    InterlockedExchange(&crash_note_quiet,(LONG)GetCurrentThreadId());
    if(t->teb) {read_local(t->teb+0x10,&lo,sizeof(lo));read_local(t->teb+0x08,&hi,sizeof(hi));}   /* NT_TIB StackLimit, StackBase */
    if(lo>=hi) lo=hi=0;
    const unsigned n=swatch_walk(&swatch_context,lo,hi,swatch_pcs,SWATCH_DEPTH,&faulted);
    InterlockedExchange(&crash_note_quiet,0);
    int used=0;
    for(unsigned i=0;i<n && (size_t)used+64<capacity;i++) {
        if(i) out[used++]='>';
        const int more=swatch_where_text(swatch_pcs[i],out+used,capacity-(size_t)used);
        if(more<0 || (size_t)more>=capacity-(size_t)used) break;
        used+=more;
    }
    if(faulted && (size_t)used+8<capacity) used+=snprintf(out+used,capacity-(size_t)used,"%sfault",used?">":"");
    out[used]=0;
    InterlockedIncrement64(&swatch_samples);
    return used;
}
static uint64_t swatch_100ns(FILETIME f) {return ((uint64_t)f.dwHighDateTime<<32)|f.dwLowDateTime;}
static uint64_t swatch_thread_cpu(const swatch_thread *t) {
    FILETIME c,e,k,u;
    return t->handle && GetThreadTimes(t->handle,&c,&e,&k,&u)?swatch_100ns(k)+swatch_100ns(u):0;
}
static void swatch_take(swatch_figures *f) {
    memset(f,0,sizeof(*f));
    LARGE_INTEGER now;QueryPerformanceCounter(&now);f->at=now.QuadPart;
    PROCESS_MEMORY_COUNTERS m;memset(&m,0,sizeof(m));m.cb=sizeof(m);
    if(swatch_memory && swatch_memory(GetCurrentProcess(),&m,sizeof(m))) {
        f->ws=m.WorkingSetSize;f->peak_ws=m.PeakWorkingSetSize;f->commit=m.PagefileUsage;f->faults=m.PageFaultCount;
    }
    MEMORYSTATUSEX s;memset(&s,0,sizeof(s));s.dwLength=sizeof(s);
    if(GlobalMemoryStatusEx(&s)) {f->avail_phys=s.ullAvailPhys;f->load=s.dwMemoryLoad;}
    IO_COUNTERS io;memset(&io,0,sizeof(io));
    if(GetProcessIoCounters(GetCurrentProcess(),&io)) {
        f->io_read=io.ReadTransferCount;f->io_write=io.WriteTransferCount;f->io_other=io.OtherTransferCount;
        f->io_reads=io.ReadOperationCount;f->io_writes=io.WriteOperationCount;
    }
    FILETIME c,e,k,u;
    if(GetProcessTimes(GetCurrentProcess(),&c,&e,&k,&u)) {f->kernel=swatch_100ns(k);f->user=swatch_100ns(u);}
    f->main_cpu=swatch_thread_cpu(&swatch_threads[0]);f->frame_cpu=swatch_thread_cpu(&swatch_threads[1]);
}
static uint64_t swatch_plus(uint64_t now,uint64_t base) {return now>=base?now-base:0;}
/* UTC as 2026-12-04T11:32:05.123Z. */
static void swatch_wall(char *out,size_t capacity) {
    FILETIME f;SYSTEMTIME s;GetSystemTimeAsFileTime(&f);
    if(!FileTimeToSystemTime(&f,&s)) {snprintf(out,capacity,"unknown");return;}
    snprintf(out,capacity,"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",s.wYear,s.wMonth,s.wDay,s.wHour,s.wMinute,s.wSecond,s.wMilliseconds);
}
static uint64_t swatch_ms(int64_t from,int64_t to) {
    LARGE_INTEGER f;QueryPerformanceFrequency(&f);
    return f.QuadPart>0 && to>from?(uint64_t)((to-from)*1000/f.QuadPart):0;
}
/* The text of one STEP_HANG line (tests call it directly). */
static int swatch_text(uint64_t tick,uint64_t ms,unsigned sample,const swatch_figures *now,const swatch_figures *base,char *out,size_t capacity) {
    char at[40];swatch_wall(at,sizeof(at));
    uint32_t flags=0;const int teardown=image && read_local(X4P(MT_APP_FLAGS),&flags,sizeof(flags)) && (flags&MT_TEARDOWN);
    const unsigned held=(mt_traffic.held?1u:0u)|(mt_region.held?2u:0u);
    const uint64_t mb=1024*1024;
    int n=snprintf(out,capacity,"[X4LAN] NATIVE_GATE STEP_HANG tick=%llu ms=%llu sample=%u at=%s where=%s loading=%d teardown=%d held=%u "
        "ws_mb=%llu peak_mb=%llu commit_mb=%llu faults=+%llu avail_mb=%llu load=%llu io_read_kb=+%llu io_write_kb=+%llu io_other_kb=+%llu "
        "io_ops=+%llu/+%llu cpu_ms=+%llu/+%llu main_cpu_ms=+%llu frame_cpu_ms=+%llu base_ms=%llu main=",
        (unsigned long long)tick,(unsigned long long)ms,sample,at,swatch_name(InterlockedCompareExchange(&swatch_where,0,0)),
        (int)InterlockedCompareExchange(&swatch_loading,0,0),teardown,held,
        (unsigned long long)(now->ws/mb),(unsigned long long)(now->peak_ws/mb),(unsigned long long)(now->commit/mb),
        (unsigned long long)swatch_plus(now->faults,base->faults),(unsigned long long)(now->avail_phys/mb),(unsigned long long)now->load,
        (unsigned long long)(swatch_plus(now->io_read,base->io_read)/1024),(unsigned long long)(swatch_plus(now->io_write,base->io_write)/1024),
        (unsigned long long)(swatch_plus(now->io_other,base->io_other)/1024),
        (unsigned long long)swatch_plus(now->io_reads,base->io_reads),(unsigned long long)swatch_plus(now->io_writes,base->io_writes),
        (unsigned long long)(swatch_plus(now->kernel,base->kernel)/10000),(unsigned long long)(swatch_plus(now->user,base->user)/10000),
        (unsigned long long)(swatch_plus(now->main_cpu,base->main_cpu)/10000),(unsigned long long)(swatch_plus(now->frame_cpu,base->frame_cpu)/10000),
        (unsigned long long)swatch_ms(base->at,now->at));
    if(n<0 || (size_t)n+16>=capacity) return 0;
    n+=swatch_stack(&swatch_threads[0],out+n,(capacity-(size_t)n)/2);
    n+=snprintf(out+n,capacity-(size_t)n," frame=");
    if((size_t)n+8>=capacity) return 0;
    n+=swatch_stack(&swatch_threads[1],out+n,capacity-(size_t)n-4);
    out[n++]='\r';out[n++]='\n';out[n]=0;
    return n;
}
static void swatch_write(const char *text,int n) {
    if(n<=0) return;
    crash_note_write(text,n);InterlockedIncrement64(&swatch_lines);
}
static void swatch_close(const char *ended) {
    if(swatch_open_samples) {
        char at[40];swatch_wall(at,sizeof(at));
        const int n=snprintf(swatch_line,sizeof(swatch_line),"[X4LAN] NATIVE_GATE STEP_HANG_END tick=%llu ms=%llu samples=%u at=%s ended=%s\r\n",
                             (unsigned long long)swatch_open_tick,(unsigned long long)swatch_open_ms,swatch_open_samples,at,ended);
        if(n>0 && (size_t)n<sizeof(swatch_line)) swatch_write(swatch_line,n);
    }
    swatch_open=0;swatch_open_samples=0;swatch_have_base=0;
}
/* After a world teardown (X4's Exit to main menu; the crash note's teardown, seen by this poll as well): one
 * TEARDOWN_SAMPLE line per poll with the main and the UI thread's stacks, whether the gate still runs or not, up to
 * SWATCH_TEARDOWN_SAMPLES (20 s). 5 Dec: the leaver's X4 ended with 574 4-15 s after the teardown, the gate stopped and
 * nothing written; the last lines say where its threads were. */
#define SWATCH_TEARDOWN_SAMPLES 80u
static unsigned swatch_teardown_samples;
static int64_t swatch_teardown_since;
static char swatch_teardown_stacks[2][1400];
static void swatch_teardown_poll(void) {
    LARGE_INTEGER now;QueryPerformanceCounter(&now);
    if(!swatch_teardown_since) {
        if(!crash_note_teardown_seen()) return;
        swatch_teardown_since=now.QuadPart;
    }
    if(swatch_teardown_samples>=SWATCH_TEARDOWN_SAMPLES || !InterlockedCompareExchange(&crash_note_armed,0,0)) return;
    swatch_follow(&swatch_threads[0],main_thread);swatch_follow(&swatch_threads[1],ui_thread);
    swatch_stack(&swatch_threads[0],swatch_teardown_stacks[0],sizeof(swatch_teardown_stacks[0]));
    swatch_stack(&swatch_threads[1],swatch_teardown_stacks[1],sizeof(swatch_teardown_stacks[1]));
    char at[40];swatch_wall(at,sizeof(at));
    const int n=snprintf(swatch_line,sizeof(swatch_line),"[X4LAN] NATIVE_GATE TEARDOWN_SAMPLE n=%u ms=%llu at=%s flag=%d active=%d main=%s frame=%s\r\n",
                         swatch_teardown_samples+1,(unsigned long long)swatch_ms(swatch_teardown_since,now.QuadPart),at,mt_world_going(),
                         (int)InterlockedCompareExchange((volatile LONG *)&stats.active,0,0),swatch_teardown_stacks[0],swatch_teardown_stacks[1]);
    if(n>0 && (size_t)n<sizeof(swatch_line)) swatch_write(swatch_line,n);
    ++swatch_teardown_samples;
}
/* One poll of the watch thread. */
static void swatch_poll(void) {
    InterlockedIncrement64(&swatch_polls);
    swatch_teardown_poll();
    const int active=InterlockedCompareExchange((volatile LONG *)&stats.active,0,0) && stats.issued && !(boot_mode && boot_phase<3);
    if(active && !swatch_was_active) swatch_modules_take();   /* a gate start: the modules of the loaded game */
    swatch_was_active=active;
    const int64_t since=InterlockedCompareExchange64(&swatch_since,0,0);
    LARGE_INTEGER now;QueryPerformanceCounter(&now);
    const uint64_t age=since?swatch_ms(since,now.QuadPart):0;
    if(swatch_open) {
        if(!active) swatch_close("stopped");
        else if(since!=swatch_open_since) swatch_close(since?swatch_name(InterlockedCompareExchange(&swatch_where,0,0)):"wait");
        else swatch_open_ms=age;
    }
    if(!active) {swatch_have_base=0;return;}
    swatch_follow(&swatch_threads[0],main_thread);swatch_follow(&swatch_threads[1],ui_thread);
    if(!swatch_open) {
        /* The base of the + figures: the last poll that saw the gate's own code or a young stretch. */
        if(!since || age<SWATCH_PERIOD_MS || !swatch_have_base) {swatch_take(&swatch_base);swatch_have_base=1;}
        if(!since || age<swatch_threshold_ms) return;
        swatch_open=1;swatch_open_since=since;swatch_open_tick=stats.issued;swatch_open_ms=age;swatch_open_samples=0;swatch_open_next=1;
        InterlockedIncrement64(&swatch_hangs);
        if((uint64_t)InterlockedCompareExchange64(&swatch_hangs,0,0)<=SWATCH_HANGS) InterlockedIncrement64(&swatch_logged);
        else swatch_open_next=0;   /* counted only */
    }
    if((int64_t)age>InterlockedCompareExchange64(&swatch_longest_ms,0,0)) InterlockedExchange64(&swatch_longest_ms,(LONG64)age);
    if(!swatch_open_next || swatch_open_samples>=SWATCH_SAMPLES || age<(uint64_t)swatch_threshold_ms*swatch_open_next) return;
    swatch_figures figures;swatch_take(&figures);
    const int n=swatch_text(swatch_open_tick,age,swatch_open_samples+1,&figures,&swatch_base,swatch_line,sizeof(swatch_line));
    swatch_write(swatch_line,n);
    ++swatch_open_samples;swatch_open_next*=2;
}
static DWORD WINAPI swatch_main(LPVOID unused) {
    (void)unused;
    swatch_modules_take();
    while(WaitForSingleObject(swatch_stop_event,SWATCH_PERIOD_MS)==WAIT_TIMEOUT) swatch_poll();
    return 0;
}
/* gate.step_watch(ms): process-wide, binds to no thread (armed by the probe at load, like the crash note). Again with
 * another threshold (a reloaded UI): the new threshold. Tests take thresholds from SWATCH_PERIOD_MS. */
static int swatch_arm(unsigned threshold_ms) {
    if(threshold_ms<SWATCH_PERIOD_MS || threshold_ms>600000u) return 0;
    swatch_threshold_ms=threshold_ms;
    if(swatch_armed) return 1;
    HMODULE kernel=GetModuleHandleW(L"kernel32.dll");
    swatch_memory=(swatch_memory_fn)(void *)GetProcAddress(kernel,"K32GetProcessMemoryInfo");
    swatch_query=(swatch_query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQueryInformationThread");
    swatch_stop_event=CreateEventW(NULL,TRUE,FALSE,NULL);
    swatch_handle=swatch_stop_event?CreateThread(NULL,0,swatch_main,NULL,0,NULL):NULL;
    if(!swatch_handle) {
        if(swatch_stop_event) CloseHandle(swatch_stop_event);
        swatch_stop_event=NULL;swatch_stage="thread";return 0;
    }
    SetThreadPriority(swatch_handle,THREAD_PRIORITY_ABOVE_NORMAL);
    swatch_armed=1;swatch_stage="watching";return 1;
}
/* Tests only: the thread ends after its current poll. */
static __attribute__((unused)) void swatch_stop(void) {
    if(!swatch_handle) return;
    SetEvent(swatch_stop_event);
    if(WaitForSingleObject(swatch_handle,5000)==WAIT_OBJECT_0) {
        CloseHandle(swatch_handle);CloseHandle(swatch_stop_event);swatch_handle=swatch_stop_event=NULL;swatch_armed=0;swatch_stage="stopped";
    } else swatch_stage="stop_timeout";
    for(unsigned i=0;i<2;i++) {if(swatch_threads[i].handle) CloseHandle(swatch_threads[i].handle);memset(&swatch_threads[i],0,sizeof(swatch_threads[i]));}
}
static int swatch_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"armed=%d threshold_ms=%u hangs=%lld logged=%lld lines=%lld longest_ms=%lld open=%d samples=%lld "
        "failed=%lld faults=%lld modules=%u polls=%lld stage=%s",swatch_armed,swatch_threshold_ms,(long long)swatch_hangs,(long long)swatch_logged,
        (long long)swatch_lines,(long long)swatch_longest_ms,swatch_open,(long long)swatch_samples,(long long)swatch_failed,
        (long long)swatch_faults,swatch_module_count,(long long)swatch_polls,swatch_stage);
    return n>0 && (size_t)n<capacity?n:0;
}
