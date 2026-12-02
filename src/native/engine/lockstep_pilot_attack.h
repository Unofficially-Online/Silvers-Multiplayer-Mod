/* The player's attacks for every slot (part of the fire lease, lockstep_pilot_fire.h: armed with native_gate_pilot_fire,
 * a session default; stop reason 240).
 * User report, 24 Nov (rk8, player 2): shots of player 2 at a friendly ship did no damage, and the ship never turned
 * hostile as it does for player 1. The damage half was the hit claims' outgoing rule (lockstep_hit_native.h, fixed there).
 * This is the other half: what X4 does when the player's shot lands.
 * X4 9.00 has one rule for "the player's shot": the shooter (the class 0x49 ancestor of the weapon, bullet+0x2a0, or of a
 * missile's launcher) is the player's controlled ship, i.e. the first non-null entry of the universe player's controlled-object
 * vector (+0x308..+0x310) when it is the player's first class 0x70 ancestor (+0x70 chain; the player's vfunc +0x1c50 with 0
 * answers yes, 70e580). Inline in Bullet::UpdateFlight (d4f640: the ray's collision group 15, else 14; the two group filters
 * of the physics system, +0x2760 + 24*index, have the same masks, c6fa0, so no hit differs), Bullet::ApplyHit (d528f0: the
 * player's statistics and ACH_OVERKILL) and the attacked-event poster 51ff10, the one with a simulation consequence:
 *   0x520172  player && shooter == player's controlled ship: an AttackedComponentEvent (9b7cd0: kind, attacked object, hit
 *             component, weapon) posted on the PLAYER (99a3f0), which MD hears as event_player_attacked_object. The shared
 *             notifications.xml IllegalActivity.PlayerAttacks takes it: change_relation_on_attack attacker=player.controlled
 *             (the relation loss of faction.player), the warning, the reports to the police (AttackResponse). The attacked
 *             object's own "attacked by" handler (vfunc +0x1d48: Controllable 44ce30 -> Destructible 5203f0, the generic
 *             relation handling in code and the group's alarm) is NOT called for the player;
 *   otherwise the attacked-by handler, as for any NPC (slot k's ship is owned by faction.player: it counted as a player-owned
 *             NPC ship, Object::vfunc126 6d0b80 posts PlayerOwnedObjectAttackedObjectEvent).
 * Damage itself is never filtered by the shooter or a relation (51f7f0 asks the source, BulletDamageSource slot 17 = yes,
 * and the victim's modifier 51fcd0; the attacked-event throttle 51fd80 is per attacker and kind).
 * Here the decision at 0x520172 asks the same question for every player: a jump to a stub on a near page (sub rsp,0x20;
 * rcx = shooter rsi, rdx = X4's controlled ship of the singleton rdi, r8 = the singleton rbp; call patk_attacker; a player
 * back goes into rbp and on to X4's player path 0x52017c, NULL to the attacked-by path 0x5201c1). The answer: X4's own when
 * the singleton's ship shot (inside a slot's scope the singleton is that slot's player); else the slot player P_k
 * (lockstep_pilot_slots.h) whose controlled ship by X4's rule is the shooter (or slot 1's player inside another slot's
 * scope); else none. So slot k's shot posts its event on P_k: X4's player path builds it and posts it at 0x5201ba, a call
 * answered here too (patk_post). X4 posts at once (99a3f0 with immediate 1 and the hit's time): an event whose source has
 * no listener of its type is dropped there, and P_k has none of its own, so the event first goes to the scripts nobody
 * owns inside slot k's scope (lockstep_pilot_death.h pvehk_forward: player.entity/ship/controlled are slot k's there;
 * notifications.xml IllegalActivity), then X4's post runs on P_k (slot k's own cues), as the per-slot notices
 * pvehk_event_now do. First live run without that (ff-s2, 24 Nov): three attacks posted on P_2, none heard, relation
 * unchanged. The same for the second post an attack by a player-owned object makes (Object::vfunc126 0x6d0b80, the
 * attacker's own AttackedComponentEvent): PlayerOwnedObjectAttackedObjectEvent on the universe player, where X4 decides
 * whether a crewed target bails out (patk_owner_post). Deterministic on every client; what the script shows is slot
 * k's (notices per player). Bullets, missiles, turrets of the ship and rams alike: every caller of 51ff10. Not ported:
 * the player's combat check 0x70d280 that vfunc126 runs on the universe player (P_1) for every player-owned attacker,
 * and Object::vfunc125's post for a player-owned VICTIM (its call crosses two 16-byte blocks).
 * Not here (stock for slot 1 only, presentation): the statistics and the achievement of ApplyHit, the collision group index.
 * patk_slot_of_ship() is the one "whose shot is it" answer for other modules (the fire sound, presentation per client).
 * Provoke (manual test 1 Dec, 0.24.0, player 2 at a Terran Katana in Mars: no "is now hostile", no fire back, no bail).
 * The relation's answer to the attack is change_relation_on_attack in IllegalActivity.PlayerAttacks (above): its Execute
 * (Scripts::ChangeRelationOnAttackAction 0xbda3a0) calls the victim's attacked-by handler +0x1d48 (Destructible 0x5203f0)
 * with (method, attacker = player.controlled, weapon, victim, now). For an attacker the player faction owns, 0x5203f0 adds
 * the relation boost toward that faction at full weight (1.0, 0x2cbe5d4) only when the shot is the player's own: X4's
 * player (the singleton, slot k's P_k inside its scope) controls the attacker by X4's rule AND the weapon (class 0x6b) has
 * a controller whose vfunc +0x80 says "the player's" (PlayerShootController 0x9c980: yes; Mindless, Basic, the bomb
 * launcher's 0xb38c0: no) - else, unless the attacker already fights the victim (0x4f1a10), a stray shot of a player-owned
 * ship: 0.01 (0x2cbe1a4). The fire lease puts a MindlessShootController on every slot's guns, player 1's included, so
 * every player's aimed fire counted as stray shots: a hundredth of the boost, the victim never turned hostile, never
 * defended itself as against player 1 in single player. Here that question (0x520628, the 7 bytes of mov rcx,[rsi+0x318]:
 * a jump to the page's +0x80, which asks patk_manual(weapon, attacker) and goes on at X4's full weight 0x52066e or its
 * stray path 0x520641) answers X4's own, and yes for a gun the fire lease holds for the slot whose ship is the attacker
 * (its Mindless controller, the one X4's player controller would be in single player). The lease is the same on every
 * client at every tick, so is the answer. Missiles stay X4's (launchers answer no for player 1 too). Status boosts=
 * (manual answers per slot) stray= (X4's no), owner_calls= (every post of vfunc126, matched or not) owner_last=.
 * Own companies (factions mode, the same manual test was one): slot k's ship and fleet are its own faction's
 * (x4lan_player<k>), and Object::vfunc126 posts the player-owned attack (the bail roll's event) only for an attacker the
 * player faction owns: none was ever posted for player 2..N. Its owner call (0x6d0b99, call [rax+0x1620]) is a call of
 * the page's +0xc0 (patk_owner_answer): an attacker of a slot's own company is answered with X4's player faction of the
 * moment and its slot remembered on the thread; the post then goes to P_k (slot k's ship as before, another ship of its
 * company as player 1's fleet's goes to player 1). The PlayerAttacks frame of slot k already runs with slot k's faction
 * as the player faction (lockstep_mission_owners.h, notice frames), so the boost's own "player faction" test holds there.
 * Status fleet= company=. The reputation an attack costs goes to that company too (patk_rel_add below), and a ship its
 * player claims (patk_claim).
 * Pins: 51ff10..0x520172 and 0x52017c..0x5202d5 (no relocations; the post call inside), Object::vfunc126 (its post call
 * inside), the attacked-by handler 0x5203f0..0x5207c3, every site's bytes, PostEvent.
 * Written by 16-byte CAS at arm (before the first tick), the sites and the page re-checked every gate tick (240:
 * site_changed, page_changed), restored at stop. */
