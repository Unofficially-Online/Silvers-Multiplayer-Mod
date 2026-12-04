/* Diagnostic, Windows gate, default off (Lua: health_watch(i, first, last), health_watch_tick(tick) each gate tick,
 * health_watch_row(n), health_watch_status()): hardware write watches on world hash watch i's stored hull (object
 * +0x280, a double) and its shield group's stored value (group +0x68, a double; group = object +0x290), DR2 and DR3 on
 * every thread of the process, armed at the gate tick `first` and cleared at `last`. A vectored handler keeps one row
 * per write: the tick, the thread, the RVA after the writing instruction (a data breakpoint traps after it), which word,
 * the value now stored and the caller chain unwound from the trap's context (image RVAs, outermost last). Why (3 Dec,
 * game 1c48af2a at 30600): Antigone M trader FKM-518 lost its shield at 28971 and hull from 29121 on; player 2's PC
 * stored another hull than the host's for the same inputs. The rows name the code that computes the damage. DR0/DR1
 * stay the bank watch's; not with the body watch (DR2/DR3 too). Threads created after the arm are not watched. */
#include <tlhelp32.h>
#define HLW_ROWS 4096u
#define HLW_FRAMES 14u
#define HLW_FIELDS 44u
typedef struct {uint64_t tick,value;uint32_t thread,rva,word,frames[HLW_FRAMES];unsigned count;uint64_t fields[HLW_FIELDS];} hlw_row;
static hlw_row hlw_rows[HLW_ROWS];
static volatile LONG64 hlw_count;
static uint64_t hlw_first,hlw_last;
static unsigned hlw_index;
static unsigned char *hlw_hull,*hlw_shield,*hlw_object,*hlw_exec_at;
/* Exec mode (health_watch's 4th argument, a 9.00 RVA; 0x87cd20 = the area damage sensor handler 0x87c380's call of
 * ApplyDamage 0x51f7f0): DR2 traps before that instruction, DR3 watches the hull. A trap whose rbx is the watched
 * object keeps the handler's sensor (r15), its parents and owner, its radius/falloff/duration/damage fields, the
 * computed factors (xmm6, xmm7), the damage source on the stack and the thread's game times (r13 = TLS block). */
