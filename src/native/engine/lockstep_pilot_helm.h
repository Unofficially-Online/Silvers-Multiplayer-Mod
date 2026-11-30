/* The ship's NPC pilot at a player 2..N's seat (native_gate_pilot_helm, a default; stop reason 225; with
 * native_gate_pilot_foot_slots). Part of lockstep_pilot_foot_slots.h's pass, after its seats and stand-ups.
 *
 * Seen 27 Nov (showcase take crisis0): slot 2 given a saved Argon destroyer (ship_arg_l_destroyer_02_a, bridge
 * bridge_arg_l_01) whose NPC pilot sat in the chair. Player 2 flew it from inside that chair: the NPC stayed seated, its
 * order scripts kept the ship, and client 2's view had the NPC's legs above it. A session hull made by MD has no pilot
 * (native_gate_session_start.py), so no session had shown it.
 *
 * What X4 does for its own player [F, 9.00; MD md/npc_state_machines.xml, libraries/parameters.xml]:
 *   the chair, taken    U::ControlPositionAction's execute (35b8a0), the click on a seat or "Take Command of Ship": for the
 *                       pilot position (type 7: 8d3f60 of the pilot position) it asks the component the seat belongs to
 *                       for the entity in it: 456160(ship, &out, 7) for a ship's own seat, 771600(room, &out, 7) for a
 *                       room's (a class 0x54 component: an L or XL ship's bridge, its commander's terminal). None: 716670 seats the player. An entity: when the ship's current order is critical
 *                       and not the player's to cancel (ship +0x4b0..+0x4b8 orders, +0x4e0 the current one: state +0x20
 *                       == 6, its definition +0x10 -> +0x115 == 0) or 44f710 (a control entity at the post 0x38f4df8)
 *                       says so, the entity speaks line 0x13a3 and nothing else happens. Otherwise, for an NPC (class
 *                       0x48): its room slot is let go (55b5d0), the player takes over that slot's reservation, and the
 *                       NPC is signalled the script parameter npcstatemachine.signal_leavechair ('npc__leave_post'):
 *                       622980(config +0x5300, "npcstatemachine", "signal_leavechair") -> d199b0 (the value) -> 9cb6f0
 *                       (U::ObjectSignalledEvent, 0x30 bytes) -> PostEvent(NPC, event, now, immediate). The player is
 *                       NOT seated by that click; the next one seats it in the empty chair.
 *   the NPC's side      MD's state machine (STATE_ai_pilot_leave_post): deactivate_chair_steering on the chair, the NPC's
 *                       order scripts aborted, busy, a walk to the control room's transporter waypoint (or a service slot
 *                       within 20 m), hidden there when that is no NPC slot. A busy pilot is no control entity of the ship
 *                       (44d680 asks the entity's +0x1c50(1)), so the ship is the player's alone.
 *   a start, a load     the player seated by the start seat (7142a0 -> 716670) in a ship whose pilot also controls it:
 *                       MD's ENTER_ai_pilot / STATE_ai_pilot_at_post (patch 2) send that pilot to leave_post ("controlling
 *                       ... at the same time as the player").
 *   a teleport          Player::vfunc76 (7052f0) into a ship's seat refuses the seat while 44f2d0 finds an aipilot
 *                       control entity ("Unable to place player in control ... a control entity present"); MD that hands
 *                       the player a crewed ship signals 'npc__leave_post' first (md/story_research_welfare_1.xml
 *                       Time_Trial_Conv_End: signal, 2 s, teleport_player control="true").
 *   the stand-up        716e20 from the pilot position of a ship (class 0x75): its aipilot entity (44f380) is signalled
 *                       npcstatemachine.signal_pilotreturntochair ('npc__return_to_post', 0x717159..0x7172d5) before the
 *                       placement. MD walks it back to the chair (activate_chair_steering), not busy: its order scripts run
 *                       again and the ship is its. The same signal goes to the ship a teleport leaves (7052f0) and, from
 *                       MD, to the last ship of player 1 (md/setup.xml PlayerControlledChanged).
 * For slots 2..N none of it ran: the gate seats P_k itself (pslot_seat_ship, pfslot_sit_down: P_k is no member of the
 * component tree), MD's tests compare with player.controlled (player 1's), and 716e20 never runs for P_k.
 *
 * Here, every step on every client at the same tick, decided in slot k's scope from simulation state only:
 *   seat      (pslot_seat_ship, a seat at the controls: the session's seat at take-1, a late enrollment, a respawn, the
 *             way home; a docked ship's seat too, not the board's stand-up seat of lockstep_pilot_teleport.h) the NPC in
 *             the pilot seat (456160 or 771600, class 0x48), else an aipilot control entity at work (44f2d0, 44f380): it is
 *             signalled to leave, as MD does for X4's own player seated beside it. The seat itself stays (a session
 *             handover cannot wait).
 *   sit down  (pfslot_sit_down, the seat click and Ctrl+D of a walking slot) X4's click: the NPC in the seat is
 *             signalled to leave and the slot stays on foot (counted waited); its next sit-down takes the empty chair. A
 *             critical order (the click's two tests) keeps the NPC and the slot as they are (counted refused; the NPC's
 *             line 0x13a3 is not spoken: named, not done). An aipilot control entity outside the seat is signalled to
 *             leave and the slot sits, as at a seat.
 *   get up    (pfslot_get_up, before the placement) 716e20's signal to the ship's aipilot entity.
 * Not done for P_k (named): the click's room-slot reservation for the player (55b5d0 on the NPC, 3d87e0 for the player:
 * P_k is no member of the tree, a reservation would reconnect it: stop 185 slot_moved); MD's own leave_post moves the
 * NPC's slot itself.
 * The signal is posted outside every scope, right after the slot's scope is left in the same pass (phelm_flush): the
 * NPC's state machine is everybody's script, and X4's own click posts it in the canonical frame. A joiner's rebuild of a
 * seat its save holds (pjoin_rebuild_slot, phelm_hold) posts nothing: the save holds the NPC's state.
 * Status (PILOT_INPUTS row, after the chair): helm=stage/left/returned/waited/refused/digest helm_why=...
 * helm<k>=left/returned/waited/refused/kept/held; the digest hashes tick, slot, NPC ID and kind of every signal. */
