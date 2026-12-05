/* lockstep_fpc_base.h: whose FPC base becomes its seat (synthetic: the players, their ships, the seat function, the seat's
 * own target and X4's copy are substituted; the entry, the trampoline's source bytes and the seat function are checked
 * against the image below). */
static unsigned test_fpcb_copied,test_fpcb_seats,test_fpcb_targets;static void *test_fpcb_copy_of;
static unsigned char test_fpcb_bridge[0x100];        /* a seat's own target (an L bridge): answers every position */
static int test_fpcb_no_target;
static void test_fpcb_original(void *fpc) {++test_fpcb_copied;test_fpcb_copy_of=fpc;}
static unsigned char test_fpcb_seat(void *ship,float *out,void *room,const int *position) {
    ++test_fpcb_seats;(void)room;
    if(ship==(void*)test_fpcb_bridge) {out[0]=0.0f;out[1]=1.25f;out[2]=-2.5f;return 1;}
    if(*position==7) return 0;                                  /* a position without a seat */
    out[0]=0.0f;out[1]=-0.0383f;out[2]=-0.1493f;               /* the scout's seat: con_uianchor - con_cockpit */
    return 1;
}
static void *test_fpcb_target(const pslot_slot *s) {++test_fpcb_targets;(void)s;return test_fpcb_no_target?NULL:(void*)test_fpcb_bridge;}
static void test_fpcb_base_is(const unsigned char *fpc,float y,float z) {
    float b[16];memcpy(b,fpc+FPCB_BASE,64);
    assert(b[0]==0.0f && b[1]==y && b[2]==z && b[3]==0.0f && b[4]==1.0f && b[9]==1.0f && b[14]==1.0f && b[5]==0.0f && b[15]==0.0f);
}
static void test_fpc_base(void) {
    static __attribute__((aligned(16))) unsigned char p1[0x7000],fpc[0x400],other[0x400],ship[0x800],room[0x100],slot2_room[0x100];
    static __attribute__((aligned(16))) unsigned char p2[0x7000],fpc2[0x400],suit[0x800],ship2[0x800],room2[0x100];
    static pslot_slot saved_slots[PILOT_SLOTS+1];static pfslot_slot saved_foot[PILOT_SLOTS+1];
    unsigned char *const saved_p1=pslot_p1,*const saved_ship=pilot_slots[0].object;const int saved_mode=fpcb_mode;
    const fpcb_seat_fn saved_seat=fpcb_seat;const fpcb_fn saved_original=fpcb_original_test;
    void *(*const saved_target)(const pslot_slot*)=fpcb_target_of;
    unsigned char *at=fpc,*parent=room,*cockpit=room,*none=NULL;int position=3;
    memcpy(saved_slots,pslots,sizeof(pslots));memcpy(saved_foot,pfslots,sizeof(pfslots));
    for(unsigned k=2;k<=PILOT_SLOTS;k++) {pslots[k].player=NULL;pfslots[k].fpc=NULL;}
    memset(p1,0,sizeof(p1));memset(fpc,0x11,sizeof(fpc));memset(other,0x22,sizeof(other));memset(ship,0,sizeof(ship));
    memcpy(p1+FPCB_MOVEMENT,&at,8);memcpy(p1+FPCB_PARENT,&parent,8);memcpy(p1+FPCB_POSITION,&position,4);memcpy(ship+PSLOT_ROOM,&cockpit,8);
    pslot_p1=p1;pilot_slots[0].object=ship;fpcb_seat=test_fpcb_seat;fpcb_original_test=test_fpcb_original;fpcb_target_of=test_fpcb_target;
    fpcb_calls=fpcb_p1=fpcb_seated=fpcb_original=fpcb_slots=fpcb_slot_seated=fpcb_slot_target=fpcb_kept=0;
    test_fpcb_copied=test_fpcb_seats=test_fpcb_targets=0;test_fpcb_no_target=0;
    /* On: the canonical player's FPC, seated in its ship's cockpit room, gets the seat; X4's copy does not run. */
    fpcb_mode=FPCB_ON;fpcb_copy(fpc);test_fpcb_base_is(fpc,-0.0383f,-0.1493f);
    assert(!test_fpcb_copied && test_fpcb_seats==1 && fpcb_seated==1 && fpcb_p1==1 && fpc[FPCB_BASE+64]==0x11);
    /* A controller of no player (an NPC's): X4's copy, nothing written. */
    fpcb_copy(other);assert(test_fpcb_copied==1 && test_fpcb_copy_of==other && other[FPCB_BASE]==0x22 && fpcb_p1==1 && !fpcb_slots);
    /* Seated in the ship itself (no room): the seat too. */
    parent=ship;memcpy(p1+FPCB_PARENT,&parent,8);memset(fpc+FPCB_BASE,0x11,64);fpcb_copy(fpc);assert(fpcb_seated==2 && test_fpcb_copied==1);
    /* On foot elsewhere (a station room): X4's copy. */
    parent=slot2_room;memcpy(p1+FPCB_PARENT,&parent,8);fpcb_copy(fpc);assert(test_fpcb_copied==2 && fpcb_seated==2);
    /* A presentation scope holds slot k's room and position on the player: the canonical ones count. */
    pres_parent_saved=room;memcpy(&pres_position_saved,&position,4);InterlockedExchange(&pres_open,1);
    fpcb_copy(fpc);assert(fpcb_seated==3 && test_fpcb_copied==2);
    InterlockedExchange(&pres_open,0);pres_parent_saved=NULL;
    /* No seat found: X4's copy (the canonical player's seat is asked of its ship only, open). */
    parent=room;memcpy(p1+FPCB_PARENT,&parent,8);position=7;memcpy(p1+FPCB_POSITION,&position,4);
    fpcb_copy(fpc);assert(test_fpcb_copied==3 && fpcb_seated==3 && test_fpcb_seats==4 && !test_fpcb_targets);
    /* Slot 2's player in its suit (a ship without a cockpit room: its seat's room is the suit), its controller made at its
     * first stand-up: 3 Dec, X4 copied each client's own camera into it every tick. Now the seat, X4's copy not run. */
    {   unsigned char *ctl=fpc2,*up=suit;int pos=3;pslot_slot *s=&pslots[2];
        memset(p2,0,sizeof(p2));memset(fpc2,0x33,sizeof(fpc2));memset(suit,0,sizeof(suit));memset(ship2,0,sizeof(ship2));
        memcpy(p2+FPCB_MOVEMENT,&ctl,8);memcpy(p2+FPCB_PARENT,&up,8);memcpy(p2+FPCB_POSITION,&pos,4);
        s->player=p2;s->ship=suit;s->room=suit;s->seated=1;s->walking=0;
        fpcb_copy(fpc2);test_fpcb_base_is(fpc2,-0.0383f,-0.1493f);
        assert(test_fpcb_copied==3 && fpcb_slots==1 && fpcb_slot_seated==1 && test_fpcb_seats==5 && fpc2[FPCB_BASE+64]==0x33 && fpc2[FPCB_BASE-1]==0x33);
        /* In a ship's cockpit room: the seat of that ship. */
        up=room2;memcpy(p2+FPCB_PARENT,&up,8);memcpy(ship2+PSLOT_ROOM,&up,8);s->ship=ship2;s->room=room2;
        memset(fpc2+FPCB_BASE,0x33,64);fpcb_copy(fpc2);test_fpcb_base_is(fpc2,-0.0383f,-0.1493f);assert(fpcb_slot_seated==2 && test_fpcb_copied==3);
        /* Found by the controller its stand-up made while another one is its movement controller. */
        memcpy(p2+FPCB_MOVEMENT,&none,8);pfslots[2].fpc=fpc2;memset(fpc2+FPCB_BASE,0x33,64);
        fpcb_copy(fpc2);test_fpcb_base_is(fpc2,-0.0383f,-0.1493f);assert(fpcb_slot_seated==3 && fpcb_slots==3);
        pfslots[2].fpc=NULL;memcpy(p2+FPCB_MOVEMENT,&ctl,8);
        /* The ship answers no seat for the position (an L bridge): the seat's own target's. */
        pos=7;memcpy(p2+FPCB_POSITION,&pos,4);memset(fpc2+FPCB_BASE,0x33,64);
        fpcb_copy(fpc2);test_fpcb_base_is(fpc2,1.25f,-2.5f);
        assert(fpcb_slot_seated==4 && fpcb_slot_target==1 && test_fpcb_targets==1 && test_fpcb_seats==9 && test_fpcb_copied==3);
        /* Neither answers: the base stays, X4's copy not run. */
        test_fpcb_no_target=1;memset(fpc2+FPCB_BASE,0x33,64);fpcb_copy(fpc2);
        assert(fpc2[FPCB_BASE]==0x33 && fpc2[FPCB_BASE+63]==0x33 && fpcb_kept==1 && test_fpcb_copied==3 && fpcb_slot_seated==4 && test_fpcb_targets==2);
        test_fpcb_no_target=0;pos=3;memcpy(p2+FPCB_POSITION,&pos,4);
        /* Walking, or its parent another room than its seat's: kept, no seat asked. */
        s->walking=1;fpcb_copy(fpc2);assert(fpcb_kept==2 && fpc2[FPCB_BASE]==0x33 && test_fpcb_seats==10);s->walking=0;
        up=slot2_room;memcpy(p2+FPCB_PARENT,&up,8);fpcb_copy(fpc2);assert(fpcb_kept==3 && fpc2[FPCB_BASE]==0x33 && test_fpcb_seats==10);
        up=room2;memcpy(p2+FPCB_PARENT,&up,8);
        assert(test_fpcb_copied==3 && fpcb_slots==7 && fpcb_p1==5);
    }
    /* Observe: counted, X4's copy runs, for the canonical player and a slot alike. */
    position=3;memcpy(p1+FPCB_POSITION,&position,4);fpcb_mode=FPCB_OBSERVE;fpcb_copy(fpc);assert(test_fpcb_copied==4 && fpcb_p1==6 && fpcb_seated==3);
    fpcb_copy(fpc2);assert(test_fpcb_copied==5 && test_fpcb_copy_of==fpc2 && fpcb_slots==8 && fpcb_slot_seated==4);
    {char row[320];assert(fpcb_status(row,sizeof(row)) &&
        strstr(row," mode=observe calls=15 p1=6 seated=3 original=5 slots=8 slot_seated=4 slot_target=1 kept=3 "));}
    /* Arming refuses an unknown mode and a late call. */
    {const int installed=fpcb_installed;fpcb_installed=0;assert(!fpcb_arm(3));const uint64_t issued=stats.issued;stats.issued=5;
     assert(!fpcb_arm(FPCB_ON));stats.issued=issued;fpcb_installed=installed;}
    pslot_p1=saved_p1;pilot_slots[0].object=saved_ship;fpcb_mode=saved_mode;fpcb_seat=saved_seat;fpcb_original_test=saved_original;
    fpcb_target_of=saved_target;memcpy(pslots,saved_slots,sizeof(pslots));memcpy(pfslots,saved_foot,sizeof(pfslots));
    fpcb_calls=fpcb_p1=fpcb_seated=fpcb_original=fpcb_slots=fpcb_slot_seated=fpcb_slot_target=fpcb_kept=0;
    puts("fpc base: the canonical player's FPC at its seat (cockpit room, the ship, in a presentation scope) gets the seat's "
         "UI anchor and X4's camera copy does not run; a slot's FPC at its seat (its suit, a cockpit room, the controller its "
         "stand-up made) gets its seat's, or its seat's own target's where the ship answers none, and never X4's copy: off "
         "its seat or without a seat it is kept; a controller of no player, the canonical player on foot or without a seat "
         "and observe go to X4's copy; arming refuses another mode and a late call PASS");
}
/* The live pin on X4 9.00's own image: the copy's bytes, the two instructions the trampoline re-issues (the universe load
 * is rip-relative to VPL_UNIVERSE), its three callers, and the seat function. */