#define PATK_STOP_REASON 240u
#define PATK_FN 0x51ff10u
#define PATK_SITE 0x520172u          /* test rbp,rbp; je 5201c1; cmp rsi,rdi; jne 5201c1 */
#define PATK_PLAYER_PATH 0x52017cu   /* the AttackedComponentEvent posted on rbp */
#define PATK_GROUP_PATH 0x5201c1u    /* the attacked object's vfunc +0x1d48 */
#define PATK_CONTROLLING 0x1c50u     /* the player's vfunc: controls something (with 0: yes) */
#define PATK_IS_CLASS 0x11e8u        /* component vtable: IsClass */
#define PATK_CLASS_CONTROLLED 0x70
#define PATK_DEPTH 16u
#define PATK_STUB_HANDLER 0x30u      /* the stub's data: handler, player path, attacked-by path */
#define PATK_POST_SITE 0x5201bau     /* call 99a3f0: the player path's post on rbp */
#define PATK_POST 0x99a3f0u          /* EventSource::PostEvent(source, event, time, immediate) */
#define PATK_POST_STUB 0x60u         /* on the page: jmp [rip]; patk_post */
#define PATK_OWNER_FN 0x6d0b80u      /* Object::vfunc126: a player-owned object attacked something */
#define PATK_OWNER_SITE 0x6d0cd4u    /* its call 99a3f0: the PlayerOwnedObjectAttackedObjectEvent on the universe player */
#define PATK_OWNER_STUB 0x70u        /* on the page: jmp [rip]; patk_owner_post */
#define PATK_BOOST_FN 0x5203f0u     /* Destructible: attacked by (method, attacker, weapon, victim, time, ...) */
#define PATK_BOOST_FN_SIZE 0x3d3u
#define PATK_BOOST_SITE 0x520628u   /* mov rcx,[rsi+0x318]: the weapon's controller (rsi weapon, rbx attacker) */
#define PATK_BOOST_FULL 0x52066eu   /* the boost at X4's full weight */
#define PATK_BOOST_STRAY 0x520641u  /* the stray-shot test (0.01 unless the attacker fights the victim) */
#define PATK_BOOST_STUB 0x80u       /* on the page: the question's stub, its three addresses at +0xa8 */
#define PATK_BOOST_STUB_CODE 0x24u
#define PATK_WEAPON_CONTROLLER 0x318u
#define PATK_CONTROLLER_PLAYERS 0x80u   /* controller vfunc: the player's (PlayerShootController yes) */
#define PATK_OWNER_CALL 0x6d0b99u    /* Object::vfunc126: call [rax+0x1620], the attacker's true owner (rcx the attacker) */
#define PATK_OWNER_ANSWER_STUB 0xc0u /* on the page: jmp [rip]; patk_owner_answer */
#define PATK_REL_FN 0xbdacc0u        /* Scripts::FactionRelationAction::Execute: add_faction_relation / set_faction_relation */
#define PATK_REL_FN_SIZE 0x11fu
#define PATK_REL_ADD_SITE 0xbdad9du   /* call 0x9da850(faction, otherfaction, value, reason): add_faction_relation */
#define PATK_REL_SET_SITE 0xbdadbdu   /* call 0x9da580(faction, otherfaction, value, reason, 1): set_faction_relation */
#define PATK_REL_ADD 0x9da850u
#define PATK_REL_SET 0x9da580u
#define PATK_REL_ADD_STUB 0xd0u       /* on the page: jmp [rip]; patk_rel_add */
#define PATK_REL_SET_STUB 0xe0u       /* on the page: jmp [rip]; patk_rel_set */
#define PATK_CLAIM_FN 0xbbdf30u      /* Scripts::ClaimShipAction::Execute: claim_ship target= pilot= faction= */
#define PATK_CLAIM_FN_SIZE 0x565u
#define PATK_CLAIM_SITE 0xbbe38du     /* call [rax+0x1f40]: the target's Claim(pilot, faction) (rcx ship, rdx pilot, r8 faction) */
#define PATK_CLAIM_SLOT 0x1f40u
#define PATK_CLAIM_PILOT_SITE 0xbbe301u /* the pilot= path: mov rcx,[rdi]; mov r9,[rcx+0x1f40] (then rcx ship, rdx pilot, r8 faction; call r9) */
#define PATK_CLAIM_STUB 0xf0u         /* on the page: jmp [rip]; patk_claim */
#define PATK_STUB_SIZE 0x100u
static const unsigned char patk_site_original[10]={0x48,0x85,0xed,0x74,0x4a,0x48,0x3b,0xf7,0x75,0x45};
static const unsigned char patk_boost_original[7]={0x48,0x8b,0x8e,0x18,0x03,0x00,0x00};
static const unsigned char patk_owner_call_original[6]={0xff,0x90,0x20,0x16,0x00,0x00};
static const unsigned char patk_rel_add_original[5]={0xe8,0xae,0xfa,0xdf,0xff},patk_rel_set_original[5]={0xe8,0xbe,0xf7,0xdf,0xff};
static const unsigned char patk_claim_original[6]={0xff,0x90,0x40,0x1f,0x00,0x00};
static const unsigned char patk_claim_pilot_original[10]={0x48,0x8b,0x0f,0x4c,0x8b,0x89,0x40,0x1f,0x00,0x00};
/* The sites besides the decision and the two posts: the boost question (a jump to its stub), vfunc126's owner call and the
 * two relation calls of FactionRelationAction (calls of their stubs). Each but the relation calls inside one 16-byte block
 * (CAS); those cross one and are written whole at arm and at stop (crossing 1), before the first tick and after the last. */
