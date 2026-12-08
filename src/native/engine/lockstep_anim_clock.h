/* An animation sequence goes on at the time its stages ended, the same on every client (native_gate_anim_clock, a session
 * default; Windows gate; stop 249). Report: docs/PLAYTEST.md "Big battles: animated parts on one clock".
 *
 * Seen 26 Nov, the showcase's observe battle (two clients on one PC, player 2 on a Terran destroyer's bridge, player 1's
 * fighter beside it, each player in X4's target view of another ship): the destroyer's turret 0xa317a shot at 2,264 on
 * client 1 alone, the first difference of the run (WEAPON_FIRE_RNG shots=, one key). At 2,256 X4's weapon-mode update
 * picked a target for it on client 1 and none on client 2. The pick's arc check reads the turret's launch frame through
 * its skeleton (slot 0x1ec8 = 0x81c960 -> 0xe22b70), and that frame was not the same on the two clients with every joint
 * at rest: (-2.28, 5.34, 7.27) on client 1, (-2.28, 2.37, 3.75) on client 2 at 2,200, client 2's moving to client 1's over
 * the next fifty ticks. The turret's part animation ran on two timelines. ANIM_SET_ROW (the set-state watch below
 * lockstep_anim_listeners.h): client 1 drew the destroyer from the start (its exterior, 250 m away) and its render pass
 * had moved the turret's sequence on long before; client 2 (on the bridge) never drew it, and the simulation moved it on
 * at 2,256, inside the arc check itself (0x80bfdd -> 0x81ca57 -> 0xe22f12 -> 0x74c37a -> 0x1165440 -> 0x1165ee0).
 *
 * What X4 does [static, 9.00]. A sequence (0x90 bytes) holds its queued stages from a start +0x08; its stage at time t
 * (0x1165ee0, the cached sample every reader of an animated part goes through: aim and arc frames, the nav mesh's gather
 * of fences and doors, the render pass) walks the stages, each its length (+0xa0, a float) after the one before. When t is
 * past all of them it asks the sequence's control unit for the next state (vtable slot 6, the call at 0x1165f96; the
 * SequenceControlUnit's is 0x1169f40), and that sets the state (0x116a1f0 -> 0x1165930) starting at the thread's game time
 * TLS+0x300: when the last stage is over, the next one starts when somebody first looks, not when the last one ended.
 * A client that draws the object samples it every frame and goes on at once; one that does not goes on when the
 * simulation first reads it, so from there on the part's pose (a turret's deploy, a bay door, a fence) runs later there.
 *
 * Here the five bytes at 0x1165f91 (xor r8d,r8d; mov dl,1: the call's arguments, inside one 16-byte block) become a jump
 * to a stub on a page near the image. The stub hands the unit, its slot 6 and the end of the finished stages (xmm1 there:
 * the start plus every stage's length, as the walk summed them) to animc_advance, entered as X4's call would be (the
 * return address 0x1165f99 pushed, no frame of the stub's own), which sets the thread's game time to
 * that end for the call and puts it back. So every client, and every sampler on it, goes on at the time the last stage
 * ended: the time a sampler that looked at every instant would have taken, within a frame. A sampler ahead of the
 * simulation (the render samples at its display time, a step ahead in a predicted frame) does not move a sequence on
 * before the game time (GAME_RVA, the same on every client) has reached its end: the sample keeps the last stage. The
 * part's pose becomes a function of the simulation's time alone. Every control unit goes through the same call (sequences, engine jets, cargo
 * fill, fog, highway, look-at).
 * A client's own samples (27 Nov, showcase take crisis1, run 20261127-135009: the regenerate of player 2's frigate 0xa214c
 * on client 1 alone at 8,631, the navmesh part of the digest apart from 8,641). The clock above makes WHEN a sequence goes
 * on the same everywhere, but not WHO moves it on: the first sampler does, and with it everything the step does on the
 * spot: the set-state serves the listeners waiting for the new state (0x116a1f0 -> 0x1169a90: an AnimationTickedEvent per
 * listener, posted at once). At 8,617 client 2's cache build (U::Component::BuildCache, the publication its cameras ask
 * for) sampled the frigate's docking-bay fence 0xa2152: the sequence went on there, and the listener rule
 * (lockstep_anim_listeners.h) held the post (held 7th count 2, last=8617:7:f41e19606ad467c9), so the fence's
 * DockingBayFenceStateListener kept waiting for a state client 2 had already reached. At 8,629 the simulation's sample (the
 * fence's physics shape, XPhys::Body_UpdateShape 0xbff80 -> 0xc6580 -> GetNodeTransform 0x74c2d0 -> 0x1165440 -> 0x1165ee0)
 * moved it on on client 1 only, which served the listener (ANIM_SERVED_ROW on client 1 alone, frames 116a2d3 116a03b
 * 1165f99 1165481 74c37a c6609 c2efe bffbc) and its handler 0x116e660 asked for the frigate's rebuild (0x75b440, call
 * 0x116e7e1); client 2 had nothing left to move on.
 * So a SequenceControlUnit (slot 6 0x1169f40) with a listener waiting for the state it goes on to (its next state
 * [unit+0x30] against each waiting listener's slot 0x11b0, the first words as 0x1169a90 compares them; listeners waiting for
 * another state do not count: rooms, 27 Nov, player 2's transporter, moved on by its player's own click, has those) does not
 * go on in what a client draws (the render pass, a camera event, a cache build on the stack;
 * animl_local_context; a player's own presentation scope, UI Move, view calls and dispatch are that player's code, as
 * player 1's runs unscoped: rooms, 27 Nov, player 2's transporter menu did not open while the presentation scope was held
 * too): the sample keeps the last stage (as the clock's ahead rule does) and the simulation's next sample
 * moves it on, at the stages' end, on every client in the same tick, and serves its listeners there (local=). A unit
 * without waiting listeners goes on as before: nothing the simulation hears happens at its step, the clock alone makes
 * its pose a function of the game time, and a part only a client draws (a radar dish's loop) keeps moving.
 * A held sample must not leave its answer in the sequence's cache (+0x60 the stage, +0x68 its time; the sample returns the
 * cached stage for a time within 1e-7 of +0x68 without walking): a simulation sample at the same game time later in the
 * tick (a cache build at the frame's own time, a render a step ahead at the next tick's time) would get the held answer
 * and not go on there while a peer that sampled nothing goes on. Both holds set +0x68 to +infinity: no hit and no store
 * (the sample stores only a time above +0x68) until the next set-state, whose stage queue 0x1165930 puts -1 there.
 * 0x1165ee0 is the only reader of +0x68 (the queue the only other writer). The stub hands the sequence (rdi there) too.
 * A unit that hears events (30 Nov, issue 109, the 2-client cut of the showcase take crisis6t, runs cr17/cr17b): a capital's
 * guns fired at 3,415 on client 1 and 3,522 on client 2 (the split at 3,416). Their units (vtable 0x2c80090, made on both
 * clients in the simulation at 1,905) took the stance events alike at 1,937 and 1,945 and stood in a timed state (7ce2...)
 * with no transition an event takes. When its stage ended client 2, which watches the capital, moved them on in what it
 * draws: its cache build at 2,029 (scope 7), the render pass inside its presentation scope at 2,030, while nobody waited
 * on them, so 'any' let it through. The step reached the state c54d... (through ab03..., a transition without conditions),
 * and the set-state's Attach (0x116a060) registered the unit's listener face (+0x10) on the owner for that state's trigger
 * types: 0x86, the stance event 0x80ca10 posts, and 0x1fc (UNIT_ROW sub rows). Client 1 drew six of the eight guns not at
 * all: their units stayed in 7ce2... and registered nothing. At 3,385 the next stance event reached every gun on client 2
 * (e61a..., 7ce2..., ready at 3,522) and one on client 1; client 1's simulation moved 6f203's unit on at 3,398 in the arc
 * check (ready at 3,415). So a step that nobody waits on still changes what the simulation hears: the state a unit is in
 * decides which events it takes. Rule 'events' (local_rule 3) also holds, in what a client draws, the step of a unit whose
 * state machine takes events: a state of its definition ([unit+0x38], {begin, end} of state pointers) has a transition
 * (state +0x30 {begin, end}, 0x90 bytes each) with triggers (+0x58 {begin, end}; none: taken at once) and event types
 * (+0x70 {begin, end}, four bytes each), as Attach registers them (0x116a0b6..0x116a132). The verdict is the definition's
 * and kept per definition. A unit whose machine takes no event (a dish's loop, a jet) goes on as before. What it costs: a
 * part that takes events and that only a client draws stays at the end of its stage there until the simulation samples
 * it (a turret's stance at rest: the end of its last stage).
 * Narrowed to weapons (30 Nov, rooms rmf): held that way, every event-driven part a client draws waited (~120 holds a tick a
 * client): the owners held most were a build module's room, builder ships and production modules near the docked players
 * (saved IDs 1b5db, 89eb7, 69246, 66a0f..), which both clients drew alike, so the holds fixed nothing there, but they moved
 * those parts' steps to the simulation's next sample: the nav mesh gathered other poses from tick 14 and player 2's walk
 * took 64 turns instead of 39. The event types do not tell a gun from a door: every event-driven definition of the mine8
 * cut (m8f, 271 of them, 512 read) lists the same two, 2 and the stance event 0x86. The owner does: the crisis cut's guns
 * (6f1fe..6f207) are turrets. So 'events' holds a unit nobody waits on only when its definition takes events (the verdict
 * above, kept per definition) and its owner ([[unit+8]+0x58], the registry's object of that ID, as Find 0xced70 reads it)
 * is a weapon: U::Weapon, U::Turret, U::MissileTurret, U::MissileLauncher or U::BombLauncher by its primary vtable
 * (ANIMC_WEAPON_VT, RTTI-checked in the native test). Both halves are the same on every client: the definition is asset
 * data, the owner is the same component everywhere. ANIM_CLOCK_DEF_ROW (gate.anim_clock_def_row(i), written at the stop)
 * shows each kept definition: its states, its first state's key, whether it takes events, its first event types, the last
 * owner's class, and the holds (drawn samples of a weapon's unit) and passes (samples of a unit not owned by a weapon).
 * The kept definitions are a hash of 4,096 by address; a hit is checked against the definition's {begin, end} (a freed
 * definition's memory taken by another is read again).
 * And docking bays (5 Dec, rc3 run s15 and its rerun x2, three clients, player 1 standing on foot on station CZF-533's
 * dock): a docking bay's own parts are U::DockingBay units of event-driven definitions too, and the client whose player
 * stands among them draws them close up. In x2 client 1's render and cache build stepped sixteen part units of bay 665ad
 * into their loop state (ANIM_SET_ROW scope 4 and 7, state a785..) where clients 2 and 3 never sampled them; at 10,340 a
 * docking ship's event reached the bay: the fence went f271.. -> 6d18.. (closed) on every client, and on client 1 alone
 * the sixteen units took the event too, in the simulation (scope 0, 5947.. -> 2ee0.. each, through the event dispatch
 * 0x9a1ae4). The s15 split is that kind of difference: client 1 alone ran a docking ship's dock range test otherwise at
 * that station (14,901..14,960, dock_frame +14), its motion apart at the next census. A DockingBay hold (2384e19b1, with the
 * verdict below) removed the difference, but the bay's pulsing pad and rail lights then stood still for the player on the
 * pad (x4 against x5, pictures synced to ticks: moving pixels 83/220/172 -> 3/2/30). So bays (and production modules, whose
 * units client 1 had also stepped alone: 665b7, 665e5) are not held: their units are caught up before each due event their
 * owner gets (animc_catch_up below), and the steps' next-state picks are keyed, so whoever stepped a unit before, every
 * client has it in the same state with the same registrations when the event arrives. Rooms and dock areas stay as they are.
 * x8 (6 Dec): the catch-up still missed some of a bay's units (its fences at 7,640 and 8,780 took the event on client 1
 * alone), so for now a docking bay's and a production module's event-driven units are held again (the lights' cost
 * above) and the catch-up is off; the keyed picks and the verdict below stay.
 * The verdict, corrected (x3, the same run with the bay hold): the sixteen units still took the event on client 1 alone. Their
 * definition's transitions have triggers but list no event type at +0x70, so the verdict read them as taking no event; Attach
 * (0x116a060) registers the unit's face for 0x1fc (TriggerAnimationEvent, the bay's open/close fence trigger) after every
 * state with a triggered transition all the same (0x116a185, 0x116a1a4). A transition with triggers now makes the definition take
 * events, and 0x1fc is among its types.
 * The render pass inside a presentation scope (native_gate_anim_clock_present, its own switch): client k's GameRender::Move
 * runs in its slot's presentation scope (lockstep_pilot_present.h, render_rng_in_slot set around it), where view_ui_scope
 * answers PRESENT and animl_local_context answers 0 (a player's own code: rooms, 27 Nov). Its samples are what client k
 * draws all the same: cr17b's step of 30 Nov at 2,030 (1165f99 < 1165481 < 116d588 < 116d741 < 74f5e6 < 74dc1d < the
 * node update 0x74ff70 the render rows show) ran there. With the switch the holds count it as drawn (context 1); the
 * scope's UI Move and dispatch, where a player's clicks move units on, are not.
 * Not here: the Linux gate (no twin yet: a mixed session leaves this off).
 * Pins (refuse the arming): the sample function with its original site bytes, the control unit's slot 6, the set-state
 * and the stage queue, the four places that take the time. Installed before the snapshot load (CAS of the five bytes);
 * every gate tick checks the site (stop 249, why site_lost); the stop restores by CAS. Status ANIM_CLOCK. */
