/* The camera's cockpit head is this client's own player's (native_gate_head_own, a session default; 'observe' counts
 * only; stop reason 263 when a hook is lost).
 *
 * Seen 7 Dec (0.26.3-pre1, the user as host, player 2 over the internet; first 3 Dec on 0.25.1): with player 1 parked and
 * its map open, the map moved and scaled while player 2 flew (sharp turns, boost, travel), and X4's game option "Head
 * Movement Intensity" decided how much (config.xml cockpitcamerascale, 0..1, X4's default 0.5; the global 0x2f4b9c8).
 *
 * What X4 does [F, X4 9.00 pinned]. A seated player's head sways with a U::CockpitHeadCameraMovementController (class 7,
 * vtable 0x2bae898) on the chain of the player camera (Universe+0x3d0, +0x20; lockstep_pilot_walk_camera.h). Its pose
 * (slot 49, 0x988af0) comes from the PlayerController it was made for (+0x90): that controller's pathing state (slot 68:
 * the bank at g_PathingStateBufferIndex, +0x60 and +0x70) and the travel and boost shakes it owns (Shaking links made with
 * it by 0x987b20, weighted by the controller's slots 0x60 and 0x1c8), all scaled by the option. 0xd895a0(controller), from a
 * ship's take of control (0x4500a0 -> 0xd83550 / 0xd83ae0) and from the player's seat and camera changes (0x71a560,
 * 0x71abd0, Player slot 217, the load), makes one when the camera holds none and X4's player sits in the ship it controls
 * (Player slot 906 with 0), and puts it on this client's camera for that controller. A PlayerController's end (0xd84730)
 * drops the camera's FIRST class 7 link (0xd89840), whoever's it is.
 * In a session X4's player is slot k's P_k inside slot k's scope, and slot k's PlayerController C_k is made and ended
 * there (its take of control at every sit-down, its release at every stand-up, a dock, a death, the session's end), on
 * every client and against that client's camera (lockstep_pilot_slots.h). So on client 1: slot 2's stand-up dropped player
 * 1's own head (C_1's), and slot 2's next seat made one for C_2 there; and with player 1 off its seat (walking, docked)
 * when slot 2 sat, the head made was C_2's at once, and kept when player 1 sat down (a head already there). From then on
 * client 1's camera swayed with player 2's ship: its turns, its boost and its travel drive, as strong as the option says.
 * Client 1 shows a seated head's pose to the UI's camera (U::Camera::UICameraBridge slots 2 and 3, which take every head
 * and shake link off: since native_gate_fpc_base the eye has none, so the UI moved instead; lockstep_fpc_base.h), to the
 * eye of a walking player (Camera::GetOffset 0x97a300 applies the chain off a seat) and to the zoom (0x97c140 reads the
 * first link's pose). Client k (2..N) the same way with every other slot's seats.
 *
 * Here, two hooks and a sweep. 0xd895a0's entry: the head is made for a slot's player: the slot of the scope open on the
 * frame thread, else the slot whose controller it is, else X4's own player's (slot 1: outside every scope X4's player is
 * slot 1's on every client). When that slot is not this client's own (client 1: every slot 2..N; client k: slot 1 and
 * every other slot), X4 makes no head on this client's camera (skipped=); else X4's function (made=). 0xd89840 at a PlayerController's
 * end (the controller from 0xd84730's entry, lockstep_pilot_slots.h pslot_ending): that controller's own head link off, if
 * this camera holds it (dropped=), the others kept (kept=: the camera held a head, not this controller's); called
 * otherwise (a camera's making, 0x71a560): X4's rule, the first class 7 link (plain=). The camera's links are walked and
 * unlinked with X4's own calls (IsOfClass slot 3, the next link slot 20, 0x9828a0), as 0xd89840 does. The sweep, every
 * gate tick outside every scope: a head on this client's camera made for another slot's controller (the load's, before
 * the hooks: on client k X4's own player's, slot 1's) goes off with 0x9828a0 (swept=), so client k's camera gets its own
 * slot's head at that slot's next take of control. A head of no known controller is left as it is.
 * Presentation only: the camera and its chain are this client's; the simulation reads neither (the canonical player's
 * base is its seat, lockstep_fpc_base.h). What it costs: none (a head is X4's own player's, as in single player).
 * 'observe' counts what it would skip or keep and lets X4 do as it does. Pinned at the arm (d895a0's first 0x40 bytes,
 * 0xd89840 and 0x9828a0 whole), the hooks checked every gate tick (lost: stop reason 263), restored at stop. A pin of these
 * functions by another module sees X4's own bytes (hown_pin_view, through fpcb_pin_hash).
 * Status HEAD_OWN installed= on= mode= asked= made= skipped= dropped= kept= plain= swept= head=<the camera's head links' slots,
 * 0 none, ? not a player's> foreign= (rows whose camera held another slot's head) why=.
 *
 * The camera's check in a player's Move is this client's own player's too (the judge; 9 Dec, the owner's Boron prelude scene
 * as player 1, player 2 in another sector: the scene looked broken, and while it ran X4 logged "AddContextRequest already
 * ... CAMERA_COCKPIT" about 40 times a second).
 * What X4 does [F, X4 9.00 pinned]: U::Player's Move (0x7113e0, r15 the player all through) checks this client's camera
 * (Universe+0x3d0) on every frame, 0x71301f..0x713099: when the camera is in a mode other than cockpit, or a cutscene's
 * camera is live (0x10f2110 on the cutscene manager) and is not the player camera, and the camera has an anchor (+0x770),
 * the anchor must pass the view rule 0x9fa960 for X4's player (Universe+0x230): its own object or ship, or something in
 * its sector. Otherwise, with no cinematic cutscene (manager +0x48 zero), it puts the camera back to the cockpit view
 * (0x9f9fe0(?, 1, 1) at 0x71308c: SetMode, and SetAnchor to the player's ship, whose 0x71abd0 asks for the
 * CAMERA_COCKPIT input context again and makes or drops the head). In a game of one only the one player's Move asks that.
 * In a session X4 runs the Move of every slot's player, slot k's in its scope, where Universe+0x230 is P_k. So on client 1,
 * during player 1's full-screen scene, player 2's Move judged client 1's camera (anchored on player 1's ship, in another
 * sector than P_2) by player 2's sector and reset it to P_2's cockpit at every step, and player 1's Move put it back at the
 * next one: two resets a step, each with its input context request, while the scene ran. The same on client k during a
 * scene of player 1 (P_1's Move outside the scopes), and for any external, target or map view of one player while another
 * player is in another sector.
 * Here: the two instructions before that call (mov r8b,1; movzx edx,r8b: seven bytes in one 16-byte block, 0x713085) become
 * a call of a stub on this module's page (and a 2-byte nop), which does them and then, when the Move's player (r15) is not
 * this client's own player, returns past the reset's call to 0x713091, where X4's own "no reset" branches go (the reset is
 * skipped: kept as X4 leaves it otherwise). This client's own player is a cell
 * the frame thread keeps every gate tick outside the scopes (hown_judge_refresh: client 1 X4's own player, client k P_k);
 * while it is empty (no player yet, observe, the module off) every Move judges as before. The stub uses rax and r11 (free
 * there: rax is not read again, r11 is volatile across the call) and the flags (not read before the call). The camera is
 * this client's only; the reset's event and context are this client's presentation (each client's camera differs anyway).
 * Pinned with the whole check (0x71301f, 0x7a bytes). Status judge=<installed>/<skipped>/<kept> (resets skipped: another
 * player's Move; kept: this client's own player's).
 *
 * The speed blur in a player's Move is this client's own player's too (the blur; 11 Dec, the owner's 0.26.5.1 game as
 * player 1, player 2 over the internet: "when player 2 is on a highway it affects player 1's camera with the same
 * effect"; the host's log: slot 2's ship in a highway with its scene from tick ~21645 to ~23410, the report in that time).
 * What X4 does [F, X4 9.00 read in the image]: the screen's speed motion blur is ONE global float, 0x6adfb74, read only by
 * the render (VideoBase::RenderView 0xf874c0 at 0xf87531 and its pass 0xf827a0 at 0xf8299f, a pass left out while it is
 * not above 0). U::Player's Move (0x7113e0, r15 the player) sets it on every frame, 0x71148a..0x71178f: when the player's
 * ancestors hold a highway (class 0x33) with a scene (+0x680), the highway's motion blur (libraries/highwayconfigurations
 * .xml: playerspeedfactor 1, highwayspeedfactor 2) by the player's ship's speed (0x9fc6f0) plus the highway's own
 * (0x5ef060), stored at 0x71177b; else, with this client's camera in its cockpit mode (Universe+0x3d0 +0x868 zero) and
 * X4's player's controller boosting (0x9fc550 on 0x3d196f0, 0xea7600), the boost's blur by its speed (the curves at
 * config +0x608 / +0x638), stored at 0x7115d0; else 0, stored at 0x711785. In a game of one that is the one player.
 * In a session X4 runs the Move of every slot's player (P_k in slot k's scope, where X4's player, its controller and its
 * ship are slot k's) on every client, and the last Move of the frame leaves its value: on client 1 player 2's Move in its
 * highway (or with its boost) blurred player 1's screen, and in the other order one player's Move zeroed the other's own
 * blur (client k the same with slot 1's and every other slot's). Travel has no term here (its camera push is the head's,
 * above). Here: the first five bytes of that block (mov rbx,[r15+0x70] and the first byte of test rbx,rbx; one 16-byte
 * block, 0x71148a) become a call of a stub on this module's page, which does those two instructions and returns past them
 * (to the je at 0x711491) when the Move's player is this client's own (the judge's cell, the same player), and otherwise
 * goes on at 0x71178f, the block's end, where X4's own jump of a paused game (0x711484) goes with the same registers: the
 * global keeps what this client's own player's Move left. The block's calls are lookups (0x9fc550, 0xea7600, 0x14e0180,
 * 0x5f2180, 0x9fc6f0, 0x5ef060, the controller's speed, the scene's player test) and an error line for a bad highway
 * configuration: nothing of the simulation is skipped. Checked at the arm by bytes and targets (the site, the je, the
 * three stores reaching 0x6adfb74, the pause's jump to 0x71178f, the instruction there), no hash: no build table row.
 * Status blur=<installed>/<skipped>/<kept> blur_why= blur_now=<the global as the render reads it now, - unarmed>. */