static const struct {unsigned rva,size,stub;unsigned char opcode,crossing;const unsigned char *original;} patk_extra[]={
    {PATK_BOOST_SITE,7u,PATK_BOOST_STUB,0xe9,0,patk_boost_original},{PATK_OWNER_CALL,6u,PATK_OWNER_ANSWER_STUB,0xe8,0,patk_owner_call_original},
    {PATK_REL_ADD_SITE,5u,PATK_REL_ADD_STUB,0xe8,1,patk_rel_add_original},{PATK_REL_SET_SITE,5u,PATK_REL_SET_STUB,0xe8,1,patk_rel_set_original},
    {PATK_CLAIM_SITE,6u,PATK_CLAIM_STUB,0xe8,1,patk_claim_original},{PATK_CLAIM_PILOT_SITE,10u,PATK_CLAIM_STUB,0x49,0,patk_claim_pilot_original}};
#define PATK_EXTRA (sizeof(patk_extra)/sizeof(*patk_extra))
static const struct {unsigned rva,size;const char *sha;} patk_pins_list[]={
    {PATK_FN,0x262u,"0bfb19c54e1ced3b5b4bb7ad3de337a7fc8768973700ebeefe816b8734d1a223"},
    {PATK_PLAYER_PATH,0x159u,"d01378f842e98d830963b5a217c8eb84bd1bb4f8a9eb883c1593779ad868752a"},
    {PATK_POST,807u,"5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"},
    {PATK_OWNER_FN,0x170u,"f5c7a43bd378fe80652506886775e7ee8b56aee7c80f8079d68561bfa80cc8ae"},
    {PATK_BOOST_FN,PATK_BOOST_FN_SIZE,"89817c1d6b49bd47aa6a17962ba4fcb74380ee3b5b02f6858d4b2541c4a2b027"},
    {PATK_REL_FN,PATK_REL_FN_SIZE,"bdf2be81e0d2151fc192d5ac3ef02f00867b9f3a2d3daad9582b0b478e82280c"},
    {PATK_CLAIM_FN,PATK_CLAIM_FN_SIZE,"c06426ce3a900f2ece019e8c83e30a47f3bebfd0c605f287b6bb6f0e5d13047f"}};
static int patk_installed,patk_done,patk_restored,patk_pins_checked;
static unsigned char *patk_page;
static volatile LONG64 patk_own,patk_group,patk_slot[PILOT_SLOTS+1],patk_told,patk_unscoped,patk_owner_posts,patk_failures;
static volatile LONG64 patk_boost[PILOT_SLOTS+1],patk_stray,patk_owner_calls,patk_owner_last;   /* [0]: X4's own yes */
static volatile LONG64 patk_company[PILOT_SLOTS+1],patk_fleet_posts,patk_faction,patk_relations[PILOT_SLOTS+1],patk_claims[PILOT_SLOTS+1];
static _Thread_local unsigned patk_owner_slot;   /* the slot whose own company the attacker of this thread's vfunc126 is */
static void *(*patk_owner_test)(void *object);   /* tests: an object's true owner */
static void *volatile *(*patk_cell_test)(void);   /* tests: X4's player faction cell */
static void *uitrade_owner(void *object);static void *volatile *uitrade_player_faction(void);   /* lockstep_ui_trade.h */
static const char *patk_stage="off";
static unsigned char *(*patk_singleton_test)(void);   /* tests: the universe player */
static void (*patk_told_test)(unsigned k,unsigned char *event,double time);   /* tests: in place of slot k's scope and forward */

