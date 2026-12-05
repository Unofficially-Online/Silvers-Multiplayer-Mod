/* ---- Music and the collect sound of this client's own player, not player 1's (native_gate_local_audio, a session
 * default; stop reason 256 when a site is lost; docs/P1_ONLY_CONTENT.md items A1..A3) ----
 *
 * Trigger: the 3 Dec playtest (Getsu Fune looked and sounded wrong to a player away from player 1). X4 plays its music
 * and its region ambience through ONE music system per PC, the music state [0x6cf2218], with one call: 0x14f2cd0
 * (state, mode, &FNV hash of a track or an ambience id). Who calls it [F, X4.exe 9.00, read in the image]:
 *   - U::Player::vfunc674 0x7113e0 (Player::Move): the region ambience (0x3bd520 picks the strongest AmbientSoundField at
 *     the player's position; modes 0/1 at 0x711f1b / 0x711ff8) and the combat/interior edges (modes 3/4 at 0x713182 /
 *     0x7131be); the combat check 0x70d280 (0x70d9fe, 0x70db20) and its music step 0x70d0e0 (0x70d1b2);
 *   - U::Player::vfunc113 0x703da0, an event on the player itself: the cluster music (mode 2 at 0x703e3e, the first
 *     class 0x57 parent that passes StaticComponentCheckerByHasMusic 0x31b4bd8, its macro data 0x7aeaa0 +0x328), and in
 *     modes 4/5 the fight music edges 0x70d070 (mode 8, 0x70d099) and 0x70d210 (mode 6, 0x70d239);
 *   - U::Player::vfunc587 0x702b10 (mode 4 at 0x702c2c, the interior edge's reset);
 *   - the UI (StartIntroAnimation, StopStartMenuBGMusic, PlayCredits, 0xac515d), MD's MusicAction (0xc1dc37, 0xc1dc9e:
 *     lockstep_md_presentation.h already keeps an owned cue's music to its owner) and XSfx itself (0x14e9e8d).
 * The Player calls are about whoever X4 moves: X4's own player (slot 1's, outside every scope) and, inside slot k's
 * scope on every client, a seated slot's player P_k (its Move runs there: lockstep_pilot_foot_body.h pfbody_move_*).
 * So every client's music system took every player's ambience and combat commands, the last one winning, and the
 * cluster music was always player 1's (P_k never gets vfunc113: it is in no child list).
 * Here, on every client, the music call's entry (its first instruction, mov [rsp+8],rbx, on a trampoline of this
 * module's own near page) goes through laud_music_entry: a call from one of the Player sites above is the slot's whose
 * scope is open (pstk_scope_slot), this client's own inside its presentation scope, else slot 1's; it reaches the music
 * system only when that slot is this client's own (stats.slot). Every other call (UI, MD, XSfx) passes as it came.
 * Then, on a client of slot k >= 2, every gate frame (frame thread, before X4's frame): X4's own cluster walk for P_k
 * (its +0x70 parents to the first class 0x57 space with music, that space's music id), and when it changed, X4's music
 * call with mode 2 as vfunc113 makes it (through the trampoline: not filtered). The fight-music edges of vfunc113 are
 * not made for P_k (owed: docs/P1_ONLY_CONTENT.md).
 * What it costs the simulation: nothing. The music state is each client's own already (real-time holds, the UI and
 * MD music); the combat check that reads its mode draws presentation words (lockstep_present_rng.h prng_combat).
 *
 * The collect sound (item A3). Collectable::vfunc539 0x3cbba0 (a collector touched a drop, simulation thread): when
 * the collector is X4's player's controlled ship (0x9f9250, slot 1's) it starts "collect_drop" (0x14e8ec0 at 0x3cbdc3,
 * a 2D sound, the manager [0x6cf15b8], no emitter), then takes the drop (vtable +0x2168 at 0x3cbdd1). Client k heard
 * player 1's pick-ups and never its own. Here the sound's call goes to laud_collect_sound: it starts on the client
 * whose slot that collector is (slot 1, or the slot whose scope is open); the take's call goes to laud_collect_take:
 * on a client of slot k >= 2 whose seated ship is the collector (not X4's player's), the same sound with the same
 * arguments is started there, then X4's take runs as it came. Sounds only: their draws are the sound system's words
 * (native_gate_sound_rng 'split'), the take and everything else run on every client alike.
 *
 * Pins (refuse the arming): the music function (0x914 bytes) and its first instruction, every Player site's call to it
 * (return addresses below), Collectable::vfunc539 (0x262 bytes, both call sites inside it), the cluster data lookup
 * 0x7aeaa0, 0x9f9250's first bytes, the sound start (with lockstep_pilot_present.h's pin) and the id text. Installed
 * by gate.local_audio(1) before the first tick on the frame thread, checked every gate frame (stop 256), restored at
 * the stop. A fault in the cluster walk ends the walk on this client (walk_faults=), not the session.
 * Status LOCAL_AUDIO installed= on= music=calls/own/dropped/other spaces=sent/last walk_faults= collect=p1/dropped/own
 * why=. */