#define HOWN_STOP_REASON 263u
#define HOWN_MAKE 0xd895a0u             /* (controller): a cockpit head on the camera for it, when the camera has none */
#define HOWN_MAKE_PIN 0x40u             /* its first bytes (0x40 of 0x29a; a pinned allocation site lies further in) */
#define HOWN_MAKE_SHA "0b59be90a0c73c5ec6bcd16ab2a59764159136aebb00c2b8b4f9bb8eca581509"
#define HOWN_DROP 0xd89840u             /* (): the camera's first class 7 link off (a PlayerController's end, 0xd849e3) */
#define HOWN_DROP_SIZE 0x7fu
#define HOWN_DROP_SHA "468d2289030d02b2d7eab8859fc95d1da1540840de540623458f6eee266d4f07"
#define HOWN_UNLINK 0x9828a0u           /* (camera, link): a link off the chain and freed (0x675f50) */
#define HOWN_UNLINK_SIZE 0x70u
#define HOWN_UNLINK_SHA "651d156fc90ec1c2f7ca9880b980ef0f3406571dc7f4de6a023d20c9d0632272"
#define HOWN_CAMERA 0x3d0u              /* Universe: this client's player camera */
#define HOWN_CHAIN 0x20u                /* Camera: the chain's first link */
#define HOWN_OWNER 0x90u                /* a CockpitHead link: the PlayerController it sways with */
#define HOWN_ISA_SLOT 3u                /* vtable +0x18: IsOfClass(link, class) */
#define HOWN_NEXT_SLOT 20u              /* vtable +0xa0: the next link (0xd89840's walk) */
#define HOWN_HEAD_CLASS 7
#define HOWN_LINKS 64u                  /* the walks' bound: a loop guard */
#define HOWN_SHIP_CONTROLLER 0x200u     /* Component: its movement controller (a seated player's ship: its PlayerController) */
#define HOWN_MAKE_STUB 0x00u            /* on this module's own near page */
#define HOWN_MAKE_TRAMPOLINE 0x20u      /* d895a0's first instruction, then on at +5 */
#define HOWN_DROP_STUB 0x40u
#define HOWN_JUDGE 0x71301fu            /* Player::Move: the camera's check, up to the call after the reset */
#define HOWN_JUDGE_SIZE 0x7au
#define HOWN_JUDGE_SHA "2262656a95ac6e03d4e0d13f481e7e451ffa0fc1b2a58526a03fc2474a25379a"
#define HOWN_JUDGE_SITE 0x713085u       /* mov r8b,1; movzx edx,r8b; then call 0x9f9fe0 at 0x71308c */
#define HOWN_JUDGE_SITE_SIZE 7u
#define HOWN_JUDGE_CALL 0x71308cu
#define HOWN_JUDGE_RESET 0x9f9fe0u      /* the cockpit view's setter */
#define HOWN_JUDGE_AFTER 0x713091u      /* mov rcx,r15: past the reset's call, X4's own no-reset target (jne at 0x713075, 0x713083) */
/* The skip's return: from the site's call (its return address SITE+5, the site's 2-byte nop) to X4's no-reset target. */
#define HOWN_JUDGE_RESUME_SKIP (HOWN_JUDGE_AFTER-(HOWN_JUDGE_SITE+5u))
#define HOWN_JUDGE_STUB 0x60u
#define HOWN_JUDGE_STUB_SIZE 47u
#define HOWN_BLUR_SITE 0x71148au        /* Player::Move: mov rbx,[r15+0x70]; test rbx,rbx; je 0x7114b5 (the blur's block) */
#define HOWN_BLUR_SITE_SIZE 5u          /* the call written: the mov and the test's first byte */
#define HOWN_BLUR_RESUME_SKIP 2u        /* the stub's return goes past the test's last two bytes, to the je */
#define HOWN_BLUR_PAST 0x71178fu        /* the block's end: movaps xmm6,xmm9 (the pause's jump target, 0x711484) */
#define HOWN_BLUR_GLOBAL 0x6adfb74u     /* float: the render's speed motion blur */
#define HOWN_BLUR_STUB 0xa0u
#define HOWN_BLUR_STUB_SIZE 64u
enum {HOWN_OFF=0,HOWN_ON=1,HOWN_OBSERVE=2};
static const unsigned char hown_judge_head[HOWN_JUDGE_SITE_SIZE]={0x41,0xb0,0x01,0x41,0x0f,0xb6,0xd0};
static unsigned char hown_judge_patched[HOWN_JUDGE_SITE_SIZE];
/* The stub's cell: this client's own player (NULL: every Move judges), resets skipped, resets kept. */
static volatile struct {void *own;LONG64 skipped,kept;} __attribute__((aligned(16))) hown_judge;
static int hown_judge_installed;static const char *hown_judge_why="-";
/* The blur's (header, the blur): the same player; blocks skipped (another player's Move), blocks kept. */
static const unsigned char hown_blur_head[9]={0x49,0x8b,0x5f,0x70,0x48,0x85,0xdb,0x74,0x22};   /* site + test's rest + je 0x7114b5 */
static unsigned char hown_blur_patched[HOWN_BLUR_SITE_SIZE];
static volatile struct {void *own;LONG64 skipped,kept;} __attribute__((aligned(16))) hown_blur;
static int hown_blur_installed;static const char *hown_blur_why="-";
static const float *hown_blur_global;   /* the render's blur value, for the row (set at the arm) */
typedef void (*hown_make_fn)(void *controller);
typedef void *(*hown_unlink_fn)(void *camera,void *link);
typedef unsigned char (*hown_isa_fn)(void *link,int cls);
typedef void *(*hown_next_fn)(void *link);
static const unsigned char hown_make_head[5]={0x48,0x89,0x5c,0x24,0x08};   /* mov [rsp+8],rbx */
static const unsigned char hown_drop_head[5]={0x48,0x83,0xec,0x28,0x48};   /* sub rsp,0x28; the first byte of the load */
static unsigned char hown_make_patched[5],hown_drop_patched[5];
static unsigned char *hown_page;
static int hown_installed,hown_mode;static const char *hown_why="-";
static volatile LONG64 hown_asked,hown_made,hown_skipped,hown_dropped,hown_kept,hown_plain,hown_foreign,hown_swept;
static hown_make_fn hown_make_original;          /* the trampoline (tests: theirs) */
static hown_unlink_fn hown_unlink;               /* X4's 0x9828a0 (tests: theirs) */
static unsigned char *const volatile *hown_universe;   /* X4's universe pointer (tests: theirs) */
static uintptr_t hown_head_vtable;               /* the CockpitHead class's vtable (status rows; tests: theirs) */
static unsigned hown_own_test;                   /* tests: this client's own slot */
static unsigned hown_own(void) {return hown_own_test?hown_own_test:pstk_capture_slot?pstk_capture_slot:1u;}
/* The slot whose PlayerController this is: 1 X4's own player's (the controller of slot 1's ship), k a slot's, 0 none. */
static unsigned hown_slot_of(const void *controller) {
    unsigned char *ship=pilot_slot_count>=1?pilot_slots[0].object:NULL,*c1=NULL;
    if(!controller) return 0;
    if(ship && read_local(ship+HOWN_SHIP_CONTROLLER,&c1,8) && c1==controller) return 1;
    return pslot_of(controller);
}
/* Whose head X4 makes now: the frame thread's open slot scope, else the controller's slot, else X4's own player's (1). */
static unsigned hown_maker(const void *controller) {
    const unsigned scope=GetCurrentThreadId()==ui_thread?pstk_scope_slot:0u,of=pslot_of(controller);
    return scope?scope:of?of:1u;
}
/* d895a0's entry. */
static __attribute__((noinline)) void hown_make(void *controller) {
    InterlockedIncrement64(&hown_asked);
    if(hown_mode!=HOWN_OFF && hown_maker(controller)!=hown_own()) {
        InterlockedIncrement64(&hown_skipped);
        if(hown_mode==HOWN_ON) return;
    }
    InterlockedIncrement64(&hown_made);
    hown_make_original(controller);
}
/* The camera's links: the class 7 one made for `controller` (NULL: none), and the first class 7 one, by X4's calls. */
static void hown_heads(unsigned char *camera,const void *controller,unsigned char **mine,unsigned char **first) {
    unsigned char *link=NULL;*mine=*first=NULL;
    if(!read_local(camera+HOWN_CHAIN,&link,8)) return;
    for(unsigned n=0;link && n<HOWN_LINKS;n++) {
        void *const *vt=*(void *const *const*)(void*)link;
        if(((hown_isa_fn)vt[HOWN_ISA_SLOT])(link,HOWN_HEAD_CLASS)) {
            unsigned char *owner=NULL;
            if(!*first) *first=link;
            if(controller && read_local(link+HOWN_OWNER,&owner,8) && owner==controller) {*mine=link;return;}
        }
        link=((hown_next_fn)vt[HOWN_NEXT_SLOT])(link);
    }
}
/* 0xd89840 (no arguments; X4's own walk and unlink with the rule above). */
static __attribute__((noinline)) void hown_drop(void) {
    unsigned char *universe=hown_universe?*hown_universe:NULL,*camera=NULL,*mine=NULL,*first=NULL;
    if(!universe || !read_local(universe+HOWN_CAMERA,&camera,8) || !camera) return;
    void *const ending=pslot_ending_thread==GetCurrentThreadId()?pslot_ending:NULL;
    hown_heads(camera,ending,&mine,&first);
    if(hown_mode==HOWN_ON && ending) {
        if(mine) {hown_unlink(camera,mine);InterlockedIncrement64(&hown_dropped);}
        else if(first) InterlockedIncrement64(&hown_kept);
        return;
    }
    if(ending && first && first!=mine) InterlockedIncrement64(&hown_kept);   /* observe: what it would have kept */
    if(first) hown_unlink(camera,first);
    InterlockedIncrement64(&hown_plain);
}
/* Every gate tick (frame thread, no scope open, no presentation scope: the walk and seat cameras hold X4's chain start
 * there): a head made for another slot's controller off this client's camera. */