/* X4's rule: the player's controlled ship, or NULL. */
static unsigned char *patk_controlled(unsigned char *player) {
    void **vtable=NULL,*entry=NULL;unsigned char **at=NULL,**end=NULL,*first=NULL,*c=NULL;
    if(!player || !read_local(player,&vtable,8) || !vtable || !read_local((unsigned char*)vtable+PATK_CONTROLLING,&entry,8) || !entry ||
       !((unsigned char(*)(void*,unsigned char))entry)(player,0)) return NULL;
    if(!read_local(player+0x308,&at,8) || !read_local(player+0x310,&end,8) || !at || end<at || end-at>4096) return NULL;
    for(;at<end && !first;at++) if(!read_local(at,&first,8)) return NULL;
    if(!first || !read_local(player+0x70,&c,8)) return NULL;
    for(unsigned depth=0;c && depth<PATK_DEPTH;depth++) {
        void *is=NULL;
        if(!read_local(c,&vtable,8) || !vtable || !read_local((unsigned char*)vtable+PATK_IS_CLASS,&is,8) || !is) return NULL;
        if(((unsigned char(*)(void*,int))is)(c,PATK_CLASS_CONTROLLED)) return c==first?c:NULL;
        unsigned char *parent=NULL;
        if(!read_local(c+0x70,&parent,8) || parent==c) return NULL;
        c=parent;
    }
    return NULL;
}
static unsigned char *patk_singleton(void) {
    unsigned char *universe=NULL,*player=NULL;
    if(patk_singleton_test) return patk_singleton_test();
    return read_local(X4P(VPL_UNIVERSE),&universe,8) && universe && read_local(universe+VPS_SINGLETON,&player,8)?player:NULL;
}
/* Slot 1's player: the canonical one the slot module latched, else the singleton (no scopes without it). */
static unsigned char *patk_player1(void) {return pslot_p1?pslot_p1:pstk_scope_slot?NULL:patk_singleton();}
/* Whose shot: the slot (1..N) whose player controls `ship` by X4's rule, else 0. The same answer on every client. */
static unsigned patk_slot_of_ship(const unsigned char *ship) {
    if(!ship) return 0;
    unsigned char *p1=patk_player1();
    if(p1 && patk_controlled(p1)==ship) return 1;
    for(unsigned k=2;k<=PILOT_SLOTS;k++) if(pslots[k].player && patk_controlled(pslots[k].player)==ship) return k;
    return 0;
}
/* The stub's question at 0x520172: the player the attack is posted on, NULL for the attacked-by path. */
static unsigned char *patk_attacker(unsigned char *shooter,unsigned char *controlled,unsigned char *player) {
    if(player && shooter==controlled) {InterlockedIncrement64(&patk_own);return player;}   /* X4's own answer */
    const unsigned k=player?patk_slot_of_ship(shooter):0;
    unsigned char *const p=k==1?patk_player1():k?pslots[k].player:NULL;
    if(p && p!=player) {InterlockedIncrement64(&patk_slot[k]);return p;}
    InterlockedIncrement64(&patk_group);return NULL;
}
/* The player path's post (0x5201ba). Slot k's player (k >= 2): the scripts nobody owns hear it first, inside slot k's
 * scope, then X4's post on P_k (which drops it unless one of slot k's own cues listens). Anyone else: X4's post.
 * The scripts hear it with slot k's faction as the player faction (mpp_faction_enter: a player's own company in factions
 * mode; coop: the same faction, nothing changes), as slot k's notice frames run: md.Notifications.PlayerOwnedShipAttacks
 * asks $attacker.isplayerowned (the true owner against g_PlayerFaction) before the pilot bails and leaves the ship to be
 * claimed, and its frame is no notice frame (live fac3, 1 Dec: rolls with own=1, a 15 % hull Katana, never a bail). */
static void patk_post(unsigned char *source,unsigned char *event,double time,unsigned char immediate) {
    unsigned k=0;
    for(unsigned j=2;source && j<=PILOT_SLOTS && !k;j++) if(pslots[j].player==source) k=j;
    int entered=0;
    if(k && patk_told_test) {
        const int faction=mpp_faction_enter(k);
        patk_told_test(k,event,time);InterlockedIncrement64(&patk_told);
        if(faction) {mpp_faction_leave(k);InterlockedIncrement64(&patk_faction);}
    }
    else if(k) {
        entered=pstk_scope_slot==k?0:pslot_enter(k);
        if(pstk_scope_slot==k) {
            const int faction=mpp_faction_enter(k);
            pvehk_forward(k,event,time);InterlockedIncrement64(&patk_told);
            if(faction) {mpp_faction_leave(k);InterlockedIncrement64(&patk_faction);}
        }
        else InterlockedIncrement64(&patk_unscoped);
    }
    ((void(*)(void*,void*,double,unsigned char))(void*)(X4P(PATK_POST)))(source,event,time,immediate);
    if(entered) (void)pslot_leave(k);
}
/* Object::vfunc126's post (0x6d0cd4): a player-owned object attacked something, and X4 tells the universe player
 * (PlayerOwnedObjectAttackedObjectEvent, the attacker's ID at +0x28; MD event_player_owned_attacked_object). The bail-out
 * of a crewed target is decided there (notifications.xml PlayerOwnedShipAttacks: hull below 75 %, shield below 20 %, a
 * chance quartered unless the attacker is player.occupiedship, every 30 s; the pilot bails when the rest of the crew has).
 * Outside every scope that player is player 1, so slot k's ship got a quarter of the chance and player 1's lines. When the
 * attacker is the ship slot k's player controls, the event goes to P_k as the attack itself does (patk_post). */
static uint64_t patk_ship_runtime(unsigned k) {
    unsigned char *ship=pslots[k].player?patk_controlled(pslots[k].player):NULL;uint64_t id=0;
    return ship && read_local(ship+8,&id,8)?id:0;
}
/* vfunc126's owner call (0x6d0b99): X4 posts the player-owned attack only for an attacker the player faction owns. In
 * factions mode slot k's ship and fleet belong to slot k's own company (x4lan_player<k>), so nothing was posted and no bail
 * was rolled for player 2..N (0.24.0 manual test, 1 Dec: owner=0, no event_player_owned_attacked_object all session). The
 * owner a slot's company: X4's player faction of the moment (the attack is a player's, as player 1's company's is), and the
 * slot is remembered for the post that follows on this thread. Coop: every slot is the player faction, X4's own answer. */
