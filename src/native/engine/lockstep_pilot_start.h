/* A continued session's slots 2..N where they were saved (6 Dec 2026, the user: a save resumes every player exactly where
 * they were; live: player 2, saved out in its suit, sat in its fighter again with the suit left floating, and saved
 * standing in the ship it had claimed it sat in its fighter again).
 *   suit   the slot's hull is the saved suit itself (src/lockstep/launcher/milestone.py), so its first seat is in it, at the
 *          suit's saved place. Left to say: the slot is out in its suit (out 2) and which ship it left (d->home: the way
 *          home and the board need it; the saved ID, reversed). Event suited, as after an airlock: its oxygen and its HUD.
 *   foot   the slot's hull is its own ship. Its first seat there is untaken, as the suit's board makes it (pslot_seat: no
 *          controller, the ship's NPC pilot keeps its chair, pfslot_undocked and the bodies leave it alone), and once the
 *          window is open it stands up without X4's placement and is put into the saved room at the saved place, as the
 *          board puts it (lockstep_pilot_teleport.h ptele_board): the upward pointer, walk_room, X4's own 55d2a0. Event board.
 *   post   at a secondary post aboard another ship of its faction (lockstep_pilot_foot_slots.h pfslot_sit_post_aboard): on foot
 *          in that ship's room as above, then at the post in the same step, as its seat click sits it; its own ship stays its
 *          ship. A ship it may not sit in any more, or a post this X4 does not have: it stands there.
 *          Its player is marked as in the universe then (Component +0xd1, pfbody_place_seat): a seat that is taken gets the
 *          mark with its body, this one had none, and to X4 the player did not exist for as long as it walked (7 Dec, the
 *          user's save standing in a station: MD's distanceto failed at every step, GetNPCBlackboard "does not exist").
 * From the save alone (gate.pilot_slot_start_foot / _suit, before the first seat), at the same tick on every client. What
 * the save named is not there (the room gone, the hull no suit): the slot keeps its seat, event nostart. A joiner takes
 * what is still pending from its package (lockstep_pilot_join_modules.h m5). */
#define PSTART_LAG 2u   /* ticks into the window: the walking hook is live by then (pfslot_pass from take on) */
static uint64_t (*pstart_reverse_test)(uint64_t saved);   /* tests: in place of the world's identities */
static uint64_t pstart_runtime(uint64_t saved) {return !saved?0:pstart_reverse_test?pstart_reverse_test(saved):pilot_reverse(saved);}
static int pstart_drop(unsigned k) {memset(&pstart[k],0,sizeof(pstart[k]));pdeath_event("nostart",k);return 1;}
/* x, y, z and the forward axis' x and z as X4's PosRot: the position, then the rows right, up, forward. */
static void pstart_posrot(const float place[5],float out[16]) {
    const float s=place[3],c=place[4];
    memset(out,0,16*sizeof(float));
    out[0]=place[0];out[1]=place[1];out[2]=place[2];
    out[4]=c;out[6]=-s;out[9]=1.0f;out[12]=s;out[14]=c;
}
/* From the death module's pass, outside every scope: 1 done or not yet, 0 failed (pdeath_why names it). */
static int pstart_pass(unsigned k,uint64_t tick) {
    const pstart_slot p=pstart[k];pslot_slot *x=&pslots[k];pdeath_slot *d=&pdeath_slots[k-1];
    if(pilot_slots[k-1].dead || d->lost) {memset(&pstart[k],0,sizeof(pstart[k]));return 1;}
    if(!x->seated || !x->ship) return 1;
    if(p.kind==PSTART_SUIT) {
        void *vtable=NULL;
        if(d->out || !read_local(x->ship,&vtable,8) || vtable!=(void*)(X4B(pnat_base,PVEH_SUIT_VTABLE))) return pstart_drop(k);
        memset(&pstart[k],0,sizeof(pstart[k]));
        d->home=pstart_runtime(p.id);d->out=2;d->suit=0;d->suit_tick=0;d->ask=d->ranged=0;d->dock_tick=0;d->arrive=0;d->arrive_room=NULL;
        pvehk_watch_start(k,x->ship,tick);pdeath_event("suited",k);
        return 1;
    }
    if(p.kind!=PSTART_FOOT) return pstart_drop(k);
    if(tick<pilot_start+PSTART_LAG) return 1;
    unsigned char *room=NULL,*const old=x->room,life=1,in=0;uint64_t at=0;const uint64_t id=pstart_runtime(p.id);double now=0;int fault=0;
    if(!ptele_board_on() || x->walking || x->controller || !x->player || !id || !pdeath_find || !(room=pdeath_find(pdeath_map,id,4)) ||
       !read_local(room+8,&at,8) || at!=id || !read_local(room+PFBODY_LIFECYCLE,&life,1) || life || !read_local(room+PFBODY_PLACED,&in,1) || !in ||
       pfbody_up_id(room,0x54)!=id || !pnat_fn.time(&now)) return pstart_drop(k);
    memset(&pstart[k],0,sizeof(pstart[k]));
    __attribute__((aligned(16))) float place[16];pstart_posrot(p.place,place);
    if(!pfbody_release_slot(k)) {pdeath_why=pfbody_why;return 0;}   /* none (pfbody_seat_ok); for the order */
    if(!pslot_enter(k)) {pdeath_why="start_scope";return 0;}
    const int stood=pfslot_stand(k,now,0,NULL);
    if(stood) {
        x->docked=0;x->at_post=0;x->aboard=NULL;
        pfbody_place_seat(k);   /* in the universe for X4 and MD (its seat never had a body to say so): before the handler's events */
        *(unsigned char *volatile*)(x->player+0x70)=room;x->walk_room=room==x->room?NULL:room;
        __try {ptele_room_handler(x->player,x->player,now,room,place,1,1);}   /* X4's own: P_k in that room, the place */
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
        if(!fault && old!=room) pfbody_room_notice(k,old,room);
        if(!fault && p.post[0]) {
            unsigned char *const ship=pfslot_ship_here(k);const int position=pslot_post_index(p.post);int pilot=0;
            if(ship && position && read_local(X4B(pnat_base,PSLOT_PILOT_POSITION),&pilot,4) && position!=pilot && pfslot_may_post(k,ship))
                (void)pfslot_sit_post_aboard(k,position,ship);
        }
    }
    const int left=pslot_leave(k);
    if(!stood) {pdeath_why=pfslot_why;return 0;}
    if(fault) {pdeath_why="start_fault";return 0;}
    if(!left) {pdeath_why=pslot_leave_named("start_leave");return 0;}
    pdeath_event("board",k);
    return 1;
}