static uint32_t hlw_exec;
static int hlw_configured,hlw_armed;
static unsigned hlw_threads;
static void *hlw_veh;
static const char *hlw_stage="idle";
static uint32_t hlw_rva(uintptr_t at) {return at>=(uintptr_t)image && at<(uintptr_t)X4P(0x6fa9000)?(uint32_t)(X4R(at)):0xffffffffu;}
static LONG CALLBACK hlw_handler(EXCEPTION_POINTERS *e) {
    if(e->ExceptionRecord->ExceptionCode!=EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT *c=e->ContextRecord;const DWORD64 dr6=c->Dr6;
    if(!(dr6&0xcu)) return EXCEPTION_CONTINUE_SEARCH;
    if(hlw_exec && (dr6&4u)) {   /* execute trap: only the watched object's calls are kept; RF resumes past the trap */
        c->EFlags|=0x10000u;c->Dr6=0;
        if((unsigned char *)(uintptr_t)c->Rbx!=hlw_object) return EXCEPTION_CONTINUE_EXECUTION;
        const LONG64 k=InterlockedIncrement64(&hlw_count)-1;
        if(k>=0 && k<(LONG64)HLW_ROWS) {
            hlw_row *r=&hlw_rows[k];uint64_t *f=r->fields;unsigned n=0;memset(f,0,sizeof(r->fields));
            r->tick=stats.issued;r->thread=GetCurrentThreadId();r->rva=hlw_rva((uintptr_t)c->Rip);r->word=2u;r->count=0;r->value=0;
            unsigned char *s=(unsigned char *)(uintptr_t)c->R15,*rsp=(unsigned char *)(uintptr_t)c->Rsp,*rbp=(unsigned char *)(uintptr_t)c->Rbp,
                *tls=(unsigned char *)(uintptr_t)c->R13,*o=NULL;uintptr_t vt=0;
            f[n++]=(uint64_t)(uintptr_t)s;
            memcpy(&f[n++],&c->Xmm6,8);memcpy(&f[n++],&c->Xmm7,8);
            /* the sensor and up to three parents (+0x70): vtable RVA, ID */
            o=s;for(unsigned up=0;up<4u;up++) {
                vt=0;uint64_t id=0;if(o) {read_local(o,&vt,8);read_local(o+8,&id,8);}
                f[n++]=vt?hlw_rva(vt):0;f[n++]=id;
                unsigned char *next=NULL;if(o) read_local(o+0x70,&next,8);o=next;
            }
            /* owner +0x120: vtable RVA, ID; +0x128 flag */
            o=NULL;read_local(s+0x120,&o,8);vt=0;{uint64_t id=0;if(o) {read_local(o,&vt,8);read_local(o+8,&id,8);} f[n++]=vt?hlw_rva(vt):0;f[n++]=id;}
            static const unsigned offsets[]={0xa8,0xc0,0x128,0x138,0x140,0x148,0x150,0x160,0x168,0x170,0x178,0x188,0x190,0x1b0,0x1f8,0x230};
            for(unsigned j=0;j<sizeof(offsets)/sizeof(offsets[0]);j++) read_local(s+offsets[j],&f[n++],8);
            static const int frame[]={0x68,0x70,0x78};
            for(unsigned j=0;j<3u;j++) read_local(rsp+frame[j],&f[n++],8);
            read_local(rbp-0x80,&f[n++],8);read_local(rbp-0x78,&f[n++],8);
            read_local(rbp+0x10,&f[n++],8);read_local(rbp+0x18,&f[n++],8);read_local(rbp+0x1e0,&f[n++],8);read_local(rbp+0x1e8,&f[n++],8);
            read_local(rbp+0x20,&f[n++],8);read_local(rbp+0x28,&f[n++],8);
            read_local(tls+0x300,&f[n++],8);read_local(tls+0x328,&f[n++],8);
            r->count=n;   /* fields used */
        }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    const LONG64 i=InterlockedIncrement64(&hlw_count)-1;
    if(i>=0 && i<(LONG64)HLW_ROWS) {
        hlw_row *r=&hlw_rows[i];
        /* DR2 is the hull and DR3 the shield, except in execute mode, where DR3 is the hull */
        r->tick=stats.issued;r->thread=GetCurrentThreadId();r->rva=hlw_rva((uintptr_t)c->Rip);r->word=((dr6&4u) || hlw_exec)?0u:1u;r->count=0;r->value=0;
        read_local(r->word?hlw_shield:hlw_hull,&r->value,8);
        CONTEXT walk=*c;
        for(unsigned f=0;f<HLW_FRAMES && walk.Rip;f++) {
            DWORD64 module=0;PRUNTIME_FUNCTION fn=RtlLookupFunctionEntry(walk.Rip,&module,NULL);
            if(fn) {PVOID handler=NULL;DWORD64 frame=0;RtlVirtualUnwind(UNW_FLAG_NHANDLER,module,walk.Rip,fn,&walk,&handler,&frame,NULL);}
            else {DWORD64 back=0;if(!read_local((const void *)(uintptr_t)walk.Rsp,&back,8)) break;walk.Rip=back;walk.Rsp+=8;}
            if(!walk.Rip) break;
            r->frames[r->count++]=hlw_rva((uintptr_t)walk.Rip);
        }
    }
    c->Dr6=0;return EXCEPTION_CONTINUE_EXECUTION;
}
static int hlw_set_thread(DWORD tid,int on) {
    HANDLE h=OpenThread(THREAD_GET_CONTEXT|THREAD_SET_CONTEXT|THREAD_SUSPEND_RESUME,FALSE,tid);int ok=0;
    if(!h) return 0;
    if(SuspendThread(h)!=(DWORD)-1) {
        CONTEXT c;memset(&c,0,sizeof(c));c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
        if(GetThreadContext(h,&c)) {
            c.Dr7&=~(DWORD64)0xff0000f0u;   /* L2, G2, L3, G3; RW/LEN 2 and 3 */
            if(on && hlw_exec) {   /* DR2 execute (RW 00, LEN 00) at the call, DR3 the hull write */
                c.Dr2=(DWORD64)(uintptr_t)hlw_exec_at;c.Dr7|=0x10u;
                c.Dr3=(DWORD64)(uintptr_t)hlw_hull;c.Dr7|=0x40u|(1u<<28)|(2u<<30);
            } else if(on) {   /* write (RW 01), 8 bytes (LEN 10) */
                c.Dr2=(DWORD64)(uintptr_t)hlw_hull;c.Dr7|=0x10u|(1u<<24)|(2u<<26);
                if(hlw_shield) {c.Dr3=(DWORD64)(uintptr_t)hlw_shield;c.Dr7|=0x40u|(1u<<28)|(2u<<30);}
            } else {c.Dr2=c.Dr3=0;}
            ok=SetThreadContext(h,&c)!=0;
        }
        ResumeThread(h);
    }
    CloseHandle(h);return ok;
}
static volatile LONG hlw_helper_on;
static DWORD WINAPI hlw_helper(void *param) {return (DWORD)hlw_set_thread((DWORD)(uintptr_t)param,(int)hlw_helper_on);}
static unsigned hlw_set_all(int on) {
    const DWORD self=GetCurrentThreadId(),pid=GetCurrentProcessId();unsigned n=0;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if(snap!=INVALID_HANDLE_VALUE) {
        THREADENTRY32 t;t.dwSize=sizeof(t);
        if(Thread32First(snap,&t)) do {
            if(t.th32OwnerProcessID==pid && t.th32ThreadID!=self) n+=(unsigned)hlw_set_thread(t.th32ThreadID,on);
        } while(Thread32Next(snap,&t));
        CloseHandle(snap);
    }
    InterlockedExchange(&hlw_helper_on,on);
    HANDLE helper=CreateThread(NULL,0,hlw_helper,(void *)(uintptr_t)self,0,NULL);
    if(helper) {DWORD code=0;WaitForSingleObject(helper,5000);if(GetExitCodeThread(helper,&code) && code) ++n;CloseHandle(helper);}
    return n;
}
static int hlw_configure(unsigned index,uint64_t first,uint64_t last,uint32_t exec) {
    if(hlw_armed || !first || last<=first || last-first>1800) return 0;
    if(hlw_configured) return index==hlw_index && first==hlw_first && last==hlw_last && exec==hlw_exec;
    hlw_index=index;hlw_first=first;hlw_last=last;hlw_exec=exec;hlw_hull=hlw_shield=hlw_object=NULL;hlw_count=0;hlw_configured=1;hlw_stage="configured";
    return 1;
}
/* Each gate tick (UI thread): arm at first (the watched object found again, as world_health_row finds it), clear at last. */
static void hlw_tick(uint64_t tick) {
    if(!hlw_configured) return;
    if(!hlw_armed && tick>=hlw_first && tick<hlw_last) {
        if(hlw_index>=world_hash_watch_count) {hlw_stage="no_watch";hlw_configured=0;return;}
        const world_hash_watch *watch=&world_hash_watches[hlw_index];void *map=NULL;uint64_t id=0;unsigned char *group=NULL;
        if(!read_local(X4P(0x6cf1500),&map,8) || !map || !watch->runtime) {hlw_stage="unresolved";return;}
        unsigned char *object=((world_hash_find_fn)(X4P(0xced70)))(map,watch->runtime,4);
        if(!object || !read_local(object+8,&id,8) || id!=watch->runtime) {hlw_stage="gone";return;}
        hlw_hull=object+0x280;hlw_object=object;hlw_exec_at=hlw_exec?X4P(hlw_exec):NULL;
        if(read_local(object+0x290,&group,8) && group) hlw_shield=group+0x68;
        if(!hlw_veh) hlw_veh=AddVectoredExceptionHandler(1,hlw_handler);
        if(!hlw_veh) {hlw_stage="handler";hlw_configured=0;return;}
        hlw_threads=hlw_set_all(1);hlw_armed=1;hlw_stage="armed";
    } else if(hlw_armed && tick>=hlw_last) {
        hlw_set_all(0);hlw_armed=0;hlw_configured=0;hlw_stage="done";
    }
}
static void hlw_restore(void) {
    if(hlw_armed) {hlw_set_all(0);hlw_armed=0;}
    if(hlw_veh) {RemoveVectoredExceptionHandler(hlw_veh);hlw_veh=NULL;}
    hlw_configured=0;
}
static int hlw_text(uint64_t index,char *out,size_t cap) {
    const LONG64 count=InterlockedCompareExchange64(&hlw_count,0,0);
    if((LONG64)index>=count || index>=HLW_ROWS) return 0;
    const hlw_row *r=&hlw_rows[index];
    if(r->word==2u) {
        int n=snprintf(out,cap,"index=%llu tick=%llu thread=%x rva=%x word=exec fields=",(unsigned long long)index,(unsigned long long)r->tick,r->thread,r->rva);
        for(unsigned f=0;f<r->count && f<HLW_FIELDS && n>0 && (size_t)n<cap;f++) n+=snprintf(out+n,cap-(size_t)n,"%s%llx",f?",":"",(unsigned long long)r->fields[f]);
        return n>0 && (size_t)n<cap?n:0;
    }
    int n=snprintf(out,cap,"index=%llu tick=%llu thread=%x rva=%x word=%s value=%016llx chain=",(unsigned long long)index,
        (unsigned long long)r->tick,r->thread,r->rva,r->word?"shield":"hull",(unsigned long long)r->value);
    for(unsigned f=0;f<r->count && n>0 && (size_t)n<cap;f++) n+=snprintf(out+n,cap-(size_t)n,"%s%x",f?",":"",r->frames[f]);
    return n>0 && (size_t)n<cap?n:0;
}
static int hlw_status(char *out,size_t cap) {
    const int n=snprintf(out,cap,"configured=%d armed=%d index=%u exec=%x window=%llu-%llu threads=%u writes=%lld hull=%llx shield=%llx stage=%s",
        hlw_configured,hlw_armed,hlw_index,hlw_exec,(unsigned long long)hlw_first,(unsigned long long)hlw_last,hlw_threads,
        (long long)InterlockedCompareExchange64(&hlw_count,0,0),(unsigned long long)(uintptr_t)hlw_hull,(unsigned long long)(uintptr_t)hlw_shield,hlw_stage);
    return n>0 && (size_t)n<cap?n:0;
}
