/* A walking player that talks looks at the same point of its partner on every client (native_gate_talk_look, a session
 * default; 'observe' lets X4's point through and counts it; native_gate_talk_look_rows: TALK_LOOK_ROW rows).
 *
 * Seen 9 and 10 Dec (the owner's two hand tests of pre6, two players on foot; split at 8362 and at 8779, part rid). In a
 * journal replay of each game player 1's yaw, as its stand-in figure's cue reads it (FOOT_AVATAR_AT), parted on player 1's
 * own PC from the first steps of a talk (game 1 time 4816.1, game 2 4790.3) and wobbled with the partner's talk loop (89
 * steps); after the talk 0.00052 rad of it stayed, player 1 walked apart and its figure took its turns steps apart. The
 * PILOT_INPUTS rows (foot_fpc=, player 1's U::FirstPersonController every 60 ticks, game 1): the controller's own rotation
 * rows apart from 4460 (yaw 0.6531 / 0.6426, pitch +0.113 / -0.645), PC 1 with look rates (+0xc0/+0xc4, +0xd0/+0xd4) in
 * every row of the talk, PC 2 none; the replayed bank (foot_bank=), the process-local look conditions (foot_locals=) and
 * the seat flag +0x2e0 equal on both. Not the seat (native_gate_fpc_seat counted no camera answer; FPC_BASE no copy).
 *
 * What X4 does [F, X4 9.00, pinned]: the walking update's look step (0xd7f0c0) takes its turn rates from 0xd7ed80, which
 * hands them to 0xd7e7e0: while the controller has a look target (+0x260, a component ID; X4 sets the partner of a talk)
 * and no stick or mouse look is given, the rates steer the controller's yaw and pitch toward that target's point. The
 * point (0xd7ec17..0xd7ec72) is the target's place in the player's room (GetTransformRelativeTo at the thread's time) and,
 * for an NPC (class 0x48), plus (0, top - 0.3, 0) of the box its slot 664 returns: U::NPC 0x6bd660, NPC+0x5a0's +0x1c0
 * (else an empty box at 0x6b66000), the box of the NPC's body as its animation and drawing left it (+0x00 extents,
 * +0x10 centre; X4 adds extent y - 0.3 and the centre). A body this client draws moves that box with every animation
 * frame; a body it does not draw keeps another one. So the talking player's controller looked at the partner's moving head
 * on the one client that draws it and somewhere else on every other client: the player's simulated turn apart. [The box
 * as the cause is read from code; TALK_LOOK_ROW rows give each client's box, and the place before it, in every 5th step.]
 *
 * Here: the two calls of slot 664 at 0xd7ec31..0xd7ec4b (the jump of the site to a stub on this module's own near page,
 * which calls tlook_box_for with the NPC, the place and the controller and goes on at 0xd7ec4c with the box in rax and
 * rdi, as X4's code had them). On: every client gets the same box, a standing figure's (top 1.8 m, centre 0.9 m up: the
 * point 1.5 m above the partner's place, its face), whatever this client drew; observe: X4's box, counted. The talk, its
 * camera, the partner's animation and every other look target (a place, +0x268) are untouched.
 * Fail closed: the window of the two calls and the use of the box are pinned at the arm; the site not ours any more
 * stops the session (stop reason 265).
 * Status TALK_LOOK installed= on= mode= calls= npc=<calls for an NPC> empty=<X4's box the empty one> held=<on: ours given>
 * first= last=<gate ticks of the first and last call> rows= why=
 * Row TALK_LOOK_ROW seq= tick= slot=<1 player 1's controller, else 0> npc=<the target's ID> at=<its place in the room>
 * x4=<X4's box: extents x,y,z, centre x,y,z> empty= used=on|x4 yaw= pitch=<the controller's, before the step> */
