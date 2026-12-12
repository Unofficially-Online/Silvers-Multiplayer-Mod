/* What an MD cue shows, on its owner's client only (C6 of reports/LOCKSTEP-UI-MISSIONS-20261101.txt). Armed with missions
 * per player (native_gate_missions_per_player, on by default); Windows gate; no stop reason of its own.
 *
 * MD runs on every client. A cue that belongs to slot k (a mission slot k accepted, the story of the start slot k took:
 * lockstep_mission_owners.h) runs in slot k's scope on every client, and so did what it only SHOWS: help texts,
 * notifications, a menu it opens, the cockpit tint, a screen fade, music, an achievement. Player 1 got player 2's hints
 * and player 2's music.
 *
 * Those are Scripts::*Action objects; the interpreter calls their vtable slot 3 (action node, exec state, frame). The slot
 * of each action below points at a wrapper here: inside an MD frame of a cue slot k owns (the frame rule,
 * mpp_show_slot: slot k's scope is open and mpp_depth counts an owned frame, or the frame is one of slot 1's own cues),
 * on a client whose own slot is not k, the action is not run. Everywhere else the stock function runs: on client k, in a
 * frame nobody owns (the session's own story and the world's cues show on every client as before), off the simulation's
 * thread, before the session and after it. play_sound is one of them since 15 Nov (a mission's alarm, its UI sounds).
 * set_ambient_sound_state since 4 Dec (docs/P1_ONLY_CONTENT.md item A4): it sets one global, 0x38f9d6f, that only the
 * ambient-class voice gate 0x14f0460 reads (and 0x9ec1d0 resets): an owned story's cue (gs_boron1, gs_terran2,
 * gs_workshop, the timelines scenarios) muted the ambient voices of every client, not only its owner's.
 *
 * The actions here change no simulation state by what they are for (UI queues, sound, the screen, the platform's
 * achievements); whether one of them draws from the script's RNG stream or takes a runtime ID on the way is not read
 * statically: a run with an owned story compares the RNG and ID rows of the owner's client (ran) and another client's
 * (skipped). Spoken lines are not here: they must run everywhere (their end is an event), only their voice is local
 * (lockstep_speech_local.h). A mission's picture on the target monitor (play_cutscene) must run everywhere too: its
 * start is an event the dialogue waits for (lockstep_md_media.h). write_to_logbook and raise_lua_event are not here
 * either (a logbook is in the save; a Lua event can be anything). */
typedef void (*mdp_fn)(void *,void *,void *);
#define MDP_ACTIONS 13u
#define MDP_SLOT 0x18u   /* vtable slot 3: the action's execute */
static const struct {const char *name;uint32_t vtable,execute;} mdp_actions[MDP_ACTIONS]={
    {"show_help",0x2c0f760u,0xb7a1b0u},{"show_help_multi",0x2c0f6e8u,0xb7b1e0u},{"show_help_overlay",0x2c0f710u,0xb7bfb0u},
    {"remove_help_overlay",0x2c0f7d8u,0xb7c290u},{"remove_help",0x2c0f7b0u,0xb7dfe0u},{"show_notification",0x2c0e0c0u,0xbb9ab0u},
    {"open_menu",0x2c0c550u,0xbf4320u},{"set_cockpit_tint",0x2c0b5e0u,0xc08b80u},{"unlock_achievement",0x2c0aaf8u,0xc1e8d0u},
    {"fade_screen",0x2c0a458u,0xc32f10u},{"music",0x2c0abe8u,0xc1db30u},{"play_sound",0x2c0abc0u,0xc1d8e0u},
    {"set_ambient_sound_state",0x2c0ac60u,0xc1e530u}};
