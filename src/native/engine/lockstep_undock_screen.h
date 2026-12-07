/* An undock's, a stand-up's and a sit-down's UI events reach that player's screen only (native_gate_undock_screen, a
 * session default; Windows gate).
 *
 * Action parity runs of 21 Nov (tools/dev/action_parity.py, scenario dockpair: both players docked at one station,
 * their dock menus read every 10 ticks): either player's undock closed the OTHER player's dock menu while that player
 * stayed docked (player 1 undocked at 3848, player 2's menu closed at 3856; with --swap player 2 at 4684, player 1's
 * at 4688), and after its own undock player 2 never got the HUD's top level menu back.
 *
 * What X4 does [static, 9.00]. Two Lua events of the UI, both raised by 0xb3af30 (events, &name):
 *   playerUndock    UndockPlayerShip's core 0x72fe40 raises it at 0x73000a, after it started move.undock on the ship.
 *                   lockstep_ui_replay.h replays that core on every client (slots 2..N inside the slot's scope), and
 *                   the UNDOCK key's record runs it there too: menu_docked.lua's close and the menu helper's
 *                   "undocking" ran on every screen.
 *   playerUndocked  the end of an undock 0x5423c0 raises it at 0x5426ee only for the ship 0x9f7a40 calls the
 *                   player's (cmp at 0x5426a6): outside a slot's scope X4's own player, slot 1. menu_toplevel.lua
 *                   opens the top level menu on it and the helper's "undocking" ends: slot 1's undock on every
 *                   screen, a slot 2..N's on none.
 * Both are UI: their handlers open and close this client's menus.
 *
 * The change: the raise's entry is ours (its first instruction on a trampoline of the slots' near page, as
 * lockstep_anim_listeners.h). A call from one of the two sites (its return address) is the undock of the slot whose
 * scope is open (pstk_scope_slot; none: slot 1) and goes through on that slot's client only; on any other client it
 * is held and counted. Every other event is X4's. The simulation is untouched: move.undock, the undock's end and all
 * their other calls run on every client as before. A slot 2..N has no playerUndocked of X4's: the UI replay core
 * raises it on that slot's own client, in its presentation scope, at the tick its ship is out of the dock
 * (native_gate_ui_replay_core.lua undock_watch). The call sites themselves are not re-pointed: 0x5426ee's five bytes
 * lie across a 16-byte block, which the gate's atomic patch does not write.
 *
 * Getting up and sitting down (6 Dec). [static, 9.00] X4's stand-up of its own player 0x716e20 (simulation: slot 1's runs
 * on every client) does two things to the UI of whatever process it runs in, its sit-down 0x716670 and its teleport
 * 0x7052f0 the second:
 *   playerGetUp     raised at 0x717154: menu_docked.lua closes an open dock menu on it. Player 1 getting up closed every
 *                   other player's. A third site of the raise above, the same rule. A slot 2..N's stand-up does not
 *                   run 0x716e20; its own client closes its menu (native_gate_ui_replay_core.lua getup_watch).
 *   the game plan   UI::CUIController's second vtable 0x2bc07f0, entries 1..3: 0xb3be20 the player sits, 0xb3be90 it is on
 *                   foot, 0xb3bf00 it stands up. Each sends the UI "gameplanchange", and menu_toplevel.lua closes the
 *                   HUD's top level menu at "firstperson". On another player's client lockstep_pilot_present.h's
 *                   pres_plan_follow puts the plan back in the same tick, but that menu stays shut: run hand1 of 28 Nov,
 *                   player 1 up at 2746, client 2's TopLevelMenu menu_close in that step (applied 2748), its player
 *                   seated until 2766. A slot 2..N's suit and seat changes run them too, in that slot's scope, on every
 *                   client (pres_plan_canon's note). The three entries are ours while armed: a call for the slot
 *                   whose scope is open (none: slot 1) runs on that slot's client only. A client of slot 2..N that is not
 *                   presenting its slot keeps X4's (nothing would put its plan right); the presentation's own calls go
 *                   to X4's functions directly and are not asked.
 * The handlers are UI (the presentation already runs them on one client alone). The simulation is untouched.
 * Fail closed: the raise's first bytes and the three sites' chunks (each with its lea of the event's name), the three
 * handlers are pinned, the names and the entries read; restored on stop. Status installed= why= undock=shown/held
 * undocked=shown/held getup=shown/held plan=installed/shown/held. */
