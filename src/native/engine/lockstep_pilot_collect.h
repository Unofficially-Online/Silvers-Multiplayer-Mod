/* ---- What a slot's ship picks up, in that slot's scope (docs/P1_ONLY_CONTENT.md L7: deployables picked up again;
 * L6: ware containers; installed with the pilot death module's notices, lockstep_pilot_death.h pdeath_guard_install) ----
 *
 * X4 9.00 [F, read in the image]: a deployable of the player faction (a satellite, a nav beacon, a resource probe, a
 * laser tower) that a ship touches goes back into that ship's hold only when the ship is X4's player's occupied ship.
 * The test is inside the touch handler, slot 539 of the deployable's vtable (the collision report: this, the other
 * object, the time, the toucher, eight more):
 *   NavBeacon::vfunc539 0x6b6600, ResourceProbe::vfunc539 0x76b3e0, Satellite::vfunc539 0x778580 (one body, 0x33e
 *   bytes each): this == other, not dying (+0x1560), its macro's ware (+0x1c8) set, its owner (+0x1620) the player
 *   faction [0x38f4bd0]; then 0x55b150(g_Universe+0x230, &out), the player's occupied ship, compared with the toucher;
 *   then the ware into the toucher's hold (0x4e1120), "collect_drop" (0x14e8ec0, a 2D sound), U::CollectedAmmoEvent
 *   on the toucher and on the universe's player (deferred posts, 0x99a3f0 with immediate 0), the deployable removed
 *   (+0x1548, reason 13); the tail calls Object::vfunc539 (the collision event and its effect).
 *   Ship::vfunc539 0x7ce490 (U::Ship and its five size classes): the same branch for a ship whose macro's kind
 *   (0x328f30 +0x1410) is 6, the laser towers, after a part about the player's own ship hitting something.
 * The touch runs in the simulation outside every scope, where the universe's player is player 1: a ship of slot k >= 2
 * never took its own deployables back (and X4's sound played on every client for player 1's).
 *
 * Here slot 539 of those vtables (a data exchange each, CAS) points at pkup_touch_<kind>: when this == other and the
 * toucher, or a parent of it up the +0x70 chain, is the ship slot k sits in (seated, not on foot, not X4's own
 * player's occupied ship), X4's handler runs inside slot k's scope (pslot_enter), where the universe's player is P_k:
 * X4's own test asks for P_k's occupied ship, and the event goes to P_k (delivered in its scope like every deferred
 * event of a slot's player, and handed to the scripts nobody owns: lockstep_pilot_death.h pvehk_deliver_forward).
 * For a ship (Ship::vfunc539) only when the touched ship is of kind 6, as X4's own branch asks: the player's-ship part
 * before it must stay player 1's. Everything else runs as it came. Every client decides alike from the slot table.
 * The sound's call in each handler (0x6b67f0, 0x76b5d0, 0x778770, 0x7ce9d0) goes to pkup_sound: with
 * native_gate_local_audio on (it needs the sound words split: lockstep_local_audio.h), it plays only on the client of
 * the slot whose scope is open (slot 1 outside), as the drop's collect sound does there; otherwise as it came.
 * Ware containers (L6). Collectable::vfunc539 0x3cbba0 (U::CollectableWares' slot 539; the other collectables share it):
 * this == other, the toucher made its ship (0x7ad1e0), then X4's player's controlled ship (0x9f9250) asked; the take
 * (vtable +0x2168, CollectableWares::vfunc1069 0x3ce170) puts the wares into any toucher's hold, but posts
 * U::CollectedWareEvent on the universe's player only for that ship, U::PlayerOwnedObjectCollectedResourceEvent on the
 * universe's player (player 1) for any ship of the player faction, and hands inventory items to the toucher's control
 * entity (0x44d680: nobody for slot k's ship outside its scope, so they were lost). The "cannot take it" notice
 * (+0x2178, CollectableWares::vfunc1071) is for X4's player's ship only. CollectableWares' entry goes through the same
 * scope: X4's player is P_k there, so its ware event, its owned-object event and its notice go to P_k, and its items to
 * P_k (ship k's pilot post answers P_k in the scope: lockstep_pilot_slots.h pslot_post_enter). Its collect sound is
 * lockstep_local_audio.h's (the open scope's slot's client). The ammo, power-up and shield drops stay as they were
 * (lockstep_pilot_death.h pvehk_did tells slot k's player of those).
 * Pins (no install): each handler's bytes (the three deployables whole; Ship::vfunc539's kind test and the sound's
 * block: a solver site of lockstep_solver_init_sites.h writes inside it; Collectable::vfunc539 up to the collect sound,
 * where lockstep_local_audio.h's sites begin), every vtable entry still X4's, each sound
 * call still a call of 0x14e8ec0, 0x55b150 and 0x328f30.
 * Status (the pilot death row) collect=installed/kinds/scoped/refused/sounds:played/dropped per kind
 * nav:probe:sat:tower:wares=scoped. */