#define ANIMC_STOP_REASON 249u
#define ANIMC_SAMPLE 0x1165ee0u          /* a sequence's stage at time t (the cached sample) */
#define ANIMC_SAMPLE_SIZE 0x16au
#define ANIMC_SAMPLE_SHA "431c0b83746871eecc329327a4bcb250ef4593ac8e5a79b744b9474304fec8f5"
#define ANIMC_SITE 0x1165f91u            /* xor r8d,r8d; mov dl,1 before call [rax+0x30] at 0x1165f96 */
#define ANIMC_BACK 0x1165f99u            /* after that call: test al,al */
#define ANIMC_PAGE 0x1000u
/* The stub leaves no frame of its own: it pushes the return address X4's own call pushes (0x1165f99, inside the sample
 * function) and jumps to the handler, which returns there. A stack walk from inside the advance (the listeners' serving
 * asks for the scope and the cache build up the stack, lockstep_anim_listeners.h; the view triggers, lockstep_view_points.h)
 * sees exactly X4's frames. bs8 called the handler from the page, and every ANIM_SET_ROW of an advance ended at 0x116a03b;
 * bs9's unwind entry for the page (RtlAddFunctionTable, found by RtlLookupFunctionEntry) did not help
 * RtlCaptureStackBackTrace, which still stopped there (P7, 27 Nov). */
#define ANIMC_STUB_AT 0x20u
static const unsigned char animc_site_original[5]={0x45,0x33,0xc0,0xb2,0x01};
static const struct {unsigned rva,size;const char *sha;} animc_pins_list[]={
    {0x1169f40u,0x11fu,"11c942560e4ed48c37359c5a7ad7a2f1ec93fc2d6e3f84adf0897e0e004626bc"},   /* SequenceControlUnit slot 6 */
    {0x116a1f0u,0xf0u,"da33857741236e436b681519d58ec49f58a6c48f3a9ec4e6b7ff220cf7b9db61"},    /* set-state */
    {0x1165930u,0x130u,"f18898aa0c4f3b552327df91ccb5c146719c394d3c5d1052e9523bde14c5a151"}};  /* the stage queue */