static void test_fpc_base_native_image(const char *path) {
    unsigned char *const m=test_pmath_map(path);
    assert(hash_ok(X4B(m,FPCB_FN),FPCB_SIZE,FPCB_SHA) && !memcmp(X4B(m,FPCB_FN),fpcb_head,sizeof(fpcb_head)));
    {static const unsigned char load[3]={0x48,0x8b,0x05};int32_t rel;
     assert(!memcmp(X4B(m,FPCB_FN)+4,load,3));memcpy(&rel,X4B(m,FPCB_FN)+7,4);assert(X4REL(FPCB_RESUME,rel)==VPL_UNIVERSE && FPCB_FN+11u==FPCB_RESUME);}
    static const uint32_t sites[3]={0x9fa1dbu,0xd7ceafu,0xd813beu};
    for(unsigned i=0;i<3;i++) {int32_t rel;assert(X4B(m,sites[i])[0]==0xe8);memcpy(&rel,X4B(m,sites[i])+1,4);assert(X4REL(sites[i]+5u,rel)==FPCB_FN);}
    assert(hash_ok(X4B(m,FPCB_SEAT),FPCB_SEAT_SIZE,FPCB_SEAT_SHA));
    /* With the hook in, the other modules' pins of 0xd83220 (foot slots, walk and seat cameras) still see X4's bytes. */
    {   unsigned char *const base=pnat_base;const int installed=fpcb_installed;unsigned char head[5];
        static const unsigned char jump[5]={0xe9,0x11,0x22,0x33,0x44};
        memcpy(head,X4B(m,FPCB_FN),5);memcpy(X4B(m,FPCB_FN),jump,5);pnat_base=m;fpcb_installed=1;
        assert(!hash_ok(X4B(m,FPCB_FN),FPCB_SIZE,FPCB_SHA) && fpcb_pin_hash(m,FPCB_FN,FPCB_SIZE,FPCB_SHA));
        assert(fpcb_pin_hash(m,FPCB_SEAT,FPCB_SEAT_SIZE,FPCB_SEAT_SHA) && !fpcb_pin_hash(m,FPCB_FN,FPCB_SIZE,FPCB_SEAT_SHA));
        fpcb_installed=0;assert(!fpcb_pin_hash(m,FPCB_FN,FPCB_SIZE,FPCB_SHA));
        memcpy(X4B(m,FPCB_FN),head,5);pnat_base=base;fpcb_installed=installed;
    }
    VirtualFree(m,0,MEM_RELEASE);
    puts("fpc base native image: the copy's pin and its two first instructions, its three callers, the seat function's pin, the other pins of the copy through the hook PASS");
}
