/* A docked ship with any player aboard stays on its pad (native_gate_dock_store, a session default; stop 233).
 * The user's game of 6 Dec (2 clients, player 2): the ship landed on a station's pad, rested there and was 540 m away
 * inside the station between ticks 10520 and 10580, the same on both clients, while player 2 sat in the pilot's seat
 * (the stand-up came at 12396, in the ship already in the station's internal storage).
 *
 * What X4 does [F, X4.exe 9.00]. A container clears a pad by putting the docked ship into its internal storage (0x4184b0).
 * Nine calls ask first whether it may, 0x418250 (container, ship, ...): 0 while its player is aboard (the player's parents
 * +0x70 reach the ship) or stands where that pad would move it (its FirstPersonController's +0x390 is the pad's ID and the
 * area at +0x398 has the flag 0x10 at +0xe8). Two of the nine, in the search for a pad for a ship that wants to land
 * (0x416220), then skip the ship the player flew last (U::Player +0x6a30, an ID). All of it asks the universe's one
 * player: player 1 (inside a slot's scope that slot's). So a ship with players 2..N aboard was anybody's.
 *
 * Here, on every client alike (simulation): the nine calls go through a page of this module near the image. X4's answer;
 * when that is "may", 0 for a ship with any player 1..N aboard, for the pad a slot 2..N on foot stands on, and at the two
 * pad searches for a ship a player flew last (P_k's +0x6a30, or the ship slot k's seat is in). Every other rule stays X4's:
 * a ship its player has left can still be stored by the calls that store player 1's too. Reads only, no scope.
 * 'observe' (a test's): counts what it would refuse and gives X4's answer.
 * Pins (refuse the arming): three windows of 0x418250 without references, the two reads of +0x6a30, the nine calls as X4's.
 * Installed before the snapshot load (CAS); every gate tick checks the sites (why site_lost); the stop restores by CAS.
 * Status DOCK_STORE: calls, may (X4's answer), refused by aboard / pad / last, per slot, the first and the last refusal as
 * reason:slot@tick. Not covered: the Linux gate (no twin). */
#define DKS_STOP_REASON 233u
#define DKS_MAY 0x418250u          /* (container, ship, flag, flag, flag): may the docked ship go into storage */
#define DKS_PAGE 0x1000u
#define DKS_TRAMP 16u
#define DKS_DEPTH 24u
#define DKS_PLAYER_LAST 0x6a30u    /* U::Player: the ID of the ship it flew last */
#define DKS_FPC_AREA_ID 0x390u
#define DKS_FPC_AREA 0x398u
#define DKS_AREA_FLAGS 0xe8u
enum {DKS_ABOARD=0,DKS_PAD=1,DKS_LAST=2,DKS_WHYS=3};
static const struct {unsigned rva;unsigned char pick;} dks_sites[]={
    {0x1def5au,0},    /* CanPutShipIntoStorage (the interact menu) */
    {0x416407u,1},    /* the search for a pad, every bay of the container */
    {0x416674u,1},    /* the search for a pad, the bays of one module */
    {0x418ca4u,0},    /* a pad that other ships wait for */
    {0x7cd805u,0},{0x7cd8c5u,0},   /* Ship slot 9 (its state changes) */
    {0x7ce1cfu,0},    /* Ship slot 93 */
    {0x7d2d43u,0},    /* the scripts' request_store_ship of one ship */
    {0x8104e4u,0}};   /* WalkableModule slot 982 (its bays go) */
#define DKS_SITES (sizeof(dks_sites)/sizeof(*dks_sites))
static const struct {unsigned rva;unsigned char size,code[32];} dks_pins_at[]={
    {0x418250u,32,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x60,0x45,0x0f,0xb6,0xf1,0x41,0x0f,0xb6,0xe8,
                   0x48,0x8b,0xda,0x48,0x8b,0xf9}},                       /* rbx the ship */
    {0x418414u,19,{0x48,0x8b,0x88,0x98,0x03,0x00,0x00,0x48,0x85,0xc9,0x74,0x0d,0xf6,0x81,0xe8,0x00,0x00,0x00,0x10}},   /* the area's flag */
    {0x41842du,12,{0x48,0x8b,0x07,0x48,0x8b,0x40,0x70,0x48,0x85,0xc0,0x74,0x19}},   /* the player's parents */
    {0x416433u,7,{0x48,0x81,0xc1,0x30,0x6a,0x00,0x00}},{0x4166a0u,7,{0x48,0x81,0xc1,0x30,0x6a,0x00,0x00}}};   /* +0x6a30 */