typedef unsigned char (*animc_unit_fn)(void *unit,unsigned char next,void *unused);
#define ANIMC_SEQ_SLOT6 0x1169f40u       /* the SequenceControlUnit's slot 6 (pinned below) */
#define ANIMC_UNIT_WAIT_BEGIN 0x40u      /* a SequenceControlUnit's waiting listeners (lockstep_anim_listeners.h) */
#define ANIMC_UNIT_WAIT_END 0x48u
#define ANIMC_SEQ_CACHED_TIME 0x68u      /* the sequence's cached sample: its time */
#define ANIMC_UNIT_NEXT 0x30u            /* a SequenceControlUnit's next state (slot 6 sets it and clears this) */
#define ANIMC_LISTENER_STATE_SLOT 0x11b0u /* an animation state listener's state (0x1169a90 reads it) */
#define ANIMC_UNIT_DEFINITION 0x38u      /* a SequenceControlUnit's state machine: {begin, end} of state pointers (constructor, 4th argument) */
#define ANIMC_STATE_TRANSITIONS 0x30u    /* a state's transitions {begin, end} (Attach 0x116a089) */
#define ANIMC_TRANSITION 0x90u           /* one transition's size */
#define ANIMC_TRANSITION_TRIGGERS 0x58u  /* its triggers {begin, end}: none, it is taken at once (Attach 0x116a0ba) */
#define ANIMC_TRIGGER_EVENT 0x1fcu       /* the event type Attach registers for every transition with triggers (TriggerAnimationEvent) */
#define ANIMC_TRANSITION_EVENTS 0x70u    /* the event types it registers the unit's face for, four bytes each (Attach 0x116a0cf) */
#define ANIMC_DEFINITIONS 4096u          /* definitions whose verdict is kept (a hash by address) */
#define ANIMC_DEF_TYPES 8u               /* event types a definition's row keeps */
#define ANIMC_SEQ_OWNER 0x58u            /* [unit+8] the sequence, [sequence+0x58] the owner's runtime ID */
#define ANIMC_WEAPONS 5u
/* U::Weapon, U::Turret, U::MissileTurret, U::MissileLauncher, U::BombLauncher: primary vtables (lockstep_join_world.h's SHOOT set) */
static const uint32_t animc_weapon_vt[ANIMC_WEAPONS]={0x2b68278u,0x2b6e910u,0x2b00620u,0x2b02988u,0x2b5fce8u};
/* U::DockingBay and U::ProductionModule: primary vtables, the owners whose units are caught up before an event (below) */
#define ANIMC_DOCK_VT 0x2ad9ca0u
#define ANIMC_PRODUCTION_VT 0x2b2e9c0u
#define ANIMC_UNIT_VT 0x2c80090u          /* U::Animation::SequenceControlUnit's primary vtable */
#define ANIMC_SEQUENCES 0x208u            /* a component's animations: [component+0x208] -> its sequences {begin, end}, 0x90 bytes each (Positional::vfunc622) */
#define ANIMC_SEQUENCE 0x90u
#define ANIMC_SETS 0x30u                  /* [component+0x208]+0x30: the parts' animation sets {begin, end} */
#define ANIMC_SET 0x40u
#define ANIMC_SEQ_UNIT 0x50u              /* a sequence's control unit (the sample's slot 6 call) */
#define ANIMC_SEQ_ASSET 0x48u             /* its animation asset; +0x130 set once loaded (0x1165340, as vfunc622 asks first) */
#define ANIMC_SEQ_LOAD 0x1165340u
#define ANIMC_PICK 0x4759e0u              /* the weighted target pick (Random::I32 0x14ddf70 on the thread's word) */
#define ANIMC_PICK_SITE_A 0x1169ec5u      /* 0x1169dd0's two calls of it, the unit in rdi */
#define ANIMC_PICK_SITE_B 0x1169eefu
#define ANIMC_PICK_STUB_A 0x80u
#define ANIMC_PICK_STUB_B 0xa0u
#define ANIMC_PICK_DOMAIN 0x58344c414e504b31ULL /* "X4LANPK1" */
static unsigned animl_local_context(void);   /* lockstep_anim_listeners.h: what a client draws samples it (render, camera, cache build) */
static int animc_armed,animc_installed;
static const char *animc_why="-",*animc_check_why="-";
static unsigned char *animc_page;
static unsigned char animc_patched[5];
static volatile LONG64 animc_calls,animc_earlier,animc_later,animc_same,animc_native,animc_held,animc_local,animc_local_events,animc_events_passed;
static volatile LONG64 animc_catchups,animc_caught,animc_picks,animc_picks_local;
static volatile LONG64 animc_forwarded,animc_loops_skipped;
static int animc_catch_up_on;   /* the catch-up before due events (below); off while bays and production modules are held */
static unsigned (*animc_local_test)(void);   /* tests: the context */
static int animc_present_render;             /* native_gate_anim_clock_present: the render pass inside a presentation scope is drawn too */
/* What a client draws, for the holds: animl_local_context's (render, camera, cache build), and with the switch the render pass
 * inside a presentation scope (VIEW_UI_PRESENT). 0: the simulation's or a player's own code. */
static unsigned animc_context(void) {
    if(animc_local_test) return animc_local_test();
    const unsigned c=animl_local_context();
    if(c || !animc_present_render || GetCurrentThreadId()!=ui_thread) return c;
    return InterlockedCompareExchange(&pres_open,0,0) && InterlockedCompareExchange(&render_rng_in_slot,0,0)?VIEW_UI_PRESENT:0;
}
/* ANIM_CLOCK_HOLD_ROW (rows only, nothing changed by them): a held sample of a sequence with listeners waiting, the first of
 * each (unit, end) pair: tick, kind (l: what a client draws, a: ahead of the game time), the context, the owner's runtime ID
 * ([[unit+8]+0x58]), the listeners' count and first four classes, eight X4 frames. 4,096 rows a session at most. */
#define ANIMC_HOLD_RING 4096u
#define ANIMC_HOLD_RECENT 64u
typedef struct {uint64_t tick,owner,end_bits;uint32_t kind,context,count,classes[4],frames[8];} animc_hold_row;
static animc_hold_row *animc_hold_ring;static volatile LONG64 animc_hold_rows;
static struct {void *unit;uint64_t end_bits;} animc_hold_recent[ANIMC_HOLD_RECENT];static unsigned animc_hold_next;
static CRITICAL_SECTION animc_hold_lock;static volatile LONG animc_hold_lock_ready;
static int animc_local_rule=1;               /* 1 ('any', the default): a client's own sample of a unit with waiting listeners is held;
                                                 2 ('next', a comparison): only when one waits for the unit's next state; 0 ('ends'): the clock alone;
                                                 3 ('events'): as 'any', and a unit whose state machine takes events is held too */
/* The thread's game time (TLS+0x300), NULL before X4 set the thread up (its +0x10). Tests replace it. */
static double *animc_now_native(void) {
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    unsigned char *block=tls?(unsigned char*)tls[0]:NULL;
    return block && block[0x10]?(double*)(block+0x300):NULL;
}
static double *(*animc_now)(void)=animc_now_native;
/* The simulation's game time (the timer's, GAME_RVA: the same on every client at a tick, whatever thread asks). Tests replace it. */
static double animc_game_native(void) {return *(volatile double*)(X4P(GAME_RVA));}
static double (*animc_game)(void)=animc_game_native;
/* A held sample: the sequence's cached answer is not kept (see above). */
static void animc_uncache(unsigned char *sequence) {
    if(!sequence) return;
    const double never=INFINITY;
    memcpy(sequence+ANIMC_SEQ_CACHED_TIME,&never,8);
}
/* Whether a listener waits for the state the unit goes on to: the unit's next state [unit+0x30] (what slot 6 sets, 0x1169f40)
 * against each waiting listener's state (its slot 0x11b0, as 0x1169a90 compares them: the states' first words). */
