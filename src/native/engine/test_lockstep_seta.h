/* lockstep_seta.h on synthetic memory: the key's verdict and the activity for every slot, the arming's refusals, the
 * speed at the step boundary (waiting, the ramp up, full speed, the ramp down, an interruption and its hold, X4's own
 * cancel, a change of the players present), the conditions for a requesting player, the adapter's start for slots 2..N,
 * the sites (patched, read as X4's by other pins, checked, restored) and the speed word after the stop. */
#define TEST_SETA_PLAYER 0x8a700u
static unsigned char test_seta_p1[TEST_SETA_PLAYER],test_seta_p2[TEST_SETA_PLAYER];
static int test_seta_reason1,test_seta_reason2;
static unsigned test_seta_conds,test_seta_stops,test_seta_cancels,test_seta_sets;
static unsigned test_seta_stopped[PILOT_SLOTS+1];
static void test_seta_activity_set(unsigned char *p,int a) {memcpy(p+SETA_ACTIVITY,&a,4);}
static int test_seta_activity(const unsigned char *p) {int a=0;memcpy(&a,p+SETA_ACTIVITY,4);return a;}
static int test_seta_cond(void *player,void *unused,unsigned char check) {
    assert(!unused && !check);++test_seta_conds;
    return player==(void*)test_seta_p1?test_seta_reason1:player==(void*)test_seta_p2?test_seta_reason2:-1;
}
static void test_seta_stop(unsigned k,void *player) {++test_seta_stops;++test_seta_stopped[k];(void)player;}   /* the activity stays: md/modes.xml ends it a frame later */
static void test_seta_cancel(void *player,int reason,void *unused,unsigned char flag) {
    (void)player;(void)reason;(void)unused;(void)flag;++test_seta_cancels;
    double w=0;memcpy(&w,X4P(SPEED_RVA),8);
    if(w!=1.0) {const double one=1.0;memcpy(X4P(SPEED_RVA),&one,8);}   /* X4's cancel: normal speed when it was not */
}
static unsigned test_seta_charges;
static void test_seta_charged(void *unused,int activity) {assert(!unused && activity==4);++test_seta_charges;}
static void test_seta_setter(void *player,int activity) {++test_seta_sets;memcpy((unsigned char*)player+SETA_ACTIVITY,&activity,4);}
static double test_seta_word(void) {double w=0;memcpy(&w,X4P(SPEED_RVA),8);return w;}
static void test_seta_word_set(double w) {memcpy(X4P(SPEED_RVA),&w,8);}
static void test_seta(void) {
    const uint64_t issued_was=stats.issued;const DWORD ui_was=ui_thread;const uint32_t active_was=stats.active;
    const int pnat_was=pnat_armed,mode_was=pnat_mode,uirep_was=uirep_armed,pilot_was=pilot_armed,pins_was=seta_pins_checked;
    const unsigned families_was=uirep_families,count_was=pilot_slot_count,clients_was=wire_clients,hz_was=gate_tick_hz;
    const pslot_slot slot2_was=pslots[2],slot3_was=pslots[3];unsigned char *p1_was=pslot_p1;const uirep_fns fn_was=uirep_fn;
    unsigned char sites_was[SETA_SITES][5];
    for(unsigned i=0;i<SETA_SITES;i++) {
        unsigned char *at=X4P(seta_sites[i].call);memcpy(sites_was[i],at,5);
        const int32_t rel=(int32_t)((int64_t)seta_sites[i].target-(int64_t)(seta_sites[i].call+5u));
        at[0]=0xe8;memcpy(at+1,&rel,4);   /* each site a call of its target, as in X4 */
    }
    memset(test_seta_p1,0,sizeof(test_seta_p1));memset(test_seta_p2,0,sizeof(test_seta_p2));
    memset(&pslots[2],0,sizeof(pslots[2]));memset(&pslots[3],0,sizeof(pslots[3]));pslots[2].player=test_seta_p2;pslot_p1=test_seta_p1;
    pilot_armed=0;wire_clients=2;gate_tick_hz=30;ui_thread=GetCurrentThreadId();stats.active=1;stats.issued=0;
    test_seta_word_set(1.0);*X4P(SETA_REDUCED_ON)=0;
    uirep_fn.set_activity=test_seta_setter;uirep_fn.stop=NULL;
    seta_cond_test=test_seta_cond;seta_stop_test=test_seta_stop;seta_cancel_test=test_seta_cancel;seta_charged_test=test_seta_charged;
    pnat_armed=1;pnat_mode=PNAT_MODE_STOCK;uirep_armed=1;uirep_families=UIREP_FAMILY_TRAVEL;seta_pins_checked=1;
    /* Not armed: the key refused for everybody, the start of the activity too; its stop passes for slot 1. */
    assert(!seta_armed && pstk_verdict(PSTK_ACTION,0xe1)==PSTK_REFUSE && pstk_verdict_slot(PSTK_ACTION,0xe1,1)==PSTK_REFUSE &&
           pstk_verdict_slot(PSTK_ACTION,0xe1,2)==PSTK_REFUSE);
    assert(!uirep_activity_valid(1,4,0) && !uirep_activity_valid(2,4,0) && !uirep_activity_valid(2,4,1) && uirep_activity_valid(1,4,1));
    assert(seta_speed_ok());test_seta_word_set(6.0);assert(!seta_speed_ok());test_seta_word_set(1.0);
    /* Arming: the stock slots and the travel family, the frame thread before the first tick, X4's stop, normal speed,
     * the pins. */
    pnat_armed=0;assert(!seta_arm() && !strcmp(seta_why,"needs_stock_and_travel"));pnat_armed=1;
    uirep_families=0;assert(!seta_arm() && !strcmp(seta_why,"needs_stock_and_travel"));uirep_families=UIREP_FAMILY_TRAVEL;
    stats.issued=1;assert(!seta_arm() && !strcmp(seta_why,"late_or_thread"));stats.issued=0;
    test_seta_word_set(0.5);assert(!seta_arm() && !strcmp(seta_why,"speed_not_normal"));test_seta_word_set(1.0);
    *X4P(SETA_REDUCED_ON)=1;assert(!seta_arm() && !strcmp(seta_why,"speed_not_normal"));*X4P(SETA_REDUCED_ON)=0;
    seta_pins_checked=-1;assert(!seta_arm() && !strcmp(seta_why,"pins"));seta_pins_checked=1;
    assert(seta_arm() && seta_armed && seta_arm() && !strcmp(seta_why,"-") && seta_at_rest());
    /* Every site a call of its stub now; another module's pin over a site reads X4's own call. */
    for(unsigned i=0;i<SETA_SITES;i++) {
        const unsigned char *at=X4P(seta_sites[i].call);int32_t rel=0;memcpy(&rel,at+1,4);
        assert(seta_patched[i] && at[0]==0xe8 && at+5+rel==seta_page+i*SETA_STUB && seta_page[i*SETA_STUB]==0x48 && seta_page[i*SETA_STUB+10]==0xff);
        unsigned char copy[16];memcpy(copy,at-4,16);
        assert(seta_overlaps(at-4,16) && !seta_overlaps(at+5,4));
        seta_unpatch_copy(at-4,copy,16);
        int32_t back=0;memcpy(&back,copy+5,4);assert(copy[4]==0xe8 && X4REL(seta_sites[i].call+5u,back)==seta_sites[i].target);
    }
    assert(seta_check());
    /* Armed: the key rides the record for every slot; the activity's start and stop are valid for every slot. */
    assert(pstk_verdict(PSTK_ACTION,0xe1)==PSTK_REPLAY && pstk_verdict_slot(PSTK_ACTION,0xe1,1)==PSTK_REPLAY &&
           pstk_verdict_slot(PSTK_ACTION,0xe1,2)==PSTK_REPLAY);
    assert(uirep_activity_valid(1,4,0) && uirep_activity_valid(2,4,0) && uirep_activity_valid(2,4,1));
    /* The adapter's start for slot 2: md/modes.xml's test (no SETA device: reason 1; not at the controls: 4) refuses;
     * any other reason starts it (the frame's test ends it at once). */
    test_seta_reason2=1;test_seta_sets=0;uirep_adapter_start(&pslots[2],4);assert(!test_seta_sets && !test_seta_activity(test_seta_p2) && seta_refused==1);
    test_seta_reason2=4;uirep_adapter_start(&pslots[2],4);assert(!test_seta_sets && seta_refused==2);
    test_seta_reason2=0;uirep_adapter_start(&pslots[2],4);assert(test_seta_sets==1 && test_seta_activity(test_seta_p2)==4);
    uirep_adapter_stop(&pslots[2],4);assert(test_seta_sets==2 && !test_seta_activity(test_seta_p2));
    test_seta_reason2=7;uirep_adapter_start(&pslots[2],4);assert(test_seta_sets==2 && seta_refused==3);   /* hit: no start either */
    /* MD's player.timewarp.available (slot 1's start in md/modes.xml) gets the same answer, never the UI's. */
    assert(seta_md_available(test_seta_p2,NULL,1)==7 && seta_md_available(test_seta_p1,NULL,1)==0 && seta_md_asks==2);
    test_seta_reason2=0;
    /* The boundary: nobody asks, speed 1. */
    seta_step(1);assert(seta_speed==1.0 && test_seta_word()==1.0 && gate_step_speed==1.0 && gate_step_dt()==gate_tick_dt() && seta_present_mask==3 && !seta_request_mask);
    /* Player 1 asks alone: the session waits, speed 1. */
    test_seta_activity_set(test_seta_p1,4);
    for(uint64_t t=2;t<=10;t++) {seta_step(t);assert(seta_speed==1.0 && !seta_engaged && seta_request_mask==1 && test_seta_word()==1.0);}
    /* Player 2 asks too: the ramp up, 75 ticks to X4's 6.0, smooth and rising; then full speed, the step 6/30 s. */
    test_seta_activity_set(test_seta_p2,4);
    {double last=1.0;
     for(uint64_t t=11;t<11+75;t++) {
         seta_step(t);assert(seta_engaged && seta_speed>last && seta_speed<=6.0 && test_seta_word()==seta_speed && seta_written==seta_speed);
         last=seta_speed;
     }
     assert(seta_speed==6.0 && !seta_ramp_n && seta_engages==1);}
    seta_step(86);assert(seta_speed==6.0 && gate_step_speed==6.0 && gate_step_dt()==gate_tick_dt()*6.0 && seta_speed_ok() && !seta_at_rest());
    /* Player 2 stops asking: the ramp down in 15 ticks, the request of player 1 stays. */
    test_seta_activity_set(test_seta_p2,0);
    {double last=6.0;
     for(uint64_t t=87;t<87+15;t++) {seta_step(t);assert(!seta_engaged && seta_speed<last && seta_speed>=1.0);last=seta_speed;}
     assert(seta_speed==1.0 && !seta_ramp_n && seta_drops==1 && seta_request_mask==1);}
    /* Both again: up to 6. */
    test_seta_activity_set(test_seta_p2,4);
    for(uint64_t t=102;t<102+80;t++) seta_step(t);
    assert(seta_speed==6.0 && seta_engages==2);
    /* An interruption (X4's conditions for a requesting player, in its Move): noted, its activity ended (stand-in:
     * none until md/modes.xml's next frame), and at the boundary the speed is 1 at once; that player's request does not
     * count while it is still on, and counts again after it was off. */
    stats.issued=182;test_seta_reason1=0;test_seta_reason2=10;test_seta_conds=0;
    seta_frame(test_seta_p1);assert(test_seta_conds==1 && !test_seta_stops && test_seta_charges==1 && seta_charged);   /* md/modes.xml: full speed */
    seta_frame(test_seta_p1);assert(test_seta_charges==1);   /* once */
    test_seta_conds=1;
    seta_frame(test_seta_p2);assert(test_seta_conds==2 && test_seta_stops==1 && test_seta_stopped[2]==1 && seta_cancel_mask==2 &&
                                     seta_last_slot==2 && seta_last_reason==10 && seta_last_tick==182 && seta_interrupts==1);
    assert(seta_speed_ok());   /* the word is still the gate's */
    seta_step(183);assert(seta_speed==1.0 && test_seta_word()==1.0 && !seta_engaged && seta_veto==2 && seta_forced==1 && !seta_cancel_mask);
    seta_step(184);assert(seta_speed==1.0 && !seta_engaged && seta_veto==2);   /* still asking, held */
    test_seta_activity_set(test_seta_p2,0);seta_step(185);assert(!seta_veto && !seta_engaged);
    test_seta_activity_set(test_seta_p2,4);seta_step(186);assert(seta_engaged && seta_speed>1.0);
    for(uint64_t t=187;t<187+80;t++) seta_step(t);
    assert(seta_speed==6.0);
    /* A player who does not ask is not tested; another player object is nobody's; reason 0 is none. */
    test_seta_reason2=0;test_seta_conds=0;test_seta_activity_set(test_seta_p1,0);
    seta_frame(test_seta_p1);seta_frame(test_seta_p2);seta_frame(test_seta_p2+16);assert(test_seta_conds==1 && test_seta_stops==1);
    test_seta_activity_set(test_seta_p1,4);seta_step(267);assert(seta_engaged && seta_speed==6.0);
    /* X4's own cancel (the STOP key in slot 2's replay): X4's speed back to 1 in the frame, noted for slot 2; the word
     * passes stop 3 until the boundary, which drops the speed at once. */
    seta_cancel(test_seta_p2,9,NULL,0);
    assert(test_seta_cancels==1 && test_seta_word()==1.0 && seta_cancel_mask==2 && seta_last_reason==9 && seta_x4_cancels==1 && seta_speed_ok());
    seta_step(268);assert(seta_speed==1.0 && seta_veto==2 && !seta_engaged);
    seta_cancel(test_seta_p1,9,NULL,0);assert(test_seta_cancels==2 && !seta_cancel_mask && seta_x4_cancels==2);   /* at speed 1: nothing to note */
    test_seta_word_set(6.0);assert(!seta_speed_ok());test_seta_word_set(1.0);   /* any other change of the word is foreign */
    test_seta_activity_set(test_seta_p2,0);seta_step(269);test_seta_activity_set(test_seta_p2,4);
    for(uint64_t t=270;t<270+80;t++) seta_step(t);
    assert(seta_speed==6.0);
    /* A third player arrives (present, not asking): the speed drops at once. */
    wire_clients=3;seta_step(350);assert(seta_speed==1.0 && !seta_engaged && seta_present_mask==7 && seta_forced==3);
    wire_clients=2;seta_step(351);assert(seta_engaged && seta_speed>1.0);   /* gone again: everybody present asks */
    for(uint64_t t=352;t<352+80;t++) seta_step(t);
    /* The checks: a site that is not ours any more, reduced speed mode on. */
    assert(seta_check());
    {unsigned char *at=X4P(seta_sites[SETA_SITE_ENTER].call);const unsigned char keep=at[1];at[1]^=1;
     assert(!seta_check() && !strcmp(seta_why,"site_lost"));at[1]=keep;seta_failures=0;seta_why="-";}
    *X4P(SETA_REDUCED_ON)=1;assert(!seta_check() && !strcmp(seta_why,"reduced_speed"));*X4P(SETA_REDUCED_ON)=0;seta_failures=0;seta_why="-";
    {char status[768];assert(seta_status(status,sizeof(status))>0 && strstr(status,"armed=1 speed=6.0000 engaged=1 present=0x3 requests=0x3 veto=0x0 ") &&
        strstr(status," engages=5 drops=1 forced=3 interrupts=2 x4_cancels=2 last=2:9@182 ") && strstr(status," refused=3 md_asks=2 "));}
    /* The stop: X4's calls back, the speed the gate wrote back to normal. */
    seta_restore();
    assert(!seta_armed && seta_restored && test_seta_word()==1.0 && gate_step_speed==1.0);
    for(unsigned i=0;i<SETA_SITES;i++) {
        const unsigned char *at=X4P(seta_sites[i].call);int32_t rel=0;memcpy(&rel,at+1,4);
        assert(!seta_patched[i] && at[0]==0xe8 && X4REL(seta_sites[i].call+5u,rel)==seta_sites[i].target && !seta_overlaps(at,5));
    }
    assert(pstk_verdict(PSTK_ACTION,0xe1)==PSTK_REFUSE && !uirep_activity_valid(2,4,0) && seta_speed_ok());
    /* A gate stopped while at speed 1 leaves the word alone. */
    seta_cond_test=NULL;seta_stop_test=NULL;seta_cancel_test=NULL;seta_charged_test=NULL;seta_pins_checked=pins_was;seta_reset();seta_why="off";
    for(unsigned i=0;i<SETA_SITES;i++) memcpy(X4P(seta_sites[i].call),sites_was[i],5);
    uirep_fn=fn_was;pslots[2]=slot2_was;pslots[3]=slot3_was;pslot_p1=p1_was;pilot_slot_count=count_was;wire_clients=clients_was;gate_tick_hz=hz_was;
    uirep_families=families_was;uirep_armed=uirep_was;pnat_armed=pnat_was;pnat_mode=mode_was;pilot_armed=pilot_was;
    stats.issued=issued_was;ui_thread=ui_was;stats.active=active_was;
    printf("seta: the key and the activity for every slot when armed, the arming's refusals, the speed at the boundary "
           "(waiting, ramp up, 6x, ramp down, an interruption and its hold, X4's cancel, a new player), the conditions, "
           "the adapter's start, the sites, the checks, the restore PASS\n");
}
/* The image: the pinned code, each site a call of its target, X4's own numbers (6.0, 2.5 s up, 0.5 s down), the
 * conditions' reason codes where docs/SETA.md names them, and FrameTick's dt * speed. */
