/* ---- A ship that passes a gate or an accelerator between two steps is taken through it (native_gate_gate_sweep, a
 * session default; stop 229) ----
 * User report (3 Dec, 0.25.1 on the hotfix build, two players over the internet): "accelerator doesn't work for player
 * 2". The host's log: player 2's travel drive started and was disrupted three times at Mars' accelerator (PILOT_TRAVEL
 * 9773..9934, 10314..10389, 10715..10746) with no sector change; at normal speed later the accelerator took it
 * (tick ~11500). Measured on 1 Dec, the same for X4's own player: in travel mode at 1.6 km/s through Mars' second
 * accelerator, no jump, with and without lockstep_ship_bodies.h.
 *
 * Why [F, X4 9.00 game data and image]. A gate's trigger is a thin cylinder, the part triggerpart_eventhorizon of its
 * component: its collision mesh (the vertices of triggerpart_eventhorizon-collision.xmf) is a disc of radius 1577..1586 m
 * and 50 m thick (z +-25) for the accelerators (props_gates_orb_accelerator_01/02, props_ter_accelerator_01), 1761..1770 m
 * and 52.6 m (z +-26.28) for the jump gates (props_anc_gate_01/02 of props_gates_anc_gate(_anim)_macro,
 * props_ter_gate_01). X4 takes a ship through when its body touches that disc in a physics step (Jolt sensor contact ->
 * CollisionEvent -> TriggerObject slot 539 -> Gate slot 1068 0x5cf940 -> the gate pass 0x5ce690). The step is discrete:
 * a ship that moves farther in one step than the disc is thick plus its own length is on one side at one step and on the
 * other side at the next, and nothing touches. Stock X4 steps the physics once per drawn frame (60 and more a second); a
 * lockstep session steps it once per tick, 30 a second, so a ship in travel mode (2 to 5 km/s, 70 to 170 m a step) flies
 * through. The autopilot does not need the trigger (its path posts the transition itself), nor does an NPC ship.
 *
 * Measured on 3 Dec (action tests gates and gatesnear, 2 clients at 150 ms, 9.00): alone in its sector a player's ship is
 * taken at normal speed and in travel mode at 2.2 km/s (73 m a step), jump gate and accelerator alike. With both players
 * in the sector (both entered it in the same tick) the hand passes of BOTH players went through the gate's plane
 * untouched (travel mode still went through): the trigger's body and the ships' bodies were not in the same frame of the
 * physics scene table (lockstep_view_scenes.h: scene A's anchor moved only at the next latch; contrib/ferrite-p2fall moves
 * it at the sector question, which fixed the pass side by side, not yet a pass while the other player waits beside the
 * gate). Live (0.25.1, the hotfix): both players in the Asteroid Belt, player 1 through at 467 s, player 2 never by hand.
 * This check takes such a ship through as well: it measures positions, not contacts.
 *
 * Here, the same on every client (simulation state only): each gate's frame update (Gate slot 674 0x5cd320, a vtable
 * entry swapped by CAS) runs X4's first, then measures every latched view point's ship (lockstep_view_points.h: every
 * player's ship, slot 1's included) in the gate's own frame (X4's GetTransformRelativeTo 0x3db8a0 at the thread's game
 * time). When the ship's centre was outside the disc's slab on one side and is outside it on the other side now, with
 * no gap in the gate's updates between (one step through it in travel mode, or several inside it at normal speed), and
 * the line between the two outside points crosses the disc within its radius, the crossing is noted. X4's own trigger
 * (Gate slot 1068, also swapped: X4's first, then the mark) marks a crossing it took itself: a contact since the ship
 * left the first side, or until the hand-over. Three ticks later, on the
 * frame thread at the gate tick (the crossings in the order of gate and ship ID), a noted crossing that X4 did not take,
 * whose ship is still in the gate's sector, is handed to X4's own Gate slot 1068 for that ship: X4's checks and pass,
 * as if the trigger had touched it. A ship that touched the disc at a step is X4's; one that never touched it goes
 * through as a finer step would have taken it. Gates of another component (a moving ring: props_ter_gate_02) and every
 * other class (highway gates) are X4's alone.
 * Not covered: the Linux gate (no twin: a mixed session leaves this off).
 * Pins (refuse the arming): Gate slots 674 and 1068 (their vtable entries as X4's), the head of 0x3db8a0. Installed before
 * the snapshot load; every gate tick checks the two entries (stop 229, why entry_lost); the stop restores them.
 * Status GATE_SWEEP: installed, updates (sweeps), crossings (noted), taken (X4's own trigger), fired (handed to X4),
 * left (the ship had left the sector, or the note was too old), why. */