static mdp_fn mdp_original[MDP_ACTIONS];
static int mdp_installed[MDP_ACTIONS],mdp_armed;
static volatile LONG64 mdp_runs,mdp_skips[MDP_ACTIONS];
static const char *mdp_why="-";
static unsigned mpp_show_slot(void);   /* lockstep_mission_owners.h */
/* This call is inside an MD frame of a cue another player owns. */
static int mdp_foreign(void) {
    if(!mdp_armed || !stats.active || GetCurrentThreadId()!=ui_thread) return 0;
    const unsigned k=mpp_show_slot();
    return k && k!=stats.slot;
}
/* open_menu and the conversation of now (3 Dec, the wharf action test crew, 2 clients at 150 ms: in every run player 1's
 * hire conversation ended at tick 3,093 on client 2 only, 'Next section: g_cancel', and the clients parted there, with the
 * character near rule and without it; 0.25.1 has it). Scripts::OpenMenuAction (0xbf4320) opening any menu but the
 * conversation's own (its node type +8 not 0x7f0) first cancels a running conversation: with [0x38f0a68] set and the
 * manager [0x38f0a60] not idle (+0x1a0 != 1) it calls ConversationManager::CancelConversation 0x1179b10 (manager, 0)
 * (0xbf457b..0xbf459c) and opens the menu only when that answers 1 (as the menu by name: lockstep_pilot_death.h). Player 2 docked at 3,093: the cue
 * Notifications.Init.OnDocked is slot 2's, its open_menu ran on client 2 alone (the rule above), and so did the cancel of
 * player 1's conversation, simulation state. Here the cancel is decided alike on every client from the menu, the
 * conversation's owner (lockstep_conversation_owner.h; none: slot 1) and the cue's slot k:
 *   - a conversation of another slot than k: the action runs on no client (nobody's conversation is cancelled by
 *     player k's menu; X4's own answer when the cancel fails is not to open the menu);
 *   - a conversation of slot k: client k runs the action (cancel, then menu); every other client cancels it as the
 *     action does (CancelConversation(manager, 0)) and shows nothing;
 *   - no running conversation, the conversation's own menu, a frame nobody owns: as before.
 * Pins: the branch 0xbf4500..0xbf45a5 and the cancel's head; else the menu rule is off (status menu=0) and open_menu
 * runs by the rule above. Status menu=on:kept:cancelled. */
#define MDP_OPEN_MENU 6u
#define MDP_CONV_MENU 0x7f0u
static int mdp_menu_on;
static volatile LONG64 mdp_menu_kept,mdp_menu_cancelled;
/* The manager open_menu would cancel (its branch for this node, a conversation running: lockstep_pilot_death.h), or NULL. */
static unsigned char *mdp_menu_cancels(const void *node) {
    uint32_t type=0;
    if(!read_local((const unsigned char *)node+8,&type,4) || type==MDP_CONV_MENU) return NULL;
    return conv_running(image);
}
/* Help texts of a frame nobody owns (native_gate_help_per_player, ON BY DEFAULT: gate.md_presentation_help(1) after the arm).
 * A frame nobody owns showed its help on every client. X4's help cues are about MD's player, and that is slot 1's
 * entity: md/tutorial_global.xml checks from game time 2400 s on every 11-12 s whether player.ship is within 8 km of a
 * build storage (NearBuildStorage: a hint about docking at a build storage, 15 s) or of a wharf or shipyard
 * (NearShipyardHint: a near-a-wharf hint, two pages, NO timeout: it stays until it is closed). In the Mars wharf
 * runs of 7 Dec both showed on client 2 too, at tick ~6650, player 2 a cluster away: X4's widget system then costs
 * every client 5-6 ms a step (docs/WHARF-PERFORMANCE.md), for as long as the box stays, and on client 2 nobody had a
 * reason to close it. Now the help family (show_help, show_help_multi, show_help_overlay, remove_help_overlay,
 * remove_help) of a frame nobody owns runs on the client of the slot whose call scope is open (a player's own action
 * that MD answers with a hint, notifications.xml's docking refusals), else on slot 1's client; it is skipped
 * elsewhere, as an owned frame's help is (the same actions; what they change is the UI's queue). Status help=on:held. */
#define MDP_HELP_LAST 4u
/* The screen fade of a frame nobody owns follows the same rule since 11 Dec (the 0.26.5.2 hand test): the Terran start's
 * world story (md.Story_HQ_Discovery Ch1_Deliver_Item_End: fade_screen, then the full-screen scene of the Oberth at the
 * gate) is nobody's; its scene went to player 1 alone (lockstep_md_media.h mdv_present), its fade went black on every
 * client. */
