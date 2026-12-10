/* Objects a client builds alone in its own UI do not move X4's object-code counter (native_gate_ui_codes, a session default;
 * Windows gate; no patch, no stop reason; needs the UI replay's UI-move wrapper and the probe's frame mark).
 *
 * Seen 9 Dec 2026 (second test PC, two clients, client 2's Encyclopedia with a ship entry and a ware entry, then its map):
 * the runtime-ID part parted at 1634/1635 with the worlds equal. The caller tables of 1550..1850 differ in exactly one more
 * U::Ship on client 2, made by U::JobEngine (its pass 0xf0b870 -> 0xf0bff0 -> 0xf05de0 -> InitializeShip), with its pilot
 * (Controllable::AddEntityForPost), the pilot's ai.orders.base and the pilot's md NPC_State_Machines cue tree: a job ship the
 * job engine asked for on client 2 alone. The owner's games that day parted the same way after a player's encyclopedia,
 * and after station planning with its ship and module previews.
 * Mechanism [X4 9.00, static]: every U::Object's constructor (0x6ca860 -> 0x6ca950) gives the object its code ("ABC-123",
 * ship +0x328, NPC +0x2a0) from 0x6ea780, which advances a global counter (0x38f0ae8, a u32 that runs 1..2^24 and wraps),
 * mixed with the game's code seed. A ship's code also seeds the job quota draw 0xefda70 (lockstep_join_world.h CODE: the
 * hot join found the same, w1z168: a joiner whose counter was behind built four job ships more). A menu's preview object
 * (Lua CreateObjectInPresentationCluster: the encyclopedia, the player information; the configuration maps' previews) is
 * such an object: built on one client, it moves that client's counter for good, every ship built after it carries another
 * code there, and at the next quota draw that client's job engine asks for another number of ships.
 * The objects themselves are already this client's own (their runtime IDs come from the UI list, lockstep_runtime_ids.h:
 * slot 6 is a UI site). Their codes are not: here the counter is put back after this client's UI move, as the station
 * editor's construction-ID counter is (lockstep_ui_construct.h uicons_cid_ui):
 *   - the outermost UI move (UI::CUIController::Move through the UI replay's wrapper, uirep_ui_move) starts: the counter
 *     is the simulation's (slot 3 ran before it), so it is taken as canonical;
 *   - the probe's own frame (gate.runtime_ids_probe 1/0, slot 6 too) applies what every client applies at that tick
 *     (the UI replay's records, the hot join's admission): at its start the counter goes back to the canonical value, so
 *     the applies draw from the same value on every client; at its end the canonical value is taken again (the applies'
 *     codes stay);
 *   - the UI move ends: whatever this client's own UI drew goes back.
 * A preview object keeps the code it drew (it is shown, never compared); the next object the simulation builds draws the
 * same code on every client. Outside a UI move, off the frame thread, before the session plays and after the UI replay's
 * window nothing is touched. A change of more than UICODE_LOCAL_MAX codes inside one window is no preview (a load starts
 * the counter anew and hands out some 42,000 codes): it is never put back, counted as large= and taken as canonical. The
 * hot join's own writes of the counter (CODE admission, the resume's hold) take the written value as canonical
 * (uicode_canon_set). The save and the load are not touched: neither runs inside a UI move.
 * Arming checks X4's generator on the running image (both builds; no pin row needed): its load and store of the counter
 * (mov eax,[rip+d32] at 0x6ea785, mov [rip+d32],r9d at 0x6ea7ac, both reaching 0x38f0ae8) and the 33 bytes between
 * them (the wrap at 2^24 and the increment). Status on= why= moves= rewinds= rewound= kept= large= counter= canon=. */
#define UICODE_COUNTER 0x38f0ae8u   /* X4's object-code counter (u32, 1..0x1000000) */
#define UICODE_LOAD 0x6ea785u       /* 0x6ea780: mov eax,[rip+d32] (8b 05 d32), the counter */
#define UICODE_STORE 0x6ea7acu      /* mov [rip+d32],r9d (44 89 0d d32), the counter + 1 */
#define UICODE_SPAN 0x2eu           /* UICODE_LOAD .. the store's end (0x6ea7b3) */
#define UICODE_WRAP 0xffffffu
#define UICODE_LOCAL_MAX 0x1000u    /* more codes than this in one window: no preview (a load), never put back */
/* 0x6ea78b..0x6ea7ab: mov r10d,ecx; xor ecx,ecx; mov r11d,0xfffffffb; cmp eax,0x1000000; movabs rbx,..; cmovae eax,ecx;
 * lea r9d,[rax+1]: the same bytes in both builds. */
static const unsigned char uicode_between[33]={0x44,0x8b,0xd1,0x33,0xc9,0x41,0xbb,0xfb,0xff,0xff,0xff,0x3d,0x00,0x00,0x00,0x01,
    0x48,0xbb,0x0d,0x00,0x00,0x80,0x02,0x00,0x00,0x80,0x0f,0x43,0xc1,0x44,0x8d,0x48,0x01};
