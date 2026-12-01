/* The camera of a walking or seated slot on its own client (part of lockstep_pilot_present.h, the presentation scope;
 * native_gate_pilot_present_walk_camera and _seat_camera, session defaults; Windows gate; presentation only, this client only).
 *
 * What X4 does for its own player [F, pinned 9.00]. The player camera (Universe+0x3d0) hangs on X4's player
 * (camera +0x770) and keeps a chain of movement controllers at +0x20 (each link's next at +0x80, 9828a0 unlinks one).
 * A seated player's chain holds two of them: the U::UIAnchorCameraMovementController (class 0xc, vtable 0x2b34cb0) the
 * sit-down pushes with the seat's UI anchor (7173f0 / 717a90), and the U::CockpitHeadCameraMovementController (class 7,
 * vtable 0x2bae898) its PlayerController brings (d895a0). X4's stand-up takes both off: 7176f0 / 717c30 unlink the class
 * 0xc controller (9828a0), and the PlayerController's end unlinks the class 7 one (d84730 -> d89840). So a walking player
 * has no camera chain. Camera::GetOffset (97a300) composes the camera from its anchor's pose and then, only when the
 * chain is not empty and d7d2e0 says the player is not seated (a control position, or an AnimationCameraController,
 * class 6, on the chain: 70eaa0), the chain's pose and the camera's own offset (+0x590). Seated: never; walking: no chain.
 * Either way the camera is the player's own pose, and the HUD's anchor scene (UIAnchorController, 574ef0: walking,
 * GetOffset relative to the player) publishes the identity: the HUD sits on the eye.
 *
 * On client k (k = 2..N) X4's player is slot 1's, seated in slot 1's ship, so the camera keeps slot 1's chain while slot
 * k walks. In the presentation scope X4's player has slot k's control position, none (lockstep_pilot_present.h), so
 * d7d2e0 answers 'walking' and GetOffset applies slot 1's chain: slot 1's seat UI anchor and its head on top of slot k's
 * eye (lockstep_pilot_eye.h stage 'walk'). The camera left the eye while the HUD's anchor stayed on it (the eye module
 * publishes the identity there, as X4 does for a walker): every world-space presentation of the walking UI (the crosshair
 * and its interaction text, the target monitor, the dialog menu of a conversation or the transporter) was drawn from a
 * camera in front of it, much too large and cut off at the screen's edges (user report 24 Nov, player 2 standing in the
 * cockpit of a Kukri: 'Take Command of Ship', the target monitor and 'Travel to the cockpit of Kukri' about twice their
 * size; seated and in the suit X4's seated path skips the chain and all was right). FUN_14097c140, the camera's zoom
 * (the FOV the refill 979ce0 writes to +0x878), reads the chain too. The menus and the map on foot are such
 * presentations as well: they hang on the same anchor about 0.4 m in front of the eye.
 * Seen live (one X4, player 2 of a two-player session, slot 1 seated in the start's scout, read with ReadProcessMemory):
 * the camera's chain was the CockpitHead link, then the UIAnchorCamera link with slot 1's seat anchor (0, -0.038, -0.149)
 * (the scout's con_uianchor in its room). Player 2 standing in its Kukri: the walking HUD at about half size, the map on
 * foot 1796 px wide where seated it is 2515 (2560x1440 window). The user's Kukri as slot 1 puts the anchor in front of
 * the eye instead (as the Argon fighter's 0.238 m), and the walking UI came out about twice its size.
 *
 * Here, in the presentation scope while this client's own slot walks (the eye's stage 'walk'): the camera's chain is
 * empty, as X4's stand-up leaves it, when every link is one of those two classes (their vtables); one compare-and-swap
 * of camera+0x20 at the scope's entry and one back at its exit. A link of another class (an AnimationCameraController of
 * a cutscene) leaves the chain as it is (counted, other=). X4's chain is never unlinked or freed, and nothing outside the
 * scope sees the change; the simulation never runs in it. Live with it: the walking HUD at its seated size and the map on
 * foot 2515 px wide, as seated. Status (PILOT_INPUTS present row): walk_cam=on/scopes/other/lost[/other_vtable] (lost:
 * the chain was not ours at the exit; X4's value stays).
 *
 * Seated: the head movement (native_gate_pilot_present_seat_camera, a session default). X4 moves a seated player's head
 * with the chain's class 7 link: the CockpitHead controller pushes it back 2 cm in travel mode, eases it back in about a
 * second when a menu opens or travel ends, and leans it with the ship's moves. d83220 (from the FirstPersonController's
 * update while seated) takes the head's offset from the camera: its +0x590, then the chain's pose (slot 6 of the first
 * link); the player's pose, and so the eye and the camera, carry it, and the HUD's anchor scene answers its inverse
 * (574ef0, seated: the seat's UI anchor relative to the player): the HUD stays at the seat while the eye moves. Read in
 * a test X4 as player 1 (stock path) in travel: the head link (0, 0, -0.02), the FPC's head offset (+0x2a0) the scout's
 * seat (0, -0.038, -0.149) plus that, the scene (0, 0, +0.02); the radar 398 -> 394 px, the map's buttons unchanged
 * (the 'No' of its first-run dialog 394 px wide with and without the push).
 * On client k the eye module presents slot k at its seat without any head movement (lockstep_pilot_eye.h stage 'seat':
 * the FPC and the head controller are slot 1's), and the scene's published pose in the scope is the identity, but the
 * chain on X4's camera kept its head link, and in the scope X4 still put that link's push on the world-space UI, not
 * on the eye: the UI moved toward the eye. Read in a test X4 as player 2 (slot 2 in a fighter, slot 1 in the scout),
 * travel engaged with the map open: the 'No' 418 px (394 at rest), the HUD's mission bar 626 px (590) and shifted
 * toward the screen's corner, and every change of the push showed as the UI gliding: travel on and off (a sector
 * crossed in travel), the map or a mission menu opening (user reports 24 Nov, player 2: the map drawn too large after a
 * sector change, then right again; the UI gliding when M opened the map; the UI zooming at a click on a mission). Holding the
 * head link's translation at 0 from outside put the HUD back (590); the published scene held at the identity from
 * outside did not. With the head link off the chain in the scope: 394 under the same push, and back to 418 with it on
 * again (one run, switched three times).
 * Here, in the presentation scope while this client's own slot sits and the eye presents its seat (stage 'seat'): the
 * camera's chain starts at the head link's next link (camera+0x20 = that link: one compare-and-swap each way, no link
 * written), so the UI stays at the seat where the eye is, as X4's HUD stays at a seat. A head link that is not the
 * first takes the whole chain off (GetOffset skips the chain of a seated player anyway); no head link: nothing to do;
 * another class on the chain (a zoom, a cutscene): left as it is (other=). The eye with X4's head movement (the D pose,
 * peye_own_seat 0) keeps X4's chain. Status: seat_cam=on/scopes/whole/shake (whole: the head link was not the first).
 *
 * An effect's camera shake (#115, 29 Nov). An effect with a shake element (EffectObject's maker, 0xd651b9: 0xb0 bytes,
 * U::ShakingCameraMovementController) puts a shaking link on X4's camera chain, and the effects of slot 1's shots and hits
 * are made near view point 1, slot 1's ship, on every client (lockstep_region_camera.h, the effects' camera). On client k
 * that link made the chain 'other': the scope left it whole, head link and shake, and both landed on the world-space UI
 * while slot 1 fired on its targets. The release check's hud fight (three clients, rk22 and the release line): clients 2
 * and 3, flying in another sector, saw their whole UI turn by about 9 degrees of yaw for as long as slot 1's trigger was
 * held on a target (0.10-0.12 of the window; the cockpit and the world still), walk_cam other= rising exactly then with
 * vtable 0x2bae680; nothing of it with fire=False, with the trigger held at nothing, or with slot 1 only shot at; the
 * render-only frames, the shots' and the own ship's prediction, the gate's aim assist and the zoom pulse all off: still.
 * Now a shaking link is one of the chain's known classes: the walking rule takes the chain off as before, and a seated
 * slot's chain with a shake in it comes off whole in the scope (as with a head link that is not first: GetOffset skips a
 * seated player's chain anyway), so client k's UI stays at its seat while slot 1's shots shake slot 1's camera; X4's own
 * player 1 keeps its shake. Counted shake=. Every effect adds its own link: in a fight the chain held more than the walk's
 * first bound of 8 links (the proof's first run, 30 Nov: other= rising with no class named, the UI still turning), and a
 * big battle stacks more than any bound. So the walk goes up to PWCAM_LINKS (a guard against a loop, X4's own seated chain
 * has two links) and a chain longer than that, every link seen of a known class, comes off whole in the scope as well
 * (walking or seated), counted long=.
 * The shakes' age (30 Nov). X4 ages a shake out of the chain at the camera's render (U::Camera slot 3, 0x983160): it asks
 * every link's slot 54 whether it is over (the shake's 0x977bf0: its curve at the frame's time; the head's and the UI
 * anchor's 0xb38c0: never) and takes a finished one off (0x675f50 with free=1, the link's next into the camera's +0x20 or
 * into the link before it). That render runs in the scope, and with the chain off there client k's shakes never went: in
 * the proof's second run every seated scope from slot 1's first hits to the end saw a shake and then more than 64 links.
 * Keeping the chain on for the render and skipping it only in the UI's camera rotation (U::Camera::UICameraBridge,
 * 0x978750) still let the UI turn (+0.12 of the window: the shakes sit in front of the head link, and the UI's rotation
 * has another reader of the chain). So the scope keeps the chain off, and at its exit, with X4's chain back, does what the
 * render would have done: every shaking link that its own slot 54 calls finished goes, through X4's 0x675f50, the same
 * unlink as the render's, on the scope's thread in the same frame (the head and the anchor answer never, so only shakes are
 * asked). A fault in it ends the ageing (counted). Counted aged=. Not yet (parity): the shake of client k's own shots and
 * hits, which X4 makes for view point 1's camera only. Status seat_cam=on/scopes/whole/shake/long, cam_aged=aged/faults. */