#define PHELM_STOP_REASON 225u
#define PHELM_OCCUPANT 0x456160u          /* (ship, &out, connection type) -> the entity in that control position's seat */
#define PHELM_ROOM_OCCUPANT 0x771600u     /* (room, &out, connection type) -> the same for a room's seat (a bridge) */
#define PHELM_ROOM_CLASS 0x54
#define PHELM_AIPILOT 0x44f380u           /* (ship, &out) -> the aipilot post's entity (class 0x2c), 716e20's lookup */
#define PHELM_AT_WORK 0x44f2d0u           /* (ship) -> an aipilot control entity at work (the teleport's test) */
#define PHELM_OTHER_POST 0x44f710u        /* (ship) -> a control entity at the post 0x38f4df8 (the click's refusal) */
#define PHELM_PARAM 0x622980u             /* (table, &category, &name) -> where the parameter's value lies, NULL none */
#define PHELM_VALUE 0xd199b0u             /* (out, value) -> a copy of a script value */
#define PHELM_SIGNAL 0x9cb6f0u            /* U::ObjectSignalledEvent's constructor (event, &param, &param2, &param3) */
#define PHELM_ALLOCATE 0x14b7140u         /* SMem::Allocate(size, -, -, -, alignment) */
#define PHELM_POST 0x99a3f0u              /* EventSource::PostEvent(target, event, time, immediate) */
#define PHELM_CLICK 0x35b8a0u             /* U::ControlPositionAction's execute: the occupant, the refusal, the signal */
#define PHELM_STAND 0x716e20u             /* the stand-up: the return signal */
#define PHELM_CONFIG 0x6cf1538u           /* the game's configuration (pointer): +0x5300 the script parameters */
#define PHELM_PARAMS 0x5300u
#define PHELM_EVENT_SIZE 0x30u
#define PHELM_PILOT_TYPE 7                /* 8d3f60 of the pilot position */
#define PHELM_NPC_CLASS 0x48
#define PHELM_SHIP_CLASS 0x75
#define PHELM_ORDERS 0x4b0u               /* ship: its orders (begin, end), +0x4e0 the current one's index */
#define PHELM_ORDER_NOW 0x4e0u
#define PHELM_ORDER_CRITICAL 6
#define PHELM_DOMAIN 0x5048454c4d5355ULL  /* "PHELMSU" */
enum {PHELM_LEAVE=1,PHELM_RETURN=2};
typedef struct {
    void **(*occupant)(void *,void **,int);                  /* 456160 */
    void **(*room_occupant)(void *,void **,int);             /* 771600 */
    void **(*aipilot)(void *,void **);                       /* 44f380 */
    unsigned char (*at_work)(void *);                        /* 44f2d0 */
    unsigned char (*other_post)(void *);                     /* 44f710 */
    void **(*param)(void *,const void *,const void *);       /* 622980 */
    void **(*value)(void **,const void *);                   /* d199b0 */
    void *(*signal)(void *,void **,void **,void **);         /* 9cb6f0 */
    void *(*allocate)(size_t,uintptr_t,uintptr_t,uintptr_t,unsigned);   /* 14b7140 */
    void (*post)(void *,void *,double,unsigned char);        /* 99a3f0 */
} phelm_fns;
typedef struct {unsigned char *npc;uint64_t id;int kind;} phelm_due_entry;
typedef struct {volatile LONG64 left,returned,waited,refused,kept,held;phelm_due_entry due[2];unsigned dues;} phelm_slot;
static phelm_fns phelm_fn;
static phelm_slot phelms[PILOT_SLOTS+1];
static int phelm_armed,phelm_pins_checked,phelm_hold,phelm_board;   /* phelm_failed: lockstep_pilot_inputs.h (the stop reason) */
static uint64_t phelm_digest=PHELM_DOMAIN;
static const char *phelm_stage="off",*phelm_why="-";
static const struct {unsigned rva,size;const char *sha;} phelm_pin_table[]={
    {0x456160u,0xab,"b3546ccd2d616c37472b2710b839c4fb81a40db93045f27e16a84485b9cfe276"},    /* the seat's occupant */
    {0x771600u,0xab,"df4aa4d26febdfb3316e1166d7f91732e2bff6436c8f39a16da8ae705a443874"},    /* ...in a room's seat */
    {0x44f380u,0x7d,"5ea9558b071339b62bec0f93d264f363e9bbab72cb013009fab931a4ed9a544c"},    /* the aipilot post's entity */
    {0x44f2d0u,0x35,"d457acca3eec27a63a31660f4a29eb61f96b27d506adc686d98b24d2fff3281d"},    /* an aipilot control entity at work */
    {0x44f710u,0x2d,"b7804d502bbef42a0511896849f5cb764dca726ddc9381f42a7e69408477f13c"},    /* the click's other post */
    {0x622980u,0xfa,"7bccde57356a15113e7f5f90b1607527f6cf58f453cc3e75c620ca1111427f85"},    /* a script parameter */
    {0xd199b0u,0x80,"29096a0654e492e7f42cbd5feeb1487369cb25c6ec70bdcade5f32abf47e2992"},    /* a value's copy */
    {0x9cb6f0u,0x163,"29f3c41b691dd93d4139994545cf6eb518ce9dbc910606334033b218c6792ea9"},   /* the signal event */
    {0x99a3f0u,0x327,"5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"},   /* PostEvent */
    {0x14b7140u,0x160,"2f92bf1bda4f4f9e7bfa7bdd22e5f146ef38f9bca8caa7cabfba71a89939e38e"},  /* SMem::Allocate */
    {0x35b8a0u,0x534,"21cf3cb1237650c26747101f4d94f94b8a13205850af9ec3d0bcae9da596d357"},   /* the click: its tests and its signal */
    {0x716e20u,0x5c9,"010ba9e22844f7a03046316572ee102ea8e689ec94e42ec048be93428f1d0852"},   /* the stand-up: its signal */
    {0x8d3f60u,0xa6,"6be169d571c8b043238d1fccd2b6854f18dc42f11ebddd3a7043568fbd8c70bd"}};   /* control position -> type */
