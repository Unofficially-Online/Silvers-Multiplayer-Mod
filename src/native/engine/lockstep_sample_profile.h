/* Diagnostic, DEFAULT OFF: native_gate_sample_profile = sample period in ms (1..50).
 * Where the MoveWorker's frame goes (attention study C9,
 * reports/LOCKSTEP-ATTENTION-STUDY-20261101.txt section 8; also roadmap C10).
 * FRAME_TIMING says how long the simulation thread's frame takes (sim_us); this says
 * inside which engine functions that time is spent.
 *
 * A sampler thread, created at arm, wakes every period. While the gate is active and
 * has admitted a frame it suspends the MoveWorker (ui_thread: the thread that armed, or
 * the one the gate adopts later in snapshot boot; the sampler follows it, retargets=),
 * reads its context and walks up to SPROF_DEPTH frames with RtlVirtualUnwind over the
 * function tables it located at arm (X4.exe, this DLL and every module loaded then),
 * checking every stack pointer against the thread's own stack bounds (its TEB, read at
 * each sample) and under SEH. Nothing that takes a loader, heap or gate lock runs while
 * the thread is suspended. It then resumes the thread and counts, in fixed tables:
 *   mark k  samples with a frame inside engine function k (inclusive time; the table
 *           below), matched by the start of the function that owns the frame (cold
 *           fragments through their chained unwind data);
 *   inner   the innermost X4 code of the sample: the start of the leaf's function when
 *           the leaf is in X4, else the X4 return address that called out (a wait, a
 *           gate hook, the CRT: site=1), the SPROF_TOP largest as rows;
 *   leaf    x4 / gate (this DLL) / other module / unknown code (JIT, no module);
 *   step    the same, only for samples taken while gate_sim_started is set (the
 *           simulation window from the pathing kick to the next FrameTick wait, which
 *           the mass traffic wait hook closes; without that hook it never closes).
 * It only reads: no game memory is written and no code is patched, so no simulated
 * value can change. The MoveWorker is paused while it is sampled (pause_us,
 * pause_max_us), a wall-clock effect of the same kind as waiting for the relay. The
 * marks name addresses of the pinned build (the gate checks EXE_SHA at start); a wrong
 * one would mislabel a count, never touch the game. Known risk of any suspending sampler:
 * an exception during a walk is dispatched while the MoveWorker is suspended, so if that
 * thread held the loader's function-table lock exclusively (a module load) the process
 * would hang; every stack pointer is validated first and faults= counts what still
 * happens. Diagnostic runs only. Status SAMPLE_PROFILE; rows
 * SAMPLE_PROFILE_ROW kind=mark|inner at stop, read by tools/dev/census_profile.py. */
#define SPROF_MODULES 512u
#define SPROF_DEPTH 48u
#define SPROF_INNER 4096u /* power of two */
#define SPROF_TOP 64u
#define SPROF_SITE 0x80000000u
typedef struct {uintptr_t base,end;const RUNTIME_FUNCTION *table;DWORD count;} sprof_module;
typedef struct {uint32_t rva;const char *label;uint64_t count,step;} sprof_mark;
/* Engine functions of the pinned build, by .pdata start (labels are ours). */
static sprof_mark sprof_marks[]={
    {0xef4400u,"moveworker_run",0,0},      /* U::MoveWorker::Run: the whole thread */
    {0x122b360u,"gameclient_move",0,0},    /* VBI slot 3: events, MD, AI, universe update */
    {0x9fdef0u,"universe_update",0,0},     /* UniverseFrameUpdate */
    {0xba600u,"physics_step",0,0},         /* XPhys::Scene::Step (every scene; Jolt jobs run inside it) */
    {0x13d3460u,"jolt_update",0,0},        /* JPH::PhysicsSystem::Update */
    {0x106d250u,"ai_director",0,0},        /* AIDirector::Move: AI scripts */
    {0x1121f80u,"md_scheduler",0,0},       /* MDScheduler_Update: mission director */
    {0x834950u,"zone_move",0,0},           /* U::Zone::Move: the per-zone Move tree */
    {0x7cc810u,"ship_move",0,0},           /* U::Ship::Move */
    {0x6ccf90u,"object_move",0,0},         /* U::Object::Move */
    {0x748120u,"positional_move",0,0},     /* U::Positional::Move */
    {0x3d5660u,"set_attention",0,0},       /* U::Component::SetAttention (and its change handlers) */
    {0x8185b0u,"weapon_fire",0,0},         /* U::Weapon slot 998: a shot */
    {0xd73e00u,"spawn_effect",0,0},        /* SpawnEffect */
    {0x767410u,"region_move",0,0},         /* U::Region::Move: asteroid/debris fields */
    {0xe8f250u,"agent_pathing",0,0},       /* Agent_UpdatePathing */
    {0x83e960u,"body_pass",0,0},           /* UniverseFrameUpdate's body pass */
    {0x97dff0u,"camera_context",0,0},      /* camera enter/leave events */
    {0xb3bad0u,"ui_move",0,0},             /* VBI slot 6: UI::CUIController::Move */
    {0x122bfc0u,"render_cameras",0,0},     /* VBI slot 10: GameClient render bank, every camera */
    {0xf0b870u,"job_engine",0,0},          /* VBI slot 11: U::JobEngine */
    {0x10b12c0u,"gravidar_publish",0,0},   /* the Gravidar publish the gate runs before the pathing release (lockstep_gravidar.h) */
    /* The region thread's pass (native_gate_sample_profile_thread = 'region'; lockstep_region_camera.h field_stores). */
    {0xef30b0u,"region_run",0,0},          /* U::Regions::RegionManager::Run: the whole pass */
    {0xef2e90u,"region_removed",0,0},      /* Run's removed fields */
    {0xeea8a0u,"region_store_pass",0,0},   /* one store's window around its view point: what leaves, what is generated */
    {0xee7290u,"region_generate",0,0},     /* one cell's content */
    {0xeed4c0u,"region_exclude",0,0},      /* a big object's exclusion of the smaller levels' cells */
    {0xee5eb0u,"region_entry_reset",0,0},  /* a cell given up */
    {0xeeb530u,"region_store_unload",0,0}, /* a store unloaded (a new holder) */
    {0x785db0u,"region_cell_zone",0,0},   /* the cell's zone found or made */
    /* 3 Dec (the step's serial chain by subsystem): the rest of UniverseFrameUpdate's own phases and the script engine. */
    {0x99bb50u,"due_events",0,0},          /* U::EventSystem_ProcessDueEvents: due events and their listeners (MD cues too) */
    {0x99a3f0u,"post_event",0,0},          /* U::EventSource::PostEvent: an event delivered at once */
    {0xb58bb0u,"script_exec",0,0},         /* the script interpreter's ExecState run (AI scripts, MD actions) */
    {0x3b8280u,"cluster_move",0,0},        /* U::Cluster slot 674: a cluster's Move */
    {0x784230u,"sector_move",0,0},         /* U::Sector::Move: a sector's own pass and its zones */
    {0xeac170u,"wait_swap",0,0},           /* WaitAndSwapBuffers: the pathing orders and the bank flip */
    {0x3d4a80u,"build_cache",0,0},         /* U::Component::BuildCache: the view cache build */
    {0xef41e0u,"publish_views",0,0},       /* PublishComponentViewCache */
    {0x1092e80u,"release_list",0,0}};      /* the release list (zero-reference entries) */