static __attribute__((noinline)) void *patk_owner_answer(void *object) {
    void *owner=patk_owner_test?patk_owner_test(object):uitrade_owner(object);
    void *volatile *cell=patk_cell_test?patk_cell_test():uitrade_player_faction();
    void *now=cell?*cell:NULL;
    patk_owner_slot=0;
    if(!owner || !now || owner==now) return owner;
    for(unsigned k=2;k<=pilot_slot_count && k<=PILOT_SLOTS;k++) {
        unsigned char *ship=pilot_slots[k-1].object;
        if(ship && (patk_owner_test?patk_owner_test(ship):uitrade_owner(ship))==owner) {
            patk_owner_slot=k;InterlockedIncrement64(&patk_company[k]);return now;
        }
    }
    return owner;
}
static void patk_owner_post(unsigned char *source,unsigned char *event,double time,unsigned char immediate) {
    uint64_t id=0;unsigned k=0;const unsigned company=patk_owner_slot;
    patk_owner_slot=0;
    InterlockedIncrement64(&patk_owner_calls);
    if(event && read_local(event+0x28,&id,8) && id) InterlockedExchange64(&patk_owner_last,(LONG64)id);
    if(id) for(unsigned j=2;j<=PILOT_SLOTS && !k;j++) if(patk_ship_runtime(j)==id) k=j;
    if(k) {InterlockedIncrement64(&patk_owner_posts);patk_post(pslots[k].player,event,time,immediate);return;}
    /* another ship of slot k's own company: on P_k, as player 1's fleet's goes to player 1 (the roll's quarter chance) */
    if(company && pslots[company].player) {InterlockedIncrement64(&patk_fleet_posts);patk_post(pslots[company].player,event,time,immediate);return;}
    ((void(*)(void*,void*,double,unsigned char))(void*)(X4P(PATK_POST)))(source,event,time,immediate);
}
/* The relation boost's question at 0x520628: is this weapon's shot the player's own (1: X4's full weight). X4's answer first
 * (the controller's vfunc +0x80); else a gun the fire lease holds for the slot whose ship is the attacker, with the lease's
 * Mindless controller on it, is that slot's player's aimed gun. X4 asks this only after it found its player controlling the
 * attacker. */
static unsigned char patk_manual(unsigned char *weapon,unsigned char *attacker) {
    unsigned char *controller=NULL;void **vtable=NULL,*players=NULL;
    if(!weapon || !read_local(weapon+PATK_WEAPON_CONTROLLER,&controller,8) || !controller) {InterlockedIncrement64(&patk_stray);return 0;}
    if(read_local(controller,&vtable,8) && vtable && read_local((unsigned char*)vtable+PATK_CONTROLLER_PLAYERS,&players,8) && players &&
       ((unsigned char(*)(void*))players)(controller)) {InterlockedIncrement64(&patk_boost[0]);return 1;}
    if(attacker && pfire_is(controller,PFIRE_MINDLESS_VTABLE))
        for(unsigned i=0;i<pilot_slot_count && i<PILOT_SLOTS;i++) {
            const pfire_slot *f=&pfire_slots[i];
            if(!f->leased || pilot_slots[i].object!=attacker) continue;
            for(unsigned g=0;g<f->count && g<PFIRE_GUNS;g++)
                if(f->guns[g].object==weapon && f->guns[g].controller==controller) {InterlockedIncrement64(&patk_boost[i+1]);return 1;}
        }
    InterlockedIncrement64(&patk_stray);return 0;
}
/* Own companies: what an attack costs in reputation (md.Notifications.IllegalActivityRetaliate: add_faction_relation
 * faction="faction.player" otherfaction="$lawnpc.owner"; the police's own answer, signal 'police', names the attacker's
 * ship already). MD folds faction.player into player 1's faction when the script is loaded, so a slot k's frame that runs
 * with slot k's faction as the player faction (mpp_faction_open: its notices, its owned missions, the shared scripts that
 * hear its attack; g_PlayerFaction is slot k's there) still charged player 1's company. Both calls of
 * FactionRelationAction::Execute are calls of the page's +0xd0 / +0xe0: inside slot k's faction scope player 1's faction
 * on either side is slot k's, as every engine call there sees it. Outside, and in coop (no scope opens: the same
 * faction), X4's own call. The same on every client (the scope is the simulation's). Status relations=. */
static void *volatile *(*patk_true_cell_test)(void);  /* tests: X4's player faction */
typedef uint64_t (*patk_rel_add_fn)(void *,void *,float,int);
typedef uint64_t (*patk_rel_set_fn)(void *,void *,float,int,unsigned char);
static patk_rel_add_fn patk_rel_add_test;static patk_rel_set_fn patk_rel_set_test;   /* tests: X4's two calls */
static void *patk_rel_side(void *faction) {
    const unsigned k=mpp_faction_open;
    if(k>=2 && k<=PILOT_SLOTS && faction && faction==mpp_faction_saved && mpp_faction_put) {InterlockedIncrement64(&patk_relations[k]);return mpp_faction_put;}
    if(!k && faction && faction==(patk_true_cell_test?*patk_true_cell_test():fpres_true_player())) InterlockedIncrement64(&patk_relations[1]);   /* player 1's own */
    return faction;
}
static __attribute__((noinline)) uint64_t patk_rel_add(void *faction,void *other,float value,int reason) {
    faction=patk_rel_side(faction);other=patk_rel_side(other);
    return (patk_rel_add_test?patk_rel_add_test:(patk_rel_add_fn)(void*)(X4P(PATK_REL_ADD)))(faction,other,value,reason);
}
static __attribute__((noinline)) uint64_t patk_rel_set(void *faction,void *other,float value,int reason,unsigned char flag) {
    faction=patk_rel_side(faction);other=patk_rel_side(other);
    return (patk_rel_set_test?patk_rel_set_test:(patk_rel_set_fn)(void*)(X4P(PATK_REL_SET)))(faction,other,value,reason,flag);
}
/* Own companies: a ship claimed with the suit's repair laser (md.SignalLeaks.PlayerScannedClaimLeak: claim_ship
 * target="$ship" pilot="player.entity" faction="faction.player", heard by slot k inside its scope) went to player 1's
 * company: faction.player is folded at load (live 2 Dec 01:30, factions: player 2's claim, LEAK_CLAIMED owner=player).
 * ClaimShipAction::Execute's call of the target's Claim (vfunc +0x1f40, 0xbbe38d, crosses a 16-byte block: written whole)
 * is a call of the page's +0xf0, and so is the pilot= path's call r9 (0xbbe301: mov r9 loads the stub instead of the
 * vfunc; md.SignalLeaks names a pilot): a claim for X4's player faction by slot k's player entity (k >= 2) is for slot k's own
 * company, made inside slot k's faction scope so that Claim's own player test (its post on the universe's player, slot k's
 * there: the claimed-ship notice) holds as for player 1. Coop: slot k's company is the player faction, X4's own call.
 * The same on every client (the MD frame and the slot's ship are the simulation's). Status claims= per slot. */