#define PHELM_PIN_COUNT (sizeof(phelm_pin_table)/sizeof(*phelm_pin_table))
/* The parameters the two posts name, as X4 builds them (0x35bc8e, 0x7171b6; the category at 0x2ac2480). */
static const struct {unsigned at;const char *text;} phelm_names[]={
    {0x2ac2480u,"npcstatemachine"},{0x2ac2468u,"signal_leavechair"},{0x2b4a778u,"signal_pilotreturntochair"}};
static int phelm_fail(const char *why) {
    phelm_stage="failed";if(!strcmp(phelm_why,"-")) phelm_why=why;
    phelm_failed=1;pnat_async_fail(why);return 0;   /* stop reason 225 */
}
static int phelm_is(void *component,int cls) {
    void **vtable=NULL;
    if(!component || !read_local(component,&vtable,8) || !vtable) return 0;
    return ((unsigned char(*)(void*,int))vtable[0x11e8u/8u])(component,cls)!=0;
}
/* The NPC in the pilot seat of slot k's ship (the click's lookups with the pilot position's type: the ship's own seat,
 * 456160; else the seat of the room slot k is seated in, 771600, when that room is a class 0x54 component: the click's
 * two branches 0x35b92d and 0x35b9c4); an entity of class 0x48. Live 27 Nov, player 1 on the Argon destroyer's bridge:
 * X4's click on con_commander with the returned pilot there sent it away and did not seat the player; the ship's own
 * lookup alone never finds a bridge's commander. */