typedef const uint64_t *(*animc_listener_state_fn)(void *listener);
static int animc_waits_for_next(void *unit) {
    const unsigned char *next=NULL;void **begin=NULL,**end=NULL;uint64_t want=0;
    if(!read_local((unsigned char*)unit+ANIMC_UNIT_NEXT,&next,8) || !next || !read_local(next,&want,8)) return 0;
    if(!read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_BEGIN,&begin,8) || !read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_END,&end,8) ||
       begin==end || end<begin || end-begin>256) return 0;
    for(void **at=begin;at<end;at++) {
        void *listener=NULL;unsigned char *vt=NULL;animc_listener_state_fn state_of=NULL;uint64_t has=0;
        if(!read_local(at,&listener,8) || !listener || !read_local(listener,&vt,8) || !vt || !read_local(vt+ANIMC_LISTENER_STATE_SLOT,&state_of,8) ||
           !state_of) continue;
        const uint64_t *state=state_of(listener);
        if(state && read_local(state,&has,8) && has==want) return 1;
    }
    return 0;
}
/* A definition the rule 'events' has read: whether its state machine takes events (a transition of one of its states has triggers
 * and event types: the verdict), its first event types, the class of the last owner asked, and the drawn samples held and
 * the samples passed. The definition does not change while it lives; {begin, end} tell a definition from a later one at
 * the same address. */
typedef struct {const unsigned char *definition;const void *begin,*end;uint64_t first_key;uint32_t states,type_count,types[ANIMC_DEF_TYPES],owner_vt;
                int takes;volatile LONG64 holds,passed;} animc_definition_t;
static animc_definition_t animc_definitions[ANIMC_DEFINITIONS];
static uint16_t animc_definition_order[ANIMC_DEFINITIONS];   /* the slots in the order they were filled (the rows) */
static unsigned animc_definition_count;static SRWLOCK animc_definitions_lock=SRWLOCK_INIT;
static unsigned char *(*animc_owner_test)(uint64_t id);      /* tests: in place of the registry */
static unsigned char *rshot_live(uint64_t id);               /* lockstep_render_shots.h: the registry's object of a live runtime ID */
/* Reads a definition into d (d->definition set). 0 unreadable. */
static int animc_definition_read(const unsigned char *definition,animc_definition_t *d) {
    const unsigned char *const *begin=NULL,*const *end=NULL;
    memset(d,0,sizeof(*d));d->definition=definition;
    if(!definition || !read_local(definition,&begin,8) || !read_local(definition+8,&end,8) || end<begin || end-begin>4096) return 0;
    d->begin=begin;d->end=end;
    for(const unsigned char *const *at=begin;at<end;at++) {
        const unsigned char *state=NULL,*first=NULL,*last=NULL;
        if(!read_local(at,&state,8) || !state || !read_local(state+ANIMC_STATE_TRANSITIONS,&first,8) || !read_local(state+ANIMC_STATE_TRANSITIONS+8,&last,8) ||
           last<first || (size_t)(last-first)%ANIMC_TRANSITION || (size_t)(last-first)/ANIMC_TRANSITION>4096) return 0;
        if(at==begin && !read_local(state,&d->first_key,8)) return 0;
        d->states++;
        int immediate=0;   /* a transition without triggers seen in this state (Attach's first one is taken at once) */
        for(const unsigned char *t=first;t<last;t+=ANIMC_TRANSITION) {
            uintptr_t words[4];
            if(!read_local(t+ANIMC_TRANSITION_TRIGGERS,words,16) || !read_local(t+ANIMC_TRANSITION_EVENTS,words+2,16)) return 0;
            if(words[3]<words[2] || (words[3]-words[2])%4 || (words[3]-words[2])/4>256) return 0;
            /* As Attach 0x116a060 walks a state: a transition with triggers registers, and so does every transition without
             * triggers after the state's first such (x7, 5 Dec: bay 665a3's fence closed on client 1 alone at 8,780). */
            if(words[0]==words[1] && !immediate) {immediate=1;continue;}
            d->takes=1;
            /* Attach registers the transition's event types and, for any transition with triggers, 0x1fc (TriggerAnimationEvent,
             * 0x116a185 and 0x116a1a4), also when the transition lists no type of its own (the docking bays note above). */
            for(uintptr_t y=words[2];y<=words[3];y+=4) {
                uint32_t type=ANIMC_TRIGGER_EVENT;
                if(y<words[3] && !read_local((const void*)y,&type,4)) return 0;
                unsigned i=0;while(i<d->type_count && i<ANIMC_DEF_TYPES && d->types[i]!=type) i++;
                if(i==d->type_count) {if(d->type_count<ANIMC_DEF_TYPES) d->types[d->type_count]=type;d->type_count++;}
            }
        }
    }
    return 1;
}
static unsigned animc_definition_slot(const unsigned char *definition) {
    return (unsigned)((((uint64_t)(uintptr_t)definition>>4)*0x9e3779b97f4a7c15ULL)>>52)&(ANIMC_DEFINITIONS-1u);
}
/* The kept entry of a unit's definition (read and kept on the first ask, read again when {begin, end} moved), NULL unreadable
 * or the table full (then *spare holds the reading). */
static animc_definition_t *animc_definition_entry(const void *unit,animc_definition_t *spare) {
    const unsigned char *definition=NULL;const void *now[2];
    if(!unit || !read_local((const unsigned char*)unit+ANIMC_UNIT_DEFINITION,&definition,8) || !definition || !read_local(definition,now,16)) return NULL;
    const unsigned home=animc_definition_slot(definition);
    AcquireSRWLockShared(&animc_definitions_lock);
    for(unsigned n=0,i=home;n<ANIMC_DEFINITIONS;n++,i=(i+1u)&(ANIMC_DEFINITIONS-1u)) {
        animc_definition_t *d=&animc_definitions[i];
        if(!d->definition) break;
        if(d->definition==definition) {
            const int same=d->begin==now[0] && d->end==now[1];
            ReleaseSRWLockShared(&animc_definitions_lock);
            if(same) return d;
            animc_definition_t read;   /* another definition at a freed one's address: read again, its counts from zero */
            if(!animc_definition_read(definition,&read)) return NULL;
            AcquireSRWLockExclusive(&animc_definitions_lock);
            if(d->definition==definition) *d=read;
            ReleaseSRWLockExclusive(&animc_definitions_lock);
            return d;
        }
    }
    ReleaseSRWLockShared(&animc_definitions_lock);
    if(!animc_definition_read(definition,spare)) return NULL;
    animc_definition_t *kept=NULL;
    AcquireSRWLockExclusive(&animc_definitions_lock);
    for(unsigned n=0,i=home;n<ANIMC_DEFINITIONS;n++,i=(i+1u)&(ANIMC_DEFINITIONS-1u)) {
        animc_definition_t *d=&animc_definitions[i];
        if(d->definition==definition) {kept=d;break;}   /* another thread kept it meanwhile */
        if(!d->definition) {
            if(animc_definition_count<ANIMC_DEFINITIONS-ANIMC_DEFINITIONS/8u) {*d=*spare;animc_definition_order[animc_definition_count++]=(uint16_t)i;kept=d;}
            break;
        }
    }
    ReleaseSRWLockExclusive(&animc_definitions_lock);
    return kept?kept:spare;
}
/* The primary vtable (an RVA) of a unit's owner, 0 none or not readable. */
static uint32_t animc_owner_vt(const void *unit) {
    unsigned char *sequence=NULL,*object=NULL;uint64_t id=0;uintptr_t vt=0;
    if(!unit || !read_local((const unsigned char*)unit+8,&sequence,8) || !sequence || !read_local(sequence+ANIMC_SEQ_OWNER,&id,8) || !id) return 0;
    object=animc_owner_test?animc_owner_test(id):rshot_live(id);
    if(!object || !read_local(object,&vt,8) || vt<(uintptr_t)image || X4R(vt)>=0x6fa9000u) return 0;
    return (uint32_t)(X4R(vt));
}
static int animc_weapon_class(uint32_t vt) {
    for(unsigned i=0;i<ANIMC_WEAPONS;i++) if(vt==animc_weapon_vt[i]) return 1;
    return 0;
}
/* The owners 'events' holds: a weapon, or a docking bay. */
/* The owners 'events' holds: a weapon, a docking bay, a production module (the docking bays note above: the catch-up below
 * did not yet reach every unit of a bay in x8, so the holds stay until it does; the catch-up is off: animc_catch_up_on). */