#define MDP_FADE 9u
static int mdp_help_on;
static volatile LONG64 mdp_help_held;
static unsigned mdp_help_owner(void) {
    const unsigned s=pstk_scope_slot;
    return s>=1 && s<=PILOT_SLOTS?s:1u;
}
/* ---- what a player's own frame signals (11 Dec, live H1 of 0.26.5.4) ----
 * A frame of a cue slot k owns that signals another cue with signal_cue (MD::SignalCueAction, kind 0x956: the MD
 * scheduler's kind 5, the signalled cue's check a frame of its own afterwards) hands the presentation of that frame to
 * nobody: the signalled cue is in another branch of the script, nobody owns it, and its frame runs outside every scope.
 * md.Story_Hyperion: player 2's sighting call (Hyperion_Sighting_Noise_Cutscene_Started, slot 2's by its place tree)
 * signals Ch1_CreateOffer, whose show_help 833 ("A new story mission is now available in the MISSION OFFERS tab") went to
 * player 1's screen (the help rule above: nobody's frame -> slot 1's client), six times in the H1 run, never to player 2's.
 * In a game of one the player who got the call is the player who reads it. Now such a signal notes the static cue it
 * names (one nobody owns, waiting) with the signalling frame's player (mpp_show_slot), and that cue's next frame,
 * outside every scope, within MDP_SIGNAL_TICKS, presents for that player as a frame of a script shown to it does
 * (lockstep_mission_owners.h MPP_FRAME_SHOWN): its help, notifications, music, lines on that player's client. Presentation
 * only: the frame runs as it did (no scope, the canonical player, no claim), so the listeners it registers (a reset
 * that arms a world trigger again on player.entity) stay player 1's object as before, and every client runs the same.
 * signal_cue_instantly (0x957) needs nothing: its frames run inside the signalling one. The cue is the action's own
 * (X4's 0xcc8920(action +0x28, frame), the first call of Execute, read again here: a cue reference, no RNG). Pins: the
 * vtable slot, the routine (the same pin as lockstep_npc_provenance.h) and its call. Status signals=on/noted/shown. */
#define MDP_SIGNAL_VT 0x2c74ee8u       /* MD::SignalCueAction::vftable */
#define MDP_SIGNAL_EXECUTE 0x1123610u
#define MDP_SIGNAL_EXECUTE_SIZE 615u
#define MDP_SIGNAL_EXECUTE_SHA "bde93a061287442fbea87795c10b3f0be68d246372776caeb8c850dd012fc989"
#define MDP_SIGNAL_TARGET 0xcc8920u    /* the action's cue: (action +0x28, frame), called at Execute +0x21 */
#define MDP_SIGNAL_KIND 0x956u         /* the action's +8: signal_cue */
#define MDP_SIGNAL_TICKS 2u
#define MDP_SIGNAL_WAITING 1u         /* a cue's state +0x180: waiting (lockstep_mission_owners.h MPP_STATE_WAITING) */
#define MDP_SIGNALS 16u
static mdp_fn mdp_signal_original;
static int mdp_signal_installed;
static struct {uint64_t id,tick;unsigned slot;} mdp_signals[MDP_SIGNALS];
static unsigned mdp_signal_count;
static volatile LONG64 mdp_signal_noted,mdp_signal_shown;
static unsigned char *(*mdp_signal_target_test)(void *action,void *frame);   /* tests: in place of X4's lookup */
static uint64_t mpp_static_id(const unsigned char *cue);static uint32_t mpp_cue_state(const unsigned char *cue);   /* lockstep_mission_owners.h */
static unsigned mpp_slot_of(const unsigned char *cue);
static void mdp_signal_note(uint64_t id,unsigned slot) {
    for(unsigned i=0;i<mdp_signal_count;i++) if(mdp_signals[i].id==id) {mdp_signals[i].slot=slot;mdp_signals[i].tick=stats.issued;return;}
    if(mdp_signal_count==MDP_SIGNALS) {memmove(mdp_signals,mdp_signals+1,(MDP_SIGNALS-1)*sizeof(*mdp_signals));--mdp_signal_count;}   /* the oldest goes */
    mdp_signals[mdp_signal_count].id=id;mdp_signals[mdp_signal_count].slot=slot;mdp_signals[mdp_signal_count].tick=stats.issued;++mdp_signal_count;
}
/* A frame of this cue begins outside every scope, nobody's: the player a signal of an owned frame named it for, 0 none
 * (taken: the note goes; a note older than MDP_SIGNAL_TICKS names nobody). */