#define SPROF_MARKS (sizeof(sprof_marks)/sizeof(*sprof_marks))
static sprof_module sprof_modules[SPROF_MODULES];
static unsigned sprof_module_count,sprof_x4=UINT_MAX,sprof_self=UINT_MAX;
typedef struct {uint32_t key;uint64_t count,step;} sprof_count;
static sprof_count sprof_inner[SPROF_INNER],sprof_top[SPROF_TOP];
static unsigned sprof_top_count;
static volatile uint64_t sprof_samples,sprof_step,sprof_walked,sprof_leaf_x4,sprof_leaf_gate,sprof_leaf_other,sprof_leaf_unknown,
    sprof_truncated,sprof_unwalked,sprof_faults,sprof_failed,sprof_dropped,sprof_frames,sprof_pause_us,sprof_pause_max_us;
static unsigned sprof_period_ms;
static int sprof_armed;
static const char *sprof_stage="idle";
static HANDLE sprof_thread,sprof_stop_event,sprof_target;
static unsigned char *sprof_teb;
static CONTEXT sprof_context; /* the sampler thread's only; CONTEXT is 16-byte aligned */
static uintptr_t sprof_pcs[SPROF_DEPTH];
typedef struct {LONG exit_status;PVOID teb;PVOID process,thread;ULONG_PTR affinity;LONG priority,base_priority;} sprof_thread_info;
typedef LONG (NTAPI *sprof_query_fn)(HANDLE,int,PVOID,ULONG,PULONG);
static sprof_query_fn sprof_query;
static DWORD sprof_target_id;
static volatile uint64_t sprof_retargets;
/* Another thread than the MoveWorker (native_gate_sample_profile_thread = 'region' | 'traffic', set after the arm): the
 * thread of one of the two passes the gate joins (lockstep_mass_traffic.h), sampled at all times; its step= counts are the
 * samples taken while its pass ran (the task's ready byte clear), which is the time the gate tick's join waits for.
 * The function answers the thread's id (0: not known yet, no sample) and whether its pass runs. */
static DWORD (*volatile sprof_other)(int *busy);
static uint64_t sprof_other_started;   /* the sampler thread's: when the other thread's current pass was first seen busy (spikes) */
/* Follow ui_thread: snapshot boot adopts the in-game MoveWorker as ui_thread at the first
 * admitted frame (accept_ui), after the probe armed on the loading thread. On the sampler
 * thread, with nothing suspended: a handle and the TEB (ThreadBasicInformation) of the new id. */