#define PWCAM_CHAIN 0x20u                 /* Camera: its movement controller chain */
#define PWCAM_NEXT 0x80u                  /* a controller: the next link (9828a0) */
#define PWCAM_LINKS 64u                   /* the walk's bound: a loop guard (X4's seated chain: 2 links, plus a shake per effect) */
#define PWCAM_UIANCHOR_VTABLE 0x2b34cb0u  /* U::UIAnchorCameraMovementController (class 0xc) */
#define PWCAM_HEAD_VTABLE 0x2bae898u      /* U::CockpitHeadCameraMovementController (class 7) */
#define PWCAM_SHAKE_VTABLE 0x2bae680u     /* U::ShakingCameraMovementController: an effect's shake (made at 0xd651b9) */
#define PWCAM_SHAKE_ISA 0x977b20u         /* its IsOfClass */
#define PWCAM_ISA_SLOT 3u                 /* vtable +0x18: IsOfClass */
#define PWCAM_POSE_SLOT 6u                /* vtable +0x30: the pose (CameraMovementController 986a10) */
#define PWCAM_POSE_FN 0x986a10u
#define PWCAM_FINISHED_SLOT 54u           /* vtable +0x1b0: over at the frame's time (the render's test, 0x983186) */
#define PWCAM_SHAKE_FINISHED 0x977bf0u    /* the shake's: its curve (+0x98) at TLS+0x300 */
#define PWCAM_NEVER 0xb38c0u              /* the head's and the UI anchor's: xor al,al / ret */
#define PWCAM_DETACH 0x675f50u            /* a link off (its owner told), freed with free=1; returns its next */
#define PWCAM_AGE_LINKS 4096u             /* the ageing walk's bound: a loop guard */
static const struct {unsigned rva,size;const char *sha;} pwcam_pin_table[]={
    {0x97a300u,0x1d0u,"917a4cccca3ee8fb79c3b118ecfa6c2741423b2c097b21402f420f56abe5729e"},   /* Camera::GetOffset: the chain's test */
    {0x97c140u,0x1f4u,"94efbaaf5b7548c876d7e17596cca2682403186e105f242bd7c4e2a7e8974089"},   /* the camera's zoom */
    {0x9828a0u,0x70u,"651d156fc90ec1c2f7ca9880b980ef0f3406571dc7f4de6a023d20c9d0632272"},    /* a link unlinked (+0x20, +0x80) */
    {0xd89840u,0x7fu,"468d2289030d02b2d7eab8859fc95d1da1540840de540623458f6eee266d4f07"},    /* the class 7 link at a PlayerController's end */
    {0x70eaa0u,0x6au,"aa7e69d816c8b34b9f316a55e55d612ff848e6e999ab36bcfd31413e97697d6d"},    /* an AnimationCameraController on the chain */
    {0xd7d2e0u,0x84u,"bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"},    /* seated: a control position or class 6 */
    {0x6f7d90u,0x1bu,"74b3c12ed261ee88a9028dd909f60194012cea9f2291e921e726f2e1758d662a"},    /* class 0xc's IsOfClass */
    {0x9778e0u,0x1bu,"df61489cf196cab0497d8707664da8785fd601151084783f7fdd187f75b444c1"},    /* class 7's IsOfClass */
    {0xd83220u,0xfdu,"53a8b16b72bb867d2eb6a54d59ea18a15bd1c623533de2237c6418a550c10582"},    /* a seated head: +0x590, then the chain */
    {0x574ef0u,0x374u,"53298edf586526542c5be1645cf4d32b60fa9f25a6c08adc5f8726180f4612f2"},   /* the HUD scene: the seat's anchor */
    {PWCAM_SHAKE_ISA,0x1bu,"6aac676a9db96e40818779b388e21a2e868c7af92042ac5431ec42acdb0106a1"},   /* the shake's IsOfClass */
    {0x983160u,0x90u,"836356ec10902976037a4402f802f874550010331b092157fc964c0b7223c9db"},        /* the render: finished links off */
    {PWCAM_SHAKE_FINISHED,0x31u,"18eb296b3f5dd510b23acaea0d13fc7802954915caa388dd8cbd16b89a3bd950"},  /* the shake: over? */
    {PWCAM_DETACH,0x40u,"2b59b63ab1e14d481156a4b77b64e4dfc3a5168e2a1fa91e553393fa31f2e39a"}};   /* a link off and freed */