#define PKUP_SOUND 0x14e8ec0u                 /* the sound start (lockstep_pilot_present.h PRES_SOURCE) */
#define PKUP_OCCUPIED 0x55b150u               /* (player, out): the player's occupied ship */
#define PKUP_OCCUPIED_SIZE 0x111u
#define PKUP_OCCUPIED_SHA "dd70be4494461ad9d35c55a1a413f1cdfc5c7bdd348974df2928f4853a1d2522"
#define PKUP_SHIP_DATA 0x328f30u              /* (macro): a ship macro's data */
#define PKUP_SHIP_DATA_SIZE 0xc1u
#define PKUP_SHIP_DATA_SHA "a8ab768cb684798727ee8e517fce83e2ca8b06e0bde227fea205309d2568afa9"
#define PKUP_SHIP_KIND 0x1410u                /* the data's kind: 6 a deployable ship (Ship::vfunc539 at 0x7ce818) */
#define PKUP_SHIP_DEPLOYABLE 6
#define PKUP_MACRO 0x60u                      /* a component's macro */
#define PKUP_PARENT 0x70u
#define PKUP_DEPTH 8u
#define PKUP_ENTRIES 6u
#define PKUP_FLAG 0x410u                      /* a deployable's byte X4's handler asks first (+0x1560 returns it): set, no take */
#define PKUP_OWNER 0x1620u                    /* vtable: the owner faction */
#define PKUP_PLAYER_FACTION 0x38f4bd0u        /* the player faction */
typedef void (*pkup_touch_fn)(void *self,void *other,double time,void *toucher,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8,
                              uint64_t a9,uint64_t a10,uint64_t a11,uint64_t a12);
typedef uint64_t (*pkup_sound_fn)(void *,void *,void *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,
                                  uint64_t,uint64_t,uint64_t,uint64_t);