static int sprof_follow(DWORD id) {
    if(id==sprof_target_id && sprof_target) return 1;
    HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,id);
    sprof_thread_info info;memset(&info,0,sizeof(info));
    if(!h || !sprof_query || sprof_query(h,0,&info,sizeof(info),NULL)<0 || !info.teb) {if(h) CloseHandle(h);return 0;}
    if(sprof_target) CloseHandle(sprof_target);
    sprof_target=h;sprof_teb=(unsigned char *)info.teb;sprof_target_id=id;++sprof_retargets;return 1;
}
/* A mapped image's function table, read from its own headers. */
static int sprof_module_fill(sprof_module *m,const unsigned char *base) {
    const IMAGE_DOS_HEADER *dos=(const void *)base;
    if(!base || dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0 || dos->e_lfanew>4096) return 0;
    const IMAGE_NT_HEADERS64 *nt=(const void *)(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC) return 0;
    const IMAGE_DATA_DIRECTORY *d=&nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    m->base=(uintptr_t)base;m->end=m->base+nt->OptionalHeader.SizeOfImage;
    m->table=d->VirtualAddress && d->Size>=sizeof(RUNTIME_FUNCTION) && d->VirtualAddress+d->Size<=nt->OptionalHeader.SizeOfImage?
        (const RUNTIME_FUNCTION *)(base+d->VirtualAddress):NULL;
    m->count=m->table?d->Size/(DWORD)sizeof(RUNTIME_FUNCTION):0;
    return 1;
}
static int sprof_module_order(const void *a,const void *b) {
    const sprof_module *x=a,*y=b;return x->base<y->base?-1:x->base>y->base;
}
/* Every module loaded now (K32EnumProcessModules), sorted; x4 is the module at x4_base. */
typedef BOOL (WINAPI *sprof_enum_fn)(HANDLE,HMODULE *,DWORD,LPDWORD);
static int sprof_tables(const unsigned char *x4_base) {
    static HMODULE handles[SPROF_MODULES];DWORD bytes=0;
    sprof_enum_fn enumerate=(sprof_enum_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32EnumProcessModules");
    if(!enumerate || !enumerate(GetCurrentProcess(),handles,sizeof(handles),&bytes)) return 0;
    unsigned n=0;HMODULE self=NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)(void *)sprof_tables,&self);
    for(DWORD i=0;i<bytes/sizeof(HMODULE) && i<SPROF_MODULES;i++) if(sprof_module_fill(&sprof_modules[n],(const unsigned char *)handles[i])) ++n;
    qsort(sprof_modules,n,sizeof(*sprof_modules),sprof_module_order);
    sprof_module_count=n;sprof_x4=sprof_self=UINT_MAX;
    for(unsigned i=0;i<n;i++) {
        if(sprof_modules[i].base==(uintptr_t)x4_base) sprof_x4=i;
        if(sprof_modules[i].base==(uintptr_t)self) sprof_self=i;
    }
    return sprof_x4!=UINT_MAX && sprof_modules[sprof_x4].table;
}
static unsigned sprof_module_of(uintptr_t pc) {
    unsigned lo=0,hi=sprof_module_count;
    while(lo<hi) {unsigned mid=(lo+hi)/2;if(sprof_modules[mid].base<=pc) lo=mid+1;else hi=mid;}
    return lo && pc<sprof_modules[lo-1].end?lo-1:UINT_MAX;
}
static const RUNTIME_FUNCTION *sprof_entry(const sprof_module *m,uintptr_t pc) {
    if(!m->table || pc<m->base || pc>=m->end) return NULL;
    uint32_t rva=(uint32_t)(pc-m->base);DWORD lo=0,hi=m->count;
    while(lo<hi) {
        DWORD mid=(lo+hi)/2;const RUNTIME_FUNCTION *f=&m->table[mid];
        if(rva<f->BeginAddress) hi=mid;else if(rva>=f->EndAddress) lo=mid+1;else return f;
    }
    return NULL;
}
/* The start of the function that owns an entry: a chained (cold) fragment's unwind data
 * ends with its parent's RUNTIME_FUNCTION. */
static uint32_t sprof_owner(const sprof_module *m,const RUNTIME_FUNCTION *f) {
    for(unsigned depth=0;depth<8;depth++) {
        uintptr_t info=m->base+(f->UnwindData&~1u);
        if(info+4>m->end) break;
        const unsigned char *u=(const unsigned char *)info;
        if(!((u[0]>>3)&UNW_FLAG_CHAININFO)) break;
        uintptr_t parent=info+4+(((uintptr_t)u[2]+1u)&~(uintptr_t)1u)*2u;
        if(parent+sizeof(RUNTIME_FUNCTION)>m->end) break;
        f=(const RUNTIME_FUNCTION *)parent;
    }
    return f->BeginAddress;
}
/* Walk a suspended thread's context (modified). Returns the number of pcs; *why: 0 end of
 * stack, 1 depth limit, 2 code outside every module, 3 stack pointer out of bounds. */
static unsigned sprof_walk(CONTEXT *c,uintptr_t lo,uintptr_t hi,uintptr_t *pcs,unsigned cap,int *why) {
    unsigned n=0;*why=1;
    while(n<cap) {
        uintptr_t pc=(uintptr_t)c->Rip;
        if(!pc) {*why=0;return n;}
        pcs[n]=pc;
        const unsigned index=sprof_module_of(pc);
        if(index==UINT_MAX) {*why=2;return n+1;}
        if(c->Rsp<lo || c->Rsp+8>hi) {*why=3;return n+1;}
        const sprof_module *m=&sprof_modules[index];
        /* A return address may follow a call that ends its function: look it up one byte back. */
        const RUNTIME_FUNCTION *f=sprof_entry(m,n?pc-1:pc);
        ++n;
        if(!f) {c->Rip=*(DWORD64 *)c->Rsp;c->Rsp+=8;} /* a leaf without unwind data */
        else {PVOID data=NULL;DWORD64 frame=0;RtlVirtualUnwind(UNW_FLAG_NHANDLER,m->base,pc,(PRUNTIME_FUNCTION)f,c,&data,&frame,NULL);}
        if(c->Rip && (c->Rsp<lo || c->Rsp>hi)) {*why=3;return n;}
    }
    return n;
}
static void sprof_count_add(sprof_count *table,unsigned size,uint32_t key,int step) {
    for(unsigned n=0,h=(unsigned)(lockstep_mix(key)&(size-1));n<size;n++,h=(h+1)&(size-1)) {
        if(table[h].count && table[h].key!=key) continue;
        table[h].key=key;++table[h].count;if(step) ++table[h].step;return;
    }
    ++sprof_dropped;
}
static void sprof_inner_add(uint32_t key,int step) {sprof_count_add(sprof_inner,SPROF_INNER,key,step);}
/* gate  the innermost frame in this DLL below the first X4 frame of the sample: the start of its function (the gate's
 *       own unwind table), flagged calls=1 when it is not the leaf (it waits, makes a system call or runs the CRT): the
 *       gate's own time per function, which the inner rows show only as the X4 call site of its hook (rows kind=gate;
 *       names from an object file of the same sources). */