#define PWCAM_PIN_COUNT (sizeof(pwcam_pin_table)/sizeof(*pwcam_pin_table))
static int pwcam_on,pwcam_asked;          /* armed on a client of slot 2..N; asked (gate.pilot_present_walk_camera) */
static int pwcam_seat_on,pwcam_seat_asked;   /* the same for a seated slot (gate.pilot_present_seat_camera) */
static const void *pwcam_vtables[3];      /* the image's vtables (UI anchor, head, shake), a test's */
static unsigned char *pwcam_camera,*pwcam_saved,*pwcam_put;   /* the camera, X4's chain, what the scope put there */
static int pwcam_open;
static unsigned pwcam_other_vtable;
static volatile LONG64 pwcam_scopes,pwcam_other,pwcam_lost,pwcam_seat_scopes,pwcam_seat_whole,pwcam_seat_shake,pwcam_long;
typedef void *(*pwcam_detach_fn)(void *link,unsigned char free);
typedef unsigned char (*pwcam_finished_fn)(void *link);
static pwcam_detach_fn pwcam_detach;      /* X4's 0x675f50 (a test's); NULL: no ageing */
static int pwcam_age_stopped;             /* after a fault in it */
static volatile LONG64 pwcam_aged,pwcam_age_faults;
/* The pins and the two vtables' slots as X4 has them; 1 = usable. */
static int fpcb_pin_hash(const unsigned char *base,unsigned rva,unsigned size,const char *sha);   /* lockstep_fpc_base.h: 0xd83220 seen as X4 has it */
static int pwcam_pins(void) {
    for(unsigned i=0;i<PWCAM_PIN_COUNT;i++) if(!fpcb_pin_hash(image,pwcam_pin_table[i].rva,pwcam_pin_table[i].size,pwcam_pin_table[i].sha)) {pin_failed_rva=pwcam_pin_table[i].rva;return 0;}
    void *const *a=(void *const*)(image+PWCAM_UIANCHOR_VTABLE),*const *h=(void *const*)(image+PWCAM_HEAD_VTABLE),
         *const *k=(void *const*)(image+PWCAM_SHAKE_VTABLE);
    if(a[PWCAM_ISA_SLOT]!=(void*)(image+0x6f7d90u) || h[PWCAM_ISA_SLOT]!=(void*)(image+0x9778e0u) || k[PWCAM_ISA_SLOT]!=(void*)(image+PWCAM_SHAKE_ISA) ||
       a[PWCAM_POSE_SLOT]!=(void*)(image+PWCAM_POSE_FN) || h[PWCAM_POSE_SLOT]!=(void*)(image+PWCAM_POSE_FN) ||
       k[PWCAM_POSE_SLOT]!=(void*)(image+PWCAM_POSE_FN)) {pin_failed_rva=PWCAM_UIANCHOR_VTABLE;return 0;}
    static const unsigned char never[]={0x32,0xc0,0xc3};
    if(a[PWCAM_FINISHED_SLOT]!=(void*)(image+PWCAM_NEVER) || h[PWCAM_FINISHED_SLOT]!=(void*)(image+PWCAM_NEVER) ||
       k[PWCAM_FINISHED_SLOT]!=(void*)(image+PWCAM_SHAKE_FINISHED) || memcmp(image+PWCAM_NEVER,never,sizeof(never))) {pin_failed_rva=PWCAM_SHAKE_VTABLE;return 0;}
    pwcam_detach=(pwcam_detach_fn)(void*)(image+PWCAM_DETACH);
    pwcam_vtables[0]=image+PWCAM_UIANCHOR_VTABLE;pwcam_vtables[1]=image+PWCAM_HEAD_VTABLE;pwcam_vtables[2]=image+PWCAM_SHAKE_VTABLE;
    return 1;
}
/* The chain holds only what X4's stand-up takes off and effects' shakes; 0 with the first other vtable. *shake: a shaking
 * link is on it; *longer: more than PWCAM_LINKS links (or a loop), every one seen of those classes. */