#define UDSCR_RAISE 0xb3af30u            /* the UI's Lua event raise (events, &name) */
#define UDSCR_RAISE_SIZE 0x40u
#define UDSCR_RAISE_SHA "6249e9c70fc49f4d3880a4a0c54263a3010e2483a7db04ccd7ce2b9c76891824"
#define UDSCR_UNDOCK_PIN 0x72ffdcu       /* UndockPlayerShip's core: lea 'playerUndock' ... call 0xb3af30 */
#define UDSCR_UNDOCK_PIN_SIZE 0x33u
#define UDSCR_UNDOCK_PIN_SHA "dcf89666728935c969e2cc2edf3b62e0fb649dcc907cef0adeb54dea70a49ed1"
#define UDSCR_UNDOCK_RET 0x73000fu       /* its return address */
#define UDSCR_UNDOCK_NAME 0x2b4b620u
#define UDSCR_UNDOCKED_PIN 0x5426a1u     /* the undock's end: the player's ship? lea 'playerUndocked' ... call 0xb3af30 */
#define UDSCR_UNDOCKED_PIN_SIZE 0x52u
#define UDSCR_UNDOCKED_PIN_SHA "1214d3e2a8ada7ea1d0f31b392b61c12f8a4c183165ddf326fe189d1a78a7e7d"
#define UDSCR_UNDOCKED_RET 0x5426f3u
#define UDSCR_UNDOCKED_NAME 0x2aeca88u
#define UDSCR_GETUP_PIN 0x717126u        /* the stand-up: lea 'playerGetUp' ... call 0xb3af30 */
#define UDSCR_GETUP_PIN_SIZE 0x33u
#define UDSCR_GETUP_PIN_SHA "f6bbe4796e3e2fd0fa64ce7026482509a0666dac4630ba246f732f0d16ecdc19"
#define UDSCR_GETUP_RET 0x717159u
#define UDSCR_GETUP_NAME 0x2b4a908u
#define UDSCR_PLAN_VTABLE 0x2bc07f0u     /* CUIController's second vtable: entries 1 sits, 2 on foot, 3 stands up */
#define UDSCR_PLAN_STAND 0xb3bf00u
#define UDSCR_PLAN_STAND_SIZE 0x84u
#define UDSCR_PLAN_STAND_SHA "517ba7298af3321f25153b84dd9a300f4a2a47539bd6b2bf52c5e4518ca5aebd"
#define UDSCR_STUB 0xa40u                /* on the slots' near page (free from 0x980 to 0xeff, 21 Nov) */
#define UDSCR_TRAMPOLINE 0xa60u          /* the raise's first instruction, then on at +5 */
enum {UDSCR_OTHER=0,UDSCR_UNDOCK=1,UDSCR_UNDOCKED=2,UDSCR_GETUP=3,UDSCR_SITES=4};
static const unsigned char udscr_head[5]={0x48,0x89,0x5c,0x24,0x08};   /* mov [rsp+8],rbx */
typedef uint64_t (*udscr_fn)(void *events,void *name);
static unsigned char udscr_patched[5];
static int udscr_installed;
static const char *udscr_why="-";
static volatile LONG64 udscr_shown[UDSCR_SITES],udscr_held[UDSCR_SITES];
static udscr_fn udscr_original_test;     /* tests: X4's raise */
static unsigned (*udscr_scope_test)(void);
/* Which of the sites a return address is. */
static unsigned udscr_site(uintptr_t from,uintptr_t base) {
    return from==X4B(base,UDSCR_UNDOCK_RET)?UDSCR_UNDOCK:from==X4B(base,UDSCR_UNDOCKED_RET)?UDSCR_UNDOCKED:
           from==X4B(base,UDSCR_GETUP_RET)?UDSCR_GETUP:UDSCR_OTHER;
}
/* 1: the event goes to this client's UI. A site's event is the undock (the stand-up) of the slot whose scope is open (none: slot 1). */
static int udscr_pass(unsigned site,unsigned scope_slot,unsigned own_slot) {
    return site==UDSCR_OTHER || (scope_slot?scope_slot:1u)==own_slot;
}
static uint64_t udscr_raise_impl(udscr_fn original,uintptr_t from,void *events,void *name) {
    const unsigned site=udscr_site(from,(uintptr_t)pnat_base);
    if(site!=UDSCR_OTHER) {
        if(!udscr_pass(site,udscr_scope_test?udscr_scope_test():pstk_scope_slot,stats.slot)) {InterlockedIncrement64(&udscr_held[site]);return 0;}
        InterlockedIncrement64(&udscr_shown[site]);
    }
    return original(events,name);
}
static __attribute__((noinline)) uint64_t udscr_raise(void *events,void *name) {
    return udscr_raise_impl(udscr_original_test?udscr_original_test:(udscr_fn)(void*)(pslot_page+UDSCR_TRAMPOLINE),
                            (uintptr_t)__builtin_return_address(0),events,name);
}
/* ---- the game plan's three handlers ---- */
typedef void (*udscr_plan_fn)(void *controller);
static const unsigned udscr_plan_rva[3]={PRES_PLAN_COCKPIT,PRES_PLAN_FIRSTPERSON,UDSCR_PLAN_STAND};
static int udscr_plan_installed;
static volatile LONG64 udscr_plan_shown,udscr_plan_held;
static udscr_plan_fn udscr_plan_original[3];   /* X4's (tests set their own) */
/* 1: the call is this client's own player's (or must be left to X4). presenting: a client of slot 2..N whose plan the
 * presentation keeps. */