static void hown_sweep(void) {
    unsigned char *universe=hown_universe?*hown_universe:NULL,*camera=NULL,*link=NULL;const unsigned own=hown_own();
    if(hown_mode!=HOWN_ON || pstk_scope_slot || GetCurrentThreadId()!=ui_thread || InterlockedCompareExchange(&pres_open,0,0) || pwcam_open ||
       !universe || !hown_head_vtable || !read_local(universe+HOWN_CAMERA,&camera,8) || !camera ||
       !read_local(camera+HOWN_CHAIN,&link,8)) return;
    for(unsigned i=0;link && i<HOWN_LINKS;i++) {
        uintptr_t vt=0;unsigned char *owner=NULL,*next=NULL;
        if(!read_local(link,&vt,8) || !read_local(link+PWCAM_NEXT,&next,8)) return;
        if(vt==hown_head_vtable && read_local(link+HOWN_OWNER,&owner,8)) {
            const unsigned k=hown_slot_of(owner);
            if(k && k!=own) {hown_unlink(camera,link);InterlockedIncrement64(&hown_swept);}
        }
        link=next;
    }
}
/* The judge's site as written (header, the judge): the call of the stub at `rel`, then a 2-byte nop over the rest of the
 * seven bytes; X4's call of the reset follows. */