static int pwcam_seated_chain(unsigned char *head,const void **other,int *shake,int *longer) {
    unsigned char *link=head;
    *shake=0;*longer=0;
    for(unsigned n=0;link && n<PWCAM_LINKS;n++) {
        void *vt=NULL;
        if(!read_local(link,&vt,8) || (vt!=pwcam_vtables[0] && vt!=pwcam_vtables[1] && (!pwcam_vtables[2] || vt!=pwcam_vtables[2]))) {*other=vt;return 0;}
        if(pwcam_vtables[2] && vt==pwcam_vtables[2]) *shake=1;
        if(!read_local(link+PWCAM_NEXT,&link,8)) {*other=NULL;return 0;}
    }
    if(link) *longer=1;   /* on client k a long chain comes off whole: its shakes would land on the UI */
    return 1;
}
/* The head link's place on a chain of the two classes: 0 the first, 1.. later, -1 none. */
static int pwcam_head_at(unsigned char *head) {
    unsigned char *link=head,*next=NULL;
    for(int n=0;link && n<(int)PWCAM_LINKS;n++) {
        void *vt=NULL;
        if(!read_local(link,&vt,8) || !read_local(link+PWCAM_NEXT,&next,8)) return -1;
        if(vt==pwcam_vtables[1]) return n;
        link=next;
    }
    return -1;
}
/* In pres_enter, with the eye's pose in place: a walking slot's camera without slot 1's seated chain, a seated slot's
 * without the head link. */