typedef unsigned char (*dks_may_fn)(void *,void *,unsigned char,unsigned char,unsigned char);
static int dks_installed,dks_observe;
static const char *dks_why="-",*dks_check_why="-";
static unsigned char *dks_page;
static unsigned char dks_patched[DKS_SITES][5];
static dks_may_fn dks_may_test;            /* tests: X4's answer */
static unsigned char *(*dks_player_test)(unsigned k),*(*dks_fpc_test)(unsigned k);
static volatile LONG64 dks_calls,dks_allowed,dks_refused[DKS_WHYS],dks_slots[PILOT_SLOTS+1];
static struct {unsigned why,slot;uint64_t tick;} dks_first,dks_last;
static unsigned char *dks_player(unsigned k) {
    if(dks_player_test) return dks_player_test(k);
    return k==1?pslot_p1:pslots[k].player;
}
static unsigned char *dks_fpc(unsigned k) {return k<2?NULL:dks_fpc_test?dks_fpc_test(k):pfslot_walking_fpc(k);}
static uint64_t dks_id(const unsigned char *p) {uint64_t id=0;if(p) read_local(p+8,&id,8);return id;}
/* Player k is in the ship: the ship is one of its parents. */
static int dks_in(unsigned k,const unsigned char *ship) {
    unsigned char *at=dks_player(k);
    for(unsigned depth=0;at && depth<DKS_DEPTH;depth++) {
        if(!read_local(at+0x70,&at,8)) return 0;
        if(at==ship) return 1;
    }
    return 0;
}
/* Slot k on foot where the ship's pad would move it. */
static int dks_on_pad(unsigned k,const unsigned char *ship) {
    unsigned char *fpc=dks_fpc(k),*bay=NULL,*area=NULL,flags=0;uint64_t id=0;
    return fpc && read_local(ship+0x70,&bay,8) && bay && read_local(fpc+DKS_FPC_AREA_ID,&id,8) && id && id==dks_id(bay) &&
        read_local(fpc+DKS_FPC_AREA,&area,8) && area && read_local(area+DKS_AREA_FLAGS,&flags,1) && (flags&0x10);
}
/* The ship player k flew last. */
static int dks_flew(unsigned k,uint64_t ship) {
    uint64_t id=0;const unsigned char *player=dks_player(k);
    if(!ship || !player) return 0;
    if(read_local(player+DKS_PLAYER_LAST,&id,8) && id==ship) return 1;
    return k>=2 && pslots[k].ship && pslots[k].runtime==ship;
}
/* The player for whom the ship stays (0 none), and why. */
static unsigned dks_keeper(const unsigned char *ship,int pick,unsigned *why) {
    const uint64_t id=dks_id(ship);
    for(unsigned k=1;k<=PILOT_SLOTS;k++) {
        if(dks_in(k,ship)) {*why=DKS_ABOARD;return k;}
        if(dks_on_pad(k,ship)) {*why=DKS_PAD;return k;}
        if(pick && dks_flew(k,id)) {*why=DKS_LAST;return k;}
    }
    return 0;
}
static unsigned char dks_rule(int pick,void *container,void *ship,unsigned char a,unsigned char b,unsigned char c) {
    const dks_may_fn original=dks_may_test?dks_may_test:(dks_may_fn)(void*)(X4P(DKS_MAY));
    const unsigned char may=original(container,ship,a,b,c);
    InterlockedIncrement64(&dks_calls);
    if(!may || !dks_installed || !ship) return may;
    InterlockedIncrement64(&dks_allowed);
    unsigned why=0;const unsigned k=dks_keeper((const unsigned char*)ship,pick,&why);
    if(!k) return may;
    InterlockedIncrement64(&dks_refused[why]);InterlockedIncrement64(&dks_slots[k]);
    dks_last.why=why;dks_last.slot=k;dks_last.tick=stats.issued;
    if(!dks_first.slot) dks_first=dks_last;
    return dks_observe?may:0;
}
static unsigned char dks_rule_any(void *container,void *ship,unsigned char a,unsigned char b,unsigned char c) {return dks_rule(0,container,ship,a,b,c);}
static unsigned char dks_rule_pick(void *container,void *ship,unsigned char a,unsigned char b,unsigned char c) {return dks_rule(1,container,ship,a,b,c);}
/* jmp [rip]; abs64 rule */
static void dks_write_trampoline(unsigned char *p,void *rule) {
    static const unsigned char code[6]={0xff,0x25,0,0,0,0};
    memcpy(p,code,6);memcpy(p+6,&rule,8);
}
static void dks_original(unsigned i,unsigned char out[5]) {
    const int32_t rel=(int32_t)((intptr_t)(X4P(DKS_MAY))-(intptr_t)(X4P(dks_sites[i].rva)+5));out[0]=0xe8;memcpy(out+1,&rel,4);
}
static int dks_pins(void) {
    for(unsigned i=0;i<sizeof(dks_pins_at)/sizeof(*dks_pins_at);i++) {
        unsigned char now[32];
        if(!read_local(X4P(dks_pins_at[i].rva),now,dks_pins_at[i].size) || memcmp(now,dks_pins_at[i].code,dks_pins_at[i].size)) {pin_failed_rva=dks_pins_at[i].rva;return 0;}
    }
    for(unsigned i=0;i<DKS_SITES;i++) {
        unsigned char want[5],now[5];dks_original(i,want);
        if(!read_local(X4P(dks_sites[i].rva),now,5) || memcmp(now,want,5)) {pin_failed_rva=dks_sites[i].rva;return 0;}
    }
    return 1;
}
static unsigned char *dks_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(DKS_MAY))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),DKS_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int reachable=1;
            for(unsigned i=0;i<DKS_SITES;i++) {
                const intptr_t d=(intptr_t)p-(intptr_t)(X4P(dks_sites[i].rva)+5);
                if(d<=INT32_MIN+0x10000 || d>=INT32_MAX-0x10000) reachable=0;
            }
            if(reachable) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* The trampolines and the sites (CAS of each call). 0 refused, nothing written. */
