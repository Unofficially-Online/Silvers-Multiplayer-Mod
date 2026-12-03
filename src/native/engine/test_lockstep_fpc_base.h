/* lockstep_fpc_base.h: whose FPC base becomes its seat (synthetic: the player, its ship, the seat function and X4's copy are
 * substituted; the entry, the trampoline's source bytes and the seat function are checked against the image below). */
static unsigned test_fpcb_copied,test_fpcb_seats;static void *test_fpcb_copy_of;
static void test_fpcb_original(void *fpc) {++test_fpcb_copied;test_fpcb_copy_of=fpc;}
static unsigned char test_fpcb_seat(void *ship,float *out,void *room,const int *position) {
    ++test_fpcb_seats;(void)ship;(void)room;
    if(*position==7) return 0;                                  /* a position without a seat */
    out[0]=0.0f;out[1]=-0.0383f;out[2]=-0.1493f;               /* the scout's seat: con_uianchor - con_cockpit */
    return 1;
}
static void test_fpc_base(void) {
    static __attribute__((aligned(16))) unsigned char p1[0x7000],fpc[0x400],other[0x400],ship[0x800],room[0x100],slot2_room[0x100];
    unsigned char *const saved_p1=pslot_p1,*const saved_ship=pilot_slots[0].object;const int saved_mode=fpcb_mode;
    const fpcb_seat_fn saved_seat=fpcb_seat;const fpcb_fn saved_original=fpcb_original_test;
    unsigned char *at=fpc,*parent=room,*cockpit=room;int position=3;
    memset(p1,0,sizeof(p1));memset(fpc,0x11,sizeof(fpc));memset(other,0x22,sizeof(other));memset(ship,0,sizeof(ship));
    memcpy(p1+FPCB_MOVEMENT,&at,8);memcpy(p1+FPCB_PARENT,&parent,8);memcpy(p1+FPCB_POSITION,&position,4);memcpy(ship+PSLOT_ROOM,&cockpit,8);
    pslot_p1=p1;pilot_slots[0].object=ship;fpcb_seat=test_fpcb_seat;fpcb_original_test=test_fpcb_original;
    fpcb_calls=fpcb_p1=fpcb_seated=fpcb_original=0;test_fpcb_copied=test_fpcb_seats=0;
    /* On: the canonical player's FPC, seated in its ship's cockpit room, gets the seat; X4's copy does not run. */
    fpcb_mode=FPCB_ON;fpcb_copy(fpc);
    {float b[16];memcpy(b,fpc+FPCB_BASE,64);
     assert(b[0]==0.0f && b[1]==-0.0383f && b[2]==-0.1493f && b[4]==1.0f && b[9]==1.0f && b[14]==1.0f && b[5]==0.0f);}
    assert(!test_fpcb_copied && test_fpcb_seats==1 && fpcb_seated==1 && fpcb_p1==1 && fpc[FPCB_BASE+64]==0x11);
    /* Another controller (a slot's FPC, an NPC's): X4's copy, nothing written. */
    fpcb_copy(other);assert(test_fpcb_copied==1 && test_fpcb_copy_of==other && other[FPCB_BASE]==0x22 && fpcb_p1==1);
    /* Seated in the ship itself (no room): the seat too. */
    parent=ship;memcpy(p1+FPCB_PARENT,&parent,8);memset(fpc+FPCB_BASE,0x11,64);fpcb_copy(fpc);assert(fpcb_seated==2 && test_fpcb_copied==1);
    /* On foot elsewhere (a station room): X4's copy. */
    parent=slot2_room;memcpy(p1+FPCB_PARENT,&parent,8);fpcb_copy(fpc);assert(test_fpcb_copied==2 && fpcb_seated==2);
    /* A presentation scope holds slot k's room and position on the player: the canonical ones count. */
    pres_parent_saved=room;memcpy(&pres_position_saved,&position,4);InterlockedExchange(&pres_open,1);
    fpcb_copy(fpc);assert(fpcb_seated==3 && test_fpcb_copied==2);
    InterlockedExchange(&pres_open,0);pres_parent_saved=NULL;
    /* No seat found: X4's copy. */
    parent=room;memcpy(p1+FPCB_PARENT,&parent,8);position=7;memcpy(p1+FPCB_POSITION,&position,4);
    fpcb_copy(fpc);assert(test_fpcb_copied==3 && fpcb_seated==3);
    /* Observe: counted, X4's copy runs. */
    position=3;memcpy(p1+FPCB_POSITION,&position,4);fpcb_mode=FPCB_OBSERVE;fpcb_copy(fpc);assert(test_fpcb_copied==4 && fpcb_p1==6 && fpcb_seated==3);
    {char row[320];assert(fpcb_status(row,sizeof(row)) && strstr(row," mode=observe calls=7 p1=6 seated=3 original=4 "));}
    /* Arming refuses an unknown mode and a late call. */
    {const int installed=fpcb_installed;fpcb_installed=0;assert(!fpcb_arm(3));const uint64_t issued=stats.issued;stats.issued=5;
     assert(!fpcb_arm(FPCB_ON));stats.issued=issued;fpcb_installed=installed;}
    pslot_p1=saved_p1;pilot_slots[0].object=saved_ship;fpcb_mode=saved_mode;fpcb_seat=saved_seat;fpcb_original_test=saved_original;
    fpcb_calls=fpcb_p1=fpcb_seated=fpcb_original=0;
    puts("fpc base: the canonical player's FPC at its seat (cockpit room, the ship, in a presentation scope) gets the seat's "
         "UI anchor and X4's camera copy does not run; another controller, on foot, no seat found and observe go to X4's copy; "
         "arming refuses another mode and a late call PASS");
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
