/* lockstep_image_restore.h on a stand-in image: the read-only sections found from its headers (the writable one and .reloc
 * left out), the copy taken once, then one case per family of what E0 found still patched after a stop (10 Dec):
 *   call: a whole e8 rel32 retargeted at a stub (KillRecursive +0x1b, Macro::vfunc0 +0x49, UniverseFrameUpdate 0x9fe2d7);
 *   rel32: only the high bytes of a call's rel32 (the four Player::*MemoryType flushes of player_gone, 3 bytes each);
 *   entry: a 5-byte e9 jump over a function's first instruction (the timed sweep's entry 0xa213a0);
 *   short: a 2-byte eb jump (the pilot slots' control end 0xd84730);
 *   flag: a 4-byte immediate (the pslot flag 0xd84d9c);
 *   vtable: 8-byte slots in .rdata pointing into the gate (Room/Cockpit/ControlRoom 703, FlightControl events 2, UI::ICom 114/118);
 * plus a run across two blocks (counted split=) and a section's last partial block; the writable section and .reloc
 * untouched; the status row naming what was restored and what is left; the start-menu condition; once only. */
static void test_imr_section(unsigned char *base,unsigned i,const char *name,uint32_t rva,uint32_t size,uint32_t flags) {
    unsigned char *s=base+0x80+24+0xf0+40*i;memset(s,0,40);memcpy(s,name,strlen(name));
    memcpy(s+8,&size,4);memcpy(s+12,&rva,4);memcpy(s+36,&flags,4);
}
static void test_image_restore(void) {
    unsigned char *base=VirtualAlloc(NULL,0x8000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(base);
    base[0]='M';base[1]='Z';const uint32_t pe=0x80;memcpy(base+0x3c,&pe,4);memcpy(base+pe,"PE\0\0",4);
    const uint16_t sections=4,optional=0xf0;memcpy(base+pe+6,&sections,2);memcpy(base+pe+20,&optional,2);
    test_imr_section(base,0,".text",0x1000,0x2000,0x60000020u);
    test_imr_section(base,1,".rdata",0x3000,0x1008,0x40000040u);   /* a partial last block */
    test_imr_section(base,2,".data",0x5000,0x1000,0xc0000040u);    /* writable: never compared */
    test_imr_section(base,3,".reloc",0x6000,0x1000,0x42000040u);
    for(unsigned k=0x1000;k<0x7000;k++) base[k]=(unsigned char)(k*7u+3u);
    imr_copy=NULL;imr_done=0;imr_blocks_restored=imr_blocks_failed=0;imr_stage="idle";
    assert(imr_sections_of(base,imr_sections,IMR_SECTIONS)==2);
    assert(imr_take(base)==1 && imr_count==2 && imr_bytes==0x3008 && imr_take(base)==2);
    imr_diff_t d;imr_diff(&d);assert(!d.ranges && !d.bytes && !d.listed);
    unsigned char before[0x7000];memcpy(before,base,sizeof(before));
    /* The families, each where E0 found it within its 16-byte block. */
    base[0x110b]=0xe8;{const int32_t rel=-0x2d0c40;memcpy(base+0x110c,&rel,4);}   /* call: 0x110b..0x110f */
    base[0x1235]^=0x5a;base[0x1236]^=0x11;base[0x1237]=0xff;                         /* rel32 high bytes: 0x1235..0x1237 */
    {static const unsigned char jmp[5]={0xe9,0x3b,0xeb,0x1e,0xff};memcpy(base+0x1400,jmp,5);}   /* entry: 0x1400..0x1404 */
    base[0x150c]=0xeb;base[0x150d]=0x12;                                             /* short: 0x150c..0x150d */
    {const uint32_t flag=0xff338dd3u;memcpy(base+0x1609,&flag,4);}                   /* flag: 0x1609..0x160c */
    const uint64_t slot=0x7ffd2dcc7ff0ull;memcpy(base+0x3108,&slot,8);memcpy(base+0x3128,&slot,8);   /* vtable: two slots */
    memset(base+0x1ffc,0xe9,8);                                                      /* a run across 0x2000: split */
    base[0x4007]^=1;                                                                 /* the partial last block */
    base[0x5010]^=1;base[0x6010]^=1;   /* X4's own data and the loader's table: not ours to put back */
    imr_diff(&d);assert(d.ranges==9 && d.bytes==5+3+5+2+4+8+8+8+1 && d.split==1 && d.listed==9);
    assert(d.rva[0]==0x110b && d.len[0]==5 && d.rva[1]==0x1235 && d.len[1]==3 && d.rva[5]==0x1ffc && d.len[5]==8);
    assert(d.rva[6]==0x3108 && d.rva[7]==0x3128 && d.rva[8]==0x4007);
    {char s[1400];assert(imr_status(s,sizeof(s)) && strstr(s,"image=taken") && strstr(s,"left=-"));}
    /* Not before the session is over and X4 is at its start menu. */
    assert(imr_unhook(0,0,1)==-2 && imr_unhook(1,1,1)==-2);
    assert(imr_unhook(1,0,0)==-3 && !strcmp(imr_stage,"not_menu") && imr_copy && base[0x110b]==0xe8);
    assert(imr_unhook(1,0,-1)==-3);
    assert(imr_unhook(1,0,1)==0 && imr_done && !imr_copy && imr_before.ranges==9 && imr_before.bytes==44 && !imr_after.ranges && !imr_blocks_failed);
    assert(!memcmp(base+0x1000,before+0x1000,0x3008));
    assert(base[0x5010]!=before[0x5010] && base[0x6010]!=before[0x6010]);
    assert(imr_blocks_restored==10);   /* 0x1100 0x1230 0x1400 0x1500 0x1600 0x1ff0 0x2000 0x3100 0x3120, the tail at 0x4000 */
    {char s[1400];assert(imr_status(s,sizeof(s)));
     assert(strstr(s,"image=clean") && strstr(s,"before=9/44 after=0/0 split=1") && strstr(s,"failed=0"));
     assert(strstr(s,"was=110b+5,1235+3,1400+5,150c+2,1609+4,1ffc+8,3108+8,3128+8,4007+1 left=-"));}
    base[0x1235]^=1;assert(imr_unhook(1,0,1)==0 && base[0x1235]!=before[0x1235]);   /* once: a later copy's patches are not ours */
    assert(imr_take(base)==2);
    /* A copy that never took its image has nothing to put back. */
    imr_done=0;imr_stage="idle";imr_count=0;imr_bytes=0;imr_base=NULL;memset(&imr_before,0,sizeof(imr_before));memset(&imr_after,0,sizeof(imr_after));
    imr_blocks_restored=imr_blocks_failed=0;
    assert(imr_restore()==-1 && !strcmp(imr_stage,"no_copy"));imr_stage="idle";
    assert(imr_at_start_menu()==-1);   /* the test program exports no GetGameStartName */
    assert(VirtualFree(base,0,MEM_RELEASE));
    puts("image restore: read-only sections found, taken once, call/rel32/entry/short/flag/vtable/split run/tail put back and listed, data and relocations left, only at the start menu after the session, once only PASS");
}
/* lockstep_pilot_slots.h pslot_drop_players (native_gate_again_release_players) on stand-in players: a seated one with
 * the last reference gets its own parent/vector back and goes to X4's release (state 2->3, the secondary vtable's slot 0
 * with this = +0x38); one another holder keeps is only let go; an empty slot is nothing; once only. */
static void *test_pdrop_this;static int test_pdrop_calls;
static void test_pdrop_last_release(void *self) {test_pdrop_this=self;++test_pdrop_calls;}
static void test_players_drop(void) {
    static void *vtable[1]={(void*)test_pdrop_last_release};
    static __attribute__((aligned(16))) unsigned char a[0x400],b[0x400];
    static pslot_slot saved[PILOT_SLOTS+1];memcpy(saved,pslots,sizeof(pslots));
    memset(a,0,sizeof(a));memset(b,0,sizeof(b));
    void **va=(void**)(a+0x38),**vb=(void**)(b+0x38);*va=vtable;*vb=vtable;
    *(LONG*)(a+0x40)=1;*(LONG*)(a+0x44)=2;*(LONG*)(b+0x40)=2;*(LONG*)(b+0x44)=2;
    void *seat_vector[3]={(void*)0x1111,(void*)0x2222,(void*)0x2222},*own_vector[3]={NULL,NULL,NULL};
    unsigned char *parent=(unsigned char*)0x7fff0000ull;memcpy(a+0x70,&parent,8);memcpy(a+0x308,seat_vector,sizeof(seat_vector));
    memset(&pslots[2],0,sizeof(pslots[2]));pslots[2].player=a;pslots[2].seated=1;memcpy(pslots[2].saved_vector,own_vector,sizeof(own_vector));
    pslots[2].ship=(unsigned char*)0x3333;
    for(unsigned k=3;k<=PILOT_SLOTS;k++) {pslots[k].player=NULL;pslots[k].seated=0;}
    if(PILOT_SLOTS>=3) {pslots[3].player=b;}
    test_pdrop_this=NULL;test_pdrop_calls=0;
    assert(pslot_drop_players()==1 && test_pdrop_calls==1 && test_pdrop_this==a+0x38);
    assert(*(LONG*)(a+0x40)==0 && *(LONG*)(a+0x44)==3 && !*(void**)(a+0x70) && !memcmp(a+0x308,own_vector,sizeof(own_vector)));
    assert(!pslots[2].player && !pslots[2].seated && pslots[2].released && !pslots[2].ship);
    if(PILOT_SLOTS>=3) assert(*(LONG*)(b+0x40)==1 && *(LONG*)(b+0x44)==2 && !pslots[3].player);   /* another holder keeps it */
    assert(pslot_drop_players()==0 && test_pdrop_calls==1);   /* once */
    memcpy(pslots,saved,sizeof(pslots));
    puts("players drop: a seated P_k's own parent/vector back, X4's last release with this=+0x38, a kept one let go, once PASS");
}
/* lockstep_again_values.h agv_take (norestart-11): on stand-in lists in the test image, every listed group is taken out
 * (head and tail none, its own previous/next the dummy, so its destructor's unlink writes only there), the other kinds
 * are counted (listed:held), the row says both, once per copy. */
static void test_again_values(void) {
    static __attribute__((aligned(16))) unsigned char g[3][0x80],str[2][0x20];static void *member[2]={(void*)0x1000,(void*)0x2000};
    memset(g,0,sizeof(g));memset(str,0,sizeof(str));
    for(unsigned i=0;i<3;i++) {
        agv_write_pointer(g[i],X4P(AGV_GROUP_VTABLE));agv_write_pointer(g[i]+AGV_GROUP_PREV,i?g[i-1]:NULL);agv_write_pointer(g[i]+AGV_GROUP_NEXT,i<2?g[i+1]:NULL);
        *(int32_t*)(g[i]+AGV_GROUP_REFS)=i==2?1:2;*(int32_t*)(g[i]+AGV_GROUP_REFS+4)=1;   /* the last one without a reference */
    }
    agv_write_pointer(g[1]+AGV_GROUP_MEMBERS,&member[0]);agv_write_pointer(g[1]+AGV_GROUP_MEMBERS+8u,&member[2]);
    *(int32_t*)str[0]=1;agv_write_pointer(str[0]+0x10,str[1]);   /* a string with a reference, then one without */
    agv_write_pointer(X4P(AGV_GROUP_HEAD),g[0]);agv_write_pointer(X4P(AGV_GROUP_TAIL),g[2]);agv_write_pointer(X4P(0x6cf2878u),str[0]);
    char row[1200];
    {   /* the checks before any write: a broken back link, a foreign virtual table, a tail elsewhere: nothing changed */
        agv_write_pointer(g[2]+AGV_GROUP_PREV,g[0]);agv_refused=NULL;assert(!agv_groups_check() && !strcmp(agv_refused,"link"));
        agv_write_pointer(g[2]+AGV_GROUP_PREV,g[1]);agv_write_pointer(g[1],X4P(0x2c00000u));agv_refused=NULL;
        assert(!agv_groups_check() && !strcmp(agv_refused,"vtable"));agv_write_pointer(g[1],X4P(AGV_GROUP_VTABLE));
        agv_write_pointer(X4P(AGV_GROUP_TAIL),g[1]);agv_refused=NULL;assert(!agv_groups_check() && !strcmp(agv_refused,"tail"));
        agv_write_pointer(X4P(AGV_GROUP_TAIL),g[2]);agv_refused=NULL;
        assert(agv_groups_check() && !agv_refused && agv_read_pointer(X4P(AGV_GROUP_HEAD))==g[0]);
        assert(agv_take(row,sizeof(row))>0 && agv_runs==1);agv_runs=0;agv_groups_detached=agv_group_members=0;   /* undo below */
        for(unsigned i=0;i<3;i++) {agv_write_pointer(g[i]+AGV_GROUP_PREV,i?g[i-1]:NULL);agv_write_pointer(g[i]+AGV_GROUP_NEXT,i<2?g[i+1]:NULL);}
        agv_write_pointer(X4P(AGV_GROUP_HEAD),g[0]);agv_write_pointer(X4P(AGV_GROUP_TAIL),g[2]);
    }
    assert(agv_take(row,sizeof(row))>0);
    assert(strstr(row,"again_values=1 detached=3 members=2 ") && strstr(row," group=3:2") && strstr(row," string=2:1") && strstr(row," cue=0:0"));
    assert(!agv_read_pointer(X4P(AGV_GROUP_HEAD)) && !agv_read_pointer(X4P(AGV_GROUP_TAIL)));
    for(unsigned i=0;i<3;i++) assert(agv_read_pointer(g[i]+AGV_GROUP_PREV)==agv_dummy && agv_read_pointer(g[i]+AGV_GROUP_NEXT)==agv_dummy);
    assert((void*)agv_read_pointer(g[1]+AGV_GROUP_MEMBERS)==(void*)&member[0] && agv_read_pointer(str[0]+0x10)==str[1]);   /* groups and values kept */
    {   /* a detached group's destructor later (0xc9b120's unlink): the dummy only */
        unsigned char *prev=agv_read_pointer(g[1]+AGV_GROUP_PREV),*next=agv_read_pointer(g[1]+AGV_GROUP_NEXT);
        agv_write_pointer(prev?prev+AGV_GROUP_NEXT:X4P(AGV_GROUP_HEAD),next);agv_write_pointer(next?next+AGV_GROUP_PREV:X4P(AGV_GROUP_TAIL),prev);
        assert(!agv_read_pointer(X4P(AGV_GROUP_HEAD)) && !agv_read_pointer(X4P(AGV_GROUP_TAIL)));
    }
    assert(agv_take(row,sizeof(row))>0 && !strcmp(row,"again_values=done detached=3"));   /* once per copy */
    agv_write_pointer(X4P(0x6cf2878u),NULL);agv_runs=0;agv_groups_detached=agv_group_members=0;agv_refused=NULL;
    {   /* a list that does not have the shape (a group without its virtual table): refused, nothing written */
        agv_write_pointer(g[0],NULL);agv_write_pointer(g[0]+AGV_GROUP_PREV,NULL);agv_write_pointer(g[0]+AGV_GROUP_NEXT,NULL);
        agv_write_pointer(X4P(AGV_GROUP_HEAD),g[0]);agv_write_pointer(X4P(AGV_GROUP_TAIL),g[0]);
        assert(agv_take(row,sizeof(row))>0 && strstr(row,"again_values=refused why=vtable detached=0"));
        assert(agv_read_pointer(X4P(AGV_GROUP_HEAD))==g[0] && agv_read_pointer(X4P(AGV_GROUP_TAIL))==g[0]);
        agv_write_pointer(X4P(AGV_GROUP_HEAD),NULL);agv_write_pointer(X4P(AGV_GROUP_TAIL),NULL);
        agv_runs=0;agv_groups_detached=agv_group_members=0;agv_refused=NULL;memset(agv_cut,0,sizeof(agv_cut));
    }
    puts("again values: every group of the first session out of the save's lists (dummy links) after the shape checks (links, vtable, tail), other kinds counted, a wrong shape refused unwritten, once PASS");
}
/* lockstep_gravidar.h gravidar_thread_prepare, a second session in the same X4 (norestart-4 e1r3): the Gravidar thread's
 * copy still holding the first session's later game time is a fresh thread's (0) at a later copy's first sync, once;
 * without the start menu's reset, or at any later sync, time going back still refuses. */
static void test_gravidar_time_again(void) {
    static __attribute__((aligned(16))) unsigned char slot[0x400];
    unsigned char *const saved_slot=gravidar_thread_slot;const LONG saved_sync=gravidar_time_sync,saved_key=gravidar_key_all;
    const uint64_t saved_syncs=gravidar_time_syncs,saved_stale=gravidar_time_stale;const LONG64 saved_failures=gravidar_time_failures;
    InitializeCriticalSection((CRITICAL_SECTION*)(X4P(GRAVIDAR_TIME_LOCK)));
    gravidar_thread_slot=slot;gravidar_time_sync=1;gravidar_key_all=0;gravidar_time_syncs=0;gravidar_time_again=0;gravidar_time_failures=0;
    const double first_end=7300.5,load=7200.25;double v;
    memcpy(slot+0x300,&first_end,8);*(double*)(X4P(GRAVIDAR_TIME_GLOBAL))=load;
    gravidar_again_reused=0;assert(!gravidar_thread_prepare() && gravidar_time_failures==1);   /* a first session: refuses */
    gravidar_again_reused=1;assert(gravidar_thread_prepare() && gravidar_time_again==1 && gravidar_time_syncs==1);
    memcpy(&v,slot+0x300,8);assert(v==load);memcpy(&v,slot+0x328,8);assert(v==0.0);
    memcpy(slot+0x300,&first_end,8);assert(!gravidar_thread_prepare() && gravidar_time_failures==2 && gravidar_time_again==1);   /* once */
    DeleteCriticalSection((CRITICAL_SECTION*)(X4P(GRAVIDAR_TIME_LOCK)));memset(X4P(GRAVIDAR_TIME_LOCK),0,sizeof(CRITICAL_SECTION));
    gravidar_thread_slot=saved_slot;gravidar_time_sync=saved_sync;gravidar_key_all=saved_key;gravidar_time_syncs=saved_syncs;gravidar_time_stale=saved_stale;
    gravidar_time_failures=saved_failures;gravidar_again_reused=0;gravidar_time_again=0;
    puts("gravidar time again: the first session's later thread copy is a fresh thread's at a later copy's first sync, once PASS");
}
