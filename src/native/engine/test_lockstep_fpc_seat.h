/* lockstep_fpc_seat.h: the answer the two calls get (synthetic: X4's function, the universe, its player and the control
 * position of a player that stands are substituted), and the pins and sites on the image below. */
static unsigned char test_fpcs_x4_says;static unsigned test_fpcs_x4_calls;
static unsigned char test_fpcs_x4(void) {++test_fpcs_x4_calls;return test_fpcs_x4_says;}
static void test_fpc_seat(void) {
    static __attribute__((aligned(16))) unsigned char universe[0x400],player[0x7000];
    unsigned char *at=universe,*p=player,*none_player=NULL;const int none=-5;int position=-5;
    const fpcs_fn saved_x4=fpcs_x4;unsigned char *const volatile *const saved_universe=fpcs_universe;const int *const saved_none=fpcs_none;
    const int saved_mode=fpcs_mode;const uintptr_t saved_back=fpcs_back_update;const uint64_t issued=stats.issued;
    memset(universe,0,sizeof(universe));memset(player,0,sizeof(player));
    memcpy(universe+FPCS_UNIVERSE_PLAYER,&p,8);memcpy(player+FPCS_POSITION,&position,4);
    fpcs_x4=test_fpcs_x4;fpcs_universe=(unsigned char *const volatile*)&at;fpcs_none=&none;fpcs_back_update=0x1005;
    fpcs_calls=fpcs_seated=fpcs_camera=fpcs_held=fpcs_first=fpcs_last=fpcs_at_update=fpcs_at_start=0;test_fpcs_x4_calls=0;
    fpcs_mode=FPCS_ON;
    /* X4 says 0 (walking, no camera on the player): 0, X4's function asked every time. */
    test_fpcs_x4_says=0;assert(fpcs_answer_from(0x1005)==0 && test_fpcs_x4_calls==1 && fpcs_calls==1 && !fpcs_camera && !fpcs_seated);
    /* Seated (a control position): X4's 1 stays. */
    position=3;memcpy(player+FPCS_POSITION,&position,4);test_fpcs_x4_says=1;
    assert(fpcs_answer_from(0x1005)==1 && fpcs_seated==1 && !fpcs_camera && !fpcs_held);
    /* Standing, and X4 says 1: this client's camera alone (its conversation camera on the player) -> 0 on, at either site. */
    position=-5;memcpy(player+FPCS_POSITION,&position,4);stats.issued=4614;
    assert(fpcs_answer_from(0x1005)==0 && fpcs_camera==1 && fpcs_held==1 && fpcs_at_update==1 && !fpcs_at_start && fpcs_first==4614 && fpcs_last==4614);
    stats.issued=4700;assert(fpcs_answer_from(0x2005)==0 && fpcs_camera==2 && fpcs_held==2 && fpcs_at_start==1 && fpcs_first==4614 && fpcs_last==4700);
    /* Observe: X4's answer, counted the same. */
    fpcs_mode=FPCS_OBSERVE;stats.issued=4701;assert(fpcs_answer_from(0x1005)==1 && fpcs_camera==3 && fpcs_held==2 && fpcs_last==4701 && fpcs_at_update==2);
    /* No universe, no player: X4's answer, nothing counted. */
    fpcs_mode=FPCS_ON;at=NULL;assert(fpcs_answer_from(0x1005)==1 && fpcs_camera==3);at=universe;
    memcpy(universe+FPCS_UNIVERSE_PLAYER,&none_player,8);assert(fpcs_answer_from(0x1005)==1 && fpcs_camera==3);
    memcpy(universe+FPCS_UNIVERSE_PLAYER,&p,8);
    assert(test_fpcs_x4_calls==7 && fpcs_calls==7 && fpcs_seated==1);
    {char row[512];assert(fpcs_status(row,sizeof(row)) && strstr(row," calls=7 seated=1 camera=3 held=2 first=4614 last=4701 update=2 start=1 "));}
    /* Arming refuses an unknown mode and a late call. */
    {const int installed=fpcs_installed;fpcs_installed=0;assert(!fpcs_arm(3));stats.issued=5;assert(!fpcs_arm(FPCS_ON) && !strcmp(fpcs_why,"late"));
     fpcs_installed=installed;fpcs_why="-";}
    fpcs_x4=saved_x4;fpcs_universe=saved_universe;fpcs_none=saved_none;fpcs_mode=saved_mode;fpcs_back_update=saved_back;stats.issued=issued;
    fpcs_calls=fpcs_seated=fpcs_camera=fpcs_held=fpcs_first=fpcs_last=fpcs_at_update=fpcs_at_start=0;
    puts("fpc seat: X4's 'seated' answer for a player with a control position stays, an answer of 1 from this client's own camera "
         "alone (its conversation camera on a standing player) is 0 when on and counted by site and tick, X4's when observing; "
         "no universe or player: X4's; arming refuses another mode and a late call PASS");
}
/* On the image (9.00 or the hotfix, as mapped): the function's pin, each site's call of it and the window around it (the
 * answer goes to the controller's +0x2e0 in both), and both sites patched to a stub and back. */