static void pwcam_enter(unsigned char *camera,const pslot_slot *s) {
    pwcam_open=0;
    const int walk=pwcam_on && s->walking && peye_walk_fpc,seat=!walk && pwcam_seat_on && peye_seat_mode;
    if(!camera || !peye_published || !(walk || seat)) return;
    unsigned char *head=*(unsigned char *volatile*)(camera+PWCAM_CHAIN),*put=NULL;const void *other=NULL;int shake=0,longer=0;
    if(!head) return;   /* nothing to take off */
    if(!pwcam_seated_chain(head,&other,&shake,&longer)) {
        InterlockedIncrement64(&pwcam_other);
        pwcam_other_vtable=other && image && (const unsigned char*)other>=image?(unsigned)((const unsigned char*)other-image):0;
        return;
    }
    const int whole=shake || longer;   /* a shake or a long chain on a seated chain: the whole chain off */
    const int at=seat && !whole?pwcam_head_at(head):0;
    if(at<0) return;   /* seated without a head link or a shake: no head movement to keep off the UI */
    if(seat && !whole && !at && !read_local(head+PWCAM_NEXT,&put,8)) return;   /* the head first: the chain from its next link */
    if(InterlockedCompareExchangePointer((void *volatile*)(camera+PWCAM_CHAIN),put,head)!=head) return;
    pwcam_camera=camera;pwcam_saved=head;pwcam_put=put;pwcam_open=1;
    InterlockedIncrement64(longer?&pwcam_long:!seat?&pwcam_scopes:shake?&pwcam_seat_shake:at?&pwcam_seat_whole:&pwcam_seat_scopes);
}
/* In pres_leave: slot 1's chain back where X4 keeps it (a value X4 wrote in the scope stays X4's, counted lost). */
/* With X4's chain back: what the camera's render does first (0x983160), for the shaking links: a finished one off. */
static void pwcam_age(unsigned char *camera) {
    if(!pwcam_detach || pwcam_age_stopped || !pwcam_vtables[2]) return;
    __try {
        unsigned char *link=*(unsigned char *volatile*)(camera+PWCAM_CHAIN);
        for(unsigned n=0;link && n<PWCAM_AGE_LINKS;n++) {
            void *const *vt=NULL;unsigned char *next=NULL;
            if(!read_local(link,&vt,8) || !read_local(link+PWCAM_NEXT,&next,8)) return;
            if((const void*)vt==pwcam_vtables[2] && ((pwcam_finished_fn)vt[PWCAM_FINISHED_SLOT])(link)) {
                unsigned char *volatile *at=(unsigned char *volatile*)(camera+PWCAM_CHAIN);
                for(unsigned m=0;*at && *at!=link && m<PWCAM_AGE_LINKS;m++) at=(unsigned char *volatile*)(*at+PWCAM_NEXT);
                if(*at!=link) return;   /* not on the chain any more */
                *at=(unsigned char*)pwcam_detach(link,1);   /* as the render: the next link where this one was */
                InterlockedIncrement64(&pwcam_aged);
                link=*at;continue;
            }
            link=next;
        }
    }
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {
        pwcam_age_stopped=1;InterlockedIncrement64(&pwcam_age_faults);
    }
}
static void pwcam_leave(void) {
    if(!pwcam_open) return;
    pwcam_open=0;
    if(InterlockedCompareExchangePointer((void *volatile*)(pwcam_camera+PWCAM_CHAIN),pwcam_saved,pwcam_put)!=pwcam_put) {InterlockedIncrement64(&pwcam_lost);return;}
    pwcam_age(pwcam_camera);   /* the render ran without the chain: its shakes' age now */
}
static void pwcam_reset(void) {pwcam_open=0;pwcam_camera=pwcam_saved=pwcam_put=NULL;pwcam_scopes=pwcam_other=pwcam_lost=pwcam_seat_scopes=pwcam_seat_whole=pwcam_seat_shake=pwcam_long=0;pwcam_other_vtable=0;
    pwcam_aged=pwcam_age_faults=0;pwcam_age_stopped=0;}
static int pwcam_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity," walk_cam=%d/%lld/%lld/%lld",pwcam_on,(long long)pwcam_scopes,(long long)pwcam_other,(long long)pwcam_lost);
    if(n>0 && (size_t)n<capacity && pwcam_other_vtable) n+=snprintf(out+n,capacity-(size_t)n,"/%x",pwcam_other_vtable);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," seat_cam=%d/%lld/%lld/%lld/%lld",pwcam_seat_on,(long long)pwcam_seat_scopes,(long long)pwcam_seat_whole,
                                              (long long)pwcam_seat_shake,(long long)pwcam_long);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," cam_aged=%lld/%lld",(long long)pwcam_aged,(long long)pwcam_age_faults);
    return n>0 && (size_t)n<capacity?n:0;
}