static void hown_judge_site(unsigned char out[HOWN_JUDGE_SITE_SIZE],int32_t rel) {
    out[0]=0xe8;memcpy(out+1,&rel,4);out[5]=0x66;out[6]=0x90;
}
/* The judge's stub (header, the judge) at p for the cell: X4's two instructions, then, when the cell names a player and the
 * Move's (r15) is another, back at X4's own no-reset target 0x713091 (the return address 0x71308a + HOWN_JUDGE_RESUME_SKIP:
 * over the site's nop and the reset's call). There X4's other ways in (two jne, the reset's return) leave only callee-saved
 * registers and the stack live: mov rcx,r15; call 0x70bc10, which reads no other argument (dl spilled, overwritten unread);
 * the stub changes rax, r11, r8b, edx and the flags only. 11 Dec: a skip of +5 (the return address taken as the reset's
 * own) returned 3 bytes into the call's rel32 and X4 faulted there at the first skip (live-27 L10a, F2 on client 1). */
static unsigned hown_judge_write(unsigned char *p,volatile void *cell) {
    static const unsigned char tail[]={
        0x49,0x8b,0x03,                 /* mov rax,[r11]: this client's own player */
        0x48,0x85,0xc0,                 /* test rax,rax */
        0x74,0x10,                      /* je keep: nobody named, X4's own check */
        0x4c,0x39,0xf8,                 /* cmp rax,r15: the Move's player */
        0x74,0x0b,                      /* je keep */
        0xf0,0x49,0xff,0x43,0x08,       /* lock inc qword [r11+8]: skipped */
        0x48,0x83,0x04,0x24,HOWN_JUDGE_RESUME_SKIP,   /* add qword [rsp],7: X4's no-reset target, after the reset's call */
        0xc3,                           /* ret */
        0xf0,0x49,0xff,0x43,0x10,       /* keep: lock inc qword [r11+16] */
        0xc3};                          /* ret: on to the call */
    const uint64_t at=(uint64_t)(uintptr_t)cell;unsigned n=0;
    memcpy(p+n,hown_judge_head,HOWN_JUDGE_SITE_SIZE);n+=HOWN_JUDGE_SITE_SIZE;
    p[n++]=0x49;p[n++]=0xbb;memcpy(p+n,&at,8);n+=8;   /* mov r11,&cell */
    memcpy(p+n,tail,sizeof(tail));n+=(unsigned)sizeof(tail);
    return n;
}
/* The blur's stub (header, the blur) at p for the cell; `past` the address of the block's end (0x71178f). The site's
 * call returns to the je (+2 past the test's rest) with the test's flags when the Move's player is this client's own or
 * nobody is named; otherwise the call's return address is dropped and the block is left at its end. Uses rax and r11
 * (rax is written again before any read on both ways on, r11 is not read there) and the flags (set again before a read). */
