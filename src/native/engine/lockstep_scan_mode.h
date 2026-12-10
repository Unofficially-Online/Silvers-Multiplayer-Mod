/* Scan mode and the ship's deep scan for every player (native_gate_scan_mode; needs the stock slots and the UI
 * replay's travel family, the deep scan also its flight family; Windows gate; no stop reason of its own).
 *
 * Why: X4's scan mode is an activity of the player (3; md/modes.xml sets it when the mode's key, input action 0x130,
 * is pressed). With it on, signal leaks show and open, and the ship's deep scan and a suit's module scan are offered.
 * In a session the key was refused for everybody (lockstep_pilot_stock.h: the mode once followed a soft target that
 * was each client's own) and the activity for players 2..N (md/modes.xml listens on player.entity, which stays
 * player 1's for MD). The scan key on a target (input action 0x147) was refused too.
 *
 * The mode:
 *   the key       0x130 rides the stock record like the travel key and reaches X4's own handler (0xd86c80, its case
 *                 at 0xd86d53: stop when the activity is 3, start otherwise) at the slot's replay of the tick, slot k
 *                 inside its scope, on every client;
 *   the activity  the handler ends in the two activity functions the UI replay already answers: for player 1 X4's own
 *                 path (the signal to md/modes.xml), for players 2..N the adapter there sets the activity on the
 *                 slot's player after the script's one check (the player sits in a ship; a suit is one);
 *   the end       md/modes.xml ends a mode when its player leaves the room it was started in or the ship is gone.
 *                 Nobody does that for a slot's player, so each slot's replay of the tick ends the mode here when
 *                 the slot walks or sits in another ship than the one the mode was started in.
 *
 * The deep scan (a ship scanned for its cargo and crew; police and "find the ship that carries ..." missions wait for
 * event_scan_finished). In the stock game the client's UI offers a scan action for the target; its key handler
 * (0x357370) performs it (ScanAction::Perform 0x3581f0), which calls U::Player's start 0x735000(player, target, data,
 * force): can-scan test 0x734e50, the target into player+0x8a668, progress 0 into +0x8a678, the Scan Started events.
 * The progress is then computed in U::Player's per-frame update (0x712c27..0x712f19 of vfunc674): while the target is
 * in range and in the ship's forward cone it grows by half the frame's time (two seconds on target), two seconds off
 * target abort it (0x735330), a changed target aborts it at once, and at 1.0 the finish 0x735550(player, target,
 * level) discovers the target and posts the Scan Finished events. That update runs once per frame for player 1 and at
 * no agreed moments for a slot's player, and its "changed target" test asks for the universe's player's target.
 * Here:
 *   the start     0x147 is this client's own key again; the start it ends in is one of the UI replay's generic calls
 *                 (StartScan, lockstep_ui_replay.h): captured on the pressing client, run on every client at the
 *                 slot's replay inside its scope, with no data and no force (data is read only by the block below);
 *   the progress  X4's block is switched off by two pinned jumps (0x712c34 je -> jmp over its abort tests, 0x712c90
 *                 je -> jmp over its body) and each slot's replay of the tick does the step, slot 1 canonical, slot k
 *                 inside its scope: the target still in the world (its +0xd1) and X4's can-scan test true (asked
 *                 with the player's target field empty: it is the test for a start) -> progress
 *                 += half a tick; else two seconds of grace (the player's own +0x8a680, as X4 keeps it), then X4's
 *                 abort; at 1.0 X4's finish. The state is the player's own fields: nothing here for a join.
 * Differences to the stock game, on purpose: the can-scan test (range 1.5 times the scan range, in control, target
 * scannable) stands for the range and cone tests of 0x75bf40, so the target need not stay ahead of the ship; changing
 * the target does not abort the scan; the HUD's three-colour scan state (+0x8a688) stays at its start value.
 * Live, 17 Nov (two clients, the mission matrix's deepscan type: X4's own scan library with a ship and the explicit
 * scan): player 1 and player 2 each scanned a ship 300 m ahead in 60 ticks, the library heard the scan finish for
 * each, every row equal on both clients. The start went through gate.scan_start (the wrapper the UI's action ends
 * in); the action's own key, which needs the UI to have offered the scan, is a person's test. Three things met on
 * the way are fixed where they belong: the receipt's and the UI replay's view of a target that is out of the world
 * (lockstep_ui_replay.h, uirep_target_sweep's note).
 * Not done: the mode's cockpit tint, overlay effect and sounds for players 2..N (md/modes.xml's actions on
 * player.entity). A hot join while a slot's mode is on: the activity is the player's own field and comes with the
 * world; the ship it was started in is taken from the slot the first time a frame meets the mode on without one.
 *
 * The scan on its own player's screen (switch native_gate_scan_mode_hud, a session default; display only: nothing the
 * simulation, the wire, a save or a census reads changes). The game of 9 Dec (0.26.4): a ship scan seemed to do nothing
 * for player 2, and player 1's scan was shown on player 2's screen. Player 2's scans ran and finished in the simulation
 * (the session's rows: slot 2's target at 0.12, seven scans finished); what was wrong is where X4 shows a scan. The HUD (crosshair handling.lua) draws its scan bar from two things of X4's own player object (player 1's on every
 * client):
 *   the state     IsCurrentlyScanning 0xb091a0 (+0x8a668 set) and GetScanProgress 0xafeab0 (+0x8a678), asked by the
 *                 crosshair when it starts and every frame of the bar. Client k's presentation scope gave that object slot
 *                 k's activity, target and controls but not these: client 2 showed player 1's scan. Now the scope also
 *                 gives it slot k's scan target and, while there is one, its progress (scm_present_enter/leave; the
 *                 long-range charge shares the progress field, lockstep_scan_long.h presents it first, a deep scan wins).
 *   the events    the bar starts, ends with its "done" sound, or ends with its "aborted" sound on the Lua events
 *                 scanStarted / scanFinished / scanAborted, from UI listeners (XAnark::AnarkScan*EventInterface, made by
 *                 NotifyOnScanStarted 0xb0f990 and its two siblings) registered on X4's own player's ID. The start, the
 *                 finish and the abort post U::ScanStarted/Finished/AbortedEvent on the ship, on its control entity
 *                 (GetControlEntity 0x44d680: player 1 for player 1's ship, P_k inside slot k's scope) and on the target.
 *                 So player 1's scan reached every client's HUD and a slot k's none. Each event class hands itself to a
 *                 listener through its vtable's slot +0x10 (0x9c39e0 / 0x9c3920 / 0x9c3860: the listener's typed handler at
 *                 its vtable +0x618 / +0x610 / +0x608). The three slots are re-pointed: on a client of slot 2..N a HUD
 *                 listener does not get player 1's scan events (kept=); at this client's own slot's frame (its replay of
 *                 the tick, after the scan's step) a change of its player's scan target is that scan's edge: a new target
 *                 is a start, no target after one is a finish when the step here finished it (else an abort), and the HUD
 *                 listeners on X4's own player of that class (X4's lookup 0x999ae0, the source's vector of a type) get
 *                 their own typed handler called, as X4's delivery calls it (it only queues the Lua event). Every other
 *                 listener (MD's, the engine's) on every client, and everything on client 1, passes as it came.
 *   the result    what a scan unlocks (a ship's pilot, cargo, crew in the menus and the target info) is the player's own
 *                 discovered level of the object: the finish's Discover 0x72a5d0 raises it in the scanning player's
 *                 tree (+0x13000), and the UI reads it of the universe's player (0x72a530(player, component), asked by
 *                 the info level 0x525600, the info and trade actions and the HUD's unscanned-distance condition): on
 *                 client k player 1's, so player k never saw what its own scan unlocked. 0x72a530's entry goes through
 *                 here (its first instruction on a trampoline of an own near page): inside client k's presentation
 *                 scope, on the frame thread, a question about X4's own player is answered with the higher of player
 *                 1's level and slot k's (what the session knew stays known, as the faction's "known to" does in
 *                 lockstep_faction_present.h, and slot k's own scans count). Everywhere else X4's answer as it was.
 * Status hud=on/installed/kept/started:finished:aborted/presented/faults levels=installed/asks/raised. */