/* A RIP-relative operand's address in the mapped image: the build's RVA of the instruction's end plus its displacement.
 * X4's constants and data are not all in the build table's ranges (code is), so X4REL would answer X4_NO_RVA for them
 * on a later build; the build's own address is what the instruction reads. */
static const unsigned char *test_seta_rip(unsigned end900,int32_t rel) {return image+(size_t)((int64_t)x4_rva(end900)+rel);}
static void test_seta_native_image(const char *path) {
    unsigned char *prior=image;const int pins_was=seta_pins_checked;
    image=test_pmath_map(path);seta_pins_checked=0;
    assert(seta_pins());
    for(unsigned i=0;i<SETA_SITES;i++) assert(seta_site_ok(i));
    {const unsigned char *at=X4P(0x72d45bu);uint64_t bits=0;double v=0;memcpy(&bits,at+2,8);memcpy(&v,&bits,8);
     assert(at[0]==0x48 && at[1]==0xb9 && v==SETA_FACTOR);}                         /* movabs rcx,6.0: the ramp's target */
    {const unsigned char *at=X4P(0x72d43bu);int32_t rel=0;double v=0;memcpy(&rel,at+4,4);   /* addsd xmm1,[2.5]: the ramp up */
     assert(at[0]==0xf2 && at[1]==0x0f && at[2]==0x58);memcpy(&v,test_seta_rip(0x72d43bu+8u,rel),8);assert(v==SETA_UP_S);}
    {const unsigned char *at=X4P(0x72d7fdu);int32_t rel=0;double v=0;memcpy(&rel,at+4,4);   /* addsd xmm0,[0.5]: the ramp down */
     assert(at[0]==0xf2 && at[1]==0x0f && at[2]==0x58);memcpy(&v,test_seta_rip(0x72d7fdu+8u,rel),8);assert(v==SETA_DOWN_S);}
    {const unsigned char *at=X4P(0x72cf28u);int32_t four=0;memcpy(&four,at+1,4);assert(at[0]==0xb8 && four==4);}   /* not at the controls */
    {const unsigned char *at=X4P(0xcdb12au);assert(at[0]==0x41 && at[1]==0xb0 && at[2]==0x01);}                     /* MD asks with check=1 */
    {const unsigned char *at=X4P(0x72d215u);int32_t one=0;memcpy(&one,at+1,4);assert(at[0]==0xb8 && one==1);}     /* no SETA */
    {const unsigned char *at=X4P(SETA_ADVANCE);int32_t rel=0;memcpy(&rel,at+3+4,4);   /* mulsd xmm0,[speed] */
     assert(at[3]==0xf2 && at[4]==0x0f && at[5]==0x59 && test_seta_rip(SETA_ADVANCE+11u,rel)==X4P(SPEED_RVA));}
    seta_pins_checked=pins_was;VirtualFree(image,0,MEM_RELEASE);image=prior;
    printf("seta native image: pins, the six call sites, MD's check=1, X4's 6.0 / 2.5 s / 0.5 s, reasons 1 and 4, FrameTick's dt * speed PASS\n");
}