static unsigned hown_blur_write(unsigned char *p,volatile void *cell,const void *past) {
    static const unsigned char tail[]={
        0x49,0x8b,0x03,                 /* mov rax,[r11]: this client's own player */
        0x48,0x85,0xc0,                 /* test rax,rax */
        0x74,0x1c,                      /* je keep: nobody named, X4's block */
        0x4c,0x39,0xf8,                 /* cmp rax,r15: the Move's player */
        0x74,0x17,                      /* je keep */
        0xf0,0x49,0xff,0x43,0x08,       /* lock inc qword [r11+8]: skipped */
        0x48,0x83,0xc4,0x08,            /* add rsp,8: the call's return address off */
        0xff,0x25,0x00,0x00,0x00,0x00}; /* jmp [rip]: the block's end (the address follows) */
    static const unsigned char keep[]={
        0xf0,0x49,0xff,0x43,0x10,       /* keep: lock inc qword [r11+16] */
        0x48,0x83,0x04,0x24,HOWN_BLUR_RESUME_SKIP,   /* add qword [rsp],2: back at the je */
        0x48,0x85,0xdb,                 /* test rbx,rbx: X4's test, its flags for the je */
        0xc3};                          /* ret */
    const uint64_t at=(uint64_t)(uintptr_t)cell,to=(uint64_t)(uintptr_t)past;unsigned n=0;
    memcpy(p+n,hown_blur_head,4);n+=4;                  /* mov rbx,[r15+0x70] */
    p[n++]=0x49;p[n++]=0xbb;memcpy(p+n,&at,8);n+=8;   /* mov r11,&cell */
    memcpy(p+n,tail,sizeof(tail));n+=(unsigned)sizeof(tail);
    memcpy(p+n,&to,8);n+=8;
    memcpy(p+n,keep,sizeof(keep));n+=(unsigned)sizeof(keep);
    return n;
}
/* Every gate tick (frame thread, no scope open): the judge's and the blur's cell is this client's own player, client 1 X4's
 * own (outside the scopes Universe+0x230 is slot 1's), client k its slot's P_k; NULL while there is none or the module
 * observes. */