#define SCM_ACTIVITY 0x6ab4u
#define SCM_SCAN 3
#define SCM_KEY_CASE 0xd86d53u
#define SCM_KEY_CASE_SIZE 0x9cu
#define SCM_KEY_CASE_SHA "bfbd767706cc68915c6d19627f429f78522c2c4f051bac1c7418cfba7169f224"
#define SCM_TARGET 0x8a668u      /* the scanned component, 0: no scan */
#define SCM_PROGRESS 0x8a678u    /* float 0..1 */
#define SCM_LEVEL 0x8a67cu       /* the level the finish discovers the target at */
#define SCM_GRACE 0x8a680u       /* double: the time the scan is lost at while off target, -1 on target */
#define SCM_ALIVE 0xd1u          /* component: in the world */
#define SCM_BLOCK 0x712c27u      /* X4's per-frame progress, to 0x712f19 */
#define SCM_BLOCK_SIZE 0x2f2u
#define SCM_BLOCK_SHA "8414260d8ecf083d389b0a83a07efd12ade5af9c17864142f72885884c5b9e5f"
#define SCM_SKIP_TESTS 0x712c34u /* je 0x712c8c -> jmp: no abort tests */
#define SCM_SKIP_BODY 0x712c90u  /* je 0x712f15 -> jmp: no progress, no finish */
#define SCM_CAN 0x734e50u
#define SCM_CAN_SIZE 0x1a5u
#define SCM_CAN_SHA "95ee1ae213c58b98a04e8ba2312d6b27093437a50f115ae06131592e3ce4dbf0"
#define SCM_ABORT 0x735330u
#define SCM_ABORT_SIZE 0x220u
#define SCM_ABORT_SHA "88e12c0e552ccbcd8acdc50bcbc457df113c54bb853742711569a8ca910c6694"
#define SCM_FINISH 0x735550u
#define SCM_FINISH_SIZE 0x32du
#define SCM_FINISH_SHA "72ca6825a7f910dcf7a0f24e00fb5d35fa560b4c2edfceaa8c71f24cf43c6e59"
#define SCM_GRACE_SECONDS 2.0    /* 0x2cbe920 */
#define SCM_RATE 0.5             /* 0x2cbe430: progress per second on target */
typedef struct {unsigned char (*can)(void *,void *,unsigned char);void (*abort)(void *);void (*finish)(void *,void *,int);} scm_fns;
static const unsigned char scm_tests_was[2]={0x74,0x56},scm_tests_off[2]={0xeb,0x56};
static const unsigned char scm_body_was[6]={0x0f,0x84,0x7f,0x02,0x00,0x00},scm_body_off[6]={0xe9,0x80,0x02,0x00,0x00,0x90};
static scm_fns scm_fn;
static int scm_pins_checked,scm_scan_pins_checked,scm_patched;
static uint64_t scm_scan_ticks,scm_scan_finished,scm_scan_aborted,scm_scan_lost;
static const char *scm_why="-",*scm_scan_why="-";
static int scm_pins(void) {
    if(!scm_pins_checked) scm_pins_checked=hash_ok(X4P(SCM_KEY_CASE),SCM_KEY_CASE_SIZE,SCM_KEY_CASE_SHA)?1:-1;
    return scm_pins_checked==1;
}
static int scm_scan_pins(void) {
    if(!scm_scan_pins_checked) {
        const double grace=SCM_GRACE_SECONDS;const float rate=(float)SCM_RATE;double image_grace=0;float image_rate=0;
        scm_scan_pins_checked=hash_ok(X4P(SCM_BLOCK),SCM_BLOCK_SIZE,SCM_BLOCK_SHA) && hash_ok(X4P(SCM_CAN),SCM_CAN_SIZE,SCM_CAN_SHA) &&
            hash_ok(X4P(SCM_ABORT),SCM_ABORT_SIZE,SCM_ABORT_SHA) && hash_ok(X4P(SCM_FINISH),SCM_FINISH_SIZE,SCM_FINISH_SHA) &&
            read_local(X4P(0x2cbe920u),&image_grace,8) && image_grace==grace && read_local(X4P(0x2cbe430u),&image_rate,4) && image_rate==rate?1:-1;
    }
    return scm_scan_pins_checked==1;
}
static int scm_mode_on(unsigned slot) {
    const unsigned char *player=scm_armed && slot>=1 && slot<=PILOT_SLOTS?uirep_slot_player(slot):NULL;int activity=0;
    return player && read_local(player+SCM_ACTIVITY,&activity,4) && activity==SCM_SCAN;
}
static const unsigned char *scm_finished_player;   /* the player whose scan the step below finished last (the HUD's edge) */
/* One player's scan at its slot's replay of the tick: slot 1 canonical, slot k inside its scope. */
static int scm_scan_step(unsigned char *player,double now) {
    unsigned char *target=NULL;float progress=0.0f;double grace=-1.0;int level=0;unsigned char alive=0;
    if(!scm_scan_on || !player || !read_local(player+SCM_TARGET,&target,8) || !target) return 1;
    if(!read_local(player+SCM_PROGRESS,&progress,4) || !read_local(player+SCM_GRACE,&grace,8) || !read_local(player+SCM_LEVEL,&level,4)) return 1;
    ++scm_scan_ticks;
    if(!read_local(target+SCM_ALIVE,&alive,1) || !alive) {scm_fn.abort(player);++scm_scan_lost;return 1;}
    /* X4's test is "can this scan START": it also says no for the target the universe's player already scans
     * (0x3ebaf0 compares it with that player's +0x8a668). The field is empty for the question. */
    const void *none_target=NULL;unsigned char on=0;
    memcpy(player+SCM_TARGET,&none_target,8);on=scm_fn.can(player,target,0);memcpy(player+SCM_TARGET,&target,8);
    if(on) {
        const double none=-1.0;
        progress+=(float)(gate_step_dt()*SCM_RATE);   /* the step's game time (SETA: lockstep_seta.h) */
        memcpy(player+SCM_PROGRESS,&progress,4);memcpy(player+SCM_GRACE,&none,8);
        if(progress>=1.0f) {scm_fn.finish(player,target,level);++scm_scan_finished;scm_finished_player=player;}
        return 1;
    }
    if(grace<=-0.9999) {grace=now+SCM_GRACE_SECONDS;memcpy(player+SCM_GRACE,&grace,8);return 1;}
    if(now>grace) {scm_fn.abort(player);++scm_scan_aborted;}
    return 1;
}
/* ---- the scan on its own player's screen (header, native_gate_scan_mode_hud) ---- */
enum {SCM_HUD_STARTED,SCM_HUD_FINISHED,SCM_HUD_ABORTED,SCM_HUD_KINDS};
#define SCM_HUD_DISPATCH_SLOT 0x10u   /* an event class's vtable: the hand-over to one listener */
#define SCM_HUD_DISPATCH_SIZE 0xbfu
#define SCM_HUD_LISTENERS_MAX 256
static const struct {unsigned event,dispatch,ui,handler,type;const char *sha;} scm_hud_kind[SCM_HUD_KINDS]={
    /* U::ScanStartedEvent, its dispatch, XAnark::AnarkScanStartedEventInterface, the typed handler's slot (195), its type */
    {0x2ba84a8u,0x9c39e0u,0x2bc57c8u,0x618u,0x19bu,"d89ba899892a1ac26bb5b001e610faa3337e1d74c8660ae9a25374ace8fd2d24"},
    /* U::ScanFinishedEvent, ..., AnarkScanFinishedEventInterface (194) */
    {0x2ba84e0u,0x9c3920u,0x2bc7b48u,0x610u,0x19au,"823aceea4ceb1c7b532f5e6e9e82f1c53c87bf63375d37afb509a58eb466a457"},
    /* U::ScanAbortedEvent, ..., AnarkScanAbortedEventInterface (193) */
    {0x2ba85f8u,0x9c3860u,0x2bc8d08u,0x608u,0x199u,"3b1ba2be0034dd869555a873a0f75c837ace15b29b4e1c8bf3f45aca8d509f6c"}};