#define GSW_STOP_REASON 229u
#define GSW_GATE_VT 0x2b13b50u            /* U::Gate::vftable */
#define GSW_UPDATE_SLOT 674u
#define GSW_TRIGGER_SLOT 1068u
#define GSW_UPDATE 0x5cd320u              /* U::Gate::vfunc674: the gate's frame update */
#define GSW_UPDATE_SHA "ef502bd01afb0ce035769ee5982ae7bb784e76f46f5ce7a750015e7f10321bc9"   /* first 0x40 bytes */
#define GSW_TRIGGER 0x5cf940u             /* U::Gate::vfunc1068: an object entered the trigger -> the gate pass */
#define GSW_TRIGGER_SIZE 0xd1u
#define GSW_TRIGGER_SHA "75c52273273071230d2e7527f709bd9743c0837e26c59d4ebf144bf193f641a6"
#define GSW_GTR 0x3db8a0u                 /* U::Component::GetTransformRelativeTo */
#define GSW_GTR_SHA "bb8585368571f53e76ee392e85d1477845539c1e2db1ad1abf3a37c8c4dec521"   /* first 0x40 bytes */
#define GSW_ENTRIES 64u
#define GSW_DELAY 3u                      /* ticks between a noted crossing and its hand-over */
#define GSW_GAP 4u                        /* the most ticks between two updates of a gate that still make a pair */
#define GSW_NEAR 20000.0f                 /* a ship farther from a gate is not measured */
typedef void (*gsw_update_fn)(void *gate);
typedef void (*gsw_trigger_fn)(void *gate,void *object);
typedef void (*gsw_gtr_fn)(void *component,float *inout,double time,void *space,unsigned char flag);
/* The trigger discs by the gate's macro (9.00 game data; radius: the mesh's inner vertices, half thickness: its z). */
static const struct {const char *macro;float radius,half;} gsw_discs[]={
    {"props_gates_orb_accelerator_01_macro",1577.0f,25.0f},{"props_gates_orb_accelerator_02_macro",1577.0f,25.0f},
    {"props_ter_accelerator_01_macro",1577.0f,25.0f},{"props_gates_anc_gate_macro",1761.0f,26.28f},
    {"props_gates_anc_gate_anim_macro",1761.0f,26.28f},{"props_ter_gate_01_macro",1761.0f,26.28f}};
#define GSW_DISCS (sizeof(gsw_discs)/sizeof(*gsw_discs))
typedef struct {
    uint64_t gate_id,ship_id,tick,noted;
    void *gate,*ship;
    float x,y,z;                          /* the ship's last point outside the slab, on side `side` */
    signed char side;                     /* +1 / -1: that side; 0: none yet (or a gap in the updates) */
    unsigned char used,pending,taken,touched;
} gsw_entry;
static gsw_entry gsw_entries[GSW_ENTRIES];
static CRITICAL_SECTION gsw_lock;static volatile LONG gsw_lock_ready;
static int gsw_armed,gsw_installed;
static const char *gsw_why="-",*gsw_check_why="-";
static volatile LONG64 gsw_updates,gsw_crossings,gsw_taken,gsw_fired,gsw_left;
/* X4's functions (gsw_pins), or a test's. */
static struct {gsw_update_fn update;gsw_trigger_fn trigger;gsw_gtr_fn gtr;double *(*now)(void);uint64_t (*tick)(void);
               int (*is_class)(void *component,int cls);int (*disc)(void *gate,float *radius,float *half);} gsw_fn;