static int udscr_plan_pass(unsigned scope_slot,unsigned own_slot,int presenting) {
    if(own_slot>=2 && !presenting) return 1;
    return (scope_slot?scope_slot:1u)==own_slot;
}
static void udscr_plan_call(unsigned which,void *controller) {
    const int presenting=pres_active && pres_slot==stats.slot && pres_walk_hud && pres_plan_state==1;
    if(!udscr_plan_pass(udscr_scope_test?udscr_scope_test():pstk_scope_slot,stats.slot,presenting)) {InterlockedIncrement64(&udscr_plan_held);return;}
    InterlockedIncrement64(&udscr_plan_shown);
    udscr_plan_original[which](controller);
}
static void udscr_plan_sits(void *controller) {udscr_plan_call(0,controller);}
static void udscr_plan_foot(void *controller) {udscr_plan_call(1,controller);}
static void udscr_plan_stands(void *controller) {udscr_plan_call(2,controller);}
static const udscr_plan_fn udscr_plan_ours[3]={udscr_plan_sits,udscr_plan_foot,udscr_plan_stands};
/* The three entries of a vtable: X4's functions out, ours in (1), or back (0). All three or none. */
static int udscr_plan_swap(void **vtable,const udscr_plan_fn *from,const udscr_plan_fn *to,int protect) {
    for(unsigned i=0;i<3;i++) if(!pnat_swap8(vtable+1+i,(void*)from[i],(void*)to[i],protect)) {
        while(i-->0) (void)pnat_swap8(vtable+1+i,(void*)to[i],(void*)from[i],protect);
        return 0;
    }
    return 1;
}
/* The image as this module believes it: the raise, the three chunks, their calls of the raise and the names; the game
 * plan's handlers (their vtable's entries are asked at the swap). */