#define LAUD_STOP_REASON 256u
#define LAUD_MUSIC 0x14f2cd0u                 /* the music call (state, mode, &hash) */
#define LAUD_MUSIC_SIZE 0x914u
#define LAUD_MUSIC_SHA "4d385aaaf0435ce4c0341ab83896306463b8da846958dba1dc4701ebf4b3d21e"
#define LAUD_MUSIC_STATE 0x6cf2218u           /* the music state's pointer */
#define LAUD_MODE_SPACE 2u                    /* vfunc113's mode: the space's music */
#define LAUD_SPACE_CLASS 0x57u
#define LAUD_SPACE_FILTER 0x31b4bd8u          /* StaticComponentCheckerByHasMusic (an object: its vtable, slot 3 the test) */
#define LAUD_SPACE_DATA 0x7aeaa0u             /* a macro's data (the space's +0x60) */
#define LAUD_SPACE_DATA_SIZE 0xc1u
#define LAUD_SPACE_DATA_SHA "bc6f9fdb7f8744bd7ef3138c7bba8cd652f0ecb81eee82be310695e05fd52e5a"
#define LAUD_SPACE_MUSIC 0x328u               /* the data's music id (FNV hash; empty = LAUD_EMPTY) */
#define LAUD_IS_CLASS 0x11e8u                 /* component vtable: IsClass (slot 573) */
#define LAUD_EMPTY 0x811c9dc5ull
#define LAUD_DEPTH 16u
#define LAUD_COLLECT 0x3cbba0u                /* Collectable::vfunc539 */
#define LAUD_COLLECT_SIZE 0x262u
#define LAUD_COLLECT_SHA "2f2796380ce96e0e6d900e5e929b84271ce5f18fa134704810b17f70b9e1dbf6"
#define LAUD_COLLECT_SOUND 0x3cbdc3u          /* call 0x14e8ec0: "collect_drop" for X4's player's ship */
#define LAUD_COLLECT_TAKE 0x3cbdd1u           /* call [rax+0x2168]: the take (rcx the drop, rdx the collector) */
#define LAUD_TAKE_SLOT 0x2168u
#define LAUD_SOUND 0x14e8ec0u                 /* the sound start (lockstep_pilot_present.h PRES_SOURCE) */
#define LAUD_SOUND_MANAGER 0x6cf15b8u
#define LAUD_SOUND_NONE 0x6b63b90u            /* the collect sound's third argument (stock) */
#define LAUD_COLLECT_NAME 0x2a19290u          /* "collect_drop" */
#define LAUD_PLAYER_SHIP 0x9f9250u            /* X4's player's controlled ship (rcx unused, out) */
#define LAUD_PLAYER_SHIP_SIZE 0x3du
#define LAUD_PLAYER_SHIP_SHA "fa2ba1dc9f3212678efa99513b09b8ef37c5d3ee9e4ba6d428fd2b0cae18410c"
#define LAUD_PAGE_MUSIC 0x00u                 /* on this module's near page: jmp to laud_music_entry */
#define LAUD_PAGE_MUSIC_TRAMP 0x40u           /* mov [rsp+8],rbx; jmp music+5 */
#define LAUD_PAGE_SOUND 0x80u                 /* jmp to laud_collect_sound */
#define LAUD_PAGE_TAKE 0xc0u                  /* jmp to laud_collect_take */
/* The music call's Player sites (their return addresses): the call is about the player X4 moves there. */
static const uint32_t laud_player_sites[]={0x703e43u,0x70d09eu,0x70d1b7u,0x70d23eu,0x70da03u,0x70db25u,0x711f20u,0x711ffdu,
    0x713187u,0x7131c3u,0x702c31u};
