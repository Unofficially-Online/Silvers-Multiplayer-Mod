/* lockstep_scan_mode.h on synthetic memory: the key's verdict, the activity for slots 2..N, the adapter's start and
 * stop, the end when the slot leaves the ship the mode was started in; the deep scan's key, its step per tick (on
 * target, the grace off target, the abort, the finish, a target that left the world). */
#define TEST_SCM_PLAYER 0x8a700u
static unsigned char test_scm_p1[TEST_SCM_PLAYER],test_scm_p2[TEST_SCM_PLAYER],test_scm_ship[0x800],test_scm_universe[0x400],test_scm_target[0x100];
static unsigned test_scm_sets;static void *test_scm_set_player;
static unsigned test_scm_can_answer,test_scm_aborts,test_scm_finishes;static void *test_scm_finish_target;static int test_scm_finish_level;
static void test_scm_set_activity(void *player,int activity) {
    ++test_scm_sets;test_scm_set_player=player;memcpy((unsigned char*)player+SCM_ACTIVITY,&activity,4);
}
static int test_scm_activity(const unsigned char *player) {int a=0;memcpy(&a,player+SCM_ACTIVITY,4);return a;}
static unsigned char test_scm_can(void *player,void *target,unsigned char force) {
    void *scanned=target;memcpy(&scanned,test_scm_p2+SCM_TARGET,8);   /* asked as for a start: the player scans nothing */
    assert(player==(void*)test_scm_p2 && target==(void*)test_scm_target && !force && !scanned);return (unsigned char)test_scm_can_answer;
}
static void test_scm_abort(void *player) {++test_scm_aborts;memset((unsigned char*)player+SCM_TARGET,0,8);}
static void test_scm_finish(void *player,void *target,int level) {
    ++test_scm_finishes;test_scm_finish_target=target;test_scm_finish_level=level;memset((unsigned char*)player+SCM_TARGET,0,8);
}
static void test_scm_begin(void) {   /* what X4's start leaves in the player */
    void *t=test_scm_target;const int level=2;const double none=-1.0;const float zero=0.0f;
    memcpy(test_scm_p2+SCM_TARGET,&t,8);memcpy(test_scm_p2+SCM_LEVEL,&level,4);memcpy(test_scm_p2+SCM_GRACE,&none,8);memcpy(test_scm_p2+SCM_PROGRESS,&zero,4);
}
static float test_scm_progress(void) {float p=0;memcpy(&p,test_scm_p2+SCM_PROGRESS,4);return p;}
static double test_scm_grace(void) {double g=0;memcpy(&g,test_scm_p2+SCM_GRACE,8);return g;}
static void test_scan_mode(void) {
    const uint64_t issued_was=stats.issued;const DWORD ui_was=ui_thread;const uint32_t active_was=stats.active;
    unsigned char *base_was=pnat_base;const int pnat_was=pnat_armed,mode_was=pnat_mode,uirep_was=uirep_armed,pins_was=scm_pins_checked;
    const unsigned families_was=uirep_families,pilots_was=pilot_slot_count;const pslot_slot slot_was=pslots[2];const uirep_fns fn_was=uirep_fn;
    unsigned char universe_was[8];
    pnat_base=image;memcpy(universe_was,X4P(PNAT_UNIVERSE),8);
    memset(test_scm_p1,0,sizeof(test_scm_p1));memset(test_scm_p2,0,sizeof(test_scm_p2));memset(test_scm_universe,0,sizeof(test_scm_universe));
    memset(test_scm_target,0,sizeof(test_scm_target));
    {void *p=test_scm_universe;memcpy(X4P(PNAT_UNIVERSE),&p,8);p=test_scm_p1;memcpy(test_scm_universe+0x230,&p,8);}
    memset(&pslots[2],0,sizeof(pslots[2]));pslots[2].player=test_scm_p2;pslots[2].ship=test_scm_ship;pslots[2].runtime=0x1234;pslots[2].seated=1;
    pilot_slot_count=2;ui_thread=GetCurrentThreadId();stats.active=1;stats.issued=0;
    uirep_fn.set_activity=test_scm_set_activity;test_scm_sets=0;scm_armed=0;scm_scan_on=0;scm_pins_checked=1;
    /* Not armed: the key is refused for everybody, the activity for slots 2..N, the adapter does nothing. */
    pnat_armed=1;pnat_mode=PNAT_MODE_STOCK;uirep_armed=1;uirep_families=UIREP_FAMILY_TRAVEL;
    assert(pstk_verdict(PSTK_ACTION,0x130)==PSTK_REFUSE && pstk_verdict_slot(PSTK_ACTION,0x130,2)==PSTK_REFUSE);
    assert(!uirep_activity_valid(2,3,0) && !uirep_activity_valid(2,3,1) && uirep_activity_valid(1,3,0));
    uirep_adapter_start(&pslots[2],3);assert(!test_scm_sets && !test_scm_activity(test_scm_p2) && scm_frame_slot(2,1.0));
    /* Arming needs the stock slots, the UI replay with travel, the first tick ahead, the pin. Without the flight
     * family the mode alone is armed: X4's scan block stays as it is. */
    pnat_armed=0;assert(!scm_arm() && !strcmp(scm_why,"needs_stock_and_travel"));pnat_armed=1;
    uirep_families=0;assert(!scm_arm() && !strcmp(scm_why,"needs_stock_and_travel"));uirep_families=UIREP_FAMILY_TRAVEL;
    stats.issued=1;assert(!scm_arm() && !strcmp(scm_why,"late_or_thread"));stats.issued=0;
    scm_pins_checked=-1;assert(!scm_arm() && !strcmp(scm_why,"pins"));scm_pins_checked=1;
    assert(scm_arm() && scm_armed && scm_arm() && !scm_scan_on && !scm_patched && !strcmp(scm_scan_why,"needs_flight"));
    /* Armed: the key rides the record for every slot; the long-range scan and SETA of slots 2..N stay as they were. */
    assert(pstk_verdict(PSTK_ACTION,0x130)==PSTK_REPLAY && pstk_verdict_slot(PSTK_ACTION,0x130,2)==PSTK_REPLAY);
    assert(pstk_verdict(PSTK_ACTION,0x147)==PSTK_REFUSE && pstk_verdict_slot(PSTK_ACTION,0xe1,2)==PSTK_REFUSE);
    assert(uirep_activity_valid(2,3,0) && uirep_activity_valid(2,3,1) && !uirep_activity_valid(2,4,0) && !uirep_activity_valid(2,2,0));
    /* Start: the activity on the slot's player, the ship noted; a second start changes nothing. */
    uirep_adapter_start(&pslots[2],3);
    assert(test_scm_sets==1 && test_scm_set_player==(void*)test_scm_p2 && test_scm_activity(test_scm_p2)==3 && scm_starts==1 && scm_ship[2]==0x1234);
    assert(scm_mode_on(2) && !scm_mode_on(1) && !test_scm_activity(test_scm_p1));
    uirep_adapter_start(&pslots[2],3);assert(test_scm_sets==1 && scm_starts==1);
    /* The slot's frames keep it while the slot sits in that ship; the stop ends it. */
    assert(scm_frame_slot(2,1.0) && test_scm_sets==1 && scm_frame_slot(1,1.0) && !scm_left);
    uirep_adapter_stop(&pslots[2],3);assert(test_scm_sets==2 && !test_scm_activity(test_scm_p2) && scm_stops==1 && !scm_ship[2]);
    /* From another mode: that one is ended first. */
    {int travel=1;memcpy(test_scm_p2+SCM_ACTIVITY,&travel,4);}
    uirep_adapter_start(&pslots[2],3);assert(test_scm_sets==4 && test_scm_activity(test_scm_p2)==3 && scm_starts==2);
    /* Another ship (the first one died, the slot sits in a suit): the mode ends at the slot's next frame. */
    pslots[2].runtime=0x5678;assert(scm_frame_slot(2,1.0) && test_scm_sets==5 && !test_scm_activity(test_scm_p2) && scm_left==1 && !scm_ship[2]);
    /* On foot: no start; a slot that stands up loses the mode. */
    pslots[2].walking=1;uirep_adapter_start(&pslots[2],3);assert(test_scm_sets==5 && scm_unavailable==1 && !test_scm_activity(test_scm_p2));
    pslots[2].walking=0;uirep_adapter_start(&pslots[2],3);assert(test_scm_sets==6 && scm_ship[2]==0x5678);
    pslots[2].walking=1;assert(scm_frame_slot(2,1.0) && test_scm_sets==7 && scm_left==2);pslots[2].walking=0;
    /* A joiner meets the mode on without a noted ship: the slot's ship of that frame is taken. */
    {int scan=3;memcpy(test_scm_p2+SCM_ACTIVITY,&scan,4);}
    assert(!scm_ship[2] && scm_frame_slot(2,1.0) && scm_ship[2]==0x5678 && test_scm_sets==7 && scm_frame_slot(2,1.0) && scm_left==2);
    /* The deep scan. Its step does nothing while X4's block is on; its key is this client's own once the block is off
     * and the flight family is there. */
    test_scm_begin();test_scm_target[SCM_ALIVE]=1;test_scm_can_answer=1;test_scm_aborts=test_scm_finishes=0;
    assert(scm_scan_step(test_scm_p2,10.0) && !scm_scan_ticks && test_scm_progress()==0.0f);
    scm_scan_on=1;scm_fn.can=test_scm_can;scm_fn.abort=test_scm_abort;scm_fn.finish=test_scm_finish;
    assert(pstk_verdict(PSTK_ACTION,0x147)==PSTK_REFUSE);uirep_families|=UIREP_FAMILY_FLIGHT;
    assert(pstk_verdict(PSTK_ACTION,0x147)==PSTK_LOCAL && pstk_verdict_slot(PSTK_ACTION,0x147,2)==PSTK_LOCAL);
    /* On target: half a tick's time per tick, the finish with the target and the level after two seconds of ticks;
     * the slot's frame does the step. */
    {unsigned ticks=0;const unsigned want=(unsigned)(2.0/gate_tick_dt()+0.5);
     while(!test_scm_finishes && ticks<want+2) {assert(scm_frame_slot(2,10.0+ticks*gate_tick_dt()));++ticks;if(!test_scm_finishes) assert(test_scm_progress()>0.0f && test_scm_progress()<1.0f);}
     assert(test_scm_finishes==1 && ticks>=want && ticks<=want+1 && test_scm_finish_target==(void*)test_scm_target && test_scm_finish_level==2);
     assert(scm_scan_finished==1 && scm_scan_ticks==ticks && !test_scm_aborts);
     assert(scm_frame_slot(2,20.0) && scm_scan_ticks==ticks);}   /* no target: no step */
    /* Off target: two seconds of grace from the first tick off; back on target in time clears it. */
    test_scm_begin();test_scm_can_answer=0;
    assert(scm_scan_step(test_scm_p2,20.0) && test_scm_grace()==22.0 && test_scm_progress()==0.0f && !test_scm_aborts);
    assert(scm_scan_step(test_scm_p2,21.9) && test_scm_grace()==22.0 && !test_scm_aborts);
    test_scm_can_answer=1;assert(scm_scan_step(test_scm_p2,21.95) && test_scm_grace()==-1.0 && test_scm_progress()>0.0f);
    /* Off target past the grace: X4's abort. */
    test_scm_can_answer=0;assert(scm_scan_step(test_scm_p2,30.0) && test_scm_grace()==32.0);
    assert(scm_scan_step(test_scm_p2,32.0) && !test_scm_aborts && scm_scan_step(test_scm_p2,32.1) && test_scm_aborts==1 && scm_scan_aborted==1);
    /* The target left the world: the abort at once, the can-scan test not asked. */
    test_scm_begin();test_scm_target[SCM_ALIVE]=0;test_scm_can_answer=1;
    assert(scm_scan_step(test_scm_p2,40.0) && test_scm_aborts==2 && scm_scan_lost==1 && test_scm_finishes==1);
    {char status[384];assert(scm_status(status,sizeof(status))>0 && strstr(status,"armed=1 slots=1:0/0/0.00,2:1/0/0.00 starts=3 stops=1 left=2 unavailable=1 why=- scan=1/") &&
        strstr(status,"/1/1/1 scan_why=needs_flight"));}
    scm_scan_on=0;scm_fn=(scm_fns){0};assert(pstk_verdict(PSTK_ACTION,0x147)==PSTK_REFUSE);
    scm_stop();assert(!scm_armed && !scm_ship[2] && pstk_verdict(PSTK_ACTION,0x130)==PSTK_REFUSE && !uirep_activity_valid(2,3,0));
    scm_why="-";scm_scan_why="-";scm_pins_checked=pins_was;scm_starts=scm_stops=scm_unavailable=scm_left=0;
    scm_scan_ticks=scm_scan_finished=scm_scan_aborted=scm_scan_lost=0;
    uirep_fn=fn_was;pslots[2]=slot_was;pilot_slot_count=pilots_was;uirep_families=families_was;uirep_armed=uirep_was;pnat_armed=pnat_was;pnat_mode=mode_was;
    memcpy(X4P(PNAT_UNIVERSE),universe_was,8);
    pnat_base=base_was;stats.issued=issued_was;ui_thread=ui_was;stats.active=active_was;
    printf("scan mode: the key for every slot, the activity for slots 2..N, start, stop, the end on leaving the ship; "
           "deep scan: its key, the step on and off target, grace, abort, finish, a lost target PASS\n");
}
/* The scan on its own player's screen (native_gate_scan_mode_hud): player 1's scan events kept from a HUD listener on a
 * client of slot 2..N, the own slot's edges handed to the HUD listeners of X4's own player by their typed handlers,
 * the presentation scope's scan target and progress; slots 2, 3 and 8, and the refusals. */