typedef uint64_t (*patk_claim_fn)(void *,void *,void *);
static void *(*patk_slot_faction_test)(unsigned k);   /* tests: slot k's own faction */
static __attribute__((noinline)) uint64_t patk_claim(void *ship,void *pilot,void *faction) {
    unsigned k=0;
    for(unsigned j=2;pilot && j<=PILOT_SLOTS && !k;j++) if(pslots[j].player==pilot) k=j;
    void *const player=patk_true_cell_test?*patk_true_cell_test():fpres_true_player();
    void *const own=k && faction && faction==player?(patk_slot_faction_test?patk_slot_faction_test(k):uitrade_slot_faction(k)):NULL;
    int scope=0;
    if(own && own!=player) {faction=own;scope=mpp_faction_enter(k);InterlockedIncrement64(&patk_claims[k]);}
    void **vtable=*(void***)ship;
    const uint64_t r=((patk_claim_fn)vtable[PATK_CLAIM_SLOT/8])(ship,pilot,faction);
    if(scope) mpp_faction_leave(k);
    return r;
}
/* The redirected calls: X4's call of PostEvent at each site, ours to the page's jump. */
static const struct {unsigned rva,stub;} patk_calls[]={{PATK_POST_SITE,PATK_POST_STUB},{PATK_OWNER_SITE,PATK_OWNER_STUB}};
#define PATK_CALLS (sizeof(patk_calls)/sizeof(*patk_calls))
/* sub rsp,0x20; mov rcx,rsi; mov rdx,rdi; mov r8,rbp; call [handler]; add rsp,0x20; test rax,rax; je +9; mov rbp,rax;
 * jmp [player path]; jmp [attacked-by path]; the three addresses at +0x30. At +0x60 and +0x70 the posts' jumps:
 * jmp [rip]; patk_post / patk_owner_post. */
static void patk_write_stub(unsigned char *p) {
    static const unsigned char code[0x2b]={0x48,0x83,0xec,0x20, 0x48,0x89,0xf1, 0x48,0x89,0xfa, 0x49,0x89,0xe8,
        0xff,0x15,0x1d,0,0,0, 0x48,0x83,0xc4,0x20, 0x48,0x85,0xc0, 0x74,0x09, 0x48,0x89,0xc5,
        0xff,0x25,0x13,0,0,0, 0xff,0x25,0x15,0,0,0};
    static const unsigned char jump[6]={0xff,0x25,0,0,0,0};
    void *const data[3]={(void*)patk_attacker,(void*)(X4P(PATK_PLAYER_PATH)),(void*)(X4P(PATK_GROUP_PATH))};
    void *const targets[PATK_CALLS]={(void*)patk_post,(void*)patk_owner_post};
    memset(p,0xcc,PATK_STUB_SIZE);
    memcpy(p,code,sizeof(code));memcpy(p+PATK_STUB_HANDLER,data,sizeof(data));
    for(unsigned i=0;i<PATK_CALLS;i++) {memcpy(p+patk_calls[i].stub,jump,6);memcpy(p+patk_calls[i].stub+6,&targets[i],8);}
    /* +0x80, jumped to from 0x520628 (rsp 16-aligned there): sub rsp,0x20; mov rcx,rsi; mov rdx,rbx; call [manual];
     * add rsp,0x20; test al,al; je +6; jmp [full]; jmp [stray]; the three addresses at +0xa8. */
    static const unsigned char boost[PATK_BOOST_STUB_CODE]={0x48,0x83,0xec,0x20, 0x48,0x89,0xf1, 0x48,0x89,0xda, 0xff,0x15,0x18,0,0,0,
        0x48,0x83,0xc4,0x20, 0x84,0xc0, 0x74,0x06, 0xff,0x25,0x12,0,0,0, 0xff,0x25,0x14,0,0,0};
    void *const boost_data[3]={(void*)patk_manual,(void*)(X4P(PATK_BOOST_FULL)),(void*)(X4P(PATK_BOOST_STRAY))};
    memcpy(p+PATK_BOOST_STUB,boost,sizeof(boost));memcpy(p+PATK_BOOST_STUB+0x28,boost_data,sizeof(boost_data));
    {void *const answer=(void*)patk_owner_answer;memcpy(p+PATK_OWNER_ANSWER_STUB,jump,6);memcpy(p+PATK_OWNER_ANSWER_STUB+6,&answer,8);}
    {void *const add=(void*)patk_rel_add,*const set=(void*)patk_rel_set;
     memcpy(p+PATK_REL_ADD_STUB,jump,6);memcpy(p+PATK_REL_ADD_STUB+6,&add,8);memcpy(p+PATK_REL_SET_STUB,jump,6);memcpy(p+PATK_REL_SET_STUB+6,&set,8);}
    {void *const claim=(void*)patk_claim;memcpy(p+PATK_CLAIM_STUB,jump,6);memcpy(p+PATK_CLAIM_STUB+6,&claim,8);}
}
/* The decision stub's unwind entry (lockstep_unwind.h): in 0x51ff10's frame (jumped to from 0x520172), sub rsp,0x20. */
static int patk_unwind(void) {
    static const unwind_op_t ops[1]={UNWIND_ALLOC(4,0x20)};
    return unwind_stub_add("pilot_attack",patk_page,0x2b,PATK_SITE,ops,1)!=NULL &&
           unwind_stub_add("pilot_attack_boost",patk_page+PATK_BOOST_STUB,PATK_BOOST_STUB_CODE,PATK_BOOST_SITE,ops,1)!=NULL;
}
static int patk_stub_intact(void) {
    unsigned char want[PATK_STUB_SIZE];
    if(!patk_page) return 0;
    patk_write_stub(want);return !memcmp(patk_page,want,sizeof(want));
}
/* The ten bytes of the decision and the five of each post call, original (0) or ours (1). */
static void patk_site_bytes(int ours,unsigned char out[10]) {
    memcpy(out,patk_site_original,10);
    if(!ours) return;
    out[0]=0xe9;int32_t rel=(int32_t)((intptr_t)patk_page-(intptr_t)(X4P(PATK_SITE)+5));memcpy(out+1,&rel,4);
}
/* An extra site's bytes: original, or its jump/call of the page's stub, nops to its end (opcode 0x49: mov r9, the stub's
 * address - the claim's pilot path calls r9 a few instructions on, with its own arguments). */
