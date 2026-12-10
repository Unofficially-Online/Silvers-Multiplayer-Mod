/* A walking player's controller is not seated by this client's own camera (native_gate_fpc_seat, a session default;
 * 'observe' lets X4's answer through and counts it).
 *
 * Seen 9 and 10 Dec (the owner's two hand tests of pre6, two players on foot; split at 8362 and at
 * 8779, digest part rid: one person reached a door a step apart). Player 1 talked to a woman in a station room while its
 * own stand-in figure (lockstep_foot_figure.h, MD cue AvatarStep) walked after it on both PCs. The cue's FOOT_AVATAR_AT rows of
 * slot 1 (a journal replay of the first game, both PCs): equal up to the talk; then, with player 1 standing still, its yaw
 * was 0.6426 throughout on PC 2 and wobbled 0.643..0.653 with the woman's talk loop (89 steps) on PC 1, its own PC; after the
 * talk PC 1's yaw stayed 0.00052 rad off and player 1 WALKED apart (-2.408347 against -2.407967 m, growing). The figure, an
 * NPC that walks after that pose, took its turns a step apart; the woman's crowd agent avoided it a step apart; the split.
 *
 * What X4 does [F, X4 9.00, pinned]: every tick the per-object driver (0x748120) runs a FirstPersonController's vfunc 33
 * (0xd81340), which asks 0xd7d2e0 (call 0xd813af) whether the player is 'seated': its control position is one (not
 * 0x6d113d0's none), OR (0x70eaa0) the universe camera (+0x3d0) is anchored at that player (+0x770) and has an
 * AnimationCameraController (class 6) on its chain: X4's camera of a conversation, of a get-up, of a cutscene. While it
 * answers 1 vfunc 33 copies the universe camera into the controller's base (0xd83220, +0x2a0) every tick, and at each change
 * of the answer it moves the walk's pose (+0x20..+0x5f) into or out of that base's frame and keeps the answer in +0x2e0;
 * the walking update (0xd7f8d0) then takes no mouse look (0xd7f0c0) and no walk on the floor (0xd7e230). The controller's
 * first update (0xd7cdb0) asks the same at 0xd7ceb4. The universe camera is each client's own: only the talking player's own
 * client sees its conversation camera on that player. So on that client alone the player's pose followed the camera (its
 * look at the speaker's moving head) for the length of the talk, the replayed mouse was not applied, and the walk carried
 * the camera's last pose on: the simulation of that player apart on one PC.
 *
 * Here: the two calls go through fpcs_answer. X4's 0xd7d2e0 runs; an answer of 1 that its control position does not give
 * (the camera alone) is answered 0, on every client the same as on the clients whose camera is elsewhere. The
 * conversation, its camera and the view are untouched (the camera's own GetOffset 0x97a468 asks X4's function directly);
 * the player's controller keeps walking and turning by the replayed inputs, as every other client has it. 'observe': X4's
 * answer, counted. Not here: the call in the save's reader (0xd7c890: a game saved with the camera on its player).
 * Fail closed: the function, the two sites and their uses are pinned at the arm; both sites or neither are patched; a
 * site that no longer calls us stops the session (stop reason 264).
 * Status FPC_SEAT installed= on= mode= calls= seated= camera=<answers of 1 by the camera alone> held=<of those, answered 0>
 * first= last=<gate ticks of the first and the last> update=<camera answers at the update> start=<at the first update> why= */