static void hown_judge_refresh(void) {
    unsigned char *universe=hown_universe?*hown_universe:NULL;void *own=NULL;const unsigned k=hown_own();
    if((!hown_judge_installed && !hown_blur_installed) || pstk_scope_slot || GetCurrentThreadId()!=ui_thread) return;
    if(hown_mode==HOWN_ON) {
        if(k==1) {if(!universe || !read_local(universe+0x230,&own,8)) own=NULL;}
        else if(k<=PILOT_SLOTS) own=pslots[k].player;
    }
    hown_judge.own=hown_judge_installed?own:NULL;
    hown_blur.own=hown_blur_installed?own:NULL;
}
/* The cell's refresh, called from the frame thread's pass (lockstep_pilot_native.h pnat_pass, stock mode, before any scope of
 * the tick opens). The gate tick's own call (lockstep_gate.c gate_tick_body) runs on X4's main thread, which is not the
 * frame thread once a booted session has adopted it (accept_ui), so the cell stayed empty there: live L1d (11 Dec, three
 * clients) counted judge=1/0/N and blur=1/0/<every Move> on every client, and F2 on client 1 and 2 left the camera on slot
 * 3's player (the first Move after the switch whose sector differed reset it to its own cockpit view). */
static void hown_frame(void) {if(hown_installed) hown_judge_refresh();}
/* A pin of d895a0 or 0xd89840 by another module (lockstep_pilot_walk_camera.h pins 0xd89840; armed earlier, asked again at a
 * UI reload) sees X4's own bytes through these hooks. 1: answered into *ok. */