enum {PKUP_NAV=0,PKUP_PROBE,PKUP_SAT,PKUP_TOWER,PKUP_WARES,PKUP_KINDS};
typedef struct {
    const char *name;
    unsigned target;                          /* X4's slot 539 handler of these classes */
    unsigned pin,pin_size;const char *pin_sha;   /* the bytes of it this module relies on */
    unsigned sound;                           /* its "collect_drop" call (0: lockstep_local_audio.h's) */
    unsigned entries[PKUP_ENTRIES];           /* slot 539 of each vtable that holds it (0: none) */
    int ship;                                 /* 1: only a touched ship of the deployable kind */
} pkup_kind;
static const pkup_kind pkup_kinds[PKUP_KINDS]={
    [PKUP_NAV]  ={"nav",0x6b6600u,0x6b6600u,0x33eu,"4cacd4f096df372ebc3d9a6f0749478f57fef018abaae1d9650cdaf288cbf52c",0x6b67f0u,
                  {0x2b3e020u},0},                                   /* U::NavBeacon */
    [PKUP_PROBE]={"probe",0x76b3e0u,0x76b3e0u,0x33eu,"674560425de9f4628b4497b16d2ceda897d2254be1e8ba6bf1d6a04ab252be9e",0x76b5d0u,
                  {0x2b29988u},0},                                   /* U::ResourceProbe */
    [PKUP_SAT]  ={"sat",0x778580u,0x778580u,0x33eu,"2d05f093579bcb9da9c0128727db1558daeb304676e2241d0e111c8af6d70909",0x778770u,
                  {0x2b23958u},0},                                   /* U::Satellite */
    /* Ship::vfunc539: the kind test and the deployable branch 0x7ce80f..0x7ce9d0 (the sound's call after it) */
    [PKUP_TOWER]={"tower",0x7ce490u,0x7ce80fu,0x1c1u,"201d7c033f1aa7aeec6bb7b070fd6e1eb3fb1b8c8c88cdebca69d899f145ab1c",0x7ce9d0u,
                  {0x2b85b70u,0x2b7e810u,0x2b80f90u,0x2b83518u,0x2b9d0d0u,0x2b9ab60u},1},   /* U::Ship, XS, S, M, L, XL */
    /* Collectable::vfunc539 up to its collect sound 0x3cbdc3 (lockstep_local_audio.h's two sites follow) */
    [PKUP_WARES]={"wares",0x3cbba0u,0x3cbba0u,0x223u,"106f2f32e03c5860af84967793e4b26dbe65cd830023d69e0ab56a0ead00e2d2",0u,
                  {0x2a96600u},0},                                   /* U::CollectableWares */
};
static int pkup_installed,pkup_on;
static const char *pkup_why="-";
static unsigned char *pkup_page;              /* the sound calls' jumps */
static unsigned char pkup_sound_patched[PKUP_KINDS][5];
static unsigned char pkup_swapped[PKUP_KINDS][PKUP_ENTRIES];
static volatile LONG64 pkup_scoped[PKUP_KINDS],pkup_refused,pkup_played,pkup_dropped;
static volatile LONG64 pkup_diag[2][8];       /* a deployable's touches by player 1's ship [0] and by a slot's in its scope [1],
                                               * by which of X4's own tests fail: 1 the flag, 2 the owner, 4 the occupied ship */
/* X4's functions (pkup_pins), or a test's */
static struct {
    void **(*occupied)(void *player,void **out);
    const unsigned char *(*ship_data)(const void *macro);
    pkup_sound_fn sound;
} pkup_fn;
static pkup_touch_fn pkup_touch_test;         /* tests: in place of X4's handlers */
static int (*pkup_enter_test)(unsigned k);    /* tests: in place of the scope */
static void (*pkup_leave_test)(unsigned k);
/* The slot whose ship touched this deployable (0: none, or X4's own player's, whom X4 serves itself). */
static unsigned pkup_slot_of(unsigned kind,const unsigned char *self,const unsigned char *other,const unsigned char *toucher) {
    if(!pkup_on || kind>=PKUP_KINDS || !self || self!=other || !toucher || pstk_scope_slot || InterlockedCompareExchange(&pres_open,0,0)) return 0;
    void *first=NULL;
    if(pslot_p1 && pkup_fn.occupied) pkup_fn.occupied(pslot_p1,&first);
    unsigned found=0;
    for(unsigned depth=0;toucher && depth<PKUP_DEPTH && !found;depth++) {
        if(toucher==first) return 0;
        for(unsigned k=2;k<=PILOT_SLOTS && !found;k++) {
            const pslot_slot *s=&pslots[k];
            if(s->seated && !s->walking && s->player && s->ship==toucher) found=k;
        }
        if(!found && !read_local(toucher+PKUP_PARENT,&toucher,8)) return 0;
    }
    if(!found || !pkup_kinds[kind].ship) return found;
    /* a ship: only one of the deployable kind (X4's branch asks the same) */
    const void *macro=NULL;const unsigned char *data=NULL;int32_t is=0;
    if(!pkup_fn.ship_data || !read_local(self+PKUP_MACRO,&macro,8) || !macro || !(data=pkup_fn.ship_data(macro)) ||
       !read_local(data+PKUP_SHIP_KIND,&is,4) || is!=PKUP_SHIP_DEPLOYABLE) return 0;
    return found;
}
/* X4's own tests of a deployable's handler before the take, as the player `player` would meet them (a diagnosis: the
 * row's collect_diag; 0: all pass, the take then asks only for room in the hold). Pure reads and getters. */