static int animc_held_class(uint32_t vt) {return animc_weapon_class(vt) || vt==ANIMC_DOCK_VT || vt==ANIMC_PRODUCTION_VT;}
/* Whether 'events' holds a unit nobody waits on: its definition takes events and its owner is a weapon or a docking bay.
 * *entry: the kept definition (for its hold count), NULL when not kept. A unit of an event-driven definition with another
 * owner counts as passed. */
static int animc_event_driven(const void *unit,animc_definition_t **entry) {
    animc_definition_t spare,*d=animc_definition_entry(unit,&spare);
    if(entry) *entry=d && d!=&spare?d:NULL;
    if(!d || !d->takes) return 0;
    const uint32_t vt=animc_owner_vt(unit);
    if(d!=&spare) d->owner_vt=vt;
    if(animc_held_class(vt)) return 1;
    if(d!=&spare) InterlockedIncrement64(&d->passed);
    InterlockedIncrement64(&animc_events_passed);
    return 0;
}
/* A SequenceControlUnit with listeners waiting, sampled by what a client draws: it does not go on there (rule 'any').
 * Rule 'next' (a comparison only) holds it only when a listener waits for the unit's next state: not enough, a state
 * with an unconditional transition goes on at once in the same set-state (0x116a060 -> 0x1169dd0 -> slot 6), so the
 * listener of the state after it is served in what the client draws (takes cap0 and cap2, 28 Nov, ANIM_LISTENERS held
 * 7th count 4 and 10 on one client, local=0); a transition also posts the state's events (0x999120) and may draw a
 * weighted target (0x4759e0 -> 0x14ddf70). */
static int animc_local_hold(void *unit,uint64_t fn,animc_definition_t **held) {
    if(held) *held=NULL;
    if(!animc_local_rule || !unit || fn!=(uint64_t)(uintptr_t)(X4P(ANIMC_SEQ_SLOT6))) return 0;
    int why=1;
    if(animc_local_rule==2) {if(!animc_waits_for_next(unit)) return 0;}
    else {
        void *begin=NULL,*end=NULL;
        if(!read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_BEGIN,&begin,8) || !read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_END,&end,8) ||
           begin==end) {
            if(animc_local_rule!=3 || !animc_event_driven(unit,held)) return 0;
            why=2;   /* 'events': nobody waits, but the state it goes on to decides which events it takes */
        }
    }
    return animc_context()!=0?why:0;
}
/* A held sample's row (see ANIM_CLOCK_HOLD_ROW). Listeners are read only when they wait. */
static void animc_hold_note(void *unit,uint64_t fn,uint64_t end_bits,unsigned kind,unsigned context) {
    if(!animc_hold_ring || !unit || fn!=(uint64_t)(uintptr_t)(X4P(ANIMC_SEQ_SLOT6))) return;
    void **begin=NULL,**end=NULL;
    if(!read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_BEGIN,&begin,8) || !read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_END,&end,8) ||
       (begin==end && kind!='e') || end<begin) return;   /* 'e': an event-driven unit nobody waits on (rule 'events') */
    if(InterlockedCompareExchange64(&animc_hold_rows,0,0)>=(LONG64)ANIMC_HOLD_RING || !InterlockedCompareExchange(&animc_hold_lock_ready,0,0)) return;
    EnterCriticalSection(&animc_hold_lock);
    for(unsigned i=0;i<ANIMC_HOLD_RECENT;i++) if(animc_hold_recent[i].unit==unit && animc_hold_recent[i].end_bits==end_bits) {LeaveCriticalSection(&animc_hold_lock);return;}
    animc_hold_recent[animc_hold_next].unit=unit;animc_hold_recent[animc_hold_next].end_bits=end_bits;animc_hold_next=(animc_hold_next+1u)%ANIMC_HOLD_RECENT;
    LeaveCriticalSection(&animc_hold_lock);
    animc_hold_row r;memset(&r,0,sizeof(r));
    r.tick=*(volatile uint64_t*)&stats.issued;r.kind=kind;r.context=context;r.end_bits=end_bits;
    unsigned char *timeline=NULL;if(read_local((unsigned char*)unit+8,&timeline,8) && timeline) read_local(timeline+0x58,&r.owner,8);
    r.count=(uint32_t)(end-begin);
    for(unsigned i=0;i<4 && begin+i<end;i++) {
        void *listener=NULL;uintptr_t vt=0;
        if(read_local(begin+i,&listener,8) && listener && read_local(listener,&vt,8) && vt>=(uintptr_t)image && vt<(uintptr_t)X4P(0x6fa9000u))
            r.classes[i]=(uint32_t)(X4R(vt));
    }
    void *frames[24];const USHORT got=unwind_capture(0,24,frames,NULL);
    for(USHORT i=0,k=0;i<got && k<8;i++) {const uintptr_t f=(uintptr_t)frames[i];if(f>=(uintptr_t)image && f<(uintptr_t)X4P(0x6fa9000u)) r.frames[k++]=(uint32_t)(X4R(f));}
    const LONG64 at=InterlockedIncrement64(&animc_hold_rows)-1;
    if(at<(LONG64)ANIMC_HOLD_RING) animc_hold_ring[at]=r;
}
/* A sequence at rest (native_gate_anim_clock_rest, every client alike; default off until proven). Most sequences asked have
 * played their last stage and have no next state (a SequenceControlUnit with [unit+0x30] NULL): X4's slot 6 answers 0 and does
 * nothing (0x1169f40), and every sampler asks again every step, with the rules above worked out for each (6 Dec, stack samples:
 * 0.6 ms of a step under this call in the Move walk with three players). Here such a sample is answered 0 at once, and its answer
 * is not kept in the sequence's cache, as a held sample's is not, whoever samples: so which client drew the part before makes
 * no difference to the simulation's next sample. That is the one change: a state queued later in the same step by an event is
 * gone on to at the next sample of that step, not of the step after, on every client alike. */
static int animc_rest;
static volatile LONG64 animc_rests;
/* The stub's target, on whatever thread samples: the unit's slot 6 with the thread's game time at the end of the finished
 * stages for the call. Returns the slot's answer in al. sequence: the sampled sequence (the sample's rdi). */
static uint64_t animc_advance(void *unit,unsigned char *sequence,uint64_t fn,uint64_t end_bits) {
    const animc_unit_fn next=(animc_unit_fn)(uintptr_t)fn;
    double end;memcpy(&end,&end_bits,8);
    double *now=animc_installed?animc_now():NULL;
    InterlockedIncrement64(&animc_calls);
    if(!now || !isfinite(end)) {InterlockedIncrement64(&animc_native);return next(unit,1,NULL);}
    /* X4 was about to call the unit's slot 6, which reads this word first. */
    if(animc_rest && fn==(uint64_t)(uintptr_t)(X4P(ANIMC_SEQ_SLOT6)) && !*(void*volatile*)((unsigned char*)unit+ANIMC_UNIT_NEXT)) {
        InterlockedIncrement64(&animc_rests);animc_uncache(sequence);return 0;
    }
    /* A sampler ahead of the simulation (the render's display time, a prediction): the sequence is not over yet for the
     * simulation, so it does not go on; the sample shows its last stage, and the first sample once the game time has
     * reached the end goes on, at the end. */
    const double game=animc_game();
    if(isfinite(game) && end>game) {InterlockedIncrement64(&animc_held);animc_uncache(sequence);animc_hold_note(unit,fn,end_bits,'a',0);return 0;}
    /* Listeners wait on it, or (rule 'events') its state machine takes events, and this is a client's own sample: the
     * simulation's sample goes on, on every client. */
    animc_definition_t *d=NULL;
    const int local=animc_local_hold(unit,fn,&d);
    if(local) {
        InterlockedIncrement64(&animc_local);
        if(local==2) {InterlockedIncrement64(&animc_local_events);if(d) InterlockedIncrement64(&d->holds);}
        animc_uncache(sequence);
        if(animc_hold_ring) animc_hold_note(unit,fn,end_bits,local==2?'e':'l',animc_context());
        return 0;
    }
    const double saved=*now;
    if(end==saved) {InterlockedIncrement64(&animc_same);return next(unit,1,NULL);}
    InterlockedIncrement64(end<saved?&animc_earlier:&animc_later);
    unsigned char r=0;
    __try {*now=end;r=next(unit,1,NULL);}
    __finally {*now=saved;}
    return r;
}
static uint64_t (*animc_key_test)(uint64_t id,unsigned *klass);   /* tests: in place of the world identities */
/* The owner's portable key and the sequence's index among the owner's sequences (0xffff: not found) of a unit. 0 no key. */
static uint64_t animc_unit_key(const void *unit,unsigned *klass,unsigned *index) {
    unsigned char *sequence=NULL,*object=NULL,*vec=NULL,*begin=NULL,*end=NULL;uint64_t id=0;
    *klass=WORLD_KEY_NONE;*index=0xffffu;
    if(!unit || !read_local((const unsigned char*)unit+8,&sequence,8) || !sequence || !read_local(sequence+ANIMC_SEQ_OWNER,&id,8) || !id) return 0;
    object=animc_owner_test?animc_owner_test(id):rshot_live(id);
    if(object && read_local(object+ANIMC_SEQUENCES,&vec,8) && vec && read_local(vec,&begin,8) && read_local(vec+8,&end,8) &&
       sequence>=begin && sequence<end && (size_t)(sequence-begin)%ANIMC_SEQUENCE==0) *index=(unsigned)((size_t)(sequence-begin)/ANIMC_SEQUENCE);
    return animc_key_test?animc_key_test(id,klass):world_identity_key(id,klass);
}
/* The weighted pick of a unit's next state, keyed (both calls of 0x1169dd0, wherever the step runs: the simulation, a catch-up,
 * a client's render): the thread's word is the seed of (site, the owner's key, the sequence's index, the game time of the step,
 * which the clock above sets to the stages' end) for the call and put back after, so the pick is the same on every client and
 * no other draw of the thread moves. A unit whose owner has no portable key draws natively (counted). */