#define LAUD_PLAYER_SITES (sizeof(laud_player_sites)/sizeof(*laud_player_sites))
static const unsigned char laud_music_head[5]={0x48,0x89,0x5c,0x24,0x08};   /* mov [rsp+8],rbx */
static const unsigned char laud_take_call[6]={0xff,0x90,0x68,0x21,0x00,0x00}; /* call [rax+0x2168] */
typedef void (*laud_music_fn)(void *state,uint32_t mode,const uint64_t *hash);
typedef uint64_t (*laud_sound_fn)(void *,void *,void *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,
                                  uint64_t,uint64_t,uint64_t,uint64_t);
typedef void *(*laud_take_fn)(void *drop,void *collector);
typedef void **(*laud_out_fn)(void *,void **);
typedef unsigned char (*laud_class_fn)(const void *object,uint32_t class_id);
typedef unsigned char (*laud_filter_fn)(const void *filter,const void *object);
typedef const unsigned char *(*laud_data_fn)(const void *macro);
static int laud_on,laud_installed;
static const char *laud_why="-";
static unsigned char *laud_page;
static unsigned char laud_music_patched[5],laud_sound_original[5],laud_sound_patched[5],laud_take_patched[6];
static uint64_t laud_last;                    /* the space music this client's own slot was last given (frame thread) */
static int laud_walk_off;                     /* a fault in the walk: no more walks on this client */
static volatile LONG64 laud_calls,laud_own,laud_dropped,laud_other,laud_spaces,laud_walk_faults;
static volatile LONG64 laud_collect_p1,laud_collect_dropped,laud_collect_own;
/* X4's functions (laud_pins), or a test's. */
static struct {
    laud_music_fn music;laud_sound_fn sound;laud_out_fn player_ship;laud_class_fn is_class;laud_filter_fn has_music;
    laud_data_fn space_data;const void *filter;void **music_state;void **sound_manager;const void *sound_none;
} laud_fn;
static unsigned (*laud_thread_test)(void);    /* tests: 1 on the frame thread */
static int laud_frame_thread(void) {return laud_thread_test?(int)laud_thread_test():GetCurrentThreadId()==ui_thread;}
/* The collect sound's id: X4's FNV over "collect_drop" (64-bit products, FNV-1 32-bit constants, as 0x3cbcdd..0x3cbd57). */
static uint64_t laud_collect_id(void) {
    static const char name[]="collect_drop";uint64_t h=LAUD_EMPTY;
    for(unsigned i=0;name[i];i++) h=(h*0x1000193ull)^(uint64_t)(int64_t)(signed char)name[i];
    return h;
}
static int laud_call_pin(uint32_t ret,uint32_t target) {
    const unsigned char *call=X4P(ret-5u);int32_t rel;memcpy(&rel,call+1,4);
    return call[0]==0xe8 && rel==X4D(target,ret);
}
static int laud_pins(void) {
    if(!hash_ok(X4P(LAUD_MUSIC),LAUD_MUSIC_SIZE,LAUD_MUSIC_SHA) || memcmp(X4P(LAUD_MUSIC),laud_music_head,5) || (LAUD_MUSIC&15u)) {pin_failed_rva=LAUD_MUSIC;return 0;}
    for(unsigned i=0;i<LAUD_PLAYER_SITES;i++) if(!laud_call_pin(laud_player_sites[i],LAUD_MUSIC)) {pin_failed_rva=laud_player_sites[i];return 0;}
    if(!hash_ok(X4P(LAUD_COLLECT),LAUD_COLLECT_SIZE,LAUD_COLLECT_SHA) || !laud_call_pin(LAUD_COLLECT_SOUND+5u,LAUD_SOUND) ||
       memcmp(X4P(LAUD_COLLECT_TAKE),laud_take_call,6)) {pin_failed_rva=LAUD_COLLECT;return 0;}
    if(!hash_ok(X4P(LAUD_SPACE_DATA),LAUD_SPACE_DATA_SIZE,LAUD_SPACE_DATA_SHA)) {pin_failed_rva=LAUD_SPACE_DATA;return 0;}
    if(!hash_ok(X4P(LAUD_PLAYER_SHIP),LAUD_PLAYER_SHIP_SIZE,LAUD_PLAYER_SHIP_SHA)) {pin_failed_rva=LAUD_PLAYER_SHIP;return 0;}
    if(!hash_ok(X4P(PRES_SOURCE),PRES_SOURCE_SIZE,PRES_SOURCE_SHA) || memcmp(X4P(LAUD_COLLECT_NAME),"collect_drop",13)) {pin_failed_rva=LAUD_SOUND;return 0;}
    /* every site inside one 16-byte block (one compare-and-swap each) */
    if(((LAUD_COLLECT_SOUND+4u)&~15u)!=(LAUD_COLLECT_SOUND&~15u) || ((LAUD_COLLECT_TAKE+5u)&~15u)!=(LAUD_COLLECT_TAKE&~15u)) return 0;
    laud_fn.music=(laud_music_fn)(void*)(X4P(LAUD_MUSIC));   /* replaced by the trampoline at install */
    laud_fn.sound=(laud_sound_fn)(void*)(X4P(LAUD_SOUND));laud_fn.player_ship=(laud_out_fn)(void*)(X4P(LAUD_PLAYER_SHIP));
    laud_fn.space_data=(laud_data_fn)(void*)(X4P(LAUD_SPACE_DATA));laud_fn.filter=X4P(LAUD_SPACE_FILTER);
    laud_fn.music_state=(void**)(void*)X4P(LAUD_MUSIC_STATE);laud_fn.sound_manager=(void**)(void*)X4P(LAUD_SOUND_MANAGER);
    laud_fn.sound_none=X4P(LAUD_SOUND_NONE);laud_fn.is_class=NULL;laud_fn.has_music=NULL;   /* virtual: read per object */
    return 1;
}
/* The slot a music call from `back` is about: 0 not a Player site (passes as it came). */
static unsigned laud_music_source(uintptr_t back) {
    unsigned site=0;
    for(unsigned i=0;i<LAUD_PLAYER_SITES && !site;i++) site=back==(uintptr_t)(X4B(pnat_base,laud_player_sites[i]));
    if(!site || !laud_frame_thread()) return 0;
    if(pstk_scope_slot) return pstk_scope_slot;
    if(InterlockedCompareExchange(&pres_open,0,0)) return stats.slot;
    return 1;
}
/* 1: the call reaches the music system. */
static int laud_music_keep(uintptr_t back) {
    InterlockedIncrement64(&laud_calls);
    if(!laud_on || !stats.active) return 1;
    const unsigned source=laud_music_source(back);
    if(!source) {InterlockedIncrement64(&laud_other);return 1;}
    if(source==stats.slot) {InterlockedIncrement64(&laud_own);return 1;}
    InterlockedIncrement64(&laud_dropped);return 0;
}
static laud_music_fn laud_music_original(void) {
    return laud_page?(laud_music_fn)(void*)(laud_page+LAUD_PAGE_MUSIC_TRAMP):laud_fn.music;
}
static __attribute__((noinline)) void laud_music_entry(void *state,uint32_t mode,const uint64_t *hash) {
    if(!laud_music_keep((uintptr_t)__builtin_return_address(0))) return;
    laud_music_original()(state,mode,hash);
}
/* X4's walk of vfunc113 from `object`: the first class 0x57 parent with music, its music id; 0 none. */
static uint64_t laud_space_music(const unsigned char *object) {
    for(unsigned depth=0;object && depth<LAUD_DEPTH;depth++) {
        uintptr_t vt=0;
        if(!read_local(object,&vt,8) || !vt) return 0;
        laud_class_fn is_class=laud_fn.is_class;
        if(!is_class && !read_local((const void*)(vt+LAUD_IS_CLASS),&is_class,8)) return 0;
        if(is_class && is_class(object,LAUD_SPACE_CLASS)) {
            laud_filter_fn has=laud_fn.has_music;uintptr_t fvt=0;
            if(!has && (!read_local(laud_fn.filter,&fvt,8) || !fvt || !read_local((const void*)(fvt+0x18),&has,8))) return 0;
            if(has && has(laud_fn.filter,object)) {
                const void *macro=NULL;uint64_t id=0;
                if(!read_local(object+0x60,&macro,8) || !macro) return 0;
                const unsigned char *data=laud_fn.space_data(macro);
                return data && read_local(data+LAUD_SPACE_MUSIC,&id,8)?id:0;
            }
        }
        if(!read_local(object+0x70,&object,8)) return 0;
    }
    return 0;
}
/* Every gate frame on a client of slot k >= 2: P_k's space music, when it changed, as vfunc113 starts it. */
static void laud_frame(void) {
    if(!laud_installed || !laud_on || laud_walk_off || !stats.active || stats.slot<2 || stats.slot>PILOT_SLOTS) return;
    const unsigned char *player=pslots[stats.slot].player;
    if(!player) return;
    uint64_t id=0;int fault=0;
    __try {id=laud_space_music(player);}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
    if(fault) {InterlockedIncrement64(&laud_walk_faults);laud_walk_off=1;laud_why="walk_fault";return;}
    if(!id || id==LAUD_EMPTY || id==laud_last) return;
    void *state=NULL;
    if(!read_local(laud_fn.music_state,&state,8) || !state) return;
    laud_last=id;InterlockedIncrement64(&laud_spaces);
    laud_music_original()(state,LAUD_MODE_SPACE,&id);
}
/* The collect sound with X4's own arguments (0x3cbd59..0x3cbdc3). */
static uint64_t laud_collect_play(void) {
    uint64_t id=laud_collect_id(),minus_one;const double m=-1.0;memcpy(&minus_one,&m,8);
    void *manager=NULL;
    if(!read_local(laud_fn.sound_manager,&manager,8)) return 0;
    return laud_fn.sound(manager,&id,(void*)laud_fn.sound_none,0,0,0,0,0,0,0,0,minus_one,9,0,0);
}
/* 0x3cbdc3: X4's player's controlled ship collected (slot 1's, or the open scope's slot's): its client's sound. */
static __attribute__((noinline)) uint64_t laud_collect_sound(void *manager,void *id,void *emitter,uint64_t a4,uint64_t a5,uint64_t a6,
        uint64_t a7,uint64_t a8,uint64_t a9,uint64_t a10,uint64_t a11,uint64_t a12,uint64_t a13,uint64_t a14,uint64_t a15) {
    const unsigned source=pstk_scope_slot?pstk_scope_slot:1u;
    if(laud_on && stats.active && source!=stats.slot) {InterlockedIncrement64(&laud_collect_dropped);return 0;}
    InterlockedIncrement64(&laud_collect_p1);
    return laud_fn.sound(manager,id,emitter,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13,a14,a15);
}
/* 0x3cbdd1: the take; before it, on a client of slot k >= 2 whose seated ship collected (not X4's player's), the sound. */
static laud_take_fn laud_take_test;           /* tests: the drop's take */
static __attribute__((noinline)) void *laud_collect_take(void *drop,void *collector) {
    laud_take_fn take=laud_take_test;
    if(!take) take=*(laud_take_fn*)(*(uintptr_t*)drop+LAUD_TAKE_SLOT);   /* as X4's call reads it (0x3cbdc8..0x3cbdd1) */
    if(laud_on && stats.active && stats.slot>=2 && stats.slot<=PILOT_SLOTS && !pstk_scope_slot && collector) {
        const pslot_slot *s=&pslots[stats.slot];
        if(s->seated && s->player && s->ship==collector) {
            void *p1=NULL;laud_fn.player_ship(NULL,&p1);
            if(p1!=collector) {InterlockedIncrement64(&laud_collect_own);laud_collect_play();}
        }
    }
    return take(drop,collector);
}
static void laud_restore(void);
static void laud_reset(void);
/* gate.local_audio(1): before the first tick, on the frame thread. */
static int laud_arm(void) {
    DWORD old,ignored;
    if(laud_installed) {laud_on=1;return 1;}
    if(stats.issued || !pnat_base || !image) {laud_why=stats.issued?"late":"no_image";return 0;}
    if(!laud_pins()) {laud_why="pins";return 0;}
    if(!laud_page && !(laud_page=pslot_alloc_page())) {laud_why="page";return 0;}
    if(!VirtualProtect(laud_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {laud_why="protect";return 0;}
    memset(laud_page,0xcc,0x100);
    pview_abs_jump(laud_page+LAUD_PAGE_MUSIC,(void*)laud_music_entry);
    memcpy(laud_page+LAUD_PAGE_MUSIC_TRAMP,laud_music_head,5);
    pview_abs_jump(laud_page+LAUD_PAGE_MUSIC_TRAMP+5,X4B(pnat_base,LAUD_MUSIC)+5);
    pview_abs_jump(laud_page+LAUD_PAGE_SOUND,(void*)laud_collect_sound);
    pview_abs_jump(laud_page+LAUD_PAGE_TAKE,(void*)laud_collect_take);
    if(!VirtualProtect(laud_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {laud_why="protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),laud_page,PVIEW_PAGE);
    const intptr_t dm=(intptr_t)(laud_page+LAUD_PAGE_MUSIC)-(intptr_t)(X4B(pnat_base,LAUD_MUSIC)+5);
    const intptr_t ds=(intptr_t)(laud_page+LAUD_PAGE_SOUND)-(intptr_t)(X4B(pnat_base,LAUD_COLLECT_SOUND)+5);
    const intptr_t dt=(intptr_t)(laud_page+LAUD_PAGE_TAKE)-(intptr_t)(X4B(pnat_base,LAUD_COLLECT_TAKE)+5);
    if(dm<INT32_MIN || dm>INT32_MAX || ds<INT32_MIN || ds>INT32_MAX || dt<INT32_MIN || dt>INT32_MAX) {laud_why="page";return 0;}
    int32_t rel=(int32_t)dm;laud_music_patched[0]=0xe9;memcpy(laud_music_patched+1,&rel,4);
    memcpy(laud_sound_original,X4B(pnat_base,LAUD_COLLECT_SOUND),5);
    rel=(int32_t)ds;laud_sound_patched[0]=0xe8;memcpy(laud_sound_patched+1,&rel,4);
    rel=(int32_t)dt;laud_take_patched[0]=0xe8;memcpy(laud_take_patched+1,&rel,4);laud_take_patched[5]=0x90;
    laud_reset();laud_on=1;   /* the first arming: counters from 0 */
    if(!pview_cas(LAUD_MUSIC,laud_music_head,laud_music_patched,5)) {laud_on=0;laud_why="music_entry";return 0;}
    laud_installed=1;   /* the restore below puts back what is ours */
    if(!pview_cas(LAUD_COLLECT_SOUND,laud_sound_original,laud_sound_patched,5) ||
       !pview_cas(LAUD_COLLECT_TAKE,laud_take_call,laud_take_patched,6)) {laud_restore();laud_why="collect_site";return 0;}
    laud_why="-";return 1;
}
/* Every gate frame: every site still ours (0: lost, stop 256). */
static int laud_check(void) {
    if(!laud_installed) return 1;
    return !memcmp(X4B(pnat_base,LAUD_MUSIC),laud_music_patched,5) && !memcmp(X4B(pnat_base,LAUD_COLLECT_SOUND),laud_sound_patched,5) &&
           !memcmp(X4B(pnat_base,LAUD_COLLECT_TAKE),laud_take_patched,6);
}
static void laud_restore(void) {
    if(laud_installed) {
        int clean=1;
        if(!memcmp(X4B(pnat_base,LAUD_COLLECT_TAKE),laud_take_patched,6)) clean&=pview_cas(LAUD_COLLECT_TAKE,laud_take_patched,laud_take_call,6);
        if(!memcmp(X4B(pnat_base,LAUD_COLLECT_SOUND),laud_sound_patched,5)) clean&=pview_cas(LAUD_COLLECT_SOUND,laud_sound_patched,laud_sound_original,5);
        if(!memcmp(X4B(pnat_base,LAUD_MUSIC),laud_music_patched,5)) clean&=pview_cas(LAUD_MUSIC,laud_music_patched,laud_music_head,5);
        if(clean) laud_installed=0;else laud_why="restore";
    }
    laud_on=0;
}
static void laud_reset(void) {
    laud_calls=laud_own=laud_dropped=laud_other=laud_spaces=laud_walk_faults=0;
    laud_collect_p1=laud_collect_dropped=laud_collect_own=0;laud_last=0;laud_walk_off=0;
}
static int laud_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d on=%d music=%lld/%lld/%lld/%lld spaces=%lld/%llx walk_faults=%lld collect=%lld/%lld/%lld why=%s",
        laud_installed,laud_on,(long long)laud_calls,(long long)laud_own,(long long)laud_dropped,(long long)laud_other,
        (long long)laud_spaces,(unsigned long long)laud_last,(long long)laud_walk_faults,(long long)laud_collect_p1,
        (long long)laud_collect_dropped,(long long)laud_collect_own,laud_why);
    return n>0 && (size_t)n<capacity?n:0;
}