static unsigned pkup_check(const unsigned char *self,const unsigned char *toucher,unsigned char *player) {
    unsigned mask=0;unsigned char flag=0;void *vt=NULL,*faction=NULL,*occupied=NULL;void *(*owner)(const void*)=NULL;
    if(!read_local(self+PKUP_FLAG,&flag,1) || flag) mask|=1;
    if(!read_local(self,&vt,8) || !vt || !read_local(X4B(pnat_base,PKUP_PLAYER_FACTION),&faction,8) ||
       !read_local((const unsigned char*)vt+PKUP_OWNER,&owner,8) || !owner || owner(self)!=faction) mask|=2;
    if(!player || !pkup_fn.occupied) mask|=4;
    else {pkup_fn.occupied(player,&occupied);if(occupied!=(void*)toucher) mask|=4;}
    return mask;
}
static void pkup_touch(unsigned kind,void *self,void *other,double time,void *toucher,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8,
                       uint64_t a9,uint64_t a10,uint64_t a11,uint64_t a12) {
    const pkup_touch_fn original=pkup_touch_test?pkup_touch_test:(pkup_touch_fn)(void*)(X4B(pnat_base,pkup_kinds[kind].target));
    const unsigned k=pkup_slot_of(kind,self,other,toucher);
    int entered=0;
    const int diag=kind<PKUP_TOWER && !pkup_touch_test && pkup_on && self==other && toucher && !pstk_scope_slot;
    if(k) {
        entered=pkup_enter_test?pkup_enter_test(k):pslot_enter(k);
        if(entered) InterlockedIncrement64(&pkup_scoped[kind]);else InterlockedIncrement64(&pkup_refused);
        if(entered && diag) InterlockedIncrement64(&pkup_diag[1][pkup_check(self,toucher,pslots[k].player)&7u]);
    } else if(diag && pslot_p1 && pkup_fn.occupied) {
        void *first=NULL;pkup_fn.occupied(pslot_p1,&first);
        if(first==toucher) InterlockedIncrement64(&pkup_diag[0][pkup_check(self,toucher,pslot_p1)&7u]);
    }
    original(self,other,time,toucher,a5,a6,a7,a8,a9,a10,a11,a12);
    if(entered) {if(pkup_leave_test) pkup_leave_test(k);else (void)pslot_leave(k);}
}
#define PKUP_TOUCH(kind,fn) \
    static void fn(void *self,void *other,double time,void *toucher,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8,uint64_t a9,\
                   uint64_t a10,uint64_t a11,uint64_t a12) {pkup_touch(kind,self,other,time,toucher,a5,a6,a7,a8,a9,a10,a11,a12);}
PKUP_TOUCH(PKUP_NAV,pkup_touch_nav)
PKUP_TOUCH(PKUP_PROBE,pkup_touch_probe)
PKUP_TOUCH(PKUP_SAT,pkup_touch_sat)
PKUP_TOUCH(PKUP_TOWER,pkup_touch_tower)
PKUP_TOUCH(PKUP_WARES,pkup_touch_wares)
static void *const pkup_touches[PKUP_KINDS]={(void*)pkup_touch_nav,(void*)pkup_touch_probe,(void*)pkup_touch_sat,(void*)pkup_touch_tower,
                                             (void*)pkup_touch_wares};