static void patk_extra_bytes(unsigned i,int ours,unsigned char out[10]) {
    memcpy(out,patk_extra[i].original,patk_extra[i].size);
    if(!ours) return;
    if(patk_extra[i].opcode==0x49) {unsigned char *const at=patk_page+patk_extra[i].stub;out[0]=0x49;out[1]=0xb9;memcpy(out+2,&at,8);return;}
    out[0]=patk_extra[i].opcode;int32_t rel=(int32_t)((intptr_t)(patk_page+patk_extra[i].stub)-(intptr_t)(X4P(patk_extra[i].rva)+5));memcpy(out+1,&rel,4);
    memset(out+5,0x90,patk_extra[i].size-5);
}
static void patk_call_bytes(unsigned i,int ours,unsigned char out[5]) {
    out[0]=0xe8;
    int32_t rel=(int32_t)((intptr_t)(ours?patk_page+patk_calls[i].stub:X4P(PATK_POST))-(intptr_t)(X4P(patk_calls[i].rva)+5));memcpy(out+1,&rel,4);
}
/* 0 every site original, 1 every site ours, -1 anything else. */
static int patk_state(void) {
    unsigned char now[10],want[10],call[5],want_call[5],extra[PATK_EXTRA][10],want_extra[10];
    if(!read_local(X4P(PATK_SITE),now,10)) return -1;
    for(unsigned i=0;i<PATK_EXTRA;i++) if(!read_local(X4P(patk_extra[i].rva),extra[i],patk_extra[i].size)) return -1;
    for(int ours=0;ours<=1;ours++) {
        if(ours && !patk_page) break;
        patk_site_bytes(ours,want);
        int same=!memcmp(now,want,10);
        for(unsigned i=0;same && i<PATK_EXTRA;i++) {patk_extra_bytes(i,ours,want_extra);same=!memcmp(extra[i],want_extra,patk_extra[i].size);}
        for(unsigned i=0;same && i<PATK_CALLS;i++) {
            if(!read_local(X4P(patk_calls[i].rva),call,5)) return -1;
            patk_call_bytes(i,ours,want_call);same=!memcmp(call,want_call,5);
        }
        if(same) return ours;
    }
    return -1;
}
static int patk_pins(void) {
    if(!patk_pins_checked) {
        patk_pins_checked=1;
        for(unsigned i=0;i<sizeof(patk_pins_list)/sizeof(*patk_pins_list);i++)
            if(!hash_ok(X4P(patk_pins_list[i].rva),patk_pins_list[i].size,patk_pins_list[i].sha)) patk_pins_checked=-1;
    }
    return patk_pins_checked==1;
}
static unsigned char *patk_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(PATK_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int reach=1;
            for(unsigned i=0;i<PATK_CALLS+1+PATK_EXTRA;i++) {
                intptr_t d=(intptr_t)p-(intptr_t)(X4P((i<PATK_CALLS?patk_calls[i].rva:i==PATK_CALLS?PATK_SITE:patk_extra[i-PATK_CALLS-1].rva))+5);
                if(!(d>INT32_MIN+0x1000 && d<INT32_MAX-0x1000)) reach=0;
            }
            if(reach) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* A site that crosses a 16-byte block: one write while nothing runs there (before the first tick, after the last). */
static int patk_write_whole(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n) {
    unsigned char *at=X4P(rva);DWORD old,ignored;
    if(memcmp(at,expected,n) || !VirtualProtect(at,n,PAGE_EXECUTE_READWRITE,&old)) return 0;
    memcpy(at,value,n);VirtualProtect(at,n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),at,n);return 1;
}
static int patk_extra_swap(unsigned i,const unsigned char *from,const unsigned char *to) {
    return patk_extra[i].crossing?patk_write_whole(patk_extra[i].rva,from,to,patk_extra[i].size):view_cas_bytes(patk_extra[i].rva,from,to,patk_extra[i].size);
}
/* Every site by CAS (the two relation calls written whole), the posts first (reached only through code ours or X4's own
 * path); one fails: none. */
