/* ---- Ships have physics bodies near every player, as X4 gives them near its own player (native_gate_ship_bodies, a
 * session default; stop 228) ----
 * User report (1 Dec, release 0.23.0, the Terran Cadet start): "people can't travel through an accelerator".
 * Measured (x4ls play --solo 1 / --solo 2 of the release's terran1 session, the same script for both: the ship put 5 km in
 * front of Mars' accelerator FMK-315 to the Moon, throttle up, nothing else): X4's own player passes the ring and jumps at
 * tick 1427 (the accelerator's trigger contact, its gate pass, the jump); player 2's ship flies through the ring at the same
 * place and speed and comes out of the far side in Mars. Its ship had no physics body at all (physics trace: no body keyed
 * 1731ae in any scene from the tick it arrived there; read in memory: attention 9, Destructible +0x260 / +0x268 empty), so no
 * contact with the trigger was ever made: no collision event, no gate pass. The same ship in travel mode through
 * the other accelerator RBA-509 jumped, and so did every autopilot leg (the autopilot's path posts the transition itself).
 *
 * Why [F, X4.exe 9.00, read in the image]. Whether a ship wants a body is Ship slot 876 0x7d7f60 (asked by Destructible
 * slot 701 at every level change, and every frame by Ship slot 674 0x7cc810 while the ship is at attention 9: create
 * 0x1c40 when wanted and missing, release 0x1c48 when present and unwanted). Past its other tests (an active level, the
 * zone's physics scene from Zone slot 943) it takes two distances, both with U::Component::GetTransformRelativeTo
 * 0x3db8a0 at the thread's game time and both against 250 km (the squared length, single precision, against
 * 6.25e10 at 0x2cbef20):
 *   1. the ship from the scene's anchor zone (scene +0x40): within 250 km, a body;
 *   2. when X4's player object is not in that anchor zone (0x7d81c0: cmp rbx, rdi; je false), X4's player from the ship:
 *      within 250 km, a body (0x7d82fb: ja false); otherwise none.
 * Stock X4 anchors scene A at its player's zone, so its player's ship and everything around it pass 1 or 2. A player 2..N
 * shares its sector's scene with the first view point in it (lockstep_view_scenes.h): in the Terran Cadet start both
 * players begin in Mars (cluster_101_sector001, scene A anchored at player 1's zone004), and Mars' accelerator to the
 * Moon is 271 km from that anchor: player 2's ship there failed both tests (player 1's zone is the anchor) and lost its
 * bodies; RBA-509 is 205 km away, so there it still had them. Any player 2..N more than 250 km from the first view
 * point of its sector has no collisions, no gate or accelerator trigger, and the ships around it none either.
 *
 * Here, on every client alike (simulation): the two "too far" exits of Ship slot 876 go through stubs on this module's
 * page to one rule, X4's second test for every player: when a latched view point other than view point 1 (X4's own
 * player's, which X4 has just asked about) is the ship itself or is within 250 km of it (X4's own call 0x3db8a0, the
 * calling thread's game time TLS+0x300, X4's sum x*x + (y*y + z*z) in single precision against X4's constant), the ship
 * wants a body, as it would near X4's player; else X4's answer. The view points are latched in the simulation's order,
 * the same list on every client (lockstep_view_points.h, 'players' mode), so every client answers alike. Player 1 alone,
 * or every player within 250 km of the anchor: nothing changes.
 * Not covered: the Linux gate (no twin: a mixed session leaves this off, build_play_overlay.py).
 * Pins (refuse the arming): Ship slot 876 whole (0x3a8 bytes, the sites as X4's), the head of 0x3db8a0, the 250 km
 * constant and the PosRot template of slot 876's own calls. Installed before the snapshot load (no view point is latched
 * then: X4's answers); every gate tick checks the sites (stop 228, why site_lost); the stop restores them.
 * Status SHIP_BODIES: installed, asks (the rule asked), near (it answered yes), self (the ship was a view point's),
 * no_time (the thread had no game time), why. */