static unsigned char *phelm_in_seat(const pslot_slot *s) {
    void *out=NULL;
    phelm_fn.occupant(s->ship,&out,PHELM_PILOT_TYPE);
    if(!out && s->room && s->room!=s->ship && phelm_is(s->room,PHELM_ROOM_CLASS)) phelm_fn.room_occupant(s->room,&out,PHELM_PILOT_TYPE);
    return out && phelm_is(out,PHELM_NPC_CLASS)?(unsigned char*)out:NULL;
}
/* The aipilot post's entity at work (the teleport's test 44f2d0, then 716e20's lookup 44f380). */
static unsigned char *phelm_at_work(unsigned char *ship) {
    void *out=NULL;
    if(!phelm_fn.at_work(ship)) return NULL;
    phelm_fn.aipilot(ship,&out);
    return (unsigned char*)out;
}
/* The click's refusal (35b9d5..0x35ba3a): the ship's current order critical and not the player's to cancel, or a control
 * entity at the post 0x38f4df8. */
static int phelm_click_refused(unsigned char *ship) {
    unsigned char *begin=NULL,*end=NULL,*order=NULL,*definition=NULL,cancel=1;uint64_t now=0;int state=0;
    if(read_local(ship+PHELM_ORDERS,&begin,8) && read_local(ship+PHELM_ORDERS+8,&end,8) && read_local(ship+PHELM_ORDER_NOW,&now,8) &&
       begin && end>=begin && now<(uint64_t)(end-begin)/8u && read_local(begin+8u*now,&order,8) && order &&
       read_local(order+0x20,&state,4) && state==PHELM_ORDER_CRITICAL && read_local(order+0x10,&definition,8) && definition &&
       read_local(definition+0x115,&cancel,1) && !cancel) return 1;
    return phelm_fn.other_post(ship)!=0;
}
/* A signal for the NPC, posted at the flush (outside every scope, the same pass). */
static void phelm_queue(unsigned k,unsigned char *npc,int kind) {
    phelm_slot *h=&phelms[k];uint64_t id=0;
    if(!read_local(npc+8,&id,8) || !id) return;
    if(h->dues>=2) {phelm_fail("helm_queue");return;}
    h->due[h->dues++]=(phelm_due_entry){npc,id,kind};
}
/* X4's post of a npcstatemachine parameter as a signal to `npc` (0x35bc6a..0x35bdb0 and 0x71718e..0x7172d5). */
static int phelm_post(unsigned char *npc,int kind,double now) {
    struct {union {char buf[16];const char *text;} u;uint64_t size,capacity;} category,name;
    const char *text=kind==PHELM_LEAVE?phelm_names[1].text:phelm_names[2].text;
    memset(&category,0,sizeof(category));memset(&name,0,sizeof(name));
    memcpy(category.u.buf,phelm_names[0].text,15);category.size=15;category.capacity=15;
    name.u.text=text;name.size=strlen(text);name.capacity=0x1f;
    unsigned char *config=NULL;
    if(!read_local(pnat_base+PHELM_CONFIG,&config,8) || !config) return phelm_fail("helm_config");
    void **found=phelm_fn.param(config+PHELM_PARAMS,&category,&name);
    if(!found || !*found) return phelm_fail("helm_parameter");
    void *event=phelm_fn.allocate(PHELM_EVENT_SIZE,0,0,0,0x10);
    if(!event) return phelm_fail("helm_allocate");
    void *value=NULL,*second=NULL,*third=NULL;
    phelm_fn.value(&value,*found);
    phelm_fn.signal(event,&value,&second,&third);
    phelm_fn.post(npc,event,now,1);
    return 1;
}
/* After slot k's scope closed (pslot_replay, pslot_seat_ship): its signals of this pass, in the order they came. */
static int phelm_flush(unsigned k) {
    if(!phelm_armed || k<2 || k>PILOT_SLOTS) return 1;
    phelm_slot *h=&phelms[k];const unsigned n=h->dues;
    h->dues=0;
    if(!n) return 1;
    if(phelm_failed) return 0;
    if(pstk_scope_slot) return phelm_fail("helm_flush_scope");
    double now=0;
    if(!pnat_fn.time(&now)) return phelm_fail("helm_time");
    for(unsigned i=0;i<n;i++) {
        phelm_due_entry *d=&h->due[i];uint64_t id=0;int fault=0,ok=0;
        if(!read_local(d->npc+8,&id,8) || id!=d->id) {InterlockedIncrement64(&h->kept);continue;}   /* gone meanwhile */
        __try {ok=phelm_post(d->npc,d->kind,now);}
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
        if(fault) return phelm_fail("helm_fault");
        if(!ok) return 0;
        InterlockedIncrement64(d->kind==PHELM_LEAVE?&h->left:&h->returned);
        const uint64_t words[4]={stats.issued,k,d->id,(uint64_t)d->kind};
        for(unsigned w=0;w<4;w++) for(unsigned b=0;b<8;b++) {phelm_digest^=(unsigned char)(words[w]>>(8*b));phelm_digest*=0x100000001b3ULL;}
    }
    return 1;
}
/* In slot k's scope, a seat at the controls just made (pslot_seat_ship): the NPC in the seat, else an aipilot at work,
 * leaves (MD's answer to a pilot beside X4's own seated player). */