typedef void (*scm_hud_dispatch_fn)(void *event,void *listener,void *source,double time);
typedef void (*scm_hud_handler_fn)(void *listener,void *source,double time,void *ship,void *target);
typedef unsigned char *(*scm_hud_lookup_fn)(void *source,unsigned type,unsigned char create);
static int scm_hud_wanted,scm_hud_on,scm_hud_installed;
static const char *scm_hud_why="-";
static scm_hud_dispatch_fn scm_hud_original[SCM_HUD_KINDS];   /* X4's three dispatch functions (tests set their own) */
static scm_hud_lookup_fn scm_hud_lookup;                      /* X4's 0x999ae0 (tests set their own) */
static volatile LONG64 scm_hud_kept,scm_hud_delivered[SCM_HUD_KINDS],scm_hud_presented,scm_hud_faults;
static unsigned char *scm_hud_target;   /* this client's own slot's scan target at its last frame */
static int scm_hud_is_ui(unsigned kind,void *listener) {
    void *vtable=NULL;
    return listener && pnat_base && read_local(listener,&vtable,8) && vtable==(void*)(X4B(pnat_base,scm_hud_kind[kind].ui));
}
/* The source as X4 hands it on: X4's own player, by object or by ID. */
static int scm_hud_from_first(void *source) {
    uint64_t id=0;
    return pslot_p1 && source && (source==(void*)pslot_p1 || (read_local(pslot_p1+8,&id,8) && id && source==(void*)(uintptr_t)id));
}
static void scm_hud_dispatch(unsigned kind,void *event,void *listener,void *source,double time) {
    if(scm_hud_on && pstk_capture_slot>=2 && scm_hud_is_ui(kind,listener) && scm_hud_from_first(source)) {
        InterlockedIncrement64(&scm_hud_kept);return;   /* player 1's scan: not on this client's HUD */
    }
    scm_hud_original[kind](event,listener,source,time);
}
static void scm_hud_started(void *event,void *listener,void *source,double time) {scm_hud_dispatch(SCM_HUD_STARTED,event,listener,source,time);}
static void scm_hud_finished(void *event,void *listener,void *source,double time) {scm_hud_dispatch(SCM_HUD_FINISHED,event,listener,source,time);}
static void scm_hud_aborted(void *event,void *listener,void *source,double time) {scm_hud_dispatch(SCM_HUD_ABORTED,event,listener,source,time);}
static const scm_hud_dispatch_fn scm_hud_mine[SCM_HUD_KINDS]={scm_hud_started,scm_hud_finished,scm_hud_aborted};
/* The HUD listeners of one class on X4's own player get their typed handler called, as X4's delivery calls it. */
static void scm_hud_deliver(unsigned kind,void *ship,void *target,double now) {
    unsigned char *const first=pslot_p1,*entry=NULL;void **at=NULL,**end=NULL;
    if(!scm_hud_on || !first || !scm_hud_lookup || kind>=SCM_HUD_KINDS) return;
    __try {
        entry=scm_hud_lookup(first,scm_hud_kind[kind].type,0);
        if(entry && read_local(entry+8,&at,8) && read_local(entry+0x10,&end,8) && at && end>at && end-at<=SCM_HUD_LISTENERS_MAX)
            for(;at<end;at++) {
                void *const listener=*at;
                if(!scm_hud_is_ui(kind,listener)) continue;
                (*(scm_hud_handler_fn**)listener)[scm_hud_kind[kind].handler/8u](listener,first,now,ship,target);
                InterlockedIncrement64(&scm_hud_delivered[kind]);
            }
    }
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {InterlockedIncrement64(&scm_hud_faults);}
}
/* This client's own slot k >= 2 at its frame, after the scan's step: an edge of its player's scan target. */
static void scm_hud_edges(unsigned k,const unsigned char *player,void *ship,double now) {
    unsigned char *target=NULL;
    const int finished=player && scm_finished_player==player;
    scm_finished_player=NULL;   /* the step's word is for this frame only */
    if(!scm_hud_on || k<2 || k>PILOT_SLOTS || k!=pstk_capture_slot) return;
    if(player) read_local(player+SCM_TARGET,&target,8);
    if(target==scm_hud_target) return;
    if(scm_hud_target && !target) scm_hud_deliver(finished?SCM_HUD_FINISHED:SCM_HUD_ABORTED,ship,NULL,now);
    if(target) scm_hud_deliver(SCM_HUD_STARTED,ship,target,now);   /* a new scan (X4's start over a running one posts a start only) */
    scm_hud_target=target;
}
/* What a scan unlocked (header, the result): 0x72a530's entry. */
#define SCM_LEVEL_GET 0x72a530u          /* (player, component): the player's discovered level of it, -1 none, 6 ownerless */
#define SCM_LEVEL_GET_SIZE 0x92u
#define SCM_LEVEL_GET_SHA "7db443e3d9768a6a9916878acaa14819b28ec0893ab48fd3120ecc2bdc77a4a2"
#define SCM_LEVEL_TRAMPOLINE 0x20u       /* on the own near page, after the stub at 0 */
static const unsigned char scm_level_head[5]={0x48,0x89,0x5c,0x24,0x08};   /* mov [rsp+8],rbx */
typedef int (*scm_level_fn)(void *player,void *component);
static unsigned char *scm_level_page,scm_level_patched[5];
static int scm_level_installed;
static scm_level_fn scm_level_original;      /* tests: in place of the trampoline */
static unsigned char *volatile scm_level_own;   /* inside client k's presentation scope: slot k's player */
static volatile LONG64 scm_level_asks,scm_level_raised;
static __attribute__((noinline)) int scm_level(unsigned char *player,void *component) {
    const scm_level_fn original=scm_level_original?scm_level_original:(scm_level_fn)(void*)(scm_level_page+SCM_LEVEL_TRAMPOLINE);
    int level=original(player,component);
    unsigned char *const own=scm_level_own;
    if(own && player && player==pslot_p1 && own!=player && GetCurrentThreadId()==ui_thread) {
        const int mine=original(own,component);
        InterlockedIncrement64(&scm_level_asks);
        if(mine>level) {level=mine;InterlockedIncrement64(&scm_level_raised);}
    }
    return level;
}
static int scm_level_install(void) {
    DWORD old,ignored;int32_t rel=0;
    if(scm_level_installed) return 1;
    if(!pnat_base || !hash_ok(X4B(pnat_base,SCM_LEVEL_GET),SCM_LEVEL_GET_SIZE,SCM_LEVEL_GET_SHA) ||
       memcmp(X4B(pnat_base,SCM_LEVEL_GET),scm_level_head,sizeof(scm_level_head))) return 0;
    if(!scm_level_page && !(scm_level_page=pslot_alloc_page())) return 0;
    if(!VirtualProtect(scm_level_page,PVIEW_PAGE,PAGE_READWRITE,&old)) return 0;
    pview_abs_jump(scm_level_page,(void*)scm_level);
    memcpy(scm_level_page+SCM_LEVEL_TRAMPOLINE,scm_level_head,sizeof(scm_level_head));
    pview_abs_jump(scm_level_page+SCM_LEVEL_TRAMPOLINE+sizeof(scm_level_head),X4B(pnat_base,SCM_LEVEL_GET)+sizeof(scm_level_head));
    if(!VirtualProtect(scm_level_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) return 0;
    FlushInstructionCache(GetCurrentProcess(),scm_level_page,PVIEW_PAGE);
    rel=(int32_t)((intptr_t)scm_level_page-(intptr_t)(X4B(pnat_base,SCM_LEVEL_GET)+5));
    scm_level_patched[0]=0xe9;memcpy(scm_level_patched+1,&rel,4);
    if(!pview_cas(SCM_LEVEL_GET,scm_level_head,scm_level_patched,5)) return 0;
    scm_level_installed=1;return 1;
}
static void scm_level_restore(void) {
    if(scm_level_installed && pview_cas(SCM_LEVEL_GET,scm_level_patched,scm_level_head,5)) scm_level_installed=0;
    scm_level_own=NULL;
}
/* Client k's presentation scope (lockstep_pilot_present.h, after the long-range charge): X4's own player object shows
 * slot k's scan target, and its progress while there is one; every byte back at the exit (before the charge's). The
 * discovered levels the UI asks for meanwhile are slot k's too (scm_level). */
static unsigned char scm_present_saved_target[8],scm_present_saved_progress[4];
static int scm_present_open;
static void scm_present_enter(unsigned char *p1,unsigned k) {
    unsigned char *target=NULL;
    if(!scm_hud_on || scm_present_open || !p1 || k<2 || k>PILOT_SLOTS || !pslots[k].player || pslots[k].player==p1) return;
    const unsigned char *own=pslots[k].player;
    if(!read_local(own+SCM_TARGET,&target,8)) return;
    memcpy(scm_present_saved_target,p1+SCM_TARGET,8);memcpy(scm_present_saved_progress,p1+SCM_PROGRESS,4);
    scm_present_open=1;
    memcpy(p1+SCM_TARGET,&target,8);
    if(target) {memcpy(p1+SCM_PROGRESS,own+SCM_PROGRESS,4);InterlockedIncrement64(&scm_hud_presented);}
    if(scm_level_installed) scm_level_own=(unsigned char *)own;
}
static void scm_present_leave(unsigned char *p1) {
    if(!scm_present_open) return;
    scm_present_open=0;scm_level_own=NULL;
    memcpy(p1+SCM_TARGET,scm_present_saved_target,8);memcpy(p1+SCM_PROGRESS,scm_present_saved_progress,4);
}
static int scm_hud_uninstall(void) {
    int ok=1;
    for(unsigned i=0;i<SCM_HUD_KINDS && scm_hud_installed;i++)
        if(!pnat_swap8(X4B(pnat_base,scm_hud_kind[i].event)+SCM_HUD_DISPATCH_SLOT,(void*)scm_hud_mine[i],(void*)scm_hud_original[i],1)) ok=0;
    if(ok) scm_hud_installed=0;
    scm_hud_on=0;scm_hud_target=NULL;
    return ok;
}
/* The three dispatch slots, pinned (the functions and X4's lookup); else nothing is installed and the HUD stays X4's. */
static int scm_hud_install(void) {
    if(scm_hud_installed) return 1;
    if(!pnat_base || !hash_ok(X4B(pnat_base,PVEHK_FWD_LOOKUP),PVEHK_FWD_LOOKUP_SIZE,PVEHK_FWD_LOOKUP_SHA)) {scm_hud_why="pins";return 0;}
    for(unsigned i=0;i<SCM_HUD_KINDS;i++)
        if(!hash_ok(X4B(pnat_base,scm_hud_kind[i].dispatch),SCM_HUD_DISPATCH_SIZE,scm_hud_kind[i].sha)) {scm_hud_why="pins";return 0;}
    for(unsigned i=0;i<SCM_HUD_KINDS;i++) {
        scm_hud_original[i]=(scm_hud_dispatch_fn)(void*)(X4B(pnat_base,scm_hud_kind[i].dispatch));
        if(!pnat_swap8(X4B(pnat_base,scm_hud_kind[i].event)+SCM_HUD_DISPATCH_SLOT,(void*)scm_hud_original[i],(void*)scm_hud_mine[i],1)) {
            while(i--) (void)pnat_swap8(X4B(pnat_base,scm_hud_kind[i].event)+SCM_HUD_DISPATCH_SLOT,(void*)scm_hud_mine[i],(void*)scm_hud_original[i],1);
            scm_hud_why="slot";return 0;
        }
    }
    scm_hud_lookup=(scm_hud_lookup_fn)(void*)(X4B(pnat_base,PVEHK_FWD_LOOKUP));
    scm_hud_installed=1;scm_hud_why="-";return 1;
}
/* One slot's step at its replay of the tick, inside its scope (slots 2..N; player 1 has md/modes.xml for the mode and
 * its scan step in lockstep_pilot_native.h). */
static int scm_frame_slot(unsigned k,double now) {
    if(!scm_armed || k<2 || k>PILOT_SLOTS) return 1;
    pslot_slot *s=&pslots[k];int activity=0;
    if(s->player) scm_scan_step(s->player,now);
    scm_hud_edges(k,s->player,s->ship,now);   /* this client's own slot: its scan's start, finish, abort to its HUD */
    if(!s->player || !read_local(s->player+SCM_ACTIVITY,&activity,4) || activity!=SCM_SCAN) {scm_ship[k]=0;return 1;}
    if(!scm_ship[k]) scm_ship[k]=s->runtime;   /* a joiner: the mode came with the world */
    if(!s->walking && s->runtime && s->runtime==scm_ship[k]) return 1;
    uirep_set_activity(s,0);scm_ship[k]=0;++scm_left;
    return 1;
}
/* This client's player starts the scan of its soft target, through the wrapper the UI's scan action ends in. The
 * target is read from this client's own slot's player; the wrapper is handed the universe's player, as X4's UI
 * hands it (outside a scope that is player 1 on every client; the replay runs it for the capturing slot). */
static int scm_scan_script(void) {
    const unsigned char *own=uirep_slot_player(stats.slot);unsigned char *component=NULL;uint64_t target=0;
    if(!scm_scan_on || !own || !pnat_player() || !read_local(own+PRES_TARGET,&target,8) || !target || !(component=uirep_component(target))) return 0;
    return uirep_call_scan_start((uint64_t)(uintptr_t)pnat_player(),(uint64_t)(uintptr_t)component,0,0,0,0,0,0)!=0;
}
/* What X4's can-scan test 0x734e50 would find for this client's player and its soft target, part by part (a run's
 * diagnosis): control=<vfunc 0x1c50(0)> held=<controlled objects>/<the first is the player's ship> bit=<the ship's
 * scan capability> view=<TLS view>/<state index>/<the other> flags=<the target's state flags, both> scanning=<0x3ebaf0>
 * can=<the test itself, asked as for a start>. */
static int scm_scan_diag(char *out,size_t capacity) {
    unsigned char *player=(unsigned char*)(uintptr_t)uirep_slot_player(stats.slot),*component=NULL,*ship=NULL,*first=NULL,*table=NULL;uint64_t target=0;
    int n=0,control=-1,held=0,match=0,bit=-1,view=-1,can=-1;uint32_t index[2]={0,0},flags[2]={0,0};void *scanned=NULL;
    unsigned char *const tls=(unsigned char*)event_order_tls();   /* outside the guarded block (see its note) */
    if(!player || !read_local(player+PRES_TARGET,&target,8) || !target || !(component=uirep_component(target)))
        return snprintf(out,capacity,"player=%d target=%llx component=0",player!=NULL,(unsigned long long)target);
    __try {
        void **vt=*(void***)player;unsigned char **at=NULL,**end=NULL;
        control=((unsigned char(*)(void*,int))vt[0x1c50/8])(player,0)!=0;
        memcpy(&at,player+0x308,8);memcpy(&end,player+0x310,8);
        for(;at && at<end;at++) if(*at) {if(!first) first=*at;++held;}
        for(ship=*(unsigned char**)(player+0x70);ship;ship=*(unsigned char**)(ship+0x70))
            if(((unsigned char(*)(void*,int))(*(void***)ship)[0x11e8/8])(ship,0x70)) break;
        match=ship && ship==first;
        if(ship && read_local(X4P(0x38f0868u),&table,8) && table) {
            const unsigned char c=table[0x16c];uint64_t have=0;memcpy(&have,ship+0x450,8);
            bit=c==0xff?0:(int)((have>>c)&1u);
        }
        if(tls) memcpy(&view,tls+0x314,4);
        memcpy(&index[0],X4P(0x38f4eb4u),4);memcpy(&index[1],X4P(0x38f4ee0u),4);
        for(unsigned i=0;i<2;i++) if(index[i]<8) memcpy(&flags[i],component+((size_t)index[i]<<7)+0x11c,4);
        memcpy(&scanned,player+SCM_TARGET,8);
        if(scm_fn.can) {const void *none=NULL;memcpy(player+SCM_TARGET,&none,8);can=scm_fn.can(player,component,0)!=0;memcpy(player+SCM_TARGET,&scanned,8);}
    }
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {n=-1;}
    if(n<0) return snprintf(out,capacity,"fault");
    return snprintf(out,capacity,"control=%d held=%d/%d bit=%d view=%d/%u/%u flags=%08x/%08x scanning=%d can=%d",control,held,match,bit,view,
        (unsigned)index[0],(unsigned)index[1],(unsigned)flags[0],(unsigned)flags[1],scanned==(void*)component,can);
}
static void scm_scan_off(void) {
    if(scm_patched&2) {if(pview_cas(SCM_SKIP_BODY,scm_body_off,scm_body_was,sizeof(scm_body_was))) scm_patched&=~2;}
    if(scm_patched&1) {if(pview_cas(SCM_SKIP_TESTS,scm_tests_off,scm_tests_was,sizeof(scm_tests_was))) scm_patched&=~1;}
    scm_scan_on=0;
}
/* The deep scan's part of the arming: without the flight family or its pins the mode alone is armed. */
static void scm_scan_arm(void) {
    scm_scan_ticks=scm_scan_finished=scm_scan_aborted=scm_scan_lost=0;
    if(!(uirep_families&UIREP_FAMILY_FLIGHT)) {scm_scan_why="needs_flight";return;}
    if(!scm_scan_pins()) {scm_scan_why="pins";return;}
    scm_fn.can=(unsigned char(*)(void*,void*,unsigned char))(X4P(SCM_CAN));scm_fn.abort=(void(*)(void*))(X4P(SCM_ABORT));
    scm_fn.finish=(void(*)(void*,void*,int))(X4P(SCM_FINISH));
    if(pview_cas(SCM_SKIP_TESTS,scm_tests_was,scm_tests_off,sizeof(scm_tests_off))) scm_patched|=1;
    if((scm_patched&1) && pview_cas(SCM_SKIP_BODY,scm_body_was,scm_body_off,sizeof(scm_body_off))) scm_patched|=2;
    if(scm_patched!=3) {scm_scan_off();scm_scan_why="patch";return;}
    scm_scan_on=1;scm_scan_why="-";
}
/* gate.scan_mode(1): after the stock slots and the UI replay, before the first tick. */
static int scm_arm(void) {
    if(scm_armed) return stats.active!=0;   /* an identical re-arm after a loading-UI reload */
    if(!stats.active || stats.issued || GetCurrentThreadId()!=ui_thread) {scm_why="late_or_thread";return 0;}
    if(!pnat_armed || pnat_mode!=PNAT_MODE_STOCK || !uirep_armed || !(uirep_families&UIREP_FAMILY_TRAVEL)) {scm_why="needs_stock_and_travel";return 0;}
    if(!scm_pins()) {scm_why="pins";return 0;}
    memset(scm_ship,0,sizeof(scm_ship));
    scm_starts=scm_stops=scm_unavailable=scm_left=0;
    scm_armed=1;scm_why="-";
    scm_scan_arm();
    /* the scan on its own player's screen (header): with the deep scan only */
    scm_hud_on=0;scm_hud_target=NULL;scm_finished_player=NULL;scm_hud_kept=scm_hud_presented=scm_hud_faults=0;
    memset((void*)scm_hud_delivered,0,sizeof(scm_hud_delivered));
    if(!scm_hud_wanted) scm_hud_why="off";
    else if(!scm_scan_on) scm_hud_why="needs_scan";
    else if(scm_hud_install()) {
        scm_hud_on=1;scm_level_asks=scm_level_raised=0;
        if(!scm_level_install()) scm_hud_why="levels";   /* the bar and its events still: the result stays player 1's */
    }
    return 1;
}
static void scm_stop(void) {scm_level_restore();(void)scm_hud_uninstall();scm_scan_off();scm_armed=0;memset(scm_ship,0,sizeof(scm_ship));}
static int scm_status(char *out,size_t capacity) {
    char slots[PILOT_SLOTS*96+2]="-";int k=0;   /* a slot's text stays below 96 bytes (a float's %.2f at most 42); the append never passes the end */
    for(unsigned i=0;i<PILOT_SLOTS && i<pilot_slot_count && (size_t)k+96<=sizeof(slots);i++) {
        const unsigned char *player=scm_armed?uirep_slot_player(i+1):NULL;void *target=NULL;float progress=0.0f;
        if(player) {read_local(player+SCM_TARGET,&target,8);read_local(player+SCM_PROGRESS,&progress,4);}
        k+=snprintf(slots+k,sizeof(slots)-(size_t)k,"%s%u:%d/%d/%.2f",i?",":"",i+1,scm_mode_on(i+1),target!=NULL,(double)(target?progress:0.0f));
    }
    int n=snprintf(out,capacity,"armed=%d slots=%s starts=%llu stops=%llu left=%llu unavailable=%llu why=%s scan=%d/%llu/%llu/%llu/%llu scan_why=%s",
        scm_armed,slots,(unsigned long long)scm_starts,(unsigned long long)scm_stops,(unsigned long long)scm_left,
        (unsigned long long)scm_unavailable,scm_why,scm_scan_on,(unsigned long long)scm_scan_ticks,(unsigned long long)scm_scan_finished,
        (unsigned long long)scm_scan_aborted,(unsigned long long)scm_scan_lost,scm_scan_why);
    if(n>0 && (size_t)n<capacity)
        n+=snprintf(out+n,capacity-(size_t)n," hud=%d/%d/%lld/%lld:%lld:%lld/%lld/%lld hud_why=%s levels=%d/%lld/%lld",scm_hud_on,scm_hud_installed,(long long)scm_hud_kept,
            (long long)scm_hud_delivered[SCM_HUD_STARTED],(long long)scm_hud_delivered[SCM_HUD_FINISHED],(long long)scm_hud_delivered[SCM_HUD_ABORTED],
            (long long)scm_hud_presented,(long long)scm_hud_faults,scm_hud_why,scm_level_installed,(long long)scm_level_asks,(long long)scm_level_raised);
    return n>0 && (size_t)n<capacity?n:0;
}