static int patk_swap(int ours) {
    unsigned char a[10],b[10],c[5],d[5],e[10],g[10];
    patk_site_bytes(!ours,a);patk_site_bytes(ours,b);
    if(ours) {
        unsigned done=0,extra=0;
        for(;done<PATK_CALLS;done++) {patk_call_bytes(done,0,c);patk_call_bytes(done,1,d);if(!view_cas_bytes(patk_calls[done].rva,c,d,5)) break;}
        if(done==PATK_CALLS)
            for(;extra<PATK_EXTRA;extra++) {patk_extra_bytes(extra,0,e);patk_extra_bytes(extra,1,g);if(!patk_extra_swap(extra,e,g)) break;}
        if(extra==PATK_EXTRA && view_cas_bytes(PATK_SITE,a,b,10)) return 1;
        while(extra--) {patk_extra_bytes(extra,1,e);patk_extra_bytes(extra,0,g);(void)patk_extra_swap(extra,e,g);}
        while(done--) {patk_call_bytes(done,1,c);patk_call_bytes(done,0,d);(void)view_cas_bytes(patk_calls[done].rva,c,d,5);}
        return 0;
    }
    if(!view_cas_bytes(PATK_SITE,a,b,10)) return 0;
    int ok=1;
    for(unsigned i=0;i<PATK_EXTRA;i++) {patk_extra_bytes(i,1,e);patk_extra_bytes(i,0,g);if(!patk_extra_swap(i,e,g)) ok=0;}
    for(unsigned i=0;i<PATK_CALLS;i++) {patk_call_bytes(i,1,c);patk_call_bytes(i,0,d);if(!view_cas_bytes(patk_calls[i].rva,c,d,5)) ok=0;}
    return ok;
}
/* With the fire lease's arm (ui thread, before the first tick). Refused: the fire lease refuses too (fail closed). */
static int patk_arm(void) {
    if(patk_installed) return 1;
    if(!patk_pins() || patk_state()!=0) {patk_stage="pins";return 0;}
    if(!patk_page) patk_page=patk_alloc_page();
    DWORD old,ignored;
    if(!patk_page || !VirtualProtect(patk_page,0x1000,PAGE_READWRITE,&old)) {patk_stage="page";return 0;}
    patk_write_stub(patk_page);
    if(!VirtualProtect(patk_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {patk_stage="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),patk_page,0x1000);
    if(!patk_unwind()) {patk_stage="unwind";return 0;}
    patk_own=patk_group=patk_told=patk_unscoped=patk_owner_posts=patk_failures=0;memset((void*)patk_slot,0,sizeof(patk_slot));
    patk_stray=patk_owner_calls=patk_owner_last=patk_fleet_posts=patk_faction=0;memset((void*)patk_boost,0,sizeof(patk_boost));
    memset((void*)patk_company,0,sizeof(patk_company));memset((void*)patk_relations,0,sizeof(patk_relations));memset((void*)patk_claims,0,sizeof(patk_claims));
    patk_restored=0;
    if(!patk_swap(1)) {patk_stage="cas";return 0;}
    patk_done=1;patk_installed=1;patk_stage="armed";return 1;
}
static int patk_owned(void) {return !patk_done || (patk_state()==1 && patk_stub_intact());}
/* Every gate tick; a failure stops the gate with reason 240. */
static int patk_check(void) {
    if(!patk_installed) return 1;
    if(InterlockedCompareExchange64(&patk_failures,0,0)) return 0;
    const char *why=patk_owned()?NULL:patk_state()!=1?"site_changed":"page_changed";
    if(why) {patk_stage=why;InterlockedIncrement64(&patk_failures);return 0;}
    return 1;
}
/* At stop: the sites back by CAS (a foreign value is left); the page stays, so a call already past the jump returns. */
static void patk_restore(void) {
    if(!patk_installed) return;
    if(patk_done && patk_state()==1 && patk_swap(0)) patk_done=0;
    if(!patk_done) {patk_installed=0;patk_restored=1;}
}
static int patk_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"attacks=%s own=%lld group=%lld told=%lld unscoped=%lld owner=%lld slots=",patk_stage,(long long)patk_own,
                   (long long)patk_group,(long long)patk_told,(long long)patk_unscoped,(long long)patk_owner_posts);
    for(unsigned k=1;n>0 && (size_t)n<capacity && k<=PILOT_SLOTS;k++)
        n+=snprintf(out+n,capacity-(size_t)n,"%s%lld",k>1?"/":"",(long long)patk_slot[k]);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," boosts=%lld",(long long)patk_boost[0]);
    for(unsigned k=1;n>0 && (size_t)n<capacity && k<=PILOT_SLOTS;k++) n+=snprintf(out+n,capacity-(size_t)n,"/%lld",(long long)patk_boost[k]);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," stray=%lld owner_calls=%lld owner_last=%016llx fleet=%lld faction=%lld company=",(long long)patk_stray,
                                              (long long)patk_owner_calls,(unsigned long long)patk_owner_last,(long long)patk_fleet_posts,
                                              (long long)patk_faction);
    for(unsigned k=2;n>0 && (size_t)n<capacity && k<=PILOT_SLOTS;k++) n+=snprintf(out+n,capacity-(size_t)n,"%s%lld",k>2?"/":"",(long long)patk_company[k]);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," relations1=%lld relations=",(long long)patk_relations[1]);
    for(unsigned k=2;n>0 && (size_t)n<capacity && k<=PILOT_SLOTS;k++) n+=snprintf(out+n,capacity-(size_t)n,"%s%lld",k>2?"/":"",(long long)patk_relations[k]);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," claims=");
    for(unsigned k=2;n>0 && (size_t)n<capacity && k<=PILOT_SLOTS;k++) n+=snprintf(out+n,capacity-(size_t)n,"%s%lld",k>2?"/":"",(long long)patk_claims[k]);
    return n>0 && (size_t)n<capacity?n:0;
}