#define SBODY_STOP_REASON 228u
#define SBODY_FN 0x7d7f60u               /* U::Ship::vfunc876: does the ship want its physics bodies at this level */
#define SBODY_FN_SIZE 0x3a8u
#define SBODY_FN_SHA "0333dd237e07837ec2ebd16964e19ef92909f28c3928c1479e94670b36052f02"
#define SBODY_GTR 0x3db8a0u              /* U::Component::GetTransformRelativeTo(component, inout PosRot, time, space, 0) */
#define SBODY_GTR_SHA "bb8585368571f53e76ee392e85d1477845539c1e2db1ad1abf3a37c8c4dec521"   /* its first 0x40 bytes */
#define SBODY_RANGE 0x2cbef20u           /* 6.25e10f: (250 km) squared */
#define SBODY_RANGE_SHA "a5a31df40962a98e411a9e40c3bd57c5c02621a5e9c54ecfa0ee2c431ef58986"
#define SBODY_TEMPLATE 0x23127c0u        /* the three rotation rows slot 876 starts its PosRots from */
#define SBODY_TEMPLATE_SHA "31cfe40cbf2cff090f2776a574a157ff4dc1119954f6be87cf98c285b067ee98"
#define SBODY_ZONE_SITE 0x7d81c0u        /* cmp rbx, rdi; je 0x7d8081: X4's player in the anchor zone, too far: no body */
#define SBODY_FAR_SITE 0x7d82fbu         /* ja 0x7d8081: X4's player more than 250 km from the ship: no body */
#define SBODY_FALSE 0x7d8081u            /* xor al, al: the answer no */
#define SBODY_TRUE 0x7d8301u             /* mov al, 1: the answer yes */
#define SBODY_ZONE_GOON 0x7d81c9u        /* X4's player elsewhere: X4's second test */
#define SBODY_PAGE 0x1000u
#define SBODY_STUB_FAR 0x80u             /* the second stub's offset on the page */
static const unsigned char sbody_zone_original[9]={0x48,0x3b,0xdf,0x0f,0x84,0xb8,0xfe,0xff,0xff};
static const unsigned char sbody_far_original[6]={0x0f,0x87,0x80,0xfd,0xff,0xff};
typedef void (*sbody_gtr_fn)(void *component,float *inout,double time,void *space,unsigned char flag);
static int sbody_armed,sbody_installed;
static const char *sbody_why="-",*sbody_check_why="-";
static unsigned char *sbody_page;
static unsigned char sbody_zone_patched[9],sbody_far_patched[6];
static volatile LONG64 sbody_asks,sbody_near_count,sbody_self,sbody_no_time;
/* X4's functions and data (sbody_pins), or a test's. */
static struct {sbody_gtr_fn gtr;const float *range,*rows;double *(*now)(void);} sbody_fn;
static double *sbody_now_native(void) {   /* the thread's game time (TLS+0x300), NULL before X4 set the thread up (+0x10) */
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    unsigned char *block=tls?(unsigned char*)tls[0]:NULL;
    return block && block[0x10]?(double*)(block+0x300):NULL;
}
static int sbody_pins(void) {
    static const struct {unsigned rva,size;const char *sha;} pins[]={{SBODY_FN,SBODY_FN_SIZE,SBODY_FN_SHA},{SBODY_GTR,0x40u,SBODY_GTR_SHA},
        {SBODY_RANGE,4u,SBODY_RANGE_SHA},{SBODY_TEMPLATE,0x30u,SBODY_TEMPLATE_SHA}};
    for(unsigned i=0;i<sizeof(pins)/sizeof(*pins);i++) if(!hash_ok(X4P(pins[i].rva),pins[i].size,pins[i].sha)) {pin_failed_rva=pins[i].rva;return 0;}
    sbody_fn.gtr=(sbody_gtr_fn)(void*)(X4P(SBODY_GTR));sbody_fn.range=(const float*)(void*)(X4P(SBODY_RANGE));
    sbody_fn.rows=(const float*)(void*)(X4P(SBODY_TEMPLATE));sbody_fn.now=sbody_now_native;
    return 1;
}
/* The rule (both stubs, the thread X4 asks on): 1 when a view point other than view point 1 is the ship or within 250 km. */
static unsigned char sbody_near(unsigned char *ship) {
    InterlockedIncrement64(&sbody_asks);
    if(!sbody_installed || !ship || view_mode!=VIEW_PLAYERS || !InterlockedCompareExchange(&view_active,0,0) || !sbody_fn.gtr) return 0;
    const unsigned count=view_count<VIEW_MAX?view_count:VIEW_MAX;
    double *now=NULL;
    for(unsigned i=1;i<count;i++) {
        unsigned char *const point=(unsigned char*)view_points[i];uint64_t id=0;
        if(!point || !read_local(point+8,&id,8) || id!=view_ids[i]) continue;
        if(point==ship) {InterlockedIncrement64(&sbody_self);InterlockedIncrement64(&sbody_near_count);return 1;}
        if(!now && !(now=sbody_fn.now())) {InterlockedIncrement64(&sbody_no_time);return 0;}
        float m[16]={0,0,0,0};memcpy(m+4,sbody_fn.rows,0x30);   /* translation 0 and the rotation rows, as slot 876 starts */
        sbody_fn.gtr(point,m,*now,ship,0);
        const float x=m[0]*m[0],y=m[1]*m[1],z=m[2]*m[2],d=x+(y+z);
        if(!(d>*sbody_fn.range)) {InterlockedIncrement64(&sbody_near_count);return 1;}
    }
    return 0;
}
/* ff 25 00000000 abs64 */
static unsigned char *sbody_emit_jump(unsigned char *p,const void *to) {p[0]=0xff;p[1]=0x25;memset(p+2,0,4);memcpy(p+6,&to,8);return p+14;}
/* The question and its two answers: sub rsp,0x20; mov rcx,rsi; mov rax,sbody_near; call rax; add rsp,0x20; test al,al;
 * jnz yes; no: jmp 0x7d8081; yes: jmp 0x7d8301. The stack is 16-aligned at both sites (three pushes and sub rsp,0x80 in
 * the prologue, nothing pushed after it). */