#define FPCS_FN 0xd7d2e0u                /* 'seated': a control position, or the universe camera's animation on the player */
#define FPCS_FN_SIZE 0x84u
#define FPCS_FN_SHA "bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"
#define FPCS_SITE_UPDATE 0xd813afu       /* FirstPersonController vfunc 33: base copy, +0x2e0 change */
#define FPCS_SITE_START 0xd7ceb4u        /* its first update 0xd7cdb0: +0x2e0 */
#define FPCS_UNIVERSE_PLAYER 0x230u
#define FPCS_POSITION 0x6ab8u            /* Player: control position */
#define FPCS_STUB 0x00u                  /* on this module's own near page */
#define FPCS_STOP_REASON 264u            /* a site no longer calls us */
enum {FPCS_OFF=0,FPCS_ON=1,FPCS_OBSERVE=2};
typedef unsigned char (*fpcs_fn)(void);
static const struct {unsigned site,pin,size;const char *sha;} fpcs_sites[2]={
    {FPCS_SITE_UPDATE,0xd813a0u,0x42u,"4746d0f431fb443a26ca001fb6e5a4e581460bd7ead4a88132ca602c06a812b8"},   /* call; movzx ebx,al; .. mov [rsi+0x2e0],bl */
    {FPCS_SITE_START,0xd7cea1u,0x28u,"4218ba019ddb027a1dc36aff49c443c494e2b8d4c4ce0981bb22bd134ee74fa1"}};   /* call; mov rcx,rbx; mov [rbx+0x2e0],al */
static unsigned char fpcs_patched[2][5];
static unsigned char *fpcs_page;
static int fpcs_installed,fpcs_mode;static const char *fpcs_why="-";
static fpcs_fn fpcs_x4;                                  /* X4's 0xd7d2e0 (the arm), or a test's */
static unsigned char *const volatile *fpcs_universe;    /* X4's universe pointer */
static const int *fpcs_none;                            /* the control position of a player that stands */
static uintptr_t fpcs_back_update;                       /* where the update's call comes back to */
static volatile LONG64 fpcs_calls,fpcs_seated,fpcs_camera,fpcs_held,fpcs_first,fpcs_last,fpcs_at_update,fpcs_at_start;
/* X4's answer, less the camera's part when on. `back`: the caller's return address (which of the two sites). */
static __attribute__((noinline)) unsigned char fpcs_answer_from(uintptr_t back) {
    const unsigned char x4=fpcs_x4();
    unsigned char *universe=NULL,*player=NULL;int position=0;
    InterlockedIncrement64(&fpcs_calls);
    if(!x4 || !fpcs_universe || !fpcs_none) return x4;
    universe=*fpcs_universe;
    if(!universe || !read_local(universe+FPCS_UNIVERSE_PLAYER,&player,8) || !player || !read_local(player+FPCS_POSITION,&position,4)) return x4;
    if(position!=*fpcs_none) {InterlockedIncrement64(&fpcs_seated);return x4;}
    /* the camera alone: this client's own */
    const LONG64 tick=(LONG64)stats.issued;
    if(InterlockedIncrement64(&fpcs_camera)==1) InterlockedExchange64(&fpcs_first,tick);
    InterlockedExchange64(&fpcs_last,tick);
    InterlockedIncrement64(back==fpcs_back_update?&fpcs_at_update:&fpcs_at_start);
    if(fpcs_mode!=FPCS_ON) return x4;
    InterlockedIncrement64(&fpcs_held);
    return 0;
}
static unsigned char fpcs_answer(void) {return fpcs_answer_from((uintptr_t)__builtin_return_address(0));}
/* The site still calls X4's function (rel32 of the running build), and its pin holds. */
static int fpcs_site_ok(unsigned char *base,unsigned i) {
    int32_t rel=0;
    if(X4B(base,fpcs_sites[i].site)[0]!=0xe8) return 0;
    memcpy(&rel,X4B(base,fpcs_sites[i].site)+1,4);
    return X4REL(fpcs_sites[i].site+5u,rel)==FPCS_FN && hash_ok(X4B(base,fpcs_sites[i].pin),fpcs_sites[i].size,fpcs_sites[i].sha);
}
static int fpcs_pins(unsigned char *base) {
    return hash_ok(X4B(base,FPCS_FN),FPCS_FN_SIZE,FPCS_FN_SHA) && fpcs_site_ok(base,0) && fpcs_site_ok(base,1);
}
/* One site's call to `target` (1) or back to X4's function (0). The patch is the call's rel32 alone (the 4 bytes at site+1;
 * the opcode stays): vfunc 33's call starts on the last byte of a 16-byte block, so its 5 bytes cross a block line, and
 * pview_cas writes inside one aligned block: it refuses them. Each rel32 lies in one block (the image test checks it). */