#define SPROF_GATE 4096u /* power of two */
#define SPROF_GATE_CALLS 0x80000000u
static sprof_count sprof_gate[SPROF_GATE],sprof_gate_top[SPROF_TOP];
static unsigned sprof_gate_top_count;
/* gatecaller: the innermost gate function of the sample (a leaf that calls nothing: memcpy, a hash; or one that waits or
 * calls into the system: a stack walk's RtlVirtualUnwind) and the first gate function of another start that called it,
 * then that caller and its own caller (a sample counts in two rows), keyed (callee's index << 24) | caller rva: who
 * copies, who walks, and for whom. Callees are numbered as they come (at most 255); rows show them as leaf=. */
static sprof_count sprof_gate_caller[SPROF_GATE],sprof_gate_caller_top[SPROF_TOP];
static unsigned sprof_gate_caller_top_count;
static uint32_t sprof_leaves[256];static unsigned sprof_leaf_count;
static unsigned sprof_leaf_index(uint32_t rva) {
    for(unsigned i=0;i<sprof_leaf_count;i++) if(sprof_leaves[i]==rva) return i;
    if(sprof_leaf_count<255) {sprof_leaves[sprof_leaf_count]=rva;return sprof_leaf_count++;}
    return 255;
}
static uint32_t sprof_rva900(uint32_t rva) {
    const size_t r=x4_rva900(rva);return r==X4_NO_RVA || r>=SPROF_SITE?0u:(uint32_t)r;
}
/* After the thread runs again: classify and count one sample (*seen: its marks, *innermost: its inner key, 0: none). */
static void sprof_tally(const uintptr_t *pcs,unsigned n,int why,int step,uint64_t *out_seen,uint32_t *innermost) {
    *out_seen=0;*innermost=0;
    ++sprof_samples;if(step) ++sprof_step;
    if(!n) {++sprof_unwalked;return;}
    ++sprof_walked;sprof_frames+=n;if(why==1) ++sprof_truncated;
    const unsigned leaf=sprof_module_of(pcs[0]);
    if(leaf==UINT_MAX) ++sprof_leaf_unknown;else if(leaf==sprof_x4) ++sprof_leaf_x4;else if(leaf==sprof_self) ++sprof_leaf_gate;else ++sprof_leaf_other;
    if(sprof_x4==UINT_MAX) return;
    const sprof_module *x4=&sprof_modules[sprof_x4];
    if(sprof_self!=UINT_MAX) {
        const sprof_module *g=&sprof_modules[sprof_self];
        for(unsigned i=0;i<n;i++) {
            if(pcs[i]>=x4->base && pcs[i]<x4->end) break;
            if(pcs[i]<g->base || pcs[i]>=g->end) continue;
            const RUNTIME_FUNCTION *f=sprof_entry(g,i?pcs[i]-1:pcs[i]);
            const uint32_t owner=f?sprof_owner(g,f):(uint32_t)(pcs[i]-g->base);
            sprof_count_add(sprof_gate,SPROF_GATE,(owner&~SPROF_GATE_CALLS)|(i?SPROF_GATE_CALLS:0u),step);
            /* the innermost gate function: its first gate caller of another function, and that one's (two rows: a helper
             * such as read_local or unwind_capture shows who called it) */
            uint32_t callee=owner;unsigned pairs=0;
            for(unsigned j=i+1;j<n && pairs<2;j++) {
                if(pcs[j]>=x4->base && pcs[j]<x4->end) break;
                if(pcs[j]<g->base || pcs[j]>=g->end) continue;
                const RUNTIME_FUNCTION *cf=sprof_entry(g,pcs[j]-1);
                const uint32_t caller=cf?sprof_owner(g,cf):(uint32_t)(pcs[j]-g->base);
                if(caller==callee) continue;
                sprof_count_add(sprof_gate_caller,SPROF_GATE,(sprof_leaf_index(callee)<<24)|(caller&0xffffffu),step);
                callee=caller;++pairs;
            }
            break;
        }
    }
    uint64_t seen=0;int inner=0;
    for(unsigned i=0;i<n;i++) {
        if(pcs[i]<x4->base || pcs[i]>=x4->end) continue;
        const RUNTIME_FUNCTION *f=sprof_entry(x4,i?pcs[i]-1:pcs[i]);
        /* The marks and the rows name X4 9.00 RVAs: a later build's addresses go through its map (lockstep_builds.h;
         * before 4 Dec the hotfix's own RVAs were compared with the 9.00 marks, and only the functions in front of the
         * first moved one, physics_step, ever counted). Code the 9.00 image has no counterpart of counts as rva 0. */
        const uint32_t owner=f?sprof_rva900(sprof_owner(x4,f)):0;
        if(!inner) {inner=1;*innermost=i?SPROF_SITE|sprof_rva900((uint32_t)(pcs[i]-x4->base)):owner;sprof_inner_add(*innermost,step);}
        if(owner) for(unsigned k=0;k<SPROF_MARKS && k<64;k++) if(sprof_marks[k].rva==owner) seen|=1ULL<<k;
    }
    for(unsigned k=0;k<SPROF_MARKS && k<64;k++) if((seen>>k)&1u) {++sprof_marks[k].count;if(step) ++sprof_marks[k].step;}
    *out_seen=seen;
}
/* Spikes, DEFAULT OFF (native_gate_sample_spike_ms = S, beside native_gate_sample_profile): the samples of every
 * simulation window (gate_sim_started, one step) that lasted at least S ms, as one SAMPLE_SPIKE row each: the tick, the
 * window's length (its first sample to its last plus a period), per mark how many of its samples were inside it, and its
 * three most frequent innermost X4 functions or call sites. The window's samples wait in a buffer of the sampler
 * thread; a short window's are dropped. The rows go through a ring the UI thread drains (gate.sample_spike()). Reads
 * only, like the sampler. With native_gate_sample_profile_thread (region, traffic) a window is one pass of that thread
 * (from the first sample that finds it busy to the last), so a slow pass the gate's join waits for gets its row. */