static int uicode_on,uicode_pending,uicode_window,uicode_in_probe;
static uint32_t uicode_canon,uicode_probe_start;
static uint64_t uicode_moves,uicode_rewinds,uicode_rewound,uicode_kept,uicode_large;
static const char *uicode_why="-";
static volatile uint32_t *uicode_counter_test;   /* tests: the counter's place (NULL: X4's) */
static volatile uint32_t *uicode_counter(void) {
    return uicode_counter_test?uicode_counter_test:(volatile uint32_t *)(void *)X4P(UICODE_COUNTER);
}
/* Codes drawn from a to b (the counter runs 1..2^24 and wraps to 1). */
static uint32_t uicode_drawn(uint32_t a,uint32_t b) {return (b-a)&UICODE_WRAP;}
static int uicode_live(void) {
    return uicode_on && !uirep_stopped && GetCurrentThreadId()==ui_thread && !(boot_mode && boot_phase<3);
}
static void uicode_snapshot(void) {uicode_canon=*uicode_counter();uicode_window=1;}
static void uicode_rewind(void) {
    if(!uicode_window) return;
    const uint32_t now=*uicode_counter();
    if(now==uicode_canon) return;
    const uint32_t drawn=uicode_drawn(uicode_canon,now);
    if(drawn>UICODE_LOCAL_MAX) {++uicode_large;uicode_canon=now;return;}   /* no preview: kept, canonical from here */
    uicode_rewound+=drawn;++uicode_rewinds;*uicode_counter()=uicode_canon;
}
/* uirep_ui_move: the outermost UI move starts (the simulation ran before it: canonical) or ends (its own draws go back). */
static void uicode_ui(int enter) {
    if(!uicode_live()) {uicode_window=0;uicode_in_probe=0;return;}
    if(enter) {++uicode_moves;uicode_in_probe=0;uicode_snapshot();}
    else {if(!uicode_in_probe) uicode_rewind();uicode_window=0;uicode_in_probe=0;}
}
/* gate.runtime_ids_probe: the probe's frame (applies, every client alike) starts (this client's draws before it go back)
 * or ends (what the applies drew is canonical). */
static void uicode_probe(int on) {
    if(!uicode_live() || !uicode_window) return;
    if(on) {uicode_rewind();uicode_in_probe=1;uicode_probe_start=*uicode_counter();}
    else {
        if(uicode_in_probe) uicode_kept+=uicode_drawn(uicode_probe_start,*uicode_counter());
        uicode_in_probe=0;uicode_snapshot();
    }
}
/* A canonical write of the counter (the hot join's CODE admission and the resume's hold, lockstep_join_world.h): inside an
 * open window the written value is the canonical one. */
static void uicode_canon_set(void) {
    if(uicode_live() && uicode_window) uicode_canon=*uicode_counter();
}
/* X4's generator on the running image: its load and its store reach the counter, the increment between them is X4's. */
static int uicode_sites_ok(void) {
    unsigned char b[UICODE_SPAN];int32_t load,store;
    if(!image || !read_local(X4P(UICODE_LOAD),b,sizeof(b))) return 0;
    if(b[0]!=0x8b || b[1]!=0x05 || memcmp(b+6,uicode_between,sizeof(uicode_between))) return 0;
    const unsigned at=UICODE_STORE-UICODE_LOAD;
    if(b[at]!=0x44 || b[at+1]!=0x89 || b[at+2]!=0x0d) return 0;
    memcpy(&load,b+2,4);memcpy(&store,b+at+3,4);
    return X4REL(UICODE_LOAD+6u,load)==UICODE_COUNTER && X4REL(UICODE_STORE+7u,store)==UICODE_COUNTER;
}
static void uicode_reset(void) {
    uicode_window=uicode_in_probe=0;uicode_canon=uicode_probe_start=0;
    uicode_moves=uicode_rewinds=uicode_rewound=uicode_kept=uicode_large=0;
}
/* gate.ui_codes(1): on the frame thread, after gate.ui_replay. 1 armed (now, already, or pending). The UI replay installs its
 * wrappers at its first pass, after the probe's arm: asked before that, the arm is pending (why=pending) and completes when
 * the wrappers are in (uirep_install -> uicode_installed); nothing is touched until then. X4's generator is checked here. */
static int uicode_arm(void) {
    if(uicode_on || uicode_pending) return 1;
    if(!image) {uicode_why="no_image";return 0;}
    if(GetCurrentThreadId()!=ui_thread) {uicode_why="thread";return 0;}
    if(!uicode_sites_ok()) {uicode_why="sites";return 0;}
    uicode_reset();
    if(!uirep_installed) {uicode_pending=1;uicode_why="pending";return 1;}
    uicode_on=1;uicode_why="-";return 1;
}
static void uicode_installed(void) {
    if(!uicode_pending) return;
    uicode_pending=0;uicode_reset();uicode_on=1;uicode_why="-";
}
static int uicode_status(char *out,size_t capacity) {
    const uint32_t counter=uicode_on && (uicode_counter_test || image)?*uicode_counter():0u;
    const int n=snprintf(out,capacity,"on=%d why=%s moves=%llu rewinds=%llu rewound=%llu kept=%llu large=%llu counter=%u canon=%u",
        uicode_on,uicode_why,(unsigned long long)uicode_moves,(unsigned long long)uicode_rewinds,(unsigned long long)uicode_rewound,
        (unsigned long long)uicode_kept,(unsigned long long)uicode_large,counter,uicode_canon);
    return n>0 && (size_t)n<capacity?n:0;
}