#define TLOOK_SITE 0xd7ec31u               /* mov rax,[rbx]: the first of the two slot 664 calls */
#define TLOOK_BACK 0xd7ec4cu               /* movups xmm1,[rax]: the box's use */
#define TLOOK_PIN 0xd7ec1cu                /* the class test, both calls, the first use */
#define TLOOK_PIN_SIZE 0x37u
#define TLOOK_PIN_SHA "f83d5222e3c1abee5af50e71eb3e5a2be7715cd43af129d6f601b38efbc14435"
#define TLOOK_PLACE_LEA 0xd7ec10u          /* lea rdx,[rbp-0x70]: the place GetTransformRelativeTo writes */
#define TLOOK_USE 0xd7ec67u                /* addps xmm2,[rdi+0x10]; movaps xmm6,[rbp-0x70]; addps xmm6,xmm2; movaps [rbp-0x70],xmm6 */
#define TLOOK_EMPTY 0x6b66000u             /* U::NPC slot 664's box without a body */
#define TLOOK_SLOT 0x14c0u                 /* slot 664 */
#define TLOOK_STOP_REASON 265u             /* the site is not ours any more */
#define TLOOK_STUB_SIZE 0x40u
#define TLOOK_ROWS 4096u
enum {TLOOK_OFF=0,TLOOK_ON=1,TLOOK_OBSERVE=2};
static const unsigned char tlook_original[5]={0x48,0x8b,0x03,0x48,0x8b};   /* mov rax,[rbx]; the first bytes of mov rcx,rbx */
static const unsigned char tlook_lea[4]={0x48,0x8d,0x55,0x90};
static const unsigned char tlook_use[16]={0x0f,0x58,0x57,0x10,0x0f,0x28,0x75,0x90,0x0f,0x58,0xf2,0x0f,0x29,0x75,0x90,0xeb};
/* A standing figure's box: extents (0, 0.9, 0), centre (0, 0.9, 0): X4's point 0.9 - 0.3 + 0.9 = 1.5 m above the place.
 * 16-byte aligned: X4 adds the centre with addps [rdi+0x10]. */
static const float tlook_box[8] __attribute__((aligned(16)))={0.0f,0.9f,0.0f,0.0f,0.0f,0.9f,0.0f,0.0f};
typedef const float *(*tlook_box_fn)(void *);
typedef struct {uint64_t seq,tick,npc;float at[3],x4[6],yaw,pitch;unsigned char slot,empty,used;} tlook_row;
static tlook_row tlook_ring[TLOOK_ROWS];
static uint64_t tlook_row_seq,tlook_row_tick;static const void *tlook_row_fpc;
static unsigned char *tlook_page;
static unsigned char tlook_patched[5];
static int tlook_installed,tlook_mode,tlook_rows_on;static const char *tlook_why="-";
static const float *tlook_empty;                         /* X4's empty box (the arm), or a test's */
static unsigned char *const volatile *tlook_universe;   /* X4's universe pointer */
static volatile LONG64 tlook_calls,tlook_npc,tlook_empties,tlook_held,tlook_first,tlook_last;
/* The controller's yaw and pitch from its rotation rows (+0x50 z row; as the look step 0xd7f0c0 reads them). */
static void tlook_angles(const unsigned char *fpc,float *yaw,float *pitch) {
    float z[3]={0,0,0};*yaw=*pitch=0;
    if(!fpc || !read_local(fpc+0x50,z,12)) return;
    *yaw=atan2f(z[0],z[2]);*pitch=asinf(z[1]<-1.0f?-1.0f:z[1]>1.0f?1.0f:z[1]);
}
/* The box X4's code goes on with: called from the stub with the target NPC (rbx), the place in the player's room (rbp-0x70)
 * and the controller (rsi). X4's own box is always asked (its slot 664 is a field read), for the count and the rows. */