static unsigned char *sbody_emit_ask(unsigned char *p,const unsigned char *base) {
    static const unsigned char head[9]={0x48,0x83,0xec,0x20,0x48,0x89,0xf1,0x48,0xb8};
    static const unsigned char tail[12]={0xff,0xd0,0x48,0x83,0xc4,0x20,0x84,0xc0,0x75,0x0e,0x00,0x00};
    void *const rule=(void*)sbody_near;
    memcpy(p,head,9);memcpy(p+9,&rule,8);memcpy(p+17,tail,10);p+=27;   /* ... test al,al; jnz +14 (over the no jump) */
    p=sbody_emit_jump(p,X4B(base,SBODY_FALSE));
    return sbody_emit_jump(p,X4B(base,SBODY_TRUE));
}
/* Stub 1 (0x7d81c0): cmp rbx, rdi; jne goon (X4's second test); the question.
 * Stub 2 (0x7d82fb, the comiss's flags): ja question; jmp yes; the question. */
static void sbody_write_stubs(unsigned char *page,const unsigned char *base) {
    unsigned char *p=page;
    static const unsigned char zone_head[5]={0x48,0x3b,0xdf,0x75,0x00};
    memcpy(p,zone_head,5);
    unsigned char *const jne_at=p+4;p+=5;
    p=sbody_emit_ask(p,base);
    *jne_at=(unsigned char)(p-(jne_at+1));
    p=sbody_emit_jump(p,X4B(base,SBODY_ZONE_GOON));
    p=page+SBODY_STUB_FAR;
    p[0]=0x77;p[1]=14;p+=2;               /* ja +14: over the yes jump to the question */
    p=sbody_emit_jump(p,X4B(base,SBODY_TRUE));
    sbody_emit_ask(p,base);
}
static void sbody_site_bytes(unsigned site,unsigned length,const unsigned char *to,unsigned char *out) {
    const int32_t rel=(int32_t)((intptr_t)to-(intptr_t)(X4P(site)+5));
    out[0]=0xe9;memcpy(out+1,&rel,4);
    static const unsigned char nop4[4]={0x0f,0x1f,0x40,0x00};
    if(length==9) memcpy(out+5,nop4,4);else if(length==6) out[5]=0x90;
}
static unsigned char *sbody_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(SBODY_FN))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x60000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,SBODY_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            intptr_t d=(intptr_t)p-(intptr_t)(X4P(SBODY_FN));
            if(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static void sbody_uninstall(void) {
    if(!sbody_installed) return;
    sbody_installed=0;   /* the stubs answer X4's from here on */
    if(!view_cas_bytes(SBODY_FAR_SITE,sbody_far_patched,sbody_far_original,6)) sbody_why="restore";
    if(!view_cas_bytes(SBODY_ZONE_SITE,sbody_zone_patched,sbody_zone_original,9)) sbody_why="restore";
}
/* The stubs and the two sites (CAS of each 16-byte block a site touches). 0 refused, nothing left written. */
static int sbody_install(void) {
    if(sbody_installed) return 1;
    if(!sbody_page) sbody_page=sbody_alloc_page();
    if(!sbody_page) {sbody_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(sbody_page,SBODY_PAGE,PAGE_READWRITE,&old)) {sbody_why="page";return 0;}
    memset(sbody_page,0xcc,SBODY_PAGE);sbody_write_stubs(sbody_page,image);
    if(!VirtualProtect(sbody_page,SBODY_PAGE,PAGE_EXECUTE_READ,&ignored)) {sbody_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),sbody_page,SBODY_PAGE);
    sbody_site_bytes(SBODY_ZONE_SITE,9,sbody_page,sbody_zone_patched);
    sbody_site_bytes(SBODY_FAR_SITE,6,sbody_page+SBODY_STUB_FAR,sbody_far_patched);
    sbody_installed=1;
    if(!view_cas_bytes(SBODY_ZONE_SITE,sbody_zone_original,sbody_zone_patched,9)) {sbody_installed=0;sbody_why="site";return 0;}
    if(!view_cas_bytes(SBODY_FAR_SITE,sbody_far_original,sbody_far_patched,6)) {
        view_cas_bytes(SBODY_ZONE_SITE,sbody_zone_patched,sbody_zone_original,9);sbody_installed=0;sbody_why="site";return 0;
    }
    return 1;
}
/* The tick check (lockstep_gate.c, stop 228). */
static int sbody_check(void) {
    if(!sbody_installed) return 1;
    unsigned char zone[9],away[6];
    if(read_local(X4P(SBODY_ZONE_SITE),zone,9) && !memcmp(zone,sbody_zone_patched,9) &&
       read_local(X4P(SBODY_FAR_SITE),away,6) && !memcmp(away,sbody_far_patched,6)) return 1;
    if(!strcmp(sbody_check_why,"-")) sbody_check_why="site_lost";
    return 0;
}
/* gate.ship_bodies(): before the snapshot load and the first admitted frame, on the UI thread; 1 armed. */
static int sbody_arm(void) {
    if(sbody_installed) return stats.active!=0;
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {sbody_why="late";return 0;}
    if(!sbody_pins()) {sbody_why="pins";return 0;}
    if(!sbody_install()) return 0;
    sbody_armed=1;return 1;
}
static int sbody_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"installed=%d asks=%lld near=%lld self=%lld no_time=%lld why=%s check=%s",sbody_installed,(long long)sbody_asks,
        (long long)sbody_near_count,(long long)sbody_self,(long long)sbody_no_time,sbody_why,sbody_check_why);
    return n>0 && (size_t)n<capacity?n:0;
}
