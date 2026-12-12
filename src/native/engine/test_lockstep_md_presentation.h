/* lockstep_md_presentation.h on synthetic memory: the vtable slots, the owner rule, the refusals and the restore. */
static unsigned test_mdp_ran[MDP_ACTIONS];
#define TEST_MDP_STOCK(i) static void test_mdp_stock_##i(void *node,void *exec,void *frame) {(void)node;(void)exec;(void)frame;++test_mdp_ran[i];}
TEST_MDP_STOCK(0) TEST_MDP_STOCK(1) TEST_MDP_STOCK(2) TEST_MDP_STOCK(3) TEST_MDP_STOCK(4) TEST_MDP_STOCK(5) TEST_MDP_STOCK(6) TEST_MDP_STOCK(7)
TEST_MDP_STOCK(8) TEST_MDP_STOCK(9) TEST_MDP_STOCK(10) TEST_MDP_STOCK(11) TEST_MDP_STOCK(12)
static void *test_mdp_cancelled;static unsigned test_mdp_cancels;
static unsigned char test_mdp_cancel(void *manager,unsigned char force) {assert(!force);test_mdp_cancelled=manager;++test_mdp_cancels;return 1;}
static void test_md_presentation(void) {
    static const mdp_fn stock[MDP_ACTIONS]={test_mdp_stock_0,test_mdp_stock_1,test_mdp_stock_2,test_mdp_stock_3,test_mdp_stock_4,test_mdp_stock_5,
        test_mdp_stock_6,test_mdp_stock_7,test_mdp_stock_8,test_mdp_stock_9,test_mdp_stock_10,test_mdp_stock_11,test_mdp_stock_12};
    const uint64_t issued_was=stats.issued;const DWORD ui_was=ui_thread;const uint32_t active_was=stats.active,slot_was=stats.slot;
    const unsigned scope_was=pstk_scope_slot,depth_was=mpp_depth,depth1_was=mpp_depth1;
    void *slot_was_at[MDP_ACTIONS];
    for(unsigned i=0;i<MDP_ACTIONS;i++) {
        memcpy(&slot_was_at[i],X4P(mdp_actions[i].vtable)+MDP_SLOT,8);
        void *stock_at=X4P(mdp_actions[i].execute);memcpy(X4P(mdp_actions[i].vtable)+MDP_SLOT,&stock_at,8);
        for(unsigned j=0;j<i;j++) assert(mdp_actions[j].vtable!=mdp_actions[i].vtable && mdp_actions[j].execute!=mdp_actions[i].execute);
    }
    mdp_armed=0;memset(mdp_installed,0,sizeof(mdp_installed));
    ui_thread=GetCurrentThreadId();stats.active=1;stats.slot=1;pstk_scope_slot=0;mpp_depth=0;mpp_depth1=0;
    /* Before the first tick, on the frame thread, every slot the stock function: else nothing is swapped. */
    stats.issued=1;assert(!mdp_arm() && !strcmp(mdp_why,"late_or_thread"));stats.issued=0;
    stats.active=0;assert(!mdp_arm() && !strcmp(mdp_why,"not_started"));stats.active=1;   /* before the gate's start */
    {unsigned char *const found=image;image=NULL;assert(!mdp_arm() && !strcmp(mdp_why,"not_started"));image=found;}
    ui_thread=GetCurrentThreadId()+1;assert(!mdp_arm());ui_thread=GetCurrentThreadId();
    {void *foreign=X4P(1);memcpy(X4P(mdp_actions[6].vtable)+MDP_SLOT,&foreign,8);
     assert(!mdp_arm() && !strcmp(mdp_why,"open_menu") && !mdp_armed);
     for(unsigned i=0;i<MDP_ACTIONS;i++) {void *now;memcpy(&now,X4P(mdp_actions[i].vtable)+MDP_SLOT,8);assert(i==6 || now==(void*)(X4P(mdp_actions[i].execute)));}
     void *stock_at=X4P(mdp_actions[6].execute);memcpy(X4P(mdp_actions[6].vtable)+MDP_SLOT,&stock_at,8);}
    assert(mdp_arm() && mdp_armed && mdp_arm());
    for(unsigned i=0;i<MDP_ACTIONS;i++) {
        void *now;memcpy(&now,X4P(mdp_actions[i].vtable)+MDP_SLOT,8);
        assert(now==(void*)mdp_wrappers[i] && mdp_installed[i] && mdp_original[i]==(mdp_fn)(X4P(mdp_actions[i].execute)));
        mdp_original[i]=stock[i];   /* the test's stand-in for the stock function */
    }
    memset(test_mdp_ran,0,sizeof(test_mdp_ran));
    /* Nobody's frame (the session's story, the world): runs on every client. */
    for(unsigned i=0;i<MDP_ACTIONS;i++) mdp_wrappers[i](NULL,NULL,NULL);
    for(unsigned i=0;i<MDP_ACTIONS;i++) assert(test_mdp_ran[i]==1);
    assert(mdp_runs==MDP_ACTIONS);
    /* An owned frame of slot 2: runs on client 2, not on client 1 or 3. */
    pstk_scope_slot=2;mpp_depth=1;
    stats.slot=2;mdp_wrappers[0](NULL,NULL,NULL);assert(test_mdp_ran[0]==2 && !mdp_skips[0]);
    stats.slot=1;mdp_wrappers[0](NULL,NULL,NULL);mdp_wrappers[10](NULL,NULL,NULL);assert(test_mdp_ran[0]==2 && test_mdp_ran[10]==1 && mdp_skips[0]==1 && mdp_skips[10]==1);
    stats.slot=3;mdp_wrappers[5](NULL,NULL,NULL);assert(test_mdp_ran[5]==1 && mdp_skips[5]==1);
    /* Slot 2's scope without an owned frame (a replayed call, the pilot's update): not a cue's presentation, runs. */
    mpp_depth=0;stats.slot=1;mdp_wrappers[5](NULL,NULL,NULL);assert(test_mdp_ran[5]==2 && mdp_skips[5]==1);
    /* Another thread, a stopped session: the stock function. */
    mpp_depth=1;ui_thread=GetCurrentThreadId()+1;mdp_wrappers[1](NULL,NULL,NULL);assert(test_mdp_ran[1]==2);ui_thread=GetCurrentThreadId();
    stats.active=0;mdp_wrappers[1](NULL,NULL,NULL);assert(test_mdp_ran[1]==3 && !mdp_skips[1]);stats.active=1;
    /* A frame of one of slot 1's own cues (no scope: the canonical player): on client 1, not on client 2. */
    pstk_scope_slot=0;mpp_depth=0;mpp_depth1=1;
    stats.slot=1;mdp_wrappers[11](NULL,NULL,NULL);assert(test_mdp_ran[11]==2 && !mdp_skips[11]);
    stats.slot=2;mdp_wrappers[11](NULL,NULL,NULL);assert(test_mdp_ran[11]==2 && mdp_skips[11]==1);
    mpp_depth1=0;mdp_wrappers[11](NULL,NULL,NULL);assert(test_mdp_ran[11]==3 && mdp_skips[11]==1);   /* nobody's frame again */
    pstk_scope_slot=2;mpp_depth=1;stats.slot=1;
    {char status[512];assert(mdp_status(status,sizeof(status))>0 && strstr(status,"armed=1 installed=13/13 ") && strstr(status,"skipped=4 menu=0:0:0 "));}
    /* open_menu and a running conversation (the menu rule; the zero image has no pins, so it is switched on by hand): the
     * cancel X4's open_menu makes is decided alike on every client from the conversation's owner and the cue's slot. */
    {   static __attribute__((aligned(16))) unsigned char node[16],manager[0x200];uint64_t set_was,manager_was;
        memcpy(&set_was,X4P(CONV_SET),8);memcpy(&manager_was,X4P(CONV_MANAGER),8);
        const uint64_t set=1;unsigned char *const m=manager;memcpy(X4P(CONV_SET),&set,8);memcpy(X4P(CONV_MANAGER),&m,8);
        uint32_t type=0x123;memcpy(node+8,&type,4);int state=4;memcpy(manager+0x1a0,&state,4);
        const int cvo_armed_was=cvo_armed;const unsigned cvo_owner_was=cvo_owner;cvo_armed=1;cvo_owner=1;
        mdp_menu_on=1;conv_cancel_override=test_mdp_cancel;mdp_menu_kept=mdp_menu_cancelled=0;memset(test_mdp_ran,0,sizeof(test_mdp_ran));
        pstk_scope_slot=2;mpp_depth=1;   /* the cue is slot 2's (player 2 docked) */
        stats.slot=2;mdp_wrappers[6](node,NULL,NULL);stats.slot=1;mdp_wrappers[6](node,NULL,NULL);
        assert(!test_mdp_ran[6] && !test_mdp_cancels && mdp_menu_kept==2);   /* player 1's conversation: no client cancels it */
        cvo_owner=0;stats.slot=2;mdp_wrappers[6](node,NULL,NULL);assert(!test_mdp_ran[6] && mdp_menu_kept==3);   /* nobody's: slot 1's */
        cvo_owner=2;stats.slot=2;mdp_wrappers[6](node,NULL,NULL);assert(test_mdp_ran[6]==1 && !test_mdp_cancels);   /* player 2's: client 2 runs it */
        stats.slot=1;mdp_wrappers[6](node,NULL,NULL);
        assert(test_mdp_ran[6]==1 && test_mdp_cancels==1 && test_mdp_cancelled==manager && mdp_menu_cancelled==1);   /* client 1 cancels it as X4 does */
        state=1;memcpy(manager+0x1a0,&state,4);cvo_owner=1;stats.slot=2;mdp_wrappers[6](node,NULL,NULL);assert(test_mdp_ran[6]==2);   /* idle: as before */
        state=4;memcpy(manager+0x1a0,&state,4);type=MDP_CONV_MENU;memcpy(node+8,&type,4);
        mdp_wrappers[6](node,NULL,NULL);assert(test_mdp_ran[6]==3 && mdp_menu_kept==3);   /* the conversation's own menu: as before */
        type=0x123;memcpy(node+8,&type,4);mpp_depth=0;pstk_scope_slot=0;stats.slot=1;
        mdp_wrappers[6](node,NULL,NULL);assert(test_mdp_ran[6]==4 && mdp_menu_kept==3 && test_mdp_cancels==1);   /* nobody's frame: as before */
        {char status[512];assert(mdp_status(status,sizeof(status))>0 && strstr(status," menu=1:3:1 "));}
        memcpy(X4P(CONV_SET),&set_was,8);memcpy(X4P(CONV_MANAGER),&manager_was,8);cvo_armed=cvo_armed_was;cvo_owner=cvo_owner_was;
        mdp_menu_on=0;conv_cancel_override=NULL;mdp_menu_kept=mdp_menu_cancelled=0;test_mdp_cancels=0;pstk_scope_slot=2;mpp_depth=1;stats.slot=1;
    }
    /* The end: every slot holds what it held; a slot somebody else changed stays and is named. */
    for(unsigned i=0;i<MDP_ACTIONS;i++) mdp_original[i]=(mdp_fn)(X4P(mdp_actions[i].execute));
    /* The help rule (native_gate_help_per_player): a frame nobody owns runs its help (0..4) on slot 1's client, or on the
     * client of the slot whose call scope is open; its other actions as before; off: every client as before. */
    {for(unsigned i=0;i<MDP_ACTIONS;i++) mdp_original[i]=stock[i];
     memset(test_mdp_ran,0,sizeof(test_mdp_ran));memset((void*)mdp_skips,0,sizeof(mdp_skips));
     mpp_depth=0;mpp_depth1=0;pstk_scope_slot=0;
     assert(mdp_help(1) && mdp_help_on && !mdp_help_held);
     for(unsigned s=1;s<=3;s++) {stats.slot=s;mdp_wrappers[0](NULL,NULL,NULL);mdp_wrappers[1](NULL,NULL,NULL);mdp_wrappers[4](NULL,NULL,NULL);mdp_wrappers[5](NULL,NULL,NULL);}
     assert(test_mdp_ran[0]==1 && test_mdp_ran[1]==1 && test_mdp_ran[4]==1 && test_mdp_ran[5]==3 && mdp_help_held==6 && mdp_skips[0]==2);
     pstk_scope_slot=3;   /* player 3's own call, a cue nobody owns: client 3 */
     for(unsigned s=1;s<=3;s++) {stats.slot=s;mdp_wrappers[2](NULL,NULL,NULL);}
     assert(test_mdp_ran[2]==1 && mdp_help_held==8);
     stats.slot=8;pstk_scope_slot=8;mdp_wrappers[3](NULL,NULL,NULL);assert(test_mdp_ran[3]==1);   /* slot 8 alike */
     /* the screen fade too (11 Dec: the world story's fade before its Oberth scene went black on both screens) */
     pstk_scope_slot=0;for(unsigned s=1;s<=3;s++) {stats.slot=s;mdp_wrappers[MDP_FADE](NULL,NULL,NULL);}
     assert(test_mdp_ran[MDP_FADE]==1 && mdp_help_held==10);
     pstk_scope_slot=2;for(unsigned s=1;s<=3;s++) {stats.slot=s;mdp_wrappers[MDP_FADE](NULL,NULL,NULL);}
     assert(test_mdp_ran[MDP_FADE]==2 && mdp_help_held==12);mdp_help_held=8;pstk_scope_slot=8;
     pstk_scope_slot=2;mpp_depth=1;stats.slot=1;mdp_wrappers[0](NULL,NULL,NULL);assert(test_mdp_ran[0]==1);   /* owned: the owner rule */
     stats.slot=2;mdp_wrappers[0](NULL,NULL,NULL);assert(test_mdp_ran[0]==2);
     mpp_depth=0;pstk_scope_slot=0;assert(mdp_help(0));
     stats.slot=2;mdp_wrappers[0](NULL,NULL,NULL);assert(test_mdp_ran[0]==3 && mdp_help_held==8);   /* off: every client */
     char row[256];assert(mdp_status(row,sizeof(row))>0 && strstr(row," help=0:8 "));
     stats.slot=1;for(unsigned i=0;i<MDP_ACTIONS;i++) mdp_original[i]=(mdp_fn)(X4P(mdp_actions[i].execute));}
    mdp_restore();assert(!mdp_armed && !mdp_help(1));
    for(unsigned i=0;i<MDP_ACTIONS;i++) {void *now;memcpy(&now,X4P(mdp_actions[i].vtable)+MDP_SLOT,8);assert(now==(void*)(X4P(mdp_actions[i].execute)) && !mdp_installed[i]);}
    assert(mdp_arm());
    {void *foreign=X4P(1);memcpy(X4P(mdp_actions[2].vtable)+MDP_SLOT,&foreign,8);
     mdp_restore();assert(!mdp_armed && mdp_installed[2] && !strcmp(mdp_why,"restore"));
     void *now;memcpy(&now,X4P(mdp_actions[2].vtable)+MDP_SLOT,8);assert(now==foreign);mdp_installed[2]=0;}
    for(unsigned i=0;i<MDP_ACTIONS;i++) memcpy(X4P(mdp_actions[i].vtable)+MDP_SLOT,&slot_was_at[i],8);
    mdp_why="-";mdp_runs=0;memset((void*)mdp_skips,0,sizeof(mdp_skips));
    pstk_scope_slot=scope_was;mpp_depth=depth_was;mpp_depth1=depth1_was;stats.issued=issued_was;ui_thread=ui_was;stats.active=active_was;stats.slot=slot_was;
    printf("md presentation: slots swapped and restored, an owned frame's actions on its owner's client only, the help of a frame nobody owns on its slot's client, refusals PASS\n");
}
/* What a player's own frame signals (live H1, 11 Dec: md.Story_Hyperion's Ch1_CreateOffer, signalled by player 2's call,
 * showed its MISSION OFFERS help on player 1's screen): the signalled static cue's next frame outside every scope presents
 * for that player (slots 1, 2, 3, 8), runs as before (no scope, no claim); signal_cue_instantly, a cue somebody owns, a
 * cue that does not wait, a frame nobody owns, a stale note: nothing. */