typedef void *(*animc_pick_fn)(void *targets);
static void *(*animc_pick_native_test)(void *targets);   /* tests: in place of X4's pick */
static void *animc_pick(void *targets,void *unit,unsigned site) {
    const animc_pick_fn native=animc_pick_native_test?(animc_pick_fn)animc_pick_native_test:(animc_pick_fn)(void*)(X4P(ANIMC_PICK));
    InterlockedIncrement64(&animc_picks);
    unsigned klass,index;const uint64_t key=animc_unit_key(unit,&klass,&index);
    uint64_t *word=event_rng_word();double *now=animc_now();
    if(!key || klass==WORLD_KEY_NONE || !word || !now) {InterlockedIncrement64(&animc_picks_local);return native(targets);}
    uint64_t bits;memcpy(&bits,now,8);
    const uint64_t saved=*word;void *r=NULL;
    __try {*word=lockstep_seed(ANIMC_PICK_DOMAIN,site,key,klass,index,bits);r=native(targets);}
    __finally {*word=saved;}
    return r;
}
static void *animc_pick_a(void *targets,void *unit) {return animc_pick(targets,unit,1);}
static void *animc_pick_b(void *targets,void *unit) {return animc_pick(targets,unit,2);}
/* Catch-up (x4 / x5 of 5 Dec, the display cost of holding a bay's parts): a client's render may step a docking bay's or a
 * production module's event-driven units, which no other client samples, and the state a unit is in decides which events
 * it takes (Attach registers the unit's face on its owner). So before a due event is delivered to such an owner (the event
 * order's delivery, lockstep_event_order.h), every client samples each of the owner's event-driven SequenceControlUnits at
 * the game time in the simulation (the sample 0x1165ee0, the asset loaded first as Positional::vfunc622 does): each unit is
 * then in its clock state with that state's registrations on every client when the event arrives, whoever stepped it
 * before, and a client's render steps them freely again (the parts keep moving on screen). The steps' picks are keyed
 * (above). Not covered: an event posted for immediate delivery (PostEvent 0x99a3f0 dispatching at once, 0x99a4e8), which
 * skips the due-event batch; PostEvent is pinned whole by other modules (view events, the join), so no site of it is ours.
 * The anim watch's rows tell such a delivery by its frames (0x99a4ed instead of 0x99c3d6). */
/* An object's primary vtable as a 9.00 RVA, 0 none. Tests replace it. */
static uint32_t animc_class_native(const void *object) {
    uintptr_t vt=0;
    if(!object || !read_local(object,&vt,8) || vt<(uintptr_t)image || X4R(vt)>=0x6fa9000u) return 0;
    return (uint32_t)(X4R(vt));
}
static uint32_t (*animc_class)(const void *object)=animc_class_native;
typedef void *(*animc_sample_fn)(void *sequence,double t);
typedef int (*animc_load_fn)(void *sequence);
static void (*animc_sample_test)(void *sequence,double t);   /* tests: in place of X4's sample */
/* Self-loop fast-forward (x7, 5 Dec: client 2, which had not drawn the bay, caught its loop units up through ~6,500 set-states
 * in one tick, the step from ~29 to ~60 ms). A unit whose state's only transition, taken at once and without a draw (pick
 * mode 0..2 or total weight 1), leads back to the state itself (the pending next state [unit+0x30] is the current one
 * [unit+0x28]) and on which no listener waits only repeats that state: every native step sets the sequence's start to the end
 * of its stages (the stage queue 0x1165930 consumes them and assigns the time, which the clock makes that end), and the
 * set-state re-registers the same face for the same types. So the iterations wholly before t are skipped: the start is moved
 * by the same additions the sample makes (each stage's float length added to a double, in queue order), to the start of the
 * iteration t falls in, and the cached stage is dropped (+0x68 -1, +0x70 0, as the queue does). The sample then steps as
 * natively from there. A client that drew the unit is already there (nothing to skip); the result is the same double on
 * every client. Native when anything of it is unreadable or unusual (no stages, a zero length, more than 64 stages). */