static void phelm_seat(unsigned k) {
    if(!phelm_armed || k<2 || k>PILOT_SLOTS) return;
    phelm_slot *h=&phelms[k];pslot_slot *s=&pslots[k];
    if(phelm_hold) {InterlockedIncrement64(&h->held);return;}
    if(phelm_board) return;   /* the board's seat: on foot at once, never at the controls (lockstep_pilot_teleport.h) */
    if(pstk_scope_slot!=k || !s->ship) {phelm_fail("helm_scope");return;}
    unsigned char *npc=NULL;int fault=0;
    __try {npc=phelm_in_seat(s);if(!npc) npc=phelm_at_work(s->ship);}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
    if(fault) {phelm_fail("helm_fault");return;}
    if(!npc) {InterlockedIncrement64(&h->kept);return;}
    phelm_queue(k,npc,PHELM_LEAVE);
}
/* In slot k's scope, a sit-down due (pfslot_sit_down, its own seat's ship): 1 sit down now, 0 the slot stays on foot
 * (X4's click on an occupied seat: the NPC leaves, or refuses). */
static int phelm_sit(unsigned k) {
    if(!phelm_armed || k<2 || k>PILOT_SLOTS) return 1;
    phelm_slot *h=&phelms[k];pslot_slot *s=&pslots[k];
    if(pstk_scope_slot!=k || !s->ship) return phelm_fail("helm_scope");
    unsigned char *npc=NULL,*away=NULL;int fault=0,refused=0;
    __try {
        npc=phelm_in_seat(s);
        if(npc) refused=phelm_click_refused(s->ship);
        else away=phelm_at_work(s->ship);
    }
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
    if(fault) return phelm_fail("helm_fault");
    if(npc && refused) {InterlockedIncrement64(&h->refused);return 0;}
    if(npc) {phelm_queue(k,npc,PHELM_LEAVE);InterlockedIncrement64(&h->waited);return 0;}
    if(away) phelm_queue(k,away,PHELM_LEAVE);
    else InterlockedIncrement64(&h->kept);
    return 1;
}
/* In slot k's scope, a stand-up from its seat (pfslot_get_up, the controls released, before the placement): 716e20's
 * signal to the aipilot entity of the ship (class 0x75) when the slot held the pilot position. */