#define SPROF_SPIKE_SAMPLES 8192u
#define SPROF_SPIKE_RING 128u
/* Stacks (6 Dec, spikes): per top key the stack of the window's first sample with that key, innermost first, at most
 * SPROF_SPIKE_FRAMES frames: X4 frames as 9.00 RVAs (the leaf's pc, then return addresses), this DLL's as g:RVA, another
 * module's as name:RVA, code in no module as ?. Row fields stack0= (all frames), stack1= and stack2= (the first
 * SPROF_SPIKE_FRAMES_MORE): who called the hot code, which the innermost X4 function alone does not say. */
#define SPROF_SPIKE_FRAMES 24u
#define SPROF_SPIKE_FRAMES_MORE 12u
#define SPROF_STK_X4 0xfffeu
#define SPROF_STK_NONE 0xffffu
typedef struct {uint64_t tick,us;uint32_t samples,lost;uint32_t marks[64];uint32_t top[3],top_n[3];
                uint64_t stack[3][SPROF_SPIKE_FRAMES];uint8_t depth[3];} sprof_spike;
static uint64_t sprof_spike_us;                       /* 0: off */
static uint64_t sprof_win_start,sprof_win_tick,sprof_win_last;
static uint32_t sprof_win_n,sprof_win_lost;
static uint64_t sprof_win_seen[SPROF_SPIKE_SAMPLES];
static uint32_t sprof_win_inner[SPROF_SPIKE_SAMPLES];
static uint64_t sprof_win_stack[SPROF_SPIKE_SAMPLES][SPROF_SPIKE_FRAMES];
static uint8_t sprof_win_depth[SPROF_SPIKE_SAMPLES];
static uint32_t sprof_win_order[SPROF_SPIKE_SAMPLES];
/* The sample being noted (sprof_sample sets it before sprof_spike_note): frame codes (module index << 32) | RVA, the
 * index SPROF_STK_X4 for X4 (9.00 RVA), SPROF_STK_NONE for code in no module. */