static void animc_fast_forward(unsigned char *sequence,void *unit,double t) {
    unsigned char *cur=NULL,*next=NULL,*first=NULL,*last=NULL;void *wb=NULL,*we=NULL;uintptr_t trig[2]={0,0};int32_t pick[2]={0,0};
    if(!read_local((unsigned char*)unit+0x28,&cur,8) || !cur || !read_local((unsigned char*)unit+ANIMC_UNIT_NEXT,&next,8) || next!=cur) return;
    if(!read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_BEGIN,&wb,8) || !read_local((unsigned char*)unit+ANIMC_UNIT_WAIT_END,&we,8) || wb!=we) return;
    if(!read_local(cur+ANIMC_STATE_TRANSITIONS,&first,8) || !read_local(cur+ANIMC_STATE_TRANSITIONS+8,&last,8) || last-first!=ANIMC_TRANSITION) return;
    if(!read_local(first+ANIMC_TRANSITION_TRIGGERS,trig,16) || trig[0]!=trig[1] || !read_local(first+0x40,pick,8)) return;
    if(!(pick[0]>=0 && pick[0]<=2) && pick[1]>1) return;   /* a weighted pick that draws */
    int64_t count=0,inline_mode=0;double start=0;
    if(!read_local(sequence+8,&start,8) || !read_local(sequence+0x38,&count,8) || !read_local(sequence+0x30,&inline_mode,8) ||
       count<1 || count>64 || !isfinite(start) || !(start<=t)) return;
    unsigned char *const *stages=NULL;
    if(inline_mode==4) stages=(unsigned char *const *)(sequence+0x10);else if(!read_local(sequence+0x10,&stages,8) || !stages) return;
    float len[64];
    for(int64_t i=0;i<count;i++) {unsigned char *stage=NULL;if(!read_local(&stages[i],&stage,8) || !stage || !read_local(stage+0xa0,&len[i],4) || !(len[i]>0.0f)) return;}
    uint64_t n=0;double s=start;
    for(;;) {
        double e=s;for(int64_t i=0;i<count;i++) e=(double)len[i]+e;
        if(!(e<=t) || !(e>s)) break;
        s=e;if(++n>=10000000u) return;
    }
    if(n<2) return;   /* one step: as natively */
    const double cached=-1.0;const uint64_t zero=0;
    memcpy(sequence+8,&s,8);memcpy(sequence+ANIMC_SEQ_CACHED_TIME,&cached,8);memcpy(sequence+0x70,&zero,8);
    InterlockedIncrement64(&animc_forwarded);InterlockedExchangeAdd64(&animc_loops_skipped,(LONG64)n);
}
/* One vector of sequences {begin, end} (0x90 bytes each): each event-driven SequenceControlUnit sampled at t. */
static void animc_catch_up_vector(const unsigned char *at,double t) {
    unsigned char *begin=NULL,*end=NULL;
    if(!read_local(at,&begin,8) || !read_local(at+8,&end,8) || !begin || end<=begin || (size_t)(end-begin)%ANIMC_SEQUENCE ||
       (size_t)(end-begin)/ANIMC_SEQUENCE>256) return;
    for(unsigned char *sequence=begin;sequence<end;sequence+=ANIMC_SEQUENCE) {
        void *unit=NULL;unsigned char *asset=NULL,loaded=0;
        if(!read_local(sequence+ANIMC_SEQ_UNIT,&unit,8) || !unit || animc_class(unit)!=ANIMC_UNIT_VT) continue;
        animc_definition_t spare,*d=animc_definition_entry(unit,&spare);
        if(!d || !d->takes) continue;
        if(animc_sample_test) {animc_sample_test(sequence,t);InterlockedIncrement64(&animc_caught);continue;}
        if(!read_local(sequence+ANIMC_SEQ_ASSET,&asset,8) || !asset || !read_local(asset+0x130,&loaded,1)) continue;
        if(!loaded) ((animc_load_fn)(void*)(X4P(ANIMC_SEQ_LOAD)))(sequence);
        animc_fast_forward(sequence,unit,t);
        ((animc_sample_fn)(void*)(X4P(ANIMC_SAMPLE)))(sequence,t);
        InterlockedIncrement64(&animc_caught);
    }
}
static void animc_catch_up(void *source) {
    if(!animc_installed || animc_local_rule!=3 || !source || !stats.issued || animc_context()) return;
    const uint32_t cls=animc_class(source);
    if(cls!=ANIMC_DOCK_VT && cls!=ANIMC_PRODUCTION_VT) return;
    unsigned char *animations=NULL,*sets=NULL,*sets_end=NULL;
    if(!read_local((unsigned char*)source+ANIMC_SEQUENCES,&animations,8) || !animations) return;
    double *now=animc_now();if(!now) return;
    const double t=*now;
    InterlockedIncrement64(&animc_catchups);
    animc_catch_up_vector(animations,t);   /* the component's own sequences (Positional::vfunc622) */
    /* its parts' animation sets ([animations+0x30], 0x40 bytes each, on when +0x30 bit 0; sequences at +0 and +0x18: the
     * lights' colour and intensity, 0x116d670 / 0x116d4f0 from the light updates 0x74dc60, 0x74e360) */
    if(!read_local(animations+ANIMC_SETS,&sets,8) || !read_local(animations+ANIMC_SETS+8,&sets_end,8) || !sets || sets_end<=sets ||
       (size_t)(sets_end-sets)%ANIMC_SET || (size_t)(sets_end-sets)/ANIMC_SET>256) return;
    for(unsigned char *set=sets;set<sets_end;set+=ANIMC_SET) {
        unsigned char on=0;
        if(!read_local(set+0x30,&on,1) || !(on&1)) continue;
        animc_catch_up_vector(set,t);animc_catch_up_vector(set+0x18,t);
    }
}
/* mov rdx,rdi; mov rax,handler; jmp rax (15 bytes): a pick call's stub, the unit as the handler's second argument. */
static unsigned animc_write_pick_stub(unsigned char *p,const void *handler) {
    unsigned n=0;p[n++]=0x48;p[n++]=0x89;p[n++]=0xfa;p[n++]=0x48;p[n++]=0xb8;memcpy(p+n,&handler,8);n+=8;p[n++]=0xff;p[n++]=0xe0;return n;
}
static unsigned char animc_pick_original[2][5],animc_pick_patched[2][5];
static const unsigned animc_pick_sites[2]={ANIMC_PICK_SITE_A,ANIMC_PICK_SITE_B};
/* A pick site's call as X4 has it: e8 rel32 to the pick (mapped). */
static int animc_pick_site_native(unsigned i,unsigned char out[5]) {
    const int32_t rel=(int32_t)((intptr_t)(X4P(ANIMC_PICK))-(intptr_t)(X4P(animc_pick_sites[i])+5));
    out[0]=0xe8;memcpy(out+1,&rel,4);
    /* the unit stays in rdi from 0x1169ded (mov rdi,rcx) through both calls */
    static const unsigned char keep[3]={0x48,0x8b,0xf9};unsigned char held[3];
    unsigned char now[5];return read_local(X4P(animc_pick_sites[i]),now,5) && !memcmp(now,out,5) &&
        read_local(X4P(0x1169dedu),held,3) && !memcmp(held,keep,3);
}
/* movq r9,xmm1; mov r8,[rax+0x30]; mov rdx,rdi; mov r10,back; push r10; mov rax,animc_advance; jmp rax (36 bytes, no frame) */
static unsigned animc_write_stub(unsigned char *p,const void *handler,const void *back) {
    static const unsigned char head[12]={0x66,0x49,0x0f,0x7e,0xc9, 0x4c,0x8b,0x40,0x30, 0x48,0x89,0xfa};
    unsigned n=0;
    memcpy(p+n,head,sizeof(head));n+=sizeof(head);
    p[n++]=0x49;p[n++]=0xba;memcpy(p+n,&back,8);n+=8;
    p[n++]=0x41;p[n++]=0x52;
    p[n++]=0x48;p[n++]=0xb8;memcpy(p+n,&handler,8);n+=8;
    p[n++]=0xff;p[n++]=0xe0;
    return n;
}
static int animc_pins(void) {
    unsigned char copy[ANIMC_SAMPLE_SIZE];
    if(!read_local(X4P(ANIMC_SAMPLE),copy,sizeof(copy))) {pin_failed_rva=ANIMC_SAMPLE;return 0;}
    if(memcmp(copy+(ANIMC_SITE-ANIMC_SAMPLE),animc_site_original,sizeof(animc_site_original))) {pin_failed_rva=ANIMC_SITE;return 0;}
    if(!hash_ok(copy,sizeof(copy),ANIMC_SAMPLE_SHA)) {pin_failed_rva=ANIMC_SAMPLE;return 0;}
    for(unsigned i=0;i<sizeof(animc_pins_list)/sizeof(*animc_pins_list);i++)
        if(!hash_ok(X4P(animc_pins_list[i].rva),animc_pins_list[i].size,animc_pins_list[i].sha)) {pin_failed_rva=animc_pins_list[i].rva;return 0;}
    /* the five bytes and the call after them lie in one 16-byte block */
    if(((ANIMC_SITE+4u)&~15u)!=(ANIMC_SITE&~15u)) {pin_failed_rva=ANIMC_SITE;return 0;}
    return 1;
}
static unsigned char *animc_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(ANIMC_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),ANIMC_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(ANIMC_SITE)+5);
            if(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* The stub and the site (CAS of the five bytes). 0 refused, nothing written at the site. */
static int animc_install(void) {
    if(animc_installed) return 1;
    if(!animc_page) animc_page=animc_alloc_page();
    if(!animc_page) {animc_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(animc_page,ANIMC_PAGE,PAGE_READWRITE,&old)) {animc_why="page";return 0;}
    memset(animc_page,0xcc,0x200);animc_write_stub(animc_page+ANIMC_STUB_AT,(const void*)animc_advance,X4P(ANIMC_BACK));
    animc_write_pick_stub(animc_page+ANIMC_PICK_STUB_A,(const void*)animc_pick_a);animc_write_pick_stub(animc_page+ANIMC_PICK_STUB_B,(const void*)animc_pick_b);
    if(!VirtualProtect(animc_page,ANIMC_PAGE,PAGE_EXECUTE_READ,&ignored)) {animc_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),animc_page,ANIMC_PAGE);
    const int32_t rel=(int32_t)((intptr_t)(animc_page+ANIMC_STUB_AT)-(intptr_t)(X4P(ANIMC_SITE)+5));
    animc_patched[0]=0xe9;memcpy(animc_patched+1,&rel,4);
    for(unsigned i=0;i<2;i++) {
        if(!animc_pick_site_native(i,animc_pick_original[i])) {animc_why="pick_site";return 0;}
        const int32_t prel=(int32_t)((intptr_t)(animc_page+(i?ANIMC_PICK_STUB_B:ANIMC_PICK_STUB_A))-(intptr_t)(X4P(animc_pick_sites[i])+5));
        animc_pick_patched[i][0]=0xe8;memcpy(animc_pick_patched[i]+1,&prel,4);
    }
    /* The picks first (keyed wherever the step runs), then the clock's site. */
    for(unsigned i=0;i<2;i++) if(!view_cas_bytes(animc_pick_sites[i],animc_pick_original[i],animc_pick_patched[i],5)) {
        for(unsigned j=0;j<i;j++) (void)view_cas_bytes(animc_pick_sites[j],animc_pick_patched[j],animc_pick_original[j],5);
        animc_why="pick_site";return 0;
    }
    animc_installed=1;   /* before the site: a sample that reaches the stub already takes the end */
    if(!view_cas_bytes(ANIMC_SITE,animc_site_original,animc_patched,5)) {
        for(unsigned j=0;j<2;j++) (void)view_cas_bytes(animc_pick_sites[j],animc_pick_patched[j],animc_pick_original[j],5);
        animc_installed=0;animc_why="site";return 0;
    }
    if(animc_local_rule==3 && animc_catch_up_on) event_order_catch_up=animc_catch_up;
    return 1;
}
static void animc_uninstall(void) {
    if(!animc_installed) return;
    if(!view_cas_bytes(ANIMC_SITE,animc_patched,animc_site_original,5)) {animc_why="restore";return;}
    for(unsigned j=0;j<2;j++) if(!view_cas_bytes(animc_pick_sites[j],animc_pick_patched[j],animc_pick_original[j],5)) animc_why="restore";
    if(event_order_catch_up==animc_catch_up) event_order_catch_up=NULL;
    animc_installed=0;   /* the stub stays on its page: a thread inside it finishes there */
}
/* Every gate tick (lockstep_gate.c, stop 249). */
static int animc_check(void) {
    if(!animc_installed) return 1;
    unsigned char now[5];
    for(unsigned i=0;i<2;i++)
        if(!read_local(X4P(animc_pick_sites[i]),now,5) || memcmp(now,animc_pick_patched[i],5)) {if(!strcmp(animc_check_why,"-")) animc_check_why="pick_lost";return 0;}
    if(read_local(X4P(ANIMC_SITE),now,5) && !memcmp(now,animc_patched,5)) return 1;
    if(!strcmp(animc_check_why,"-")) animc_check_why="site_lost";
    return 0;
}
/* gate.anim_clock([rule]): before the snapshot load and the first admitted frame, on the UI thread; 1 armed. local_rule 1 (the
 * default, 'any') holds a client's own sample of a unit with waiting listeners, 2 ('next') only of one with a listener
 * waiting for its next state, 3 ('events') as 1 and of a unit whose state machine takes events, 0 ('ends', for a
 * comparison) the clock alone. */