static int udscr_pins(const unsigned char *base) {
    int32_t a=0,b=0,c=0;memcpy(&a,X4B(base,UDSCR_UNDOCK_RET)-4u,4);memcpy(&b,X4B(base,UDSCR_UNDOCKED_RET)-4u,4);memcpy(&c,X4B(base,UDSCR_GETUP_RET)-4u,4);
    if(!hash_ok(X4B(base,UDSCR_GETUP_PIN),UDSCR_GETUP_PIN_SIZE,UDSCR_GETUP_PIN_SHA) || X4B(base,UDSCR_GETUP_RET-5u)[0]!=0xe8 ||
       X4REL(UDSCR_GETUP_RET,c)!=UDSCR_RAISE || memcmp(X4B(base,UDSCR_GETUP_NAME),"playerGetUp",12) ||
       !hash_ok(X4B(base,PRES_PLAN_COCKPIT),PRES_PLAN_SIZE,PRES_PLAN_COCKPIT_SHA) || !hash_ok(X4B(base,PRES_PLAN_FIRSTPERSON),PRES_PLAN_SIZE,PRES_PLAN_FIRSTPERSON_SHA) ||
       !hash_ok(X4B(base,UDSCR_PLAN_STAND),UDSCR_PLAN_STAND_SIZE,UDSCR_PLAN_STAND_SHA)) return 0;
    return hash_ok(X4B(base,UDSCR_RAISE),UDSCR_RAISE_SIZE,UDSCR_RAISE_SHA) && !memcmp(X4B(base,UDSCR_RAISE),udscr_head,sizeof(udscr_head)) &&
           hash_ok(X4B(base,UDSCR_UNDOCK_PIN),UDSCR_UNDOCK_PIN_SIZE,UDSCR_UNDOCK_PIN_SHA) &&
           hash_ok(X4B(base,UDSCR_UNDOCKED_PIN),UDSCR_UNDOCKED_PIN_SIZE,UDSCR_UNDOCKED_PIN_SHA) &&
           X4B(base,UDSCR_UNDOCK_RET-5u)[0]==0xe8 && (uint32_t)((int64_t)UDSCR_UNDOCK_RET+a)==UDSCR_RAISE &&
           X4B(base,UDSCR_UNDOCKED_RET-5u)[0]==0xe8 && (uint32_t)((int64_t)UDSCR_UNDOCKED_RET+b)==UDSCR_RAISE &&
           !memcmp(X4B(base,UDSCR_UNDOCK_NAME),"playerUndock",13) && !memcmp(X4B(base,UDSCR_UNDOCKED_NAME),"playerUndocked",15);
}
/* gate.undock_screen(1), once the pilot modules know the game's image. 1: the entry is hooked (or was). */
static int udscr_arm(void) {
    DWORD old,ignored;int32_t rel=0;
    if(udscr_installed) return 1;
    if(!pnat_base) {udscr_why="no_image";return 0;}
    if(!pslot_page && !(pslot_page=pslot_alloc_page())) {udscr_why="page";return 0;}
    if(!udscr_pins(pnat_base)) {udscr_why="pins";return 0;}
    if(!VirtualProtect(pslot_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {udscr_why="protect";return 0;}
    pview_abs_jump(pslot_page+UDSCR_STUB,(void*)udscr_raise);
    memcpy(pslot_page+UDSCR_TRAMPOLINE,udscr_head,sizeof(udscr_head));
    pview_abs_jump(pslot_page+UDSCR_TRAMPOLINE+sizeof(udscr_head),X4B(pnat_base,UDSCR_RAISE)+sizeof(udscr_head));
    if(!VirtualProtect(pslot_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {udscr_why="protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),pslot_page,PVIEW_PAGE);
    rel=(int32_t)((intptr_t)(pslot_page+UDSCR_STUB)-(intptr_t)(X4B(pnat_base,UDSCR_RAISE)+5));
    udscr_patched[0]=0xe9;memcpy(udscr_patched+1,&rel,4);
    for(unsigned i=0;i<3;i++) udscr_plan_original[i]=(udscr_plan_fn)(void*)(X4B(pnat_base,udscr_plan_rva[i]));
    if(!udscr_plan_swap((void**)(X4B(pnat_base,UDSCR_PLAN_VTABLE)),udscr_plan_original,udscr_plan_ours,1)) {udscr_why="plan";return 0;}
    udscr_plan_installed=1;
    if(!pview_cas(UDSCR_RAISE,udscr_head,udscr_patched,5)) {
        if(udscr_plan_swap((void**)(X4B(pnat_base,UDSCR_PLAN_VTABLE)),udscr_plan_ours,udscr_plan_original,1)) udscr_plan_installed=0;
        udscr_why="entry";return 0;
    }
    udscr_installed=1;udscr_why="-";return 1;
}
static void udscr_restore(void) {
    if(udscr_plan_installed && udscr_plan_swap((void**)(X4B(pnat_base,UDSCR_PLAN_VTABLE)),udscr_plan_ours,udscr_plan_original,1)) udscr_plan_installed=0;
    if(udscr_installed && pview_cas(UDSCR_RAISE,udscr_patched,udscr_head,5)) udscr_installed=0;
}
static int udscr_status(char *out,size_t capacity) {
    return snprintf(out,capacity,"installed=%d why=%s undock=%lld/%lld undocked=%lld/%lld getup=%lld/%lld plan=%d/%lld/%lld",udscr_installed,udscr_why,
                    (long long)udscr_shown[UDSCR_UNDOCK],(long long)udscr_held[UDSCR_UNDOCK],
                    (long long)udscr_shown[UDSCR_UNDOCKED],(long long)udscr_held[UDSCR_UNDOCKED],(long long)udscr_shown[UDSCR_GETUP],(long long)udscr_held[UDSCR_GETUP],
                    udscr_plan_installed,(long long)udscr_plan_shown,(long long)udscr_plan_held);
}