static int dks_install(void) {
    if(dks_installed) return 1;
    if(!dks_page) dks_page=dks_alloc_page();
    if(!dks_page) {dks_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(dks_page,DKS_PAGE,PAGE_READWRITE,&old)) {dks_why="page";return 0;}
    memset(dks_page,0xcc,64);
    dks_write_trampoline(dks_page,(void*)dks_rule_any);dks_write_trampoline(dks_page+DKS_TRAMP,(void*)dks_rule_pick);
    if(!VirtualProtect(dks_page,DKS_PAGE,PAGE_EXECUTE_READ,&ignored)) {dks_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),dks_page,DKS_PAGE);
    dks_installed=1;
    for(unsigned i=0;i<DKS_SITES;i++) {
        unsigned char original[5];dks_original(i,original);
        const int32_t rel=(int32_t)((intptr_t)(dks_page+dks_sites[i].pick*DKS_TRAMP)-(intptr_t)(X4P(dks_sites[i].rva)+5));
        dks_patched[i][0]=0xe8;memcpy(dks_patched[i]+1,&rel,4);
        if(!view_cas_bytes(dks_sites[i].rva,original,dks_patched[i],5)) {
            for(unsigned j=0;j<i;j++) {unsigned char o[5];dks_original(j,o);view_cas_bytes(dks_sites[j].rva,dks_patched[j],o,5);}
            dks_installed=0;dks_why="site";return 0;
        }
    }
    return 1;
}
static void dks_uninstall(void) {
    if(!dks_installed) return;
    dks_installed=0;   /* the rules answer X4's from here on */
    for(unsigned i=0;i<DKS_SITES;i++) {
        unsigned char original[5];dks_original(i,original);
        if(!view_cas_bytes(dks_sites[i].rva,dks_patched[i],original,5)) dks_why="restore";
    }
}
/* Every gate tick (lockstep_gate.c, stop 233). */
static int dks_check(void) {
    if(!dks_installed) return 1;
    for(unsigned i=0;i<DKS_SITES;i++) {
        unsigned char now[5];
        if(!read_local(X4P(dks_sites[i].rva),now,5) || memcmp(now,dks_patched[i],5)) {if(!strcmp(dks_check_why,"-")) dks_check_why="site_lost";return 0;}
    }
    return 1;
}
/* gate.dock_store(observe): before the snapshot load and the first admitted step, on the UI thread; 1 armed. */
static int dks_arm(int observe) {
    if(dks_installed) return stats.active!=0;
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {dks_why="late";return 0;}
    if(!dks_pins()) {dks_why="pins";return 0;}
    dks_observe=observe;
    return dks_install();
}
static int dks_status(char *out,size_t capacity) {
    static const char *const whys[DKS_WHYS]={"aboard","pad","last"};
    const int n=snprintf(out,capacity,"installed=%d observe=%d calls=%lld may=%lld refused=%lld/%lld/%lld slots=%lld/%lld/%lld/%lld/%lld/%lld/%lld/%lld "
        "first=%s:%u@%llu last=%s:%u@%llu why=%s check=%s",dks_installed,dks_observe,(long long)dks_calls,(long long)dks_allowed,
        (long long)dks_refused[DKS_ABOARD],(long long)dks_refused[DKS_PAD],(long long)dks_refused[DKS_LAST],
        (long long)dks_slots[1],(long long)dks_slots[2],(long long)dks_slots[3],(long long)dks_slots[4],(long long)dks_slots[5],(long long)dks_slots[6],
        (long long)dks_slots[7],(long long)dks_slots[8],dks_first.slot?whys[dks_first.why]:"-",dks_first.slot,(unsigned long long)dks_first.tick,
        dks_last.slot?whys[dks_last.why]:"-",dks_last.slot,(unsigned long long)dks_last.tick,dks_why,dks_check_why);
    return n>0 && (size_t)n<capacity?n:0;
}