static int animc_arm(int local_rule) {
    if(local_rule<0 || local_rule>3) {animc_why="rule";return 0;}
    if(animc_installed) return stats.active!=0 && animc_local_rule==local_rule;
    animc_local_rule=local_rule;
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {animc_why="late";return 0;}
    if(!animc_pins()) {animc_why="pins";return 0;}
    if(!InterlockedCompareExchange(&animc_hold_lock_ready,0,0)) {InitializeCriticalSection(&animc_hold_lock);InterlockedExchange(&animc_hold_lock_ready,1);}
    if(!animc_hold_ring) animc_hold_ring=calloc(ANIMC_HOLD_RING,sizeof(*animc_hold_ring));
    if(!animc_install()) return 0;
    animc_armed=1;return 1;
}
static int animc_hold_row_text(uint64_t index,char *out,size_t cap) {
    const LONG64 count=InterlockedCompareExchange64(&animc_hold_rows,0,0);
    if(!animc_hold_ring || index>=(uint64_t)(count<(LONG64)ANIMC_HOLD_RING?count:(LONG64)ANIMC_HOLD_RING)) return 0;
    const animc_hold_row r=animc_hold_ring[index];unsigned klass=WORLD_KEY_NONE;const uint64_t key=r.owner?world_identity_key(r.owner,&klass):0;
    double end;memcpy(&end,&r.end_bits,8);
    const int n=snprintf(out,cap,"index=%llu tick=%llu kind=%c context=%u key=%016llx klass=%u end=%.4f listeners=%u classes=%x,%x,%x,%x frames=%x,%x,%x,%x,%x,%x,%x,%x",
                         (unsigned long long)index,(unsigned long long)r.tick,(char)r.kind,r.context,(unsigned long long)key,klass,end,r.count,
                         r.classes[0],r.classes[1],r.classes[2],r.classes[3],r.frames[0],r.frames[1],r.frames[2],r.frames[3],r.frames[4],r.frames[5],
                         r.frames[6],r.frames[7]);
    return n>0 && (size_t)n<cap?n:0;
}
/* ANIM_CLOCK_DEF_ROW: kept definition i (see the rule 'events' above); 0 past the last. The first state's key is the asset's. */
static int animc_definition_row_text(unsigned index,char *out,size_t cap) {
    AcquireSRWLockShared(&animc_definitions_lock);
    const unsigned count=animc_definition_count;animc_definition_t d;memset(&d,0,sizeof(d));if(index<count) d=animc_definitions[animc_definition_order[index]];
    ReleaseSRWLockShared(&animc_definitions_lock);
    if(index>=count) return 0;
    char types[ANIMC_DEF_TYPES*9+1];size_t at=0;types[0]=0;
    for(unsigned i=0;i<d.type_count && i<ANIMC_DEF_TYPES;i++) at+=(size_t)snprintf(types+at,sizeof(types)-at,i?",%x":"%x",d.types[i]);
    const int n=snprintf(out,cap,"index=%u states=%u first=%016llx takes=%d types=%u:%s owner=%x weapon=%d holds=%lld passed=%lld",index,d.states,
                         (unsigned long long)d.first_key,d.takes,d.type_count,at?types:"-",d.owner_vt,animc_weapon_class(d.owner_vt),(long long)d.holds,
                         (long long)d.passed);
    return n>0 && (size_t)n<cap?n:0;
}
static int animc_status(char *out,size_t capacity) {
    unsigned defs,weapons=0;
    AcquireSRWLockShared(&animc_definitions_lock);
    defs=animc_definition_count;for(unsigned i=0;i<defs;i++) weapons+=animc_weapon_class(animc_definitions[animc_definition_order[i]].owner_vt);
    ReleaseSRWLockShared(&animc_definitions_lock);
    const int n=snprintf(out,capacity,"installed=%d calls=%lld earlier=%lld later=%lld same=%lld native=%lld held=%lld local=%lld events=%lld passed=%lld rule=%s present=%d defs=%u weapons=%u why=%s check=%s catchups=%lld caught=%lld picks=%lld picks_local=%lld forwarded=%lld skipped=%lld rest=%d/%lld",
                         animc_installed,(long long)animc_calls,(long long)animc_earlier,(long long)animc_later,(long long)animc_same,
                         (long long)animc_native,(long long)animc_held,(long long)animc_local,(long long)animc_local_events,(long long)animc_events_passed,
                         animc_local_rule==3?"events":animc_local_rule==2?"next":animc_local_rule?"any":"ends",animc_present_render,defs,weapons,animc_why,animc_check_why,
                         (long long)animc_catchups,(long long)animc_caught,(long long)animc_picks,(long long)animc_picks_local,
                         (long long)animc_forwarded,(long long)animc_loops_skipped,animc_rest,(long long)animc_rests);
    return n>0 && (size_t)n<capacity?n:0;
}