static unsigned mdp_signal_take(const unsigned char *cue) {
    if(!mdp_signal_count) return 0;
    const uint64_t id=mpp_static_id(cue);
    if(!id) return 0;
    for(unsigned i=0;i<mdp_signal_count;i++) if(mdp_signals[i].id==id) {
        const unsigned slot=stats.issued-mdp_signals[i].tick<=MDP_SIGNAL_TICKS?mdp_signals[i].slot:0u;
        memmove(mdp_signals+i,mdp_signals+i+1,(size_t)(mdp_signal_count-i-1)*sizeof(*mdp_signals));--mdp_signal_count;
        if(slot) InterlockedIncrement64(&mdp_signal_shown);
        return slot;
    }
    return 0;
}
static void mdp_signal_execute(void *action,void *exec,void *frame) {
    if(mdp_armed && stats.active && GetCurrentThreadId()==ui_thread) {
        uint32_t kind=0;const unsigned k=mpp_show_slot();
        if(k && read_local((const unsigned char*)action+8,&kind,4) && kind==MDP_SIGNAL_KIND) {
            unsigned char *cue=NULL;
            __try {cue=mdp_signal_target_test?mdp_signal_target_test(action,frame):
                       ((unsigned char*(*)(void*,void*))(void*)(X4P(MDP_SIGNAL_TARGET)))((unsigned char*)action+0x28,frame);}
            __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {cue=NULL;}
            const uint64_t id=cue?mpp_static_id(cue):0;
            if(id && !mpp_slot_of(cue) && mpp_cue_state(cue)==MDP_SIGNAL_WAITING) {mdp_signal_note(id,k);InterlockedIncrement64(&mdp_signal_noted);}
        }
    }
    mdp_signal_original(action,exec,frame);
}
static int mdp_signal_swap(void *expected,void *value) {
    void **slot=(void **)(X4P(MDP_SIGNAL_VT)+MDP_SLOT);DWORD old,ignored;
    if(!VirtualProtect(slot,8,PAGE_READWRITE,&old)) return 0;
    void *actual=InterlockedCompareExchangePointer((PVOID volatile*)slot,value,expected);
    VirtualProtect(slot,8,old,&ignored);return actual==expected;
}
static int mdp_signal_pins(void) {
    void *now=NULL;int32_t rel=0;
    return read_local(X4P(MDP_SIGNAL_VT)+MDP_SLOT,&now,8) && now==(void*)(X4P(MDP_SIGNAL_EXECUTE)) &&
        hash_ok(X4P(MDP_SIGNAL_EXECUTE),MDP_SIGNAL_EXECUTE_SIZE,MDP_SIGNAL_EXECUTE_SHA) && X4P(MDP_SIGNAL_EXECUTE+0x21u)[0]==0xe8 &&
        read_local(X4P(MDP_SIGNAL_EXECUTE+0x22u),&rel,4) && X4REL(MDP_SIGNAL_EXECUTE+0x26u,rel)==MDP_SIGNAL_TARGET;
}
static void mdp_signal_install(void) {
    mdp_signal_count=0;mdp_signal_noted=mdp_signal_shown=0;
    if(mdp_signal_installed || !mdp_signal_pins()) return;
    mdp_signal_original=(mdp_fn)(X4P(MDP_SIGNAL_EXECUTE));
    if(mdp_signal_swap((void*)mdp_signal_original,(void*)mdp_signal_execute)) mdp_signal_installed=1;
}
static void mdp_signal_uninstall(void) {
    if(mdp_signal_installed && mdp_signal_swap((void*)mdp_signal_execute,(void*)mdp_signal_original)) mdp_signal_installed=0;
    mdp_signal_count=0;
}
static void mdp_run(unsigned i,void *node,void *exec,void *frame) {
    if(i==MDP_OPEN_MENU && mdp_menu_on && mdp_armed && stats.active && GetCurrentThreadId()==ui_thread) {
        const unsigned k=mpp_show_slot();
        unsigned char *manager=k?mdp_menu_cancels(node):NULL;
        if(manager) {
            const unsigned owner=cvo_owner_now()?cvo_owner_now():1u;
            if(owner!=k) {InterlockedIncrement64(&mdp_menu_kept);InterlockedIncrement64(&mdp_skips[i]);return;}
            if(k!=stats.slot) {conv_cancel(image,manager);InterlockedIncrement64(&mdp_menu_cancelled);InterlockedIncrement64(&mdp_skips[i]);return;}
        }
    }
    if(mdp_foreign()) {InterlockedIncrement64(&mdp_skips[i]);return;}
    if((i<=MDP_HELP_LAST || i==MDP_FADE) && mdp_help_on && mdp_armed && stats.active && GetCurrentThreadId()==ui_thread && !mpp_show_slot() &&
       mdp_help_owner()!=stats.slot) {
        InterlockedIncrement64(&mdp_help_held);InterlockedIncrement64(&mdp_skips[i]);return;
    }
    InterlockedIncrement64(&mdp_runs);mdp_original[i](node,exec,frame);
}
#define MDP_WRAP(i) static void mdp_wrap_##i(void *node,void *exec,void *frame) {mdp_run(i,node,exec,frame);}
MDP_WRAP(0) MDP_WRAP(1) MDP_WRAP(2) MDP_WRAP(3) MDP_WRAP(4) MDP_WRAP(5) MDP_WRAP(6) MDP_WRAP(7) MDP_WRAP(8) MDP_WRAP(9) MDP_WRAP(10)
MDP_WRAP(11) MDP_WRAP(12)
static const mdp_fn mdp_wrappers[MDP_ACTIONS]={mdp_wrap_0,mdp_wrap_1,mdp_wrap_2,mdp_wrap_3,mdp_wrap_4,mdp_wrap_5,mdp_wrap_6,mdp_wrap_7,
    mdp_wrap_8,mdp_wrap_9,mdp_wrap_10,mdp_wrap_11,mdp_wrap_12};