/* A handler's "collect_drop": on the client of the slot whose scope is open (slot 1 outside), when the sound words are
 * split (native_gate_local_audio on); otherwise as it came. */
static __attribute__((noinline)) uint64_t pkup_sound(void *manager,void *id,void *emitter,uint64_t a4,uint64_t a5,uint64_t a6,uint64_t a7,
        uint64_t a8,uint64_t a9,uint64_t a10,uint64_t a11,uint64_t a12,uint64_t a13,uint64_t a14,uint64_t a15) {
    const unsigned source=pstk_scope_slot?pstk_scope_slot:1u;
    if(laud_on && stats.active && source!=stats.slot) {InterlockedIncrement64(&pkup_dropped);return 0;}
    InterlockedIncrement64(&pkup_played);
    return pkup_fn.sound(manager,id,emitter,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13,a14,a15);
}
static int pkup_call_is(unsigned site,unsigned target) {
    const unsigned char *call=X4B(pnat_base,site);int32_t rel;memcpy(&rel,call+1,4);
    return call[0]==0xe8 && rel==X4D(target,site+5u) && ((site+4u)&~15u)==(site&~15u);
}
static int pkup_pins(void) {
    if(!hash_ok(X4B(pnat_base,PKUP_OCCUPIED),PKUP_OCCUPIED_SIZE,PKUP_OCCUPIED_SHA)) {pin_failed_rva=PKUP_OCCUPIED;return 0;}
    if(!hash_ok(X4B(pnat_base,PKUP_SHIP_DATA),PKUP_SHIP_DATA_SIZE,PKUP_SHIP_DATA_SHA)) {pin_failed_rva=PKUP_SHIP_DATA;return 0;}
    for(unsigned i=0;i<PKUP_KINDS;i++) {
        const pkup_kind *c=&pkup_kinds[i];
        if(!hash_ok(X4B(pnat_base,c->pin),c->pin_size,c->pin_sha) || (c->sound && !pkup_call_is(c->sound,PKUP_SOUND))) {pin_failed_rva=c->pin;return 0;}
        for(unsigned e=0;e<PKUP_ENTRIES && c->entries[e];e++) {
            void *now=NULL;
            if(!read_local(X4B(pnat_base,c->entries[e]),&now,8) || now!=(void*)(X4B(pnat_base,c->target))) {pin_failed_rva=c->entries[e];return 0;}
        }
    }
    pkup_fn.occupied=(void**(*)(void*,void**))(void*)(X4B(pnat_base,PKUP_OCCUPIED));
    pkup_fn.ship_data=(const unsigned char*(*)(const void*))(void*)(X4B(pnat_base,PKUP_SHIP_DATA));
    pkup_fn.sound=(pkup_sound_fn)(void*)(X4B(pnat_base,PKUP_SOUND));
    return 1;
}
static void pkup_restore(void);
/* With the pilot death module's notices (its first pass, frame thread). */
static void pkup_install(void) {
    DWORD old,ignored;
    if(pkup_installed) return;
    if(!pnat_base) {pkup_why="no_image";return;}
    if(!pkup_pins()) {pkup_why="pins";return;}
    if(!pkup_page && !(pkup_page=pslot_alloc_page())) {pkup_why="page";return;}
    if(!VirtualProtect(pkup_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {pkup_why="protect";return;}
    memset(pkup_page,0xcc,0x100);
    for(unsigned i=0;i<PKUP_KINDS;i++) pview_abs_jump(pkup_page+0x20u*i,(void*)pkup_sound);
    if(!VirtualProtect(pkup_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {pkup_why="protect";return;}
    FlushInstructionCache(GetCurrentProcess(),pkup_page,PVIEW_PAGE);
    pkup_on=1;pkup_installed=1;   /* the restore below puts back what is ours */
    for(unsigned i=0;i<PKUP_KINDS;i++) {
        const pkup_kind *c=&pkup_kinds[i];
        if(c->sound) {
            const intptr_t d=(intptr_t)(pkup_page+0x20u*i)-(intptr_t)(X4B(pnat_base,c->sound)+5);
            unsigned char original[5];memcpy(original,X4B(pnat_base,c->sound),5);
            if(d<INT32_MIN || d>INT32_MAX) {pkup_restore();pkup_why="page";return;}
            int32_t rel=(int32_t)d;pkup_sound_patched[i][0]=0xe8;memcpy(pkup_sound_patched[i]+1,&rel,4);
            if(!pview_cas(c->sound,original,pkup_sound_patched[i],5)) {memset(pkup_sound_patched[i],0,5);pkup_restore();pkup_why="sound";return;}
        }
        for(unsigned e=0;e<PKUP_ENTRIES && c->entries[e];e++) {
            if(!script_rng_slot_swap(c->entries[e],X4B(pnat_base,c->target),pkup_touches[i])) {pkup_restore();pkup_why="vtable";return;}
            pkup_swapped[i][e]=1;
        }
    }
    pkup_why="-";
}
static void pkup_restore(void) {
    int clean=1;
    if(!pkup_installed) return;
    for(unsigned i=0;i<PKUP_KINDS;i++) {
        const pkup_kind *c=&pkup_kinds[i];
        for(unsigned e=0;e<PKUP_ENTRIES && c->entries[e];e++) {
            if(!pkup_swapped[i][e]) continue;
            if(script_rng_slot_swap(c->entries[e],pkup_touches[i],X4B(pnat_base,c->target))) pkup_swapped[i][e]=0;else clean=0;
        }
        if(pkup_sound_patched[i][0]==0xe8) {
            const intptr_t d=(intptr_t)(X4B(pnat_base,PKUP_SOUND))-(intptr_t)(X4B(pnat_base,c->sound)+5);
            unsigned char original[5]={0xe8,0,0,0,0};int32_t rel=(int32_t)d;memcpy(original+1,&rel,4);
            if(pview_cas(c->sound,pkup_sound_patched[i],original,5)) memset(pkup_sound_patched[i],0,5);else clean=0;
        }
    }
    pkup_on=0;
    if(clean) pkup_installed=0;else pkup_why="restore";
}
static int pkup_status(char *out,size_t capacity) {
    long long scoped=0;
    for(unsigned i=0;i<PKUP_KINDS;i++) scoped+=(long long)pkup_scoped[i];
    const int n=snprintf(out,capacity," collect=%d/%d/%lld/%lld/%lld:%lld nav:probe:sat:tower:wares=%lld:%lld:%lld:%lld:%lld collect_why=%s",
                         pkup_installed,(int)PKUP_KINDS,scoped,(long long)pkup_refused,(long long)pkup_played,(long long)pkup_dropped,
                         (long long)pkup_scoped[PKUP_NAV],(long long)pkup_scoped[PKUP_PROBE],(long long)pkup_scoped[PKUP_SAT],
                         (long long)pkup_scoped[PKUP_TOWER],(long long)pkup_scoped[PKUP_WARES],pkup_why);
    if(n<=0 || (size_t)n>=capacity) return 0;
    int m=n;
    for(unsigned r=0;r<2 && m>0 && (size_t)m<capacity;r++) {
        m+=snprintf(out+m,capacity-(size_t)m,r?" slot:":" collect_diag=p1:");
        for(unsigned i=0;i<8 && m>0 && (size_t)m<capacity;i++) m+=snprintf(out+m,capacity-(size_t)m,"%s%lld",i?"/":"",(long long)pkup_diag[r][i]);
    }
    return m>0 && (size_t)m<capacity?m:0;
}