static __attribute__((noinline)) const float *tlook_box_for(void *npc,const float *at,const unsigned char *fpc) {
    const unsigned char *vtable=NULL;tlook_box_fn fn=NULL;const float *x4=tlook_empty;
    if(npc && read_local(npc,&vtable,8) && vtable && read_local(vtable+TLOOK_SLOT,&fn,8) && fn) x4=fn(npc);
    const LONG64 tick=(LONG64)stats.issued;
    InterlockedIncrement64(&tlook_calls);InterlockedIncrement64(&tlook_npc);
    InterlockedCompareExchange64(&tlook_first,tick,0);
    InterlockedExchange64(&tlook_last,tick);
    static const float zero[8];float box[8]={0};const int read=x4 && read_local(x4,box,32);
    const int empty=x4==tlook_empty || !read || !memcmp(box,zero,32);
    if(empty) InterlockedIncrement64(&tlook_empties);
    const int ours=tlook_mode==TLOOK_ON;
    if(ours) InterlockedIncrement64(&tlook_held);
    if(tlook_rows_on && (tlook_row_tick!=(uint64_t)tick || tlook_row_fpc!=fpc) && (tick%5==0 || !tlook_row_seq)) {
        tlook_row *r=&tlook_ring[tlook_row_seq%TLOOK_ROWS];unsigned char *universe=NULL,*player=NULL,*own=NULL;
        memset(r,0,sizeof(*r));r->seq=tlook_row_seq;r->tick=(uint64_t)tick;
        if(!read_local((const unsigned char*)npc+8,&r->npc,8)) r->npc=0;
        if(!at || !read_local(at,r->at,12)) memset(r->at,0,12);
        memcpy(r->x4,box,12);memcpy(r->x4+3,box+4,12);
        r->empty=(unsigned char)empty;r->used=(unsigned char)ours;
        tlook_angles(fpc,&r->yaw,&r->pitch);
        r->slot=(unsigned char)(tlook_universe && (universe=*tlook_universe) && read_local(universe+0x230,&player,8) && player &&
                                read_local(player+0x200,&own,8) && own==fpc);
        tlook_row_tick=(uint64_t)tick;tlook_row_fpc=fpc;++tlook_row_seq;
    }
    return ours?tlook_box:x4;
}
/* The stub (deterministic bytes): rcx = the NPC, rdx = the place, r8 = the controller; call; the box in rdi and rax; back.
 * It runs in X4's frame (rsp as at the site: aligned, X4's own calls there use the same shadow space). */