static void gsw_lock_on(void) {
    if(InterlockedCompareExchange(&gsw_lock_ready,1,0)==0) InitializeCriticalSection(&gsw_lock),InterlockedExchange(&gsw_lock_ready,2);
    while(InterlockedCompareExchange(&gsw_lock_ready,2,2)!=2) YieldProcessor();
    EnterCriticalSection(&gsw_lock);
}
static void gsw_lock_off(void) {LeaveCriticalSection(&gsw_lock);}
static double *gsw_now_native(void) {   /* the thread's game time (TLS+0x300), NULL before X4 set the thread up (+0x10) */
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    unsigned char *block=tls?(unsigned char*)tls[0]:NULL;
    return block && block[0x10]?(double*)(block+0x300):NULL;
}
static uint64_t gsw_tick_native(void) {return stats.issued;}
static int gsw_is_class_native(void *component,int cls) {
    void **vtable=NULL;if(!component || !read_local(component,&vtable,8) || !vtable) return 0;
    return ((unsigned char(*)(void*,int))vtable[573])(component,cls)!=0;
}
/* The gate's disc by its macro's id (the component's macro at +0x60, its id an MSVC std::string at +0x20). */
static int gsw_disc_native(void *gate,float *radius,float *half) {
    unsigned char *macro=NULL,s[0x20];uint64_t size=0,capacity=0,p=0;char name[64];
    if(!gate || !read_local((unsigned char*)gate+0x60,&macro,8) || !macro || !read_local(macro+0x20,s,sizeof(s))) return 0;
    memcpy(&size,s+0x10,8);memcpy(&capacity,s+0x18,8);memcpy(&p,s,8);
    if(!size || size>=sizeof(name) || capacity<size) return 0;
    if(capacity<16) memcpy(name,s,(size_t)size);
    else if(!read_local((const void*)(uintptr_t)p,name,(size_t)size)) return 0;
    name[size]=0;
    for(unsigned i=0;i<GSW_DISCS;i++) if(!strcmp(name,gsw_discs[i].macro)) {*radius=gsw_discs[i].radius;*half=gsw_discs[i].half;return 1;}
    return 0;
}
static void *gsw_sector_of(void *component) {   /* the sector ancestor (class 0x58) */
    unsigned char *a=(unsigned char*)component;
    for(unsigned depth=0;a && depth<24;depth++) {
        if(gsw_fn.is_class(a,0x58)) return a;
        if(!read_local(a+0x70,&a,8)) return NULL;
    }
    return NULL;
}
static int gsw_pins(void) {
    static const struct {unsigned rva,size;const char *sha;} pins[]={{GSW_UPDATE,0x40u,GSW_UPDATE_SHA},{GSW_TRIGGER,GSW_TRIGGER_SIZE,GSW_TRIGGER_SHA},
        {GSW_GTR,0x40u,GSW_GTR_SHA}};
    for(unsigned i=0;i<sizeof(pins)/sizeof(*pins);i++) if(!hash_ok(X4P(pins[i].rva),pins[i].size,pins[i].sha)) {pin_failed_rva=pins[i].rva;return 0;}
    void *const *vt=(void *const *)(void*)X4P(GSW_GATE_VT);
    if(vt[GSW_UPDATE_SLOT]!=(void*)X4P(GSW_UPDATE) || vt[GSW_TRIGGER_SLOT]!=(void*)X4P(GSW_TRIGGER)) {pin_failed_rva=GSW_GATE_VT;return 0;}
    gsw_fn.update=(gsw_update_fn)(void*)X4P(GSW_UPDATE);gsw_fn.trigger=(gsw_trigger_fn)(void*)X4P(GSW_TRIGGER);
    gsw_fn.gtr=(gsw_gtr_fn)(void*)X4P(GSW_GTR);gsw_fn.now=gsw_now_native;gsw_fn.tick=gsw_tick_native;
    gsw_fn.is_class=gsw_is_class_native;gsw_fn.disc=gsw_disc_native;
    return 1;
}
static gsw_entry *gsw_find(uint64_t gate_id,uint64_t ship_id,uint64_t tick,int make) {
    gsw_entry *free_one=NULL,*oldest=NULL;
    for(unsigned i=0;i<GSW_ENTRIES;i++) {
        gsw_entry *e=&gsw_entries[i];
        if(e->used && e->gate_id==gate_id && e->ship_id==ship_id) return e;
        if(!e->used) {if(!free_one) free_one=e;}
        else if(!e->pending && (!oldest || e->tick<oldest->tick)) oldest=e;
    }
    if(!make) return NULL;
    gsw_entry *e=free_one?free_one:oldest;
    if(!e) return NULL;
    memset(e,0,sizeof(*e));e->used=1;e->gate_id=gate_id;e->ship_id=ship_id;e->tick=tick;
    return e;
}
/* After X4's update of a gate: measure every view point's ship in the gate's frame and note a crossing no step touched. */
static void gsw_sweep(void *gate) {
    float radius=0,half=0;uint64_t gate_id=0;
    if(!gate || !gsw_fn.disc(gate,&radius,&half) || !read_local((unsigned char*)gate+8,&gate_id,8)) return;
    if(view_mode!=VIEW_PLAYERS || !InterlockedCompareExchange(&view_active,0,0)) return;
    double *now=gsw_fn.now();if(!now) return;
    const uint64_t tick=gsw_fn.tick();
    const unsigned count=view_count<VIEW_MAX?view_count:VIEW_MAX;
    InterlockedIncrement64(&gsw_updates);
    for(unsigned i=0;i<count;i++) {
        unsigned char *const ship=(unsigned char*)view_points[i];uint64_t id=0;
        if(!ship || !read_local(ship+8,&id,8) || id!=view_ids[i] || !gsw_fn.is_class(ship,0x49)) continue;
        float m[16]={0,0,0,0, 1,0,0,0, 0,1,0,0, 0,0,1,0};
        gsw_fn.gtr(ship,m,*now,gate,0);
        const float x=m[0],y=m[1],z=m[2];
        if(!(fabsf(x)<GSW_NEAR && fabsf(y)<GSW_NEAR && fabsf(z)<GSW_NEAR)) continue;
        const int cur=z>half?1:z<-half?-1:0;
        gsw_lock_on();
        gsw_entry *e=gsw_find(gate_id,id,tick,1);
        if(e) {
            if(!e->tick || tick<=e->tick || tick-e->tick>GSW_GAP) {e->side=0;e->touched=0;}
            if(cur) {
                if(e->side && cur!=e->side && !e->pending) {
                    const float t=e->z/(e->z-z),cx=e->x+t*(x-e->x),cy=e->y+t*(y-e->y);
                    if(cx*cx+cy*cy<=radius*radius) {
                        e->pending=1;e->taken=e->touched;e->noted=tick;e->gate=gate;e->ship=ship;
                        InterlockedIncrement64(&gsw_crossings);
                        if(e->taken) InterlockedIncrement64(&gsw_taken);
                    }
                }
                e->side=(signed char)cur;e->x=x;e->y=y;e->z=z;e->touched=0;
            }
            e->tick=tick;
        }
        gsw_lock_off();
    }
}
/* Gate slot 674: X4's update, then the sweep. */
static void gsw_update(void *gate) {
    gsw_fn.update(gate);
    if(gsw_installed) gsw_sweep(gate);
}
/* Gate slot 1068: X4's trigger, then a noted crossing of a view point's ship (or a ship that carries it) is X4's own. */
static void gsw_trigger(void *gate,void *object) {
    gsw_fn.trigger(gate,object);
    uint64_t gate_id=0;
    if(!gsw_installed || !gate || !object || !read_local((unsigned char*)gate+8,&gate_id,8)) return;
    gsw_lock_on();
    for(unsigned i=0;i<GSW_ENTRIES;i++) {
        gsw_entry *e=&gsw_entries[i];
        if(!e->used || e->gate_id!=gate_id) continue;
        unsigned char *a=(unsigned char*)object;
        for(unsigned depth=0;a && depth<8;depth++) {
            uint64_t id=0;
            if(read_local(a+8,&id,8) && id==e->ship_id) {
                if(e->pending && !e->taken) {InterlockedIncrement64(&gsw_taken);e->taken=1;}
                e->touched=1;break;
            }
            if(!read_local(a+0x70,&a,8)) break;
        }
    }
    gsw_lock_off();
}
/* The gate tick (frame thread, before the frame): hand each crossing X4 did not take to X4's trigger, in the order of
 * gate and ship ID, GSW_DELAY ticks after it was noted. */