static void phelm_stand(unsigned k) {
    if(!phelm_armed || k<2 || k>PILOT_SLOTS) return;
    pslot_slot *s=&pslots[k];int position=0,pilot=0,fault=0;void *npc=NULL;
    if(pstk_scope_slot!=k || !s->ship || !s->player) {phelm_fail("helm_scope");return;}
    if(!read_local(s->player+PFSLOT_POSITION,&position,4) || !read_local(pnat_base+PSLOT_PILOT_POSITION,&pilot,4) || !pilot || position!=pilot) return;
    __try {if(phelm_is(s->ship,PHELM_SHIP_CLASS)) phelm_fn.aipilot(s->ship,&npc);}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
    if(fault) {phelm_fail("helm_fault");return;}
    if(npc) phelm_queue(k,(unsigned char*)npc,PHELM_RETURN);
}
/* ---- pins, arming, status (gate.pilot_helm, after gate.pilot_foot_slots) ---- */
static int phelm_pins(void) {
    if(!phelm_pins_checked) {
        int ok=1;
        for(unsigned i=0;ok && i<PHELM_PIN_COUNT;i++)
            if(!(ok=hash_ok(image+phelm_pin_table[i].rva,phelm_pin_table[i].size,phelm_pin_table[i].sha))) pin_failed_rva=phelm_pin_table[i].rva;
        for(unsigned i=0;ok && i<sizeof(phelm_names)/sizeof(*phelm_names);i++)
            if(!(ok=!memcmp(image+phelm_names[i].at,phelm_names[i].text,strlen(phelm_names[i].text)+1))) pin_failed_rva=phelm_names[i].at;
        phelm_pins_checked=ok?1:-1;
    }
    return phelm_pins_checked==1;
}
static void phelm_use_image(void) {
    phelm_fn.occupant=(void**(*)(void*,void**,int))(image+PHELM_OCCUPANT);
    phelm_fn.room_occupant=(void**(*)(void*,void**,int))(image+PHELM_ROOM_OCCUPANT);phelm_fn.aipilot=(void**(*)(void*,void**))(image+PHELM_AIPILOT);
    phelm_fn.at_work=(unsigned char(*)(void*))(image+PHELM_AT_WORK);phelm_fn.other_post=(unsigned char(*)(void*))(image+PHELM_OTHER_POST);
    phelm_fn.param=(void**(*)(void*,const void*,const void*))(image+PHELM_PARAM);phelm_fn.value=(void**(*)(void**,const void*))(image+PHELM_VALUE);
    phelm_fn.signal=(void*(*)(void*,void**,void**,void**))(image+PHELM_SIGNAL);
    phelm_fn.allocate=(void*(*)(size_t,uintptr_t,uintptr_t,uintptr_t,unsigned))(image+PHELM_ALLOCATE);
    phelm_fn.post=(void(*)(void*,void*,double,unsigned char))(image+PHELM_POST);
}
static int phelm_arm_using(void) {
    if(phelm_armed) return 1;
    if(!pfslot_armed) return pstk_arm_refuse("helm_without_foot_slots");
    if(!phelm_fn.occupant || !phelm_fn.room_occupant || !phelm_fn.aipilot || !phelm_fn.at_work || !phelm_fn.other_post || !phelm_fn.param || !phelm_fn.value ||
       !phelm_fn.signal || !phelm_fn.allocate || !phelm_fn.post) return pstk_arm_refuse("helm_functions");
    memset(phelms,0,sizeof(phelms));phelm_digest=PHELM_DOMAIN;phelm_hold=0;phelm_board=0;
    phelm_failed=0;phelm_stage="live";phelm_why="-";phelm_armed=1;return 1;
}
static int phelm_arm(void) {
    if(!phelm_armed) {
        if(stats.issued) return pstk_arm_refuse("helm_after_first_tick");
        if(GetCurrentThreadId()!=ui_thread) return pstk_arm_refuse("thread");
        if(!phelm_pins()) {snprintf(pstk_arm_why,sizeof(pstk_arm_why),"pins_helm:%x",pin_failed_rva);return 0;}
        phelm_use_image();
    }
    return phelm_arm_using();
}
static int phelm_status(char *out,size_t capacity) {
    long long left=0,returned=0,waited=0,refused=0;
    for(unsigned k=2;k<=PILOT_SLOTS;k++) {left+=phelms[k].left;returned+=phelms[k].returned;waited+=phelms[k].waited;refused+=phelms[k].refused;}
    int n=snprintf(out,capacity," helm=%s/%lld/%lld/%lld/%lld/%016llx helm_why=%s",phelm_stage,left,returned,waited,refused,
        (unsigned long long)phelm_digest,phelm_why);
    for(unsigned k=2;n>0 && (size_t)n<capacity && k<=PILOT_SLOTS;k++) {
        const phelm_slot *h=&phelms[k];
        if(!(pslot_mask>>(k-1)&1u)) continue;
        /* left/returned/waited/refused/kept/held: the signals posted; the sit-downs that waited for the NPC or were refused;
         * the seats and sit-downs with nobody to send away (or an NPC gone before the flush); a joiner's rebuilds */
        int more=snprintf(out+n,capacity-(size_t)n," helm%u=%lld/%lld/%lld/%lld/%lld/%lld",k,(long long)h->left,(long long)h->returned,
            (long long)h->waited,(long long)h->refused,(long long)h->kept,(long long)h->held);
        if(more<0) return 0;
        n+=more;
    }
    return n>0 && (size_t)n<capacity?n:0;
}