static int fpcs_site_set(unsigned i,const unsigned char *target,int to_target) {
    const unsigned char *const next=X4B(pnat_base,fpcs_sites[i].site)+5;
    const int32_t x4=(int32_t)((intptr_t)(X4B(pnat_base,FPCS_FN))-(intptr_t)next),ours=(int32_t)((intptr_t)target-(intptr_t)next);
    return pview_cas(fpcs_sites[i].site+1u,(const unsigned char*)(to_target?&x4:&ours),(const unsigned char*)(to_target?&ours:&x4),4);
}
static void fpcs_unpatch(void) {
    for(unsigned i=0;i<2;i++) if(fpcs_patched[i][0] && fpcs_site_set(i,fpcs_page+FPCS_STUB,0)) memset(fpcs_patched[i],0,5);
}
/* gate.fpc_seat(1) on, (2) observe: before the first tick, on the frame thread. */
static int fpcs_arm(int mode) {
    DWORD old,ignored;
    if(fpcs_installed) {if(mode==FPCS_ON || mode==FPCS_OBSERVE) fpcs_mode=mode;return fpcs_mode==mode;}
    if(mode!=FPCS_ON && mode!=FPCS_OBSERVE) {fpcs_why="mode";return 0;}
    if(stats.issued || !pnat_base) {fpcs_why=stats.issued?"late":"no_image";return 0;}
    if(!fpcs_pins(pnat_base)) {fpcs_why="pins";return 0;}
    if(!fpcs_page && !(fpcs_page=pslot_alloc_page())) {fpcs_why="page";return 0;}
    if(!VirtualProtect(fpcs_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {fpcs_why="protect";return 0;}
    pview_abs_jump(fpcs_page+FPCS_STUB,(void*)fpcs_answer);
    if(!VirtualProtect(fpcs_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {fpcs_why="protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),fpcs_page,PVIEW_PAGE);
    fpcs_x4=(fpcs_fn)(void*)(X4B(pnat_base,FPCS_FN));
    fpcs_universe=(unsigned char *const volatile*)(void*)(X4B(pnat_base,VPL_UNIVERSE));
    fpcs_none=(const int*)(void*)(X4B(pnat_base,PEYE_POSITION_NONE));
    fpcs_back_update=(uintptr_t)(X4B(pnat_base,FPCS_SITE_UPDATE))+5u;
    fpcs_mode=mode;
    for(unsigned i=0;i<2;i++) {
        const int32_t rel=(int32_t)((intptr_t)(fpcs_page+FPCS_STUB)-(intptr_t)(X4B(pnat_base,fpcs_sites[i].site)+5));
        if(!fpcs_site_set(i,fpcs_page+FPCS_STUB,1)) {fpcs_unpatch();fpcs_mode=FPCS_OFF;fpcs_why="site";return 0;}
        fpcs_patched[i][0]=0xe8;memcpy(fpcs_patched[i]+1,&rel,4);
    }
    fpcs_installed=1;fpcs_why="-";return 1;
}
/* Both sites still call us. */
static int fpcs_intact(void) {
    return !fpcs_installed || (!memcmp(X4B(pnat_base,FPCS_SITE_UPDATE),fpcs_patched[0],5) && !memcmp(X4B(pnat_base,FPCS_SITE_START),fpcs_patched[1],5));
}
static void fpcs_restore(void) {
    if(fpcs_installed) {fpcs_unpatch();if(!fpcs_patched[0][0] && !fpcs_patched[1][0]) fpcs_installed=0;}
    fpcs_mode=FPCS_OFF;
}
static int fpcs_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d on=%d mode=%s calls=%lld seated=%lld camera=%lld held=%lld first=%lld last=%lld "
        "update=%lld start=%lld intact=%d why=%s",fpcs_installed,fpcs_mode!=FPCS_OFF,fpcs_mode==FPCS_ON?"on":fpcs_mode==FPCS_OBSERVE?"observe":"off",
        (long long)fpcs_calls,(long long)fpcs_seated,(long long)fpcs_camera,(long long)fpcs_held,(long long)fpcs_first,(long long)fpcs_last,
        (long long)fpcs_at_update,(long long)fpcs_at_start,fpcs_intact(),fpcs_why);
    return n>0 && (size_t)n<capacity?n:0;
}