static unsigned char *test_mdps_cue;static unsigned test_mdps_ran;
static unsigned char *test_mdps_target(void *action,void *frame) {(void)action;(void)frame;return test_mdps_cue;}
static void test_mdps_stock(void *action,void *exec,void *frame) {(void)action;(void)exec;(void)frame;++test_mdps_ran;}
static void test_md_signal_carry(void) {
    _Alignas(16) static unsigned char cue[0x200],other[0x200],action[0x40];
    const uintptr_t vt=(uintptr_t)X4P(SCRIPT_RNG_CUE_VT);uintptr_t def=(uintptr_t)cue;const uint64_t id=0x7b0001,oid=0x7b0002;
    const uint32_t waiting=MPP_STATE_WAITING,active=MPP_STATE_ACTIVE;uint32_t kind=MDP_SIGNAL_KIND;
    const uint64_t issued_was=stats.issued;const DWORD ui_was=ui_thread;const uint32_t active_was=stats.active,slot_was=stats.slot;
    const unsigned scope_was=pstk_scope_slot,depth_was=mpp_depth,depth1_was=mpp_depth1,count_was=mpp_count,first_was=mpp_first_count;
    const int armed_was=mdp_armed,mpp_armed_was=mpp_armed;
    script_rng_frame *const current_was=script_rng_current;script_rng_current=NULL;
    memset(cue,0,sizeof(cue));memcpy(cue,&vt,8);memcpy(cue+CUE_PATH_DEF,&def,8);memcpy(cue+MPP_CUE_ID,&id,8);memcpy(cue+MPP_CUE_STATE,&waiting,4);
    def=(uintptr_t)other;memset(other,0,sizeof(other));memcpy(other,&vt,8);memcpy(other+CUE_PATH_DEF,&def,8);memcpy(other+MPP_CUE_ID,&oid,8);
    memcpy(other+MPP_CUE_STATE,&waiting,4);
    memset(action,0,sizeof(action));memcpy(action+8,&kind,4);
    mdp_armed=1;mpp_armed=1;mpp_count=0;mpp_first_count=0;stats.active=1;stats.issued=500;ui_thread=GetCurrentThreadId();
    mdp_signal_original=test_mdps_stock;mdp_signal_target_test=test_mdps_target;test_mdps_cue=cue;test_mdps_ran=0;
    mdp_signal_count=0;mdp_signal_noted=mdp_signal_shown=0;mpp_shown_depth=mpp_shown_slot=0;
    static const unsigned slots[4]={1u,2u,3u,8u};
    for(unsigned s=0;s<4;s++) {
        const unsigned k=slots[s];
        /* the signal, in an owned frame of slot k (slot 1's: no scope) */
        if(k==1) {pstk_scope_slot=0;mpp_depth1=1;} else {pstk_scope_slot=k;mpp_depth=1;}
        mdp_signal_execute(action,NULL,NULL);
        assert(test_mdps_ran==s+1 && mdp_signal_count==1 && mdp_signal_noted==s+1);
        pstk_scope_slot=0;mpp_depth=0;mpp_depth1=0;
        /* its frame, outside every scope, a tick later: presents for slot k, runs where it ran (no scope, nothing claimed) */
        stats.issued=501+s*10;
        const unsigned c=mpp_frame_enter(cue);
        assert((c&MPP_FRAME_SHOWN) && !(c&0xffu) && mpp_show_slot()==k && !pstk_scope_slot && !mpp_slot_of(cue) && !mdp_signal_count);
        stats.slot=k;assert(!mdp_foreign());stats.slot=k%8u+1u;assert(mdp_foreign());stats.slot=1;   /* the owner's client only */
        mpp_frame_leave(c);assert(!mpp_show_slot() && !mpp_shown_depth && mdp_signal_shown==s+1);
        {const unsigned again=mpp_frame_enter(cue);assert(!(again&MPP_FRAME_SHOWN));mpp_frame_leave(again);}   /* taken once */
        stats.issued=500+(s+1)*10;
    }
    /* not noted: nobody's frame; signal_cue_instantly; a cue that does not wait; a cue somebody owns; another thread */
    pstk_scope_slot=0;mdp_signal_execute(action,NULL,NULL);
    pstk_scope_slot=2;mpp_depth=1;kind=0x957u;memcpy(action+8,&kind,4);mdp_signal_execute(action,NULL,NULL);
    kind=MDP_SIGNAL_KIND;memcpy(action+8,&kind,4);
    memcpy(cue+MPP_CUE_STATE,&active,4);mdp_signal_execute(action,NULL,NULL);memcpy(cue+MPP_CUE_STATE,&waiting,4);
    assert(mpp_claim_id(3,id));mdp_signal_execute(action,NULL,NULL);mpp_count=0;
    ui_thread=GetCurrentThreadId()+1;mdp_signal_execute(action,NULL,NULL);ui_thread=GetCurrentThreadId();
    assert(test_mdps_ran==9 && !mdp_signal_count && mdp_signal_noted==4);   /* X4's action ran every time */
    /* a stale note names nobody; another cue's frame does not take it; inside a scope it is not taken */
    mdp_signal_execute(action,NULL,NULL);pstk_scope_slot=0;mpp_depth=0;assert(mdp_signal_count==1);
    {unsigned c=mpp_frame_enter(other);assert(!(c&MPP_FRAME_SHOWN) && mdp_signal_count==1);mpp_frame_leave(c);
     pstk_scope_slot=3;c=mpp_frame_enter(cue);assert(!(c&MPP_FRAME_SHOWN) && mdp_signal_count==1);mpp_frame_leave(c);pstk_scope_slot=0;
     stats.issued+=MDP_SIGNAL_TICKS+1u;c=mpp_frame_enter(cue);assert(!(c&MPP_FRAME_SHOWN) && !mdp_signal_count);mpp_frame_leave(c);}
    /* sixteen notes at most: the oldest goes */
    pstk_scope_slot=2;mpp_depth=1;
    for(unsigned i=0;i<MDP_SIGNALS+1;i++) {const uint64_t many=0x7c0000+i;memcpy(cue+MPP_CUE_ID,&many,8);mdp_signal_execute(action,NULL,NULL);}
    assert(mdp_signal_count==MDP_SIGNALS && mdp_signals[0].id==0x7c0001);
    memcpy(cue+MPP_CUE_ID,&id,8);
    {char status[512];assert(mdp_status(status,sizeof(status))>0 && strstr(status," signals=0/"));}   /* the zero image: not installed */
    mdp_signal_count=0;mdp_signal_noted=mdp_signal_shown=0;mdp_signal_target_test=NULL;mdp_signal_original=NULL;
    mdp_armed=armed_was;mpp_armed=mpp_armed_was;mpp_count=count_was;mpp_first_count=first_was;pstk_scope_slot=scope_was;mpp_depth=depth_was;mpp_depth1=depth1_was;
    script_rng_current=current_was;
    stats.issued=issued_was;ui_thread=ui_was;stats.active=active_was;stats.slot=slot_was;
    printf("md presentation: what an owned frame signals presents for its player (slots 1, 2, 3, 8), runs as before; refusals PASS\n");
}
static int test_mdm_pin_answer;
static int test_mdm_pin(void) {return test_mdm_pin_answer;}
static void test_md_menu_state(void) {
    const uint64_t issued_was=stats.issued;const DWORD ui_was=ui_thread;const uint32_t active_was=stats.active;unsigned char site_was[5];
    memcpy(site_was,X4P(MDM_SITE),5);memcpy(X4P(MDM_SITE),mdm_stock,5);
    mdm_armed=0;mdm_pin=test_mdm_pin;test_mdm_pin_answer=1;ui_thread=GetCurrentThreadId();stats.active=1;
    stats.issued=1;assert(!mdm_arm() && !strcmp(mdm_why,"late_or_thread"));stats.issued=0;
    /* Before the gate's start: no image, nothing read, nothing written, and the status answers without one. */
    stats.active=0;assert(!mdm_arm() && !strcmp(mdm_why,"not_started"));stats.active=1;
    {unsigned char *const found=image;char status[64];image=NULL;
     assert(!mdm_arm() && !strcmp(mdm_why,"not_started") && mdm_status(status,sizeof(status))>0 && !strcmp(status,"armed=0 site=0000 why=not_started"));
     image=found;}
    test_mdm_pin_answer=0;assert(!mdm_arm() && !strcmp(mdm_why,"pin") && !memcmp(X4P(MDM_SITE),mdm_stock,5));test_mdm_pin_answer=1;
    X4P(MDM_SITE+1)[0]^=1;assert(!mdm_arm() && !strcmp(mdm_why,"site"));X4P(MDM_SITE+1)[0]^=1;
    assert(mdm_arm() && mdm_armed && mdm_arm() && !memcmp(X4P(MDM_SITE),mdm_patched,5));
    {char status[64];assert(mdm_status(status,sizeof(status))>0 && !strcmp(status,"armed=1 site=31c0 why=-"));}
    mdm_restore();assert(!mdm_armed && !memcmp(X4P(MDM_SITE),mdm_stock,5));
    assert(mdm_arm());X4P(MDM_SITE+4)[0]=0xcc;mdm_restore();assert(!mdm_armed && !strcmp(mdm_why,"restore") && X4P(MDM_SITE+4)[0]==0xcc);   /* a foreign byte stays */
    memcpy(X4P(MDM_SITE),site_was,5);mdm_pin=mdm_pin_image;mdm_why="-";stats.issued=issued_was;ui_thread=ui_was;stats.active=active_was;
    printf("md menu state: the property's call replaced and restored, pin, site and timing refusals PASS\n");
}
/* The real image: the site is the property evaluator's call of 0x8cd710, the pin holds, the vtables hold the stock functions. */
static void test_md_presentation_native_image(const char *path) {
    unsigned char *prior=image;
    image=test_pmath_map(path);
    assert(mdm_pin_image() && !memcmp(X4P(MDM_SITE),mdm_stock,5));
    {int32_t rel=0;memcpy(&rel,X4P(MDM_SITE)+1,4);assert(X4REL(MDM_SITE+5u,rel)==0x8cd710u);}
    for(unsigned i=0;i<MDP_ACTIONS;i++) {
        void *now=NULL;memcpy(&now,X4P(mdp_actions[i].vtable)+MDP_SLOT,8);
        assert(now==(void*)(X4P(mdp_actions[i].execute)));   /* the map is relocated: the slot points into it */
    }
    assert(mdp_signal_pins());   /* signal_cue's vtable slot, its routine and its call of the cue lookup */
    assert(x4_build || hash_ok(X4P(mdp_actions[11].execute),0x180,"eab827dc4650bbcf905ce9a7790a0315ccb5d3dd6a78af9d35005a5df6487ce6"));   /* 9.00's bytes */   /* play_sound as read */
    /* The menu rule's pins and facts: the cancel branch reads [CONV_SET] and [CONV_MANAGER] and calls the cancel. */
    assert(hash_ok(X4P(0xbf4500u),0xa5u,"50719254f93854ed58cc683d48d1b6d107daaec95d89d8c4cd797cf6434c5184") &&
           hash_ok(X4P(CONV_CANCEL),0x39u,"6d038913cf8196f7f29a81d9d48b47383522540c37cf4f13a60a692525a36e62"));
    assert(X4REL(0xbf4583u,*(int32_t *)(X4P(0xbf457eu)))==CONV_SET && X4REL(0xbf458cu,*(int32_t *)(X4P(0xbf4588u)))==CONV_MANAGER);
    assert(X4P(0xbf459cu)[0]==0xe8 && X4REL(0xbf45a1u,*(int32_t *)(X4P(0xbf459du)))==CONV_CANCEL);
    /* ...and the menu by name (lockstep_pilot_death.h): 0x8c8550 and the 'map' branch of 0x8c85f0 read the same two words
     * and call the same cancel. */
    assert(X4REL(0x8c8567u,*(int32_t *)(X4P(0x8c8562u)))==CONV_SET && X4REL(0x8c8579u,*(int32_t *)(X4P(0x8c8575u)))==CONV_MANAGER);
    assert(X4P(0x8c858eu)[0]==0xe8 && X4REL(0x8c8593u,*(int32_t *)(X4P(0x8c858fu)))==CONV_CANCEL);
    assert(X4REL(0x8c86c8u,*(int32_t *)(X4P(0x8c86c3u)))==CONV_SET && X4REL(0x8c86d5u,*(int32_t *)(X4P(0x8c86d1u)))==CONV_MANAGER);
    assert(X4P(0x8c86e9u)[0]==0xe8 && X4REL(0x8c86eeu,*(int32_t *)(X4P(0x8c86eau)))==CONV_CANCEL);
    assert(X4P(0x8c8527u)[0]==0xe8 && X4REL(0x8c852cu,*(int32_t *)(X4P(0x8c8528u)))==0x8c85f0u);   /* the seating's menu by name reaches it */
    VirtualFree(image,0,MEM_RELEASE);image=prior;
    printf("pinned native image md presentation verified (thirteen action vtables, the full-screen menu property's call)\n");
}