static unsigned tlook_stub_write(unsigned char *p,const unsigned char *back) {
    static const unsigned char head[11]={0x48,0x8b,0xcb,0x48,0x8d,0x55,0x90,0x4c,0x8b,0xc6,0x48};   /* mov rcx,rbx; lea rdx,[rbp-0x70]; mov r8,rsi; REX.W */
    static const unsigned char tail[5]={0xff,0xd0,0x48,0x8b,0xf8};                                   /* call rax; mov rdi,rax */
    unsigned n=0;const void *fn=(const void*)tlook_box_for;memset(p,0xcc,TLOOK_STUB_SIZE);
    memcpy(p,head,11);n=11;p[n++]=0xb8;memcpy(p+n,&fn,8);n+=8;          /* mov rax,tlook_box_for */
    memcpy(p+n,tail,5);n+=5;
    return n+pview_abs_jump(p+n,back);
}
static int tlook_pins(unsigned char *base) {
    return hash_ok(X4B(base,TLOOK_PIN),TLOOK_PIN_SIZE,TLOOK_PIN_SHA) && !memcmp(X4B(base,TLOOK_PLACE_LEA),tlook_lea,4) &&
           !memcmp(X4B(base,TLOOK_USE),tlook_use,sizeof(tlook_use)) && !memcmp(X4B(base,TLOOK_SITE),tlook_original,5);
}
/* The site's jump to `stub` (1) or X4's bytes back (0); the 5 bytes lie in one aligned 16-byte block (pview_cas). */
static int tlook_site_set(const unsigned char *stub,int to_stub) {
    unsigned char jump[5];const int32_t rel=(int32_t)((intptr_t)stub-(intptr_t)(X4B(pnat_base,TLOOK_SITE)+5));
    jump[0]=0xe9;memcpy(jump+1,&rel,4);
    return pview_cas(TLOOK_SITE,to_stub?tlook_original:jump,to_stub?jump:tlook_original,5);
}
/* gate.talk_look(1) on, (2) observe: before the first tick, on the frame thread. */
static int tlook_arm(int mode) {
    DWORD old,ignored;
    if(tlook_installed) {if(mode==TLOOK_ON || mode==TLOOK_OBSERVE) tlook_mode=mode;return tlook_mode==mode;}
    if(mode!=TLOOK_ON && mode!=TLOOK_OBSERVE) {tlook_why="mode";return 0;}
    if(stats.issued || !pnat_base) {tlook_why=stats.issued?"late":"no_image";return 0;}
    if(!tlook_pins(pnat_base)) {tlook_why="pins";return 0;}
    if(!tlook_page && !(tlook_page=pslot_alloc_page())) {tlook_why="page";return 0;}
    if(!VirtualProtect(tlook_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {tlook_why="protect";return 0;}
    const unsigned size=tlook_stub_write(tlook_page,X4B(pnat_base,TLOOK_BACK));
    if(!VirtualProtect(tlook_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {tlook_why="protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),tlook_page,PVIEW_PAGE);
    if(!unwind_stub_add_in(pnat_base,"talk_look",tlook_page,size,TLOOK_SITE,NULL,0)) {tlook_why="unwind";return 0;}
    tlook_empty=(const float*)(void*)(X4B(pnat_base,TLOOK_EMPTY));
    tlook_universe=(unsigned char *const volatile*)(void*)(X4B(pnat_base,VPL_UNIVERSE));
    tlook_mode=mode;
    if(!tlook_site_set(tlook_page,1)) {tlook_mode=TLOOK_OFF;tlook_why="site";return 0;}
    {const int32_t rel=(int32_t)((intptr_t)tlook_page-(intptr_t)(X4B(pnat_base,TLOOK_SITE)+5));tlook_patched[0]=0xe9;memcpy(tlook_patched+1,&rel,4);}
    tlook_installed=1;tlook_why="-";return 1;
}
/* gate.talk_look_rows(): TALK_LOOK_ROW rows, after the arm. */
static int tlook_rows_arm(void) {if(!tlook_installed) return 0;tlook_rows_on=1;return 1;}
/* The site still jumps to us. */
static int tlook_intact(void) {return !tlook_installed || !memcmp(X4B(pnat_base,TLOOK_SITE),tlook_patched,5);}
static void tlook_restore(void) {
    if(tlook_installed && tlook_site_set(tlook_page,0)) tlook_installed=0;
    tlook_mode=TLOOK_OFF;
}
static int tlook_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d on=%d mode=%s calls=%lld npc=%lld empty=%lld held=%lld first=%lld last=%lld rows=%llu why=%s",
        tlook_installed,tlook_mode!=TLOOK_OFF,tlook_mode==TLOOK_ON?"on":tlook_mode==TLOOK_OBSERVE?"observe":"off",(long long)tlook_calls,
        (long long)tlook_npc,(long long)tlook_empties,(long long)tlook_held,(long long)tlook_first,(long long)tlook_last,
        (unsigned long long)tlook_row_seq,tlook_why);
    return n>0 && (size_t)n<capacity?n:0;
}
static int tlook_row_text(uint64_t seq,char *out,size_t capacity,uint64_t *next) {
    if(seq>=tlook_row_seq) return 0;
    if(tlook_row_seq-seq>TLOOK_ROWS) seq=tlook_row_seq-TLOOK_ROWS;
    const tlook_row *r=&tlook_ring[seq%TLOOK_ROWS];
    const int n=snprintf(out,capacity,"seq=%llu tick=%llu slot=%u npc=%016llx at=%.6f,%.6f,%.6f x4=%.6f,%.6f,%.6f,%.6f,%.6f,%.6f empty=%u used=%s "
        "yaw=%.6f pitch=%.6f",(unsigned long long)r->seq,(unsigned long long)r->tick,r->slot,(unsigned long long)r->npc,r->at[0],r->at[1],r->at[2],
        r->x4[0],r->x4[1],r->x4[2],r->x4[3],r->x4[4],r->x4[5],r->empty,r->used?"on":"x4",r->yaw,r->pitch);
    *next=seq+1;
    return n>0 && (size_t)n<capacity?n:0;
}