static int mdp_slot_swap(unsigned i,void *expected,void *value) {
    void **slot=(void **)(X4P(mdp_actions[i].vtable)+MDP_SLOT);DWORD old,ignored;
    if(!VirtualProtect(slot,8,PAGE_READWRITE,&old)) return 0;
    void *actual=InterlockedCompareExchangePointer((PVOID volatile*)slot,value,expected);
    VirtualProtect(slot,8,old,&ignored);return actual==expected;
}
/* Every slot back that still holds our wrapper; 1 when none of ours is left. */
static int mdp_uninstall(void) {
    int clean=1;
    for(unsigned i=0;i<MDP_ACTIONS;i++) if(mdp_installed[i]) {
        if(mdp_slot_swap(i,(void*)mdp_wrappers[i],(void*)mdp_original[i])) mdp_installed[i]=0;else clean=0;
    }
    return clean;
}
/* gate.md_presentation(1): before the first tick, on the frame thread (MD runs on it: no action is inside a slot now).
 * Every vtable must hold the stock execute of build 9.00; one that does not refuses the whole module and nothing stays. */
static int mdp_arm(void) {
    if(mdp_armed) return 1;
    if(!image || !stats.active) {mdp_why="not_started";return 0;}   /* the gate's start finds the image */
    if(stats.issued || GetCurrentThreadId()!=ui_thread) {mdp_why="late_or_thread";return 0;}
    for(unsigned i=0;i<MDP_ACTIONS;i++) {
        void *now=NULL;
        if(!read_local(X4P(mdp_actions[i].vtable)+MDP_SLOT,&now,8) || now!=(void*)(X4P(mdp_actions[i].execute))) {mdp_why=mdp_actions[i].name;return 0;}
    }
    for(unsigned i=0;i<MDP_ACTIONS;i++) {
        mdp_original[i]=(mdp_fn)(X4P(mdp_actions[i].execute));
        if(!mdp_slot_swap(i,(void*)mdp_original[i],(void*)mdp_wrappers[i])) {mdp_uninstall();mdp_why="swap";return 0;}
        mdp_installed[i]=1;
    }
    mdp_runs=0;memset((void*)mdp_skips,0,sizeof(mdp_skips));mdp_armed=1;mdp_why="-";
    mdp_menu_kept=mdp_menu_cancelled=0;mdp_help_held=0;
    mdp_signal_install();   /* what an owned frame signals (above): off when its pins differ, the rest stays */
    mdp_menu_on=hash_ok(X4P(0xbf4500u),0xa5u,"50719254f93854ed58cc683d48d1b6d107daaec95d89d8c4cd797cf6434c5184") &&
                hash_ok(X4P(CONV_CANCEL),CONV_CANCEL_SIZE,CONV_CANCEL_SHA);
    return 1;
}
/* gate.md_presentation_help(1|0): the help rule above on or off (after the arm). */
static int mdp_help(int on) {
    if(!mdp_armed) return 0;
    mdp_help_on=on?1:0;
    return 1;
}
/* The session's end: the stock functions back in their slots. */
static void mdp_restore(void) {
    mdp_help_on=0;
    if(!mdp_armed) return;
    mdp_signal_uninstall();
    if(!mdp_uninstall()) mdp_why="restore";
    mdp_armed=0;
}
static int mdp_status(char *out,size_t capacity) {
    unsigned installed=0;long long skipped=0;
    for(unsigned i=0;i<MDP_ACTIONS;i++) {installed+=mdp_installed[i]!=0;skipped+=(long long)mdp_skips[i];}
    int n=snprintf(out,capacity,"armed=%d installed=%u/%u ran=%lld skipped=%lld menu=%d:%lld:%lld help=%d:%lld why=%s by=",mdp_armed,installed,
                   MDP_ACTIONS,(long long)mdp_runs,skipped,mdp_menu_on,(long long)mdp_menu_kept,(long long)mdp_menu_cancelled,mdp_help_on,
                   (long long)mdp_help_held,mdp_why);
    for(unsigned i=0;n>0 && (size_t)n<capacity && i<MDP_ACTIONS;i++)
        n+=snprintf(out+n,capacity-(size_t)n,"%s%lld",i?"/":"",(long long)mdp_skips[i]);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," signals=%d/%lld/%lld",mdp_signal_installed,
                                              (long long)mdp_signal_noted,(long long)mdp_signal_shown);
    return n>0 && (size_t)n<capacity?n:0;
}