static void test_fpc_seat_native_image(const char *path) {
    unsigned char *const m=test_pmath_map(path);
    assert(fpcs_pins(m));
    {static const unsigned char update_use[3]={0x0f,0xb6,0xd8},start_use[9]={0x48,0x8b,0xcb,0x88,0x83,0xe0,0x02,0x00,0x00};
     assert(!memcmp(X4B(m,FPCS_SITE_UPDATE)+5,update_use,3) && !memcmp(X4B(m,FPCS_SITE_START)+5,start_use,9));}
    /* a site that calls something else fails the pins */
    {unsigned char *const b=X4B(m,FPCS_SITE_START)+1;const unsigned char was=*b;*b^=1;assert(!fpcs_pins(m));*b=was;assert(fpcs_pins(m));}
    /* the patch itself, by the code the arming runs: each call's rel32 lies inside one aligned 16-byte block (vfunc 33's whole
     * call does not: pview_cas refuses those 5 bytes), goes to a stub and back, and the opcode and the bytes after stay */
    {unsigned char *const saved_base=pnat_base;unsigned char *const stub=X4B(m,FPCS_FN)+0x1000;pnat_base=m;
     static const unsigned char call5[5]={0xe8,0,0,0,0};
     assert(((FPCS_SITE_UPDATE+4u)&~15u)!=(FPCS_SITE_UPDATE&~15u) && !pview_cas(FPCS_SITE_UPDATE,call5,call5,5));
     for(unsigned i=0;i<2;i++) {
         const uint32_t site=fpcs_sites[i].site;unsigned char before[16],now[16];int32_t rel;memcpy(before,X4B(m,site)-4,16);
         assert(((site+1u)&~15u)==((site+4u)&~15u));
         assert(!fpcs_site_set(i,stub,0));                       /* not ours yet: back refuses */
         assert(fpcs_site_set(i,stub,1) && !fpcs_pins(m));memcpy(&rel,X4B(m,site)+1,4);memcpy(now,X4B(m,site)-4,16);
         assert(X4B(m,site)[0]==0xe8 && X4B(m,site)+5+rel==stub && !memcmp(now,before,5) && !memcmp(now+9,before+9,7));
         assert(!fpcs_site_set(i,stub,1));                       /* already ours: a second patch refuses */
         assert(fpcs_site_set(i,stub,0) && !memcmp(X4B(m,site)-4,before,16));
     }
     assert(fpcs_pins(m));pnat_base=saved_base;}
    VirtualFree(m,0,MEM_RELEASE);
    puts("fpc seat native image: the seated test's pin, its two calls (vfunc 33's and the first update's, each answer into +0x2e0) "
         "and their windows; a changed call refused; each call's rel32 inside one 16-byte block, patched to a stub and back by "
         "the arming's own code (the whole 5-byte call of vfunc 33 crosses a block line: refused) PASS");
}