static uint64_t sprof_note_stack[SPROF_SPIKE_FRAMES];
static unsigned sprof_note_depth;
static unsigned sprof_stack_encode(const uintptr_t *pcs,unsigned n,uint64_t *out) {
    unsigned d=0;
    for(unsigned i=0;i<n && d<SPROF_SPIKE_FRAMES;i++) {
        const unsigned m=sprof_module_of(pcs[i]);
        if(m==UINT_MAX) out[d++]=(uint64_t)SPROF_STK_NONE<<32;
        else if(m==sprof_x4) out[d++]=((uint64_t)SPROF_STK_X4<<32)|sprof_rva900((uint32_t)(pcs[i]-sprof_modules[m].base));
        else out[d++]=((uint64_t)m<<32)|(uint32_t)(pcs[i]-sprof_modules[m].base);
    }
    return d;
}
static sprof_spike sprof_spikes[SPROF_SPIKE_RING];
static volatile LONG64 sprof_spike_head,sprof_spike_tail,sprof_spike_dropped,sprof_spike_windows;
static const uint32_t *sprof_order_keys;   /* sprof_index_order's keys (the sampler thread's only) */
static int sprof_index_order(const void *a,const void *b) {   /* sample indexes by key, then index */
    const uint32_t i=*(const uint32_t*)a,j=*(const uint32_t*)b,x=sprof_order_keys[i],y=sprof_order_keys[j];
    return x!=y?(x<y?-1:1):(i<j?-1:i>j);
}
static void sprof_spike_close(void) {
    if(!sprof_win_start) return;
    LARGE_INTEGER f;QueryPerformanceFrequency(&f);
    const uint64_t us=f.QuadPart?(sprof_win_last-sprof_win_start)*1000000/(uint64_t)f.QuadPart+sprof_period_ms*1000u:0;
    ++sprof_spike_windows;
    if(us>=sprof_spike_us && sprof_win_n) {
        const LONG64 head=sprof_spike_head;
        if(head-InterlockedCompareExchange64(&sprof_spike_tail,0,0)>=(LONG64)SPROF_SPIKE_RING) ++sprof_spike_dropped;
        else {
            sprof_spike *s=&sprof_spikes[head%SPROF_SPIKE_RING];memset(s,0,sizeof(*s));
            s->tick=sprof_win_tick;s->us=us;s->samples=sprof_win_n;s->lost=sprof_win_lost;
            for(uint32_t i=0;i<sprof_win_n;i++) for(unsigned k=0;k<SPROF_MARKS && k<64;k++) if((sprof_win_seen[i]>>k)&1u) ++s->marks[k];
            for(uint32_t i=0;i<sprof_win_n;i++) sprof_win_order[i]=i;
            sprof_order_keys=sprof_win_inner;qsort(sprof_win_order,sprof_win_n,sizeof(uint32_t),sprof_index_order);
            for(uint32_t i=0;i<sprof_win_n;) {
                uint32_t j=i;const uint32_t key=sprof_win_inner[sprof_win_order[i]];
                while(j<sprof_win_n && sprof_win_inner[sprof_win_order[j]]==key) ++j;
                const uint32_t c=j-i,first=sprof_win_order[i];   /* the stable order: the key's first sample */
                if(key) for(unsigned t=0;t<3;t++) if(c>s->top_n[t]) {
                    for(unsigned u=2;u>t;u--) {
                        s->top[u]=s->top[u-1];s->top_n[u]=s->top_n[u-1];s->depth[u]=s->depth[u-1];
                        memcpy(s->stack[u],s->stack[u-1],sizeof(s->stack[u]));
                    }
                    s->top[t]=key;s->top_n[t]=c;s->depth[t]=sprof_win_depth[first];
                    memcpy(s->stack[t],sprof_win_stack[first],sizeof(s->stack[t]));break;
                }
                i=j;
            }
            InterlockedExchange64(&sprof_spike_head,head+1);
        }
    }
    sprof_win_start=0;sprof_win_n=0;sprof_win_lost=0;
}
static void sprof_spike_note(int step,uint64_t started,uint64_t now,uint64_t seen,uint32_t inner) {
    if(!sprof_spike_us) return;
    if(sprof_win_start && (!step || started!=sprof_win_start)) sprof_spike_close();
    if(!step || !started) return;
    if(!sprof_win_start) {sprof_win_start=started;sprof_win_tick=stats.issued;}
    if(sprof_win_n<SPROF_SPIKE_SAMPLES) {
        sprof_win_seen[sprof_win_n]=seen;sprof_win_inner[sprof_win_n]=inner;
        const unsigned d=sprof_note_depth<SPROF_SPIKE_FRAMES?sprof_note_depth:SPROF_SPIKE_FRAMES;
        sprof_win_depth[sprof_win_n]=(uint8_t)d;memcpy(sprof_win_stack[sprof_win_n],sprof_note_stack,d*sizeof(uint64_t));
        ++sprof_win_n;
    }
    else ++sprof_win_lost;
    sprof_win_last=now;
}
/* A module's file name without its folder and extension, at most 15 characters (UI thread; '' when unknown). */
static const char *sprof_module_name(unsigned index) {
    static char names[SPROF_MODULES][16];static uint8_t named[SPROF_MODULES];
    if(index>=sprof_module_count || index>=SPROF_MODULES) return "m";
    if(!named[index]) {
        char path[MAX_PATH];DWORD got=GetModuleFileNameA((HMODULE)sprof_modules[index].base,path,MAX_PATH);
        const char *base=path;if(!got || got>=MAX_PATH) {path[0]=0;got=0;}
        for(DWORD i=0;i<got;i++) if(path[i]=='\\' || path[i]=='/') base=path+i+1;
        unsigned k=0;for(;base[k] && base[k]!='.' && k<15;k++) names[index][k]=base[k];
        names[index][k]=0;if(!k) {names[index][0]='m';names[index][1]=0;}
        named[index]=1;
    }
    return names[index];
}
/* The next spike row (UI thread), 0 when none waits. */
static int sprof_spike_row(char *out,size_t capacity) {
    const LONG64 tail=sprof_spike_tail;
    if(tail>=InterlockedCompareExchange64(&sprof_spike_head,0,0)) return 0;
    const sprof_spike *s=&sprof_spikes[tail%SPROF_SPIKE_RING];
    int n=snprintf(out,capacity,"tick=%llu dur_us=%llu samples=%u lost=%u marks=",(unsigned long long)s->tick,(unsigned long long)s->us,
                   s->samples,s->lost);
    for(unsigned k=0;k<SPROF_MARKS && k<64 && n>0 && (size_t)n<capacity;k++) if(s->marks[k])
        n+=snprintf(out+n,capacity-(size_t)n,"%s:%u,",sprof_marks[k].label,s->marks[k]);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," top=");
    for(unsigned t=0;t<3 && n>0 && (size_t)n<capacity;t++) if(s->top_n[t])
        n+=snprintf(out+n,capacity-(size_t)n,"%x%s:%u,",s->top[t]&~SPROF_SITE,(s->top[t]&SPROF_SITE)?"s":"",s->top_n[t]);
    for(unsigned t=0;t<3 && n>0 && (size_t)n<capacity;t++) if(s->top_n[t] && s->depth[t]) {
        n+=snprintf(out+n,capacity-(size_t)n," stack%u=",t);
        const unsigned d=t?(s->depth[t]<SPROF_SPIKE_FRAMES_MORE?s->depth[t]:SPROF_SPIKE_FRAMES_MORE):s->depth[t];
        for(unsigned i=0;i<d && n>0 && (size_t)n<capacity;i++) {
            const unsigned m=(unsigned)(s->stack[t][i]>>32);const uint32_t rva=(uint32_t)s->stack[t][i];
            if(m==SPROF_STK_X4) n+=snprintf(out+n,capacity-(size_t)n,"%x,",rva);
            else if(m==SPROF_STK_NONE) n+=snprintf(out+n,capacity-(size_t)n,"?,");
            else if(m==sprof_self) n+=snprintf(out+n,capacity-(size_t)n,"g:%x,",rva);
            else n+=snprintf(out+n,capacity-(size_t)n,"%s:%x,",sprof_module_name(m),rva);
        }
    }
    InterlockedExchange64(&sprof_spike_tail,tail+1);
    return n>0 && (size_t)n<capacity?n:0;
}
/* One sample of the target thread. */
static void sprof_sample(int busy) {
    LARGE_INTEGER a,b,f;QueryPerformanceCounter(&a);
    if(SuspendThread(sprof_target)==(DWORD)-1) {++sprof_failed;return;}
    unsigned n=0;int why=0,step=0;uint64_t started=0;
    memset(&sprof_context,0,sizeof(sprof_context));sprof_context.ContextFlags=CONTEXT_FULL;
    if(GetThreadContext(sprof_target,&sprof_context)) {
        started=(uint64_t)gate_sim_started.QuadPart;step=busy<0?started!=0:busy;
        if(busy>=0) {   /* another thread's pass: its spike window is the pass itself (busy from its first sample on) */
            if(!busy) sprof_other_started=0;else if(!sprof_other_started) sprof_other_started=(uint64_t)a.QuadPart;
            started=sprof_other_started;
        }
        __try {
            const uintptr_t lo=*(volatile uintptr_t *)(sprof_teb+0x10),hi=*(volatile uintptr_t *)(sprof_teb+0x08); /* NT_TIB StackLimit, StackBase */
            n=sprof_walk(&sprof_context,lo,hi,sprof_pcs,SPROF_DEPTH,&why);
        } __except(EXCEPTION_EXECUTE_HANDLER) {++sprof_faults;n=0;}
    } else ++sprof_failed;
    ResumeThread(sprof_target);
    QueryPerformanceCounter(&b);QueryPerformanceFrequency(&f);
    const uint64_t us=f.QuadPart?(uint64_t)((b.QuadPart-a.QuadPart)*1000000/f.QuadPart):0;
    sprof_pause_us+=us;if(us>sprof_pause_max_us) sprof_pause_max_us=us;
    uint64_t seen;uint32_t inner;
    sprof_tally(sprof_pcs,n,why,step,&seen,&inner);
    sprof_note_depth=sprof_spike_us && step?sprof_stack_encode(sprof_pcs,n,sprof_note_stack):0u;
    sprof_spike_note(step,started,(uint64_t)a.QuadPart,seen,inner);
}
static DWORD WINAPI sprof_main(LPVOID unused) {
    (void)unused;
    HANDLE timer=CreateWaitableTimerExW(NULL,NULL,0x00000002u /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */,0x1F0003u /* TIMER_ALL_ACCESS */);
    if(timer) {
        LARGE_INTEGER due;due.QuadPart=-(LONGLONG)sprof_period_ms*10000;
        if(!SetWaitableTimer(timer,&due,(LONG)sprof_period_ms,NULL,NULL,FALSE)) {CloseHandle(timer);timer=NULL;}
    }
    HANDLE waits[2]={sprof_stop_event,timer};
    for(;;) {
        DWORD w=timer?WaitForMultipleObjects(2,waits,FALSE,1000):WaitForSingleObject(sprof_stop_event,sprof_period_ms);
        if(w==WAIT_OBJECT_0 || w==WAIT_FAILED) break;
        if(!InterlockedCompareExchange((volatile LONG *)&stats.active,0,0) || !stats.issued) continue;
        DWORD id=ui_thread;int busy=-1;
        DWORD (*const other)(int *)=sprof_other;
        if(other && !(id=other(&busy))) continue;   /* that pass's thread has not been seen yet */
        if(!sprof_follow(id)) {++sprof_failed;continue;}
        sprof_sample(busy);
    }
    if(timer) CloseHandle(timer);
    return 0;
}
/* On the MoveWorker (the thread to sample), gate active. Production: x4_base = image. */
static int sprof_arm_on(unsigned period,const unsigned char *x4_base) {
    if(sprof_armed) return sprof_period_ms==period;
    if(period<1 || period>50 || !stats.active || GetCurrentThreadId()!=ui_thread) return 0;
    if(!sprof_tables(x4_base)) {sprof_stage="tables";return 0;}
    for(unsigned k=0;k<SPROF_MARKS;k++) sprof_marks[k].count=sprof_marks[k].step=0;
    memset(sprof_inner,0,sizeof(sprof_inner));sprof_top_count=0;memset(sprof_gate,0,sizeof(sprof_gate));sprof_gate_top_count=0;
    memset(sprof_gate_caller,0,sizeof(sprof_gate_caller));sprof_gate_caller_top_count=0;sprof_leaf_count=0;
    sprof_samples=sprof_step=sprof_walked=sprof_leaf_x4=sprof_leaf_gate=sprof_leaf_other=sprof_leaf_unknown=0;
    sprof_truncated=sprof_unwalked=sprof_faults=sprof_failed=sprof_dropped=sprof_frames=sprof_pause_us=sprof_pause_max_us=0;
    sprof_teb=(unsigned char *)NtCurrentTeb();sprof_target_id=GetCurrentThreadId();sprof_retargets=0;
    sprof_query=(sprof_query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQueryInformationThread");
    if(!DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&sprof_target,
                        THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,0)) {sprof_stage="handle";return 0;}
    sprof_stop_event=CreateEventW(NULL,TRUE,FALSE,NULL);
    sprof_period_ms=period;
    sprof_thread=sprof_stop_event?CreateThread(NULL,0,sprof_main,NULL,0,NULL):NULL;
    if(!sprof_thread) {
        if(sprof_stop_event) CloseHandle(sprof_stop_event);
        CloseHandle(sprof_target);sprof_stop_event=sprof_target=NULL;sprof_stage="thread";return 0;
    }
    SetThreadPriority(sprof_thread,THREAD_PRIORITY_HIGHEST);
    sprof_armed=1;sprof_stage="sampling";return 1;
}
static int sprof_arm(unsigned period) {return sprof_arm_on(period,image);}
/* Gate stop: the sampler ends after its current sample (the target is never left suspended). */
static void sprof_restore(void) {
    if(!sprof_thread) return;
    SetEvent(sprof_stop_event);
    if(WaitForSingleObject(sprof_thread,5000)==WAIT_OBJECT_0) {
        CloseHandle(sprof_thread);CloseHandle(sprof_stop_event);CloseHandle(sprof_target);
        sprof_thread=sprof_stop_event=sprof_target=NULL;sprof_target_id=0;sprof_stage="stopped";
    } else sprof_stage="stop_timeout";
}
static int sprof_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"armed=%d period_ms=%u modules=%u samples=%llu step=%llu walked=%llu leaf=%llu/%llu/%llu/%llu "
        "truncated=%llu unwalked=%llu faults=%llu failed=%llu dropped=%llu frames=%llu pause_us=%llu pause_max_us=%llu retargets=%llu stage=%s",
        sprof_armed,sprof_period_ms,sprof_module_count,(unsigned long long)sprof_samples,(unsigned long long)sprof_step,
        (unsigned long long)sprof_walked,(unsigned long long)sprof_leaf_x4,(unsigned long long)sprof_leaf_gate,
        (unsigned long long)sprof_leaf_other,(unsigned long long)sprof_leaf_unknown,(unsigned long long)sprof_truncated,
        (unsigned long long)sprof_unwalked,(unsigned long long)sprof_faults,(unsigned long long)sprof_failed,
        (unsigned long long)sprof_dropped,(unsigned long long)sprof_frames,(unsigned long long)sprof_pause_us,
        (unsigned long long)sprof_pause_max_us,(unsigned long long)sprof_retargets,sprof_stage);
    return n>0 && (size_t)n<capacity?n:0;
}
static int sprof_top_order(const void *a,const void *b) {
    const sprof_count *x=a,*y=b;
    if(x->count!=y->count) return x->count>y->count?-1:1;
    return x->key<y->key?-1:x->key>y->key;
}
/* The SPROF_TOP largest entries of a table, largest first. */
static unsigned sprof_top_of(const sprof_count *table,unsigned size,sprof_count *top) {
    unsigned count=0;
    for(unsigned i=0;i<size;i++) {
        if(!table[i].count) continue;
        if(count<SPROF_TOP) {top[count++]=table[i];continue;}
        unsigned low=0;for(unsigned j=1;j<SPROF_TOP;j++) if(sprof_top_order(&top[j],&top[low])>0) low=j;
        if(sprof_top_order(&table[i],&top[low])<0) top[low]=table[i];
    }
    qsort(top,count,sizeof(*top),sprof_top_order);
    return count;
}
/* Rows: 0..SPROF_MARKS-1 the marks, then the largest inner entries, then the largest gate functions (the lists are taken
 * when row SPROF_MARKS is asked for). NULL past the end. */