static void gsw_tick(void) {
    if(!gsw_installed) return;
    const uint64_t tick=gsw_fn.tick();
    for(;;) {
        gsw_entry *next=NULL;
        gsw_lock_on();
        for(unsigned i=0;i<GSW_ENTRIES;i++) {
            gsw_entry *e=&gsw_entries[i];
            if(!e->used || !e->pending || tick<e->noted+GSW_DELAY) continue;
            if(!next || e->gate_id<next->gate_id || (e->gate_id==next->gate_id && e->ship_id<next->ship_id)) next=e;
        }
        void *gate=NULL,*ship=NULL;uint64_t ship_id=0,gate_id=0;int taken=0,stale=0;
        if(next) {
            gate=next->gate;ship=next->ship;ship_id=next->ship_id;gate_id=next->gate_id;taken=next->taken;stale=tick>next->noted+GSW_DELAY+GSW_GAP;
            next->pending=0;next->taken=0;
        }
        gsw_lock_off();
        if(!next) break;
        uint64_t now_ship=0,now_gate=0;
        if(taken) continue;
        if(stale || !read_local((unsigned char*)ship+8,&now_ship,8) || now_ship!=ship_id || !read_local((unsigned char*)gate+8,&now_gate,8) ||
           now_gate!=gate_id || gsw_sector_of(ship)!=gsw_sector_of(gate)) {InterlockedIncrement64(&gsw_left);continue;}
        InterlockedIncrement64(&gsw_fired);
        gsw_fn.trigger(gate,ship);
    }
}
static int gsw_swap(unsigned slot,void *expected,void *value) {
    void *volatile *at=(void *volatile *)(void*)(X4P(GSW_GATE_VT)+slot*8u);
    DWORD old,ignored;if(!VirtualProtect((void*)at,8,PAGE_READWRITE,&old)) return 0;
    void *actual=InterlockedCompareExchangePointer(at,value,expected);
    VirtualProtect((void*)at,8,old,&ignored);return actual==expected;
}
static void gsw_uninstall(void) {
    if(!gsw_installed) return;
    gsw_installed=0;
    if(!gsw_swap(GSW_UPDATE_SLOT,(void*)gsw_update,(void*)X4P(GSW_UPDATE))) gsw_why="restore";
    if(!gsw_swap(GSW_TRIGGER_SLOT,(void*)gsw_trigger,(void*)X4P(GSW_TRIGGER))) gsw_why="restore";
}
static int gsw_install(void) {
    if(gsw_installed) return 1;
    memset(gsw_entries,0,sizeof(gsw_entries));
    gsw_installed=1;
    if(!gsw_swap(GSW_TRIGGER_SLOT,(void*)X4P(GSW_TRIGGER),(void*)gsw_trigger)) {gsw_installed=0;gsw_why="entry";return 0;}
    if(!gsw_swap(GSW_UPDATE_SLOT,(void*)X4P(GSW_UPDATE),(void*)gsw_update)) {
        gsw_swap(GSW_TRIGGER_SLOT,(void*)gsw_trigger,(void*)X4P(GSW_TRIGGER));gsw_installed=0;gsw_why="entry";return 0;
    }
    return 1;
}
/* The tick check (lockstep_gate.c, stop 229). */
static int gsw_check(void) {
    if(!gsw_installed) return 1;
    void *const *vt=(void *const *)(void*)X4P(GSW_GATE_VT);
    if(vt[GSW_UPDATE_SLOT]==(void*)gsw_update && vt[GSW_TRIGGER_SLOT]==(void*)gsw_trigger) return 1;
    if(!strcmp(gsw_check_why,"-")) gsw_check_why="entry_lost";
    return 0;
}
/* gate.gate_sweep(): before the snapshot load and the first admitted frame, on the UI thread; 1 armed. */
static int gsw_arm(void) {
    if(gsw_installed) return stats.active!=0;
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {gsw_why="late";return 0;}
    if(!gsw_pins()) {gsw_why="pins";return 0;}
    if(!gsw_install()) return 0;
    gsw_armed=1;return 1;
}
static int gsw_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"installed=%d updates=%lld crossings=%lld taken=%lld fired=%lld left=%lld why=%s check=%s",gsw_installed,
        (long long)gsw_updates,(long long)gsw_crossings,(long long)gsw_taken,(long long)gsw_fired,(long long)gsw_left,gsw_why,gsw_check_why);
    return n>0 && (size_t)n<capacity?n:0;
}