static unsigned test_scm_hud_passed,test_scm_hud_calls[SCM_HUD_KINDS];
static void *test_scm_hud_last_listener,*test_scm_hud_last_target,*test_scm_hud_last_ship;static double test_scm_hud_last_time;
static void test_scm_hud_original(void *event,void *listener,void *source,double time) {(void)event;(void)listener;(void)source;(void)time;++test_scm_hud_passed;}
static void test_scm_hud_handler(unsigned kind,void *listener,void *source,double time,void *ship,void *target) {
    assert(source==(void*)test_scm_p1);
    ++test_scm_hud_calls[kind];test_scm_hud_last_listener=listener;test_scm_hud_last_time=time;test_scm_hud_last_ship=ship;test_scm_hud_last_target=target;
}
static void test_scm_hud_h0(void *l,void *s,double t,void *ship,void *target) {test_scm_hud_handler(SCM_HUD_STARTED,l,s,t,ship,target);}
static void test_scm_hud_h1(void *l,void *s,double t,void *ship,void *target) {test_scm_hud_handler(SCM_HUD_FINISHED,l,s,t,ship,target);}
static void test_scm_hud_h2(void *l,void *s,double t,void *ship,void *target) {test_scm_hud_handler(SCM_HUD_ABORTED,l,s,t,ship,target);}
/* Listener objects: their first word is the class's vtable in the image (a HUD one, or another listener's). */
static void *test_scm_hud_ui[SCM_HUD_KINDS],*test_scm_hud_other[SCM_HUD_KINDS],*test_scm_hud_other_vtable[0x100];
static unsigned char test_scm_hud_entry[SCM_HUD_KINDS][0x28];static void *test_scm_hud_vector[SCM_HUD_KINDS][2];
static unsigned test_scm_hud_lookups;
static unsigned char *test_scm_hud_lookup(void *source,unsigned type,unsigned char create) {
    ++test_scm_hud_lookups;assert(source==(void*)test_scm_p1 && !create);
    for(unsigned i=0;i<SCM_HUD_KINDS;i++) if(type==scm_hud_kind[i].type) return test_scm_hud_entry[i];
    assert(0);return NULL;
}
static int test_scm_level_p1,test_scm_level_own;static void *test_scm_level_last;
static int test_scm_level(void *player,void *component) {   /* X4's 0x72a530: each player's own level */
    (void)component;test_scm_level_last=player;return player==(void*)test_scm_p1?test_scm_level_p1:test_scm_level_own;
}
static unsigned test_scm_hud_sum(void) {return test_scm_hud_calls[0]+test_scm_hud_calls[1]+test_scm_hud_calls[2];}
static void test_scan_mode_hud(void) {
    unsigned char *base_was=pnat_base,*p1_was=pslot_p1;const unsigned capture_was=pstk_capture_slot;
    const pslot_slot slot2_was=pslots[2],slot3_was=pslots[3],slot8_was=pslots[PILOT_SLOTS];
    unsigned char saved_vt[SCM_HUD_KINDS][8];
    void (*const handlers[SCM_HUD_KINDS])(void*,void*,double,void*,void*)={test_scm_hud_h0,test_scm_hud_h1,test_scm_hud_h2};
    unsigned char ship_a[0x40],ship_b[0x40],target_a[0x40],target_b[0x40];
    pnat_base=image;pslot_p1=test_scm_p1;
    memset(test_scm_p1,0,sizeof(test_scm_p1));memset(test_scm_p2,0,sizeof(test_scm_p2));
    {const uint64_t id=0x7001;memcpy(test_scm_p1+8,&id,8);}
    for(unsigned i=0;i<SCM_HUD_KINDS;i++) {
        unsigned char *const vt=X4B(pnat_base,scm_hud_kind[i].ui);void *h=(void*)handlers[i];
        memcpy(saved_vt[i],vt+scm_hud_kind[i].handler,8);memcpy(vt+scm_hud_kind[i].handler,&h,8);
        test_scm_hud_ui[i]=(void*)vt;test_scm_hud_other[i]=(void*)test_scm_hud_other_vtable;
        /* X4's own player holds a HUD listener and another (an MD cue's) for each class: the vector holds the listeners'
         * addresses, each listener's first word is its vtable */
        test_scm_hud_vector[i][0]=(void*)&test_scm_hud_other[i];test_scm_hud_vector[i][1]=(void*)&test_scm_hud_ui[i];
        void *begin=&test_scm_hud_vector[i][0],*end=&test_scm_hud_vector[i][2];
        memset(test_scm_hud_entry[i],0,sizeof(test_scm_hud_entry[i]));memcpy(test_scm_hud_entry[i]+8,&begin,8);memcpy(test_scm_hud_entry[i]+0x10,&end,8);
        scm_hud_original[i]=test_scm_hud_original;
    }
    scm_hud_lookup=test_scm_hud_lookup;scm_hud_on=1;scm_hud_target=NULL;scm_finished_player=NULL;
    scm_hud_kept=scm_hud_presented=scm_hud_faults=0;memset((void*)scm_hud_delivered,0,sizeof(scm_hud_delivered));
    memset(test_scm_hud_calls,0,sizeof(test_scm_hud_calls));test_scm_hud_passed=0;
    /* Dispatch, on a client of slot 2, 3 and 8: player 1's event (as its object or its ID) is kept from a HUD listener;
     * another listener, another source, client 1, the switch off: X4's own hand-over. */
    for(unsigned k=2;k<=PILOT_SLOTS;k+=(k==2?1u:PILOT_SLOTS-3u)) {
        pstk_capture_slot=k;
        for(unsigned i=0;i<SCM_HUD_KINDS;i++) {
            const LONG64 kept=scm_hud_kept;const unsigned passed=test_scm_hud_passed;
            scm_hud_mine[i](NULL,&test_scm_hud_ui[i],test_scm_p1,1.0);
            scm_hud_mine[i](NULL,&test_scm_hud_ui[i],(void*)(uintptr_t)0x7001,1.0);
            assert(scm_hud_kept==kept+2 && test_scm_hud_passed==passed);
            scm_hud_mine[i](NULL,&test_scm_hud_other[i],test_scm_p1,1.0);   /* an MD cue on player 1 */
            scm_hud_mine[i](NULL,&test_scm_hud_ui[i],test_scm_p2,1.0);      /* not player 1's */
            scm_hud_mine[i](NULL,&test_scm_hud_ui[(i+1)%SCM_HUD_KINDS],test_scm_p1,1.0);   /* another class's listener */
            assert(scm_hud_kept==kept+2 && test_scm_hud_passed==passed+3);
        }
    }
    pstk_capture_slot=1;scm_hud_started(NULL,&test_scm_hud_ui[0],test_scm_p1,1.0);assert(test_scm_hud_passed==3*3*3+1);
    pstk_capture_slot=2;scm_hud_on=0;scm_hud_started(NULL,&test_scm_hud_ui[0],test_scm_p1,1.0);assert(test_scm_hud_passed==3*3*3+2);scm_hud_on=1;
    assert(!test_scm_hud_sum());
    /* The own slot's edges (slots 2, 3, 8): a start with its target, a finish the step made, an abort, a new target over
     * a running scan; to the HUD listener only (the MD cue's handler is never called: its vtable is not a HUD one). */
    for(unsigned k=2;k<=PILOT_SLOTS;k+=(k==2?1u:PILOT_SLOTS-3u)) {
        unsigned char *const own=test_scm_p2;void *t=target_a;const unsigned before=test_scm_hud_sum();
        pstk_capture_slot=k;scm_hud_target=NULL;memset(own+SCM_TARGET,0,8);
        scm_hud_edges(k,own,ship_a,5.0);assert(test_scm_hud_sum()==before);              /* nothing scanned, nothing to say */
        memcpy(own+SCM_TARGET,&t,8);scm_hud_edges(k,own,ship_a,5.0);
        assert(test_scm_hud_calls[SCM_HUD_STARTED]==1 && test_scm_hud_last_target==target_a && test_scm_hud_last_ship==ship_a &&
               test_scm_hud_last_time==5.0 && test_scm_hud_last_listener==&test_scm_hud_ui[SCM_HUD_STARTED]);
        scm_hud_edges(k,own,ship_a,5.1);assert(test_scm_hud_sum()==before+1);            /* the same scan: no edge */
        memset(own+SCM_TARGET,0,8);scm_finished_player=own;scm_hud_edges(k,own,ship_a,7.0);
        assert(test_scm_hud_calls[SCM_HUD_FINISHED]==1 && !test_scm_hud_last_target && !scm_finished_player);
        memcpy(own+SCM_TARGET,&t,8);scm_hud_edges(k,own,ship_a,8.0);
        memset(own+SCM_TARGET,0,8);scm_hud_edges(k,own,ship_a,9.0);                      /* ended, not by the step: an abort */
        assert(test_scm_hud_calls[SCM_HUD_STARTED]==2 && test_scm_hud_calls[SCM_HUD_ABORTED]==1);
        memcpy(own+SCM_TARGET,&t,8);scm_hud_edges(k,own,ship_a,10.0);
        t=target_b;memcpy(own+SCM_TARGET,&t,8);scm_hud_edges(k,own,ship_b,10.1);           /* X4's start over a running one */
        assert(test_scm_hud_calls[SCM_HUD_STARTED]==4 && test_scm_hud_calls[SCM_HUD_ABORTED]==1 && test_scm_hud_last_target==target_b);
        /* another slot's scan on this client, slot 1's: never on this HUD */
        scm_hud_edges(k==2?3u:2u,own,ship_a,11.0);scm_hud_edges(1,own,ship_a,11.0);assert(test_scm_hud_sum()==before+6);
        memset(own+SCM_TARGET,0,8);scm_hud_edges(k,own,ship_b,12.0);assert(test_scm_hud_calls[SCM_HUD_ABORTED]==2);
        assert(scm_hud_delivered[SCM_HUD_STARTED]==4 && scm_hud_delivered[SCM_HUD_FINISHED]==1 && scm_hud_delivered[SCM_HUD_ABORTED]==2);
        memset(test_scm_hud_calls,0,sizeof(test_scm_hud_calls));memset((void*)scm_hud_delivered,0,sizeof(scm_hud_delivered));
    }
    /* Through the slot's frame: the step finishes the scan and the edge says finished (slot 2, the step's own test). */
    {   const int armed_was=scm_armed,on_was=scm_scan_on;const scm_fns fn_was=scm_fn;void *t=test_scm_target;const float almost=0.999f;const int level=1;const double none=-1.0;
        memset(&pslots[2],0,sizeof(pslots[2]));pslots[2].player=test_scm_p2;pslots[2].ship=ship_a;pslots[2].seated=1;
        scm_armed=1;scm_scan_on=1;scm_fn.can=test_scm_can;scm_fn.abort=test_scm_abort;scm_fn.finish=test_scm_finish;test_scm_can_answer=1;
        test_scm_target[SCM_ALIVE]=1;pstk_capture_slot=2;scm_hud_target=NULL;
        memcpy(test_scm_p2+SCM_TARGET,&t,8);memcpy(test_scm_p2+SCM_PROGRESS,&almost,4);memcpy(test_scm_p2+SCM_LEVEL,&level,4);memcpy(test_scm_p2+SCM_GRACE,&none,8);
        scm_hud_target=test_scm_target;   /* its start was seen at an earlier frame */
        const unsigned finishes=test_scm_finishes;
        assert(scm_frame_slot(2,30.0) && test_scm_finishes==finishes+1 && test_scm_hud_calls[SCM_HUD_FINISHED]==1 && !scm_hud_target);
        /* on another client the same frame says nothing to its HUD */
        memcpy(test_scm_p2+SCM_TARGET,&t,8);memcpy(test_scm_p2+SCM_PROGRESS,&almost,4);scm_hud_target=NULL;pstk_capture_slot=3;
        assert(scm_frame_slot(2,31.0) && test_scm_hud_calls[SCM_HUD_FINISHED]==1 && !test_scm_hud_calls[SCM_HUD_STARTED] && !scm_finished_player);
        scm_armed=armed_was;scm_scan_on=on_was;scm_fn=fn_was;memset(test_scm_hud_calls,0,sizeof(test_scm_hud_calls));
    }
    /* The presentation scope of slot k (2, 3, 8): X4's own player shows slot k's scan, its progress while there is one;
     * every byte back at the exit. Slot 1, the switch off: nothing. */
    for(unsigned k=2;k<=PILOT_SLOTS;k+=(k==2?1u:PILOT_SLOTS-3u)) {
        unsigned char *const own=test_scm_p2;void *mine=target_a,*theirs=target_b,*read=NULL;const float p1_progress=0.25f,own_progress=0.6f;float shown=0;
        memset(&pslots[k],0,sizeof(pslots[k]));pslots[k].player=own;
        memcpy(test_scm_p1+SCM_TARGET,&theirs,8);memcpy(test_scm_p1+SCM_PROGRESS,&p1_progress,4);
        memcpy(own+SCM_TARGET,&mine,8);memcpy(own+SCM_PROGRESS,&own_progress,4);
        scm_present_enter(test_scm_p1,k);
        memcpy(&read,test_scm_p1+SCM_TARGET,8);memcpy(&shown,test_scm_p1+SCM_PROGRESS,4);assert(read==target_a && shown==0.6f && scm_present_open);
        scm_present_enter(test_scm_p1,k);assert(scm_hud_presented==1);   /* open already: once */
        scm_present_leave(test_scm_p1);
        memcpy(&read,test_scm_p1+SCM_TARGET,8);memcpy(&shown,test_scm_p1+SCM_PROGRESS,4);assert(read==target_b && shown==0.25f && !scm_present_open);
        /* slot k scans nothing: player 1's scan is hidden, the progress field (the long-range charge's too) left as it is */
        memset(own+SCM_TARGET,0,8);scm_present_enter(test_scm_p1,k);
        memcpy(&read,test_scm_p1+SCM_TARGET,8);memcpy(&shown,test_scm_p1+SCM_PROGRESS,4);assert(!read && shown==0.25f);
        scm_present_leave(test_scm_p1);memcpy(&read,test_scm_p1+SCM_TARGET,8);assert(read==target_b);
        scm_present_enter(test_scm_p1,1);assert(!scm_present_open);
        scm_hud_on=0;scm_present_enter(test_scm_p1,k);assert(!scm_present_open);scm_hud_on=1;
        scm_present_leave(test_scm_p1);memcpy(&read,test_scm_p1+SCM_TARGET,8);assert(read==target_b);
        scm_hud_presented=0;pslots[k]=k==2?slot2_was:k==3?slot3_was:slot8_was;
    }
    /* What a scan unlocked: inside client k's presentation scope (slots 2, 3, 8), on the frame thread, X4's own player's
     * discovered level of a component is the higher of player 1's and slot k's; outside the scope, on another thread,
     * for another player: X4's answer. */
    {   const DWORD ui_was=ui_thread;
        scm_level_original=test_scm_level;scm_level_installed=1;ui_thread=GetCurrentThreadId();scm_level_asks=scm_level_raised=0;
        for(unsigned k=2;k<=PILOT_SLOTS;k+=(k==2?1u:PILOT_SLOTS-3u)) {
            memset(&pslots[k],0,sizeof(pslots[k]));pslots[k].player=test_scm_p2;memset(test_scm_p2+SCM_TARGET,0,8);
            test_scm_level_p1=1;test_scm_level_own=3;
            assert(scm_level(test_scm_p1,target_a)==1);                        /* no scope open */
            scm_present_enter(test_scm_p1,k);assert(scm_level_own==test_scm_p2);
            assert(scm_level(test_scm_p1,target_a)==3);                        /* slot k's own scan */
            test_scm_level_own=-1;assert(scm_level(test_scm_p1,target_a)==1);  /* player 1's knowledge stays */
            test_scm_level_own=6;test_scm_level_p1=6;assert(scm_level(test_scm_p1,target_a)==6);
            assert(scm_level(test_scm_p2,target_a)==6 && test_scm_level_last==test_scm_p2);   /* asked about another player */
            ui_thread=GetCurrentThreadId()+1;test_scm_level_own=5;test_scm_level_p1=0;
            assert(scm_level(test_scm_p1,target_a)==0);ui_thread=GetCurrentThreadId();            /* another thread */
            scm_present_leave(test_scm_p1);assert(!scm_level_own && scm_level(test_scm_p1,target_a)==0);
            pslots[k]=k==2?slot2_was:k==3?slot3_was:slot8_was;scm_hud_presented=0;
        }
        assert(scm_level_asks==3*3 && scm_level_raised==3);
        scm_level_installed=0;scm_level_original=NULL;scm_level_asks=scm_level_raised=0;ui_thread=ui_was;
        memset(test_scm_p1+SCM_TARGET,0,8);
    }
    /* A fault in the hand-over (a listener vector that is not readable) is counted, not fatal. */
    {   memset(test_scm_hud_entry[0]+8,0,16);void *bad=(void*)(uintptr_t)0x10,*badend=(void*)(uintptr_t)0x18;
        memcpy(test_scm_hud_entry[0]+8,&bad,8);memcpy(test_scm_hud_entry[0]+0x10,&badend,8);
        scm_hud_deliver(SCM_HUD_STARTED,ship_a,target_a,1.0);assert(!test_scm_hud_sum() && scm_hud_faults==1);}
    /* Arming: off by the switch, without the deep scan, without the pins (a synthetic image): X4's HUD as it was. */
    {   const uint64_t issued_was=stats.issued;const DWORD ui_was=ui_thread;const uint32_t active_was=stats.active;
        const int pnat_was=pnat_armed,mode_was=pnat_mode,uirep_was=uirep_armed,pins_was=scm_pins_checked,scan_pins_was=scm_scan_pins_checked;
        const unsigned families_was=uirep_families;
        scm_hud_on=0;scm_hud_lookup=NULL;scm_armed=0;pnat_armed=1;pnat_mode=PNAT_MODE_STOCK;uirep_armed=1;ui_thread=GetCurrentThreadId();stats.active=1;stats.issued=0;
        scm_pins_checked=1;uirep_families=UIREP_FAMILY_TRAVEL;
        scm_hud_wanted=0;assert(scm_arm() && !scm_hud_on && !strcmp(scm_hud_why,"off"));scm_stop();
        scm_hud_wanted=1;assert(scm_arm() && !scm_hud_on && !strcmp(scm_hud_why,"needs_scan"));scm_stop();
        uirep_families=UIREP_FAMILY_TRAVEL|UIREP_FAMILY_FLIGHT;scm_scan_pins_checked=-1;
        assert(scm_arm() && !scm_scan_on && !scm_hud_on && !strcmp(scm_hud_why,"needs_scan"));scm_stop();
        assert(!scm_hud_install() && !strcmp(scm_hud_why,"pins") && !scm_hud_installed);   /* the synthetic image holds no dispatch */
        {char status[512];scm_hud_why="-";assert(scm_status(status,sizeof(status))>0 && strstr(status," hud=0/0/0/0:0:0/0/0 hud_why=-"));}
        scm_hud_wanted=0;scm_why="-";scm_scan_why="-";scm_hud_why="-";scm_pins_checked=pins_was;scm_scan_pins_checked=scan_pins_was;uirep_families=families_was;
        uirep_armed=uirep_was;pnat_armed=pnat_was;pnat_mode=mode_was;stats.issued=issued_was;ui_thread=ui_was;stats.active=active_was;
    }
    for(unsigned i=0;i<SCM_HUD_KINDS;i++) {memcpy(X4B(pnat_base,scm_hud_kind[i].ui)+scm_hud_kind[i].handler,saved_vt[i],8);scm_hud_original[i]=NULL;}
    scm_hud_on=0;scm_hud_lookup=NULL;scm_hud_target=NULL;scm_finished_player=NULL;scm_hud_kept=scm_hud_presented=scm_hud_faults=0;
    memset((void*)scm_hud_delivered,0,sizeof(scm_hud_delivered));
    pslots[2]=slot2_was;pslots[3]=slot3_was;pslots[PILOT_SLOTS]=slot8_was;pstk_capture_slot=capture_was;pslot_p1=p1_was;pnat_base=base_was;
    printf("scan on its own screen: player 1's scan kept from a HUD on clients of slots 2, 3, 8; the own slot's start, finish, abort "
           "to its HUD listeners only; the presentation's target and progress; the switch, the pins PASS\n");
}
static void test_scan_mode_native_image(const char *path) {
    unsigned char *prior=image;const int pins_was=scm_pins_checked,scan_pins_was=scm_scan_pins_checked;
    image=test_pmath_map(path);scm_pins_checked=0;scm_scan_pins_checked=0;
    assert(scm_pins() && scm_scan_pins());
    {const unsigned char *at=X4P(SCM_KEY_CASE);   /* the key's case: activity 3 -> stop, else start */
     int32_t rel=0;
     assert(at[0x26]==0x83 && at[0x28]==0xb4 && at[0x29]==0x6a && at[0x2c]==0x03);            /* cmp dword [rcx+0x6ab4],3 */
     memcpy(&rel,at+0x97+1,4);assert(at[0x97]==0xe9 && X4REL(0xd86deau+5u,rel)==0x9fd330u);  /* jmp StopActivity */
     at=X4P(0xd86f5eu);memcpy(&rel,at+1,4);assert(at[0]==0xe9 && X4REL(0xd86f5eu+5u,rel)==0x9fd120u);   /* jmp StartActivity */
     /* the scan block's two branches, each inside one 16-byte block, and where their jumps land */
     assert(!memcmp(X4P(SCM_SKIP_TESTS),scm_tests_was,sizeof(scm_tests_was)) && !memcmp(X4P(SCM_SKIP_BODY),scm_body_was,sizeof(scm_body_was)));
     assert(SCM_SKIP_TESTS+2u+scm_tests_off[1]==0x712c8cu && (SCM_SKIP_TESTS&~15u)==((SCM_SKIP_TESTS+1u)&~15u));
     memcpy(&rel,scm_body_was+2,4);assert(X4REL(SCM_SKIP_BODY+6u,rel)==0x712f15u);
     memcpy(&rel,scm_body_off+1,4);assert(X4REL(SCM_SKIP_BODY+5u,rel)==0x712f15u && (SCM_SKIP_BODY&~15u)==((SCM_SKIP_BODY+5u)&~15u));
     /* the block's own calls of the abort and the finish, and the start's call of the can-scan test */
     at=X4P(0x712c87u);memcpy(&rel,at+1,4);assert(at[0]==0xe8 && X4REL(0x712c87u+5u,rel)==SCM_ABORT);
     at=X4P(0x712f0eu);memcpy(&rel,at+1,4);assert(at[0]==0xe8 && X4REL(0x712f0eu+5u,rel)==SCM_FINISH);
     at=X4P(0x735015u);memcpy(&rel,at+1,4);assert(at[0]==0xe8 && X4REL(0x735015u+5u,rel)==SCM_CAN);
     /* the fields the start writes: level, state, grace, progress, then the target through 0x734d70 */
     at=X4P(0x735032u);assert(at[0]==0x89 && at[1]==0x86 && !memcmp(at+2,"\x7c\xa6\x08\x00",4));
     at=X4P(0x73504du);assert(at[0]==0x48 && at[1]==0x89 && at[2]==0x86 && !memcmp(at+3,"\x80\xa6\x08\x00",4));
     at=X4P(0x735057u);assert(at[0]==0x89 && at[1]==0xae && !memcmp(at+2,"\x78\xa6\x08\x00",4));}
    /* The scan on its own player's screen: the three event classes (their type, their dispatch in slot +0x10, pinned, which
     * calls the listener's typed handler at the HUD listener's slot), the HUD listeners' handlers, X4's lookup, and the
     * two HUD questions reading the player's +0x8a668 / +0x8a678. */
    {   for(unsigned i=0;i<SCM_HUD_KINDS;i++) {
            uint64_t v=0;const unsigned char *at=NULL;uint32_t type=0,slot=0;
            assert(hash_ok(X4P(scm_hud_kind[i].dispatch),SCM_HUD_DISPATCH_SIZE,scm_hud_kind[i].sha));
            memcpy(&v,X4P(scm_hud_kind[i].event+SCM_HUD_DISPATCH_SLOT),8);assert(v==(uint64_t)(uintptr_t)image+x4_rva(scm_hud_kind[i].dispatch));
            memcpy(&v,X4P(scm_hud_kind[i].event+8u),8);at=image+(size_t)(v-(uint64_t)(uintptr_t)image);   /* GetType (this build's address): mov eax,type; ret */
            memcpy(&type,at+1,4);assert(at[0]==0xb8 && at[5]==0xc3 && type==scm_hud_kind[i].type);
            at=X4P(scm_hud_kind[i].dispatch);   /* mov r14,[rax+handler] (rax: the listener's vtable) */
            memcpy(&slot,at+0x3f,4);assert(at[0x3c]==0x4c && at[0x3d]==0x8b && at[0x3e]==0xb0 && slot==scm_hud_kind[i].handler);
            memcpy(&v,X4P(scm_hud_kind[i].ui+scm_hud_kind[i].handler),8);
            assert(v==(uint64_t)(uintptr_t)image+x4_rva(i==SCM_HUD_STARTED?0xaf5750u:0xaf50e0u));   /* the HUD listener queues the Lua event */
        }
        assert(hash_ok(X4P(PVEHK_FWD_LOOKUP),PVEHK_FWD_LOOKUP_SIZE,PVEHK_FWD_LOOKUP_SHA));
        /* the discovered level's getter: pinned, its first instruction alone in the jump's 5 bytes, the player's tree at +0x13000 */
        assert(hash_ok(X4P(SCM_LEVEL_GET),SCM_LEVEL_GET_SIZE,SCM_LEVEL_GET_SHA) && !memcmp(X4P(SCM_LEVEL_GET),scm_level_head,sizeof(scm_level_head)));
        assert(X4P(SCM_LEVEL_GET)[5]==0x57 && !memcmp(X4P(SCM_LEVEL_GET)+0x3e,"\x4c\x8d\x87\x00\x30\x01\x00",7));
        const unsigned char *at=X4P(0xb091a0u);assert(at[0x23]==0x48 && at[0x24]==0x8b && at[0x25]==0x80 && !memcmp(at+0x26,"\x68\xa6\x08\x00",4));   /* IsCurrentlyScanning */
        at=X4P(0xafeab0u);assert(at[0x34]==0xf3 && at[0x37]==0x80 && !memcmp(at+0x38,"\x78\xa6\x08\x00",4));   /* GetScanProgress: movss xmm0,[rax+0x8a678] */
    }
    VirtualFree(image,0,MEM_RELEASE);image=prior;scm_pins_checked=pins_was;scm_scan_pins_checked=scan_pins_was;
    printf("pinned native image scan mode verified (the key's case of the mode handler, its start and stop; the scan block, its two branches, can-scan, abort, finish, the start's fields)\n");
}