static int hown_pin_view(const unsigned char *base,unsigned rva,unsigned size,const char *sha,int *ok) {
    const unsigned char *head=rva==HOWN_MAKE?hown_make_head:rva==HOWN_DROP?hown_drop_head:NULL;
    if(!head || !hown_installed || base!=pnat_base || size<5 || size>HOWN_DROP_SIZE+0x100u) return 0;
    unsigned char copy[HOWN_DROP_SIZE+0x100u];memcpy(copy,X4B(base,rva),size);memcpy(copy,head,5);
    *ok=hash_ok(copy,size,sha);return 1;
}
static int hown_entry(unsigned rva,unsigned stub,const unsigned char head[5],unsigned char patched[5]) {
    const int32_t rel=(int32_t)((intptr_t)(hown_page+stub)-(intptr_t)(X4B(pnat_base,rva)+5));
    patched[0]=0xe9;memcpy(patched+1,&rel,4);
    return pview_cas(rva,head,patched,5);
}
static int hown_judge_arm(void);
static int hown_blur_arm(void);
/* gate.head_own(1) on, (2) observe: before the first tick, on the frame thread. */
static int hown_arm(int mode) {
    DWORD old,ignored;
    if(hown_installed) {if(mode==HOWN_ON || mode==HOWN_OBSERVE) hown_mode=mode;return hown_mode==mode;}
    if(mode!=HOWN_ON && mode!=HOWN_OBSERVE) {hown_why="mode";return 0;}
    if(stats.issued || !pnat_base) {hown_why=stats.issued?"late":"no_image";return 0;}
    if(!hash_ok(X4B(pnat_base,HOWN_MAKE),HOWN_MAKE_PIN,HOWN_MAKE_SHA) || memcmp(X4B(pnat_base,HOWN_MAKE),hown_make_head,5) ||
       !hash_ok(X4B(pnat_base,HOWN_DROP),HOWN_DROP_SIZE,HOWN_DROP_SHA) || memcmp(X4B(pnat_base,HOWN_DROP),hown_drop_head,5) ||
       !hash_ok(X4B(pnat_base,HOWN_UNLINK),HOWN_UNLINK_SIZE,HOWN_UNLINK_SHA)) {hown_why="pins";return 0;}
    if(!hown_page && !(hown_page=pslot_alloc_page())) {hown_why="page";return 0;}
    if(!VirtualProtect(hown_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {hown_why="protect";return 0;}
    pview_abs_jump(hown_page+HOWN_MAKE_STUB,(void*)hown_make);
    memcpy(hown_page+HOWN_MAKE_TRAMPOLINE,hown_make_head,5);
    pview_abs_jump(hown_page+HOWN_MAKE_TRAMPOLINE+5,X4B(pnat_base,HOWN_MAKE)+5);
    pview_abs_jump(hown_page+HOWN_DROP_STUB,(void*)hown_drop);
    (void)hown_judge_write(hown_page+HOWN_JUDGE_STUB,&hown_judge);
    (void)hown_blur_write(hown_page+HOWN_BLUR_STUB,&hown_blur,X4B(pnat_base,HOWN_BLUR_PAST));
    if(!VirtualProtect(hown_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {hown_why="protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),hown_page,PVIEW_PAGE);
    hown_make_original=(hown_make_fn)(void*)(hown_page+HOWN_MAKE_TRAMPOLINE);
    hown_unlink=(hown_unlink_fn)(void*)(X4B(pnat_base,HOWN_UNLINK));
    hown_universe=(unsigned char *const volatile*)(void*)(X4B(pnat_base,VPL_UNIVERSE));
    hown_head_vtable=(uintptr_t)(X4B(pnat_base,PWCAM_HEAD_VTABLE));
    hown_mode=mode;
    if(!hown_entry(HOWN_MAKE,HOWN_MAKE_STUB,hown_make_head,hown_make_patched)) {hown_mode=HOWN_OFF;hown_why="make_entry";return 0;}
    if(!hown_entry(HOWN_DROP,HOWN_DROP_STUB,hown_drop_head,hown_drop_patched)) {
        pview_cas(HOWN_MAKE,hown_make_patched,hown_make_head,5);hown_mode=HOWN_OFF;hown_why="drop_entry";return 0;
    }
    hown_installed=1;hown_why="-";
    (void)hown_judge_arm();   /* the camera's check (header, the judge): without its pin the heads alone, as before */
    (void)hown_blur_arm();    /* the speed blur (header, the blur): refused, X4's blur as before */
    return 1;
}
/* The blur's checks on an image (header, the blur): 1 when the block is as read. Named in blur_why otherwise. */
static int hown_blur_image_ok(const unsigned char *base) {
    int32_t rel;
    if(memcmp(X4B(base,HOWN_BLUR_SITE),hown_blur_head,sizeof(hown_blur_head)) ||
       ((HOWN_BLUR_SITE+HOWN_BLUR_SITE_SIZE-1u)&~15u)!=(HOWN_BLUR_SITE&~15u)) {hown_blur_why="site";return 0;}
    if(memcmp(X4B(base,0x711442u),"\x4c\x8b\xf9",3)) {hown_blur_why="r15";return 0;}   /* mov r15,rcx: the Move's player */
    /* the pause's jump (jne rel32 at 0x711484) goes to the block's end, which holds movaps xmm6,xmm9 */
    memcpy(&rel,X4B(base,0x711486u),4);
    if(memcmp(X4B(base,0x711482u),"\x84\xc0\x0f\x85",4) || X4REL(0x71148au,rel)!=HOWN_BLUR_PAST ||
       memcmp(X4B(base,HOWN_BLUR_PAST),"\x41\x0f\x28\xf1",4)) {hown_blur_why="past";return 0;}
    /* the three stores: movss [blur],xmm0 at 0x7115d0 and 0x71177b, mov dword [blur],0 at 0x711785 */
    static const struct {unsigned at,disp,end;const char *bytes;unsigned length;} stores[3]={
        {0x7115d0u,4u,0x7115d8u,"\xf3\x0f\x11\x05",4},{0x71177bu,4u,0x711783u,"\xf3\x0f\x11\x05",4},{0x711785u,2u,0x71178fu,"\xc7\x05",2}};
    for(unsigned i=0;i<3;i++) {
        memcpy(&rel,X4B(base,stores[i].at+stores[i].disp),4);
        if(memcmp(X4B(base,stores[i].at),stores[i].bytes,stores[i].length) || X4REL(stores[i].end,rel)!=HOWN_BLUR_GLOBAL) {hown_blur_why="stores";return 0;}
    }
    if(memcmp(X4B(base,0x711785u+6u),"\x00\x00\x00\x00",4)) {hown_blur_why="stores";return 0;}
    return 1;
}
/* The blur's site (header, the blur), after the entries: 1 installed. */
static int hown_blur_arm(void) {
    if(hown_blur_installed) return 1;
    if(!hown_blur_image_ok(pnat_base)) return 0;
    const intptr_t d=(intptr_t)(hown_page+HOWN_BLUR_STUB)-(intptr_t)(X4B(pnat_base,HOWN_BLUR_SITE)+5);
    if(d<=INT32_MIN || d>=INT32_MAX) {hown_blur_why="reach";return 0;}
    const int32_t rel=(int32_t)d;
    hown_blur_patched[0]=0xe8;memcpy(hown_blur_patched+1,&rel,4);
    hown_blur.own=NULL;hown_blur.skipped=hown_blur.kept=0;
    if(!pview_cas(HOWN_BLUR_SITE,hown_blur_head,hown_blur_patched,HOWN_BLUR_SITE_SIZE)) {hown_blur_why="cas";return 0;}
    hown_blur_installed=1;hown_blur_why="-";hown_blur_global=(const float*)(const void*)X4B(pnat_base,HOWN_BLUR_GLOBAL);return 1;
}
/* The judge's site (header, the judge), after the entries: 1 installed. Refused (named in judge_why): another build's bytes,
 * a page out of a call's reach, a site that changed under the swap. */
static int hown_judge_arm(void) {
    if(hown_judge_installed) return 1;
    if(!hash_ok(X4B(pnat_base,HOWN_JUDGE),HOWN_JUDGE_SIZE,HOWN_JUDGE_SHA) ||
       memcmp(X4B(pnat_base,HOWN_JUDGE_SITE),hown_judge_head,HOWN_JUDGE_SITE_SIZE) || X4B(pnat_base,HOWN_JUDGE_CALL)[0]!=0xe8) {hown_judge_why="pins";return 0;}
    {int32_t rel;memcpy(&rel,X4B(pnat_base,HOWN_JUDGE_CALL)+1,4);if(X4REL(HOWN_JUDGE_CALL+5u,rel)!=HOWN_JUDGE_RESET) {hown_judge_why="call";return 0;}}
    const intptr_t d=(intptr_t)(hown_page+HOWN_JUDGE_STUB)-(intptr_t)(X4B(pnat_base,HOWN_JUDGE_SITE)+5);
    if(d<=INT32_MIN || d>=INT32_MAX) {hown_judge_why="reach";return 0;}
    const int32_t rel=(int32_t)d;
    hown_judge_site(hown_judge_patched,rel);   /* call stub; nop */
    hown_judge.own=NULL;hown_judge.skipped=hown_judge.kept=0;
    if(!pview_cas(HOWN_JUDGE_SITE,hown_judge_head,hown_judge_patched,HOWN_JUDGE_SITE_SIZE)) {hown_judge_why="site";return 0;}
    hown_judge_installed=1;hown_judge_why="-";return 1;
}
/* Every gate tick: both entries (and the judge's site) still jump to us (0: lost, stop 263). */
static int hown_intact(void) {
    return !hown_installed || (!memcmp(X4B(pnat_base,HOWN_MAKE),hown_make_patched,5) && !memcmp(X4B(pnat_base,HOWN_DROP),hown_drop_patched,5) &&
                               (!hown_judge_installed || !memcmp(X4B(pnat_base,HOWN_JUDGE_SITE),hown_judge_patched,HOWN_JUDGE_SITE_SIZE)) &&
                               (!hown_blur_installed || !memcmp(X4B(pnat_base,HOWN_BLUR_SITE),hown_blur_patched,HOWN_BLUR_SITE_SIZE)));
}
static void hown_restore(void) {
    hown_judge.own=NULL;hown_blur.own=NULL;
    if(hown_blur_installed && pview_cas(HOWN_BLUR_SITE,hown_blur_patched,hown_blur_head,HOWN_BLUR_SITE_SIZE)) {hown_blur_installed=0;hown_blur_global=NULL;}
    if(hown_judge_installed && pview_cas(HOWN_JUDGE_SITE,hown_judge_patched,hown_judge_head,HOWN_JUDGE_SITE_SIZE)) hown_judge_installed=0;
    if(hown_installed && !hown_judge_installed && !hown_blur_installed && pview_cas(HOWN_DROP,hown_drop_patched,hown_drop_head,5) &&
       pview_cas(HOWN_MAKE,hown_make_patched,hown_make_head,5))
        hown_installed=0;
    hown_mode=HOWN_OFF;
}
/* The camera's head links now (frame thread, read only): their slots into out ("1", "2", "1+2", "0" none, "?" another
 * controller); 1 when one of them is another slot's (not this client's own), counted foreign=. */
static int hown_heads_now(char *out,size_t capacity) {
    unsigned char *universe=hown_universe?*hown_universe:NULL,*camera=NULL,*link=NULL;size_t n=0;int foreign=0;const unsigned own=hown_own();
    if(capacity) out[0]=0;
    if(!universe || !hown_head_vtable || !read_local(universe+HOWN_CAMERA,&camera,8) || !camera || !read_local(camera+HOWN_CHAIN,&link,8)) {
        snprintf(out,capacity,"-");return 0;
    }
    for(unsigned i=0;link && i<HOWN_LINKS;i++) {
        uintptr_t vt=0;unsigned char *owner=NULL;
        if(!read_local(link,&vt,8)) break;
        if(vt==hown_head_vtable) {
            const unsigned k=read_local(link+HOWN_OWNER,&owner,8)?hown_slot_of(owner):0;
            if(k && k!=own) foreign=1;
            if(n+4<capacity) n+=(size_t)snprintf(out+n,capacity-n,"%s%c",n?"+":"",k?(char)('0'+(k%10)):'?');
        }
        if(!read_local(link+PWCAM_NEXT,&link,8)) break;
    }
    if(!n) snprintf(out,capacity,"0");
    return foreign;
}
static int hown_status(char *out,size_t capacity) {
    char heads[40],blur[24];float blur_now=0.0f;
    if(hown_heads_now(heads,sizeof(heads))) InterlockedIncrement64(&hown_foreign);
    if(hown_blur_global && read_local(hown_blur_global,&blur_now,4)) snprintf(blur,sizeof(blur),"%.3f",(double)blur_now);
    else snprintf(blur,sizeof(blur),"-");
    const int n=snprintf(out,capacity,"installed=%d on=%d mode=%s asked=%lld made=%lld skipped=%lld dropped=%lld kept=%lld plain=%lld "
        "swept=%lld head=%s foreign=%lld own=%u why=%s judge=%d/%lld/%lld judge_why=%s blur=%d/%lld/%lld blur_why=%s blur_now=%s",hown_installed,hown_mode!=HOWN_OFF,
        hown_mode==HOWN_ON?"on":hown_mode==HOWN_OBSERVE?"observe":"off",
        (long long)hown_asked,(long long)hown_made,(long long)hown_skipped,(long long)hown_dropped,(long long)hown_kept,(long long)hown_plain,
        (long long)hown_swept,heads,(long long)hown_foreign,hown_own(),hown_why,hown_judge_installed,(long long)hown_judge.skipped,
        (long long)hown_judge.kept,hown_judge_why,hown_blur_installed,(long long)hown_blur.skipped,(long long)hown_blur.kept,hown_blur_why,blur);
    return n>0 && (size_t)n<capacity?n:0;
}