static int sprof_row(unsigned index,char *out,size_t capacity) {
    int n=0;
    if(index<SPROF_MARKS) {
        const sprof_mark *m=&sprof_marks[index];
        n=snprintf(out,capacity,"index=%u kind=mark label=%s rva=%x count=%llu step=%llu",index,m->label,m->rva,
                   (unsigned long long)m->count,(unsigned long long)m->step);
    } else {
        unsigned k=index-(unsigned)SPROF_MARKS;
        if(!k) {
            sprof_top_count=sprof_top_of(sprof_inner,SPROF_INNER,sprof_top);
            sprof_gate_top_count=sprof_top_of(sprof_gate,SPROF_GATE,sprof_gate_top);
            sprof_gate_caller_top_count=sprof_top_of(sprof_gate_caller,SPROF_GATE,sprof_gate_caller_top);
        }
        if(k>=sprof_top_count) {   /* then the gate's functions */
            k-=sprof_top_count;
            if(k>=sprof_gate_top_count) {   /* then the gate leaves' callers */
                k-=sprof_gate_top_count;
                if(k>=sprof_gate_caller_top_count) return 0;
                const uint32_t key=sprof_gate_caller_top[k].key;
                n=snprintf(out,capacity,"index=%u kind=gatecaller rva=%x leaf=%x count=%llu step=%llu",index,key&0xffffffu,
                           sprof_leaves[key>>24],(unsigned long long)sprof_gate_caller_top[k].count,(unsigned long long)sprof_gate_caller_top[k].step);
                return n>0 && (size_t)n<capacity?n:0;
            }
            n=snprintf(out,capacity,"index=%u kind=gate rva=%x calls=%d count=%llu step=%llu",index,sprof_gate_top[k].key&~SPROF_GATE_CALLS,
                       (sprof_gate_top[k].key&SPROF_GATE_CALLS)!=0,(unsigned long long)sprof_gate_top[k].count,(unsigned long long)sprof_gate_top[k].step);
            return n>0 && (size_t)n<capacity?n:0;
        }
        n=snprintf(out,capacity,"index=%u kind=inner rva=%x site=%d count=%llu step=%llu",index,sprof_top[k].key&~SPROF_SITE,
                   (sprof_top[k].key&SPROF_SITE)!=0,(unsigned long long)sprof_top[k].count,(unsigned long long)sprof_top[k].step);
    }
    return n>0 && (size_t)n<capacity?n:0;
}