/* What MD may READ of this client's own screen: nothing (gate.md_menu_state(1), armed in every session before the first
 * tick; restored at the stop).
 *
 * player.isinfullscreenmenu is each PC's own answer: the property evaluator calls 0x8cd710 (is any full-screen menu
 * displayed; the export IsFullscreenMenuDisplayed(true) jumps there too) at 0xcdaa75 and stores its byte. 69 uses in 26
 * stock MD scripts wait or queue while a menu is open: hints, dialogs, the crew's ambient use cases. In a person's session
 * of 11 Nov one client had the map open: md/npc_usecases.xml queued a use case there and started it on the other client,
 * and the runtime IDs were one apart on every tick from 22776 on (read from the logs by the hot-join session:
 * RUNTIME_IDS_CALLER cue=FindUseCaseActors 28 against 27).
 * While a session runs the call is `xor eax,eax`: MD sees no full-screen menu, on every client. What waits for a menu to
 * close does not wait (a hint or an ambient line can come while a map is open). The UI's own callers of 0x8cd710 are not
 * touched. player.isinconversation reads the conversation manager's state, which is the simulation's; player.
 * isinfullscreencutscene (the call right behind this one) reads a cutscene MD itself starts: both stay. */
#define MDM_SITE 0xcdaa75u
#define MDM_PIN 0xcdaa55u   /* 64 bytes around the site: this property's and its neighbours' evaluation */
#define MDM_PIN_SHA "6bff3d2b92c3f1b4ee546d2eae00c355e212004eb0a5f0196d4b9e2e749c5215"
static const unsigned char mdm_stock[5]={0xe8,0x96,0x2c,0xbf,0xff};     /* call 0x8cd710 */
static const unsigned char mdm_patched[5]={0x31,0xc0,0x90,0x90,0x90};   /* xor eax,eax; nop x3 */
static int mdm_armed;
static const char *mdm_why="-";
static int mdm_pin_image(void) {return hash_ok(X4P(MDM_PIN),64,MDM_PIN_SHA);}
static int (*mdm_pin)(void)=mdm_pin_image;   /* tests replace it */
static int mdm_write(const unsigned char *expected,const unsigned char *value) {
    unsigned char *at=X4P(MDM_SITE);DWORD old,ignored;
    if(memcmp(at,expected,5) || !VirtualProtect(at,5,PAGE_EXECUTE_READWRITE,&old)) return 0;
    memcpy(at,value,5);VirtualProtect(at,5,old,&ignored);FlushInstructionCache(GetCurrentProcess(),at,5);return 1;
}
static int mdm_arm(void) {
    if(mdm_armed) return 1;
    if(!image || !stats.active) {mdm_why="not_started";return 0;}   /* the gate's start finds the image */
    if(stats.issued || GetCurrentThreadId()!=ui_thread) {mdm_why="late_or_thread";return 0;}
    if(!mdm_pin()) {mdm_why="pin";return 0;}
    if(!mdm_write(mdm_stock,mdm_patched)) {mdm_why="site";return 0;}
    mdm_armed=1;mdm_why="-";return 1;
}
static void mdm_restore(void) {
    if(!mdm_armed) return;
    if(!mdm_write(mdm_patched,mdm_stock)) mdm_why="restore";
    mdm_armed=0;
}
static int mdm_status(char *out,size_t capacity) {
    /* Before the gate's start there is no image to read the site from (a status asked then crashed two clients, 11 Nov). */
    int n=snprintf(out,capacity,"armed=%d site=%02x%02x why=%s",mdm_armed,image?X4P(MDM_SITE)[0]:0u,image?X4P(MDM_SITE+1)[0]:0u,mdm_why);
    return n>0 && (size_t)n<capacity?n:0;
}
