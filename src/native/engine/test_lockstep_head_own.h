/* lockstep_head_own.h: whose cockpit head the camera keeps (synthetic: the universe, the camera, its links, X4's head maker
 * and unlink are substituted; the entries, the trampoline's source bytes, the walk's slots and the callers are checked
 * against the image below). */
static unsigned char test_hown_universe[0x400],test_hown_camera[0x900];
static unsigned char *test_hown_at;                 /* the universe pointer */
static void *test_hown_head_vt[64],*test_hown_other_vt[64];
static unsigned char test_hown_links[16][0x100];
static unsigned test_hown_used,test_hown_made,test_hown_unlinked;
static unsigned char test_hown_isa_head(void *link,int cls) {(void)link;return cls==HOWN_HEAD_CLASS;}
static unsigned char test_hown_isa_other(void *link,int cls) {(void)link;(void)cls;return 0;}
static void *test_hown_next(void *link) {void *next;memcpy(&next,(unsigned char*)link+PWCAM_NEXT,8);return next;}
static unsigned char *test_hown_link(void *const *vt,const void *owner,unsigned char *next) {
    unsigned char *l=test_hown_links[test_hown_used++];assert(test_hown_used<=16);
    memset(l,0,0x100);memcpy(l,&vt,8);memcpy(l+HOWN_OWNER,&owner,8);memcpy(l+PWCAM_NEXT,&next,8);return l;
}
static unsigned char *test_hown_first(void) {unsigned char *l;memcpy(&l,test_hown_camera+HOWN_CHAIN,8);return l;}
/* X4's d895a0 as far as the camera goes: a head for the controller in front of the chain, when the chain holds none. */
static void test_hown_original(void *controller) {
    for(unsigned char *l=test_hown_first();l;l=test_hown_next(l)) if(*(void**)(void*)l==(void*)test_hown_head_vt) return;
    unsigned char *const head=test_hown_link(test_hown_head_vt,controller,test_hown_first());
    memcpy(test_hown_camera+HOWN_CHAIN,&head,8);++test_hown_made;
}
static void *test_hown_unlink(void *camera,void *link) {
    unsigned char *prev=NULL;assert(camera==(void*)test_hown_camera);
    for(unsigned char *l=test_hown_first();l;prev=l,l=test_hown_next(l)) if(l==link) {
        unsigned char *const next=test_hown_next(l);
        if(prev) memcpy(prev+PWCAM_NEXT,&next,8);else memcpy(test_hown_camera+HOWN_CHAIN,&next,8);
        ++test_hown_unlinked;return next;
    }
    assert(0);return NULL;
}
/* The slot whose head is first on the camera (0: none). */
static const void *test_hown_owner(void) {
    for(unsigned char *l=test_hown_first();l;l=test_hown_next(l)) if(*(void**)(void*)l==(void*)test_hown_head_vt) {void *o;memcpy(&o,l+HOWN_OWNER,8);return o;}
    return NULL;
}
static unsigned test_hown_heads(void) {unsigned n=0;for(unsigned char *l=test_hown_first();l;l=test_hown_next(l)) n+=*(void**)(void*)l==(void*)test_hown_head_vt;return n;}
static void test_hown_end(void *controller) {pslot_ending=controller;pslot_ending_thread=GetCurrentThreadId();hown_drop();pslot_ending=NULL;pslot_ending_thread=0;}
static void test_head_own(void) {
    static unsigned char c1[0x100],c2[0x100],c3[0x100],ship1[0x400];
    static pslot_slot saved_slots[PILOT_SLOTS+1];
    unsigned char *const saved_ship=pilot_slots[0].object,*none=NULL;const unsigned saved_count=pilot_slot_count,saved_scope=pstk_scope_slot;
    const DWORD saved_ui=ui_thread;const int saved_mode=hown_mode;
    memcpy(saved_slots,pslots,sizeof(pslots));
    for(unsigned i=0;i<64;i++) {test_hown_head_vt[i]=test_hown_other_vt[i]=NULL;}
    test_hown_head_vt[HOWN_ISA_SLOT]=(void*)test_hown_isa_head;test_hown_head_vt[HOWN_NEXT_SLOT]=(void*)test_hown_next;
    test_hown_other_vt[HOWN_ISA_SLOT]=(void*)test_hown_isa_other;test_hown_other_vt[HOWN_NEXT_SLOT]=(void*)test_hown_next;
    memset(test_hown_universe,0,sizeof(test_hown_universe));memset(test_hown_camera,0,sizeof(test_hown_camera));
    {unsigned char *c=test_hown_camera;memcpy(test_hown_universe+HOWN_CAMERA,&c,8);}
    test_hown_at=test_hown_universe;hown_universe=(unsigned char *const volatile*)&test_hown_at;hown_head_vtable=(uintptr_t)test_hown_head_vt;
    hown_make_original=test_hown_original;hown_unlink=test_hown_unlink;
    {unsigned char *c=c1;memcpy(ship1+HOWN_SHIP_CONTROLLER,&c,8);}
    pilot_slots[0].object=ship1;if(pilot_slot_count<1) pilot_slot_count=1;
    for(unsigned k=2;k<=PILOT_SLOTS;k++) pslots[k].controller=NULL;
    pslots[2].controller=c2;pslots[3].controller=c3;
    ui_thread=GetCurrentThreadId();pstk_scope_slot=0;
    hown_asked=hown_made=hown_skipped=hown_dropped=hown_kept=hown_plain=hown_foreign=hown_swept=0;
    test_hown_used=test_hown_made=test_hown_unlinked=0;
    /* The seat's UI anchor link: the chain X4 keeps behind the head. */
    {unsigned char *const anchor=test_hown_link(test_hown_other_vt,NULL,NULL);memcpy(test_hown_camera+HOWN_CHAIN,&anchor,8);}
    assert(hown_slot_of(c1)==1 && hown_slot_of(c2)==2 && hown_slot_of(c3)==3 && !hown_slot_of(ship1) && !hown_slot_of(NULL));
    /* Client 1 (its own slot 1), on: X4's own player's take of control makes its head, as stock. */
    hown_own_test=1;hown_mode=HOWN_ON;
    hown_make(c1);assert(test_hown_made==1 && test_hown_owner()==c1 && hown_made==1 && !hown_skipped);
    /* The 7 Dec case: slot 2's stand-up (its controller's end) dropped player 1's head; now player 1 keeps it. */
    test_hown_end(c2);assert(test_hown_owner()==c1 && !test_hown_unlinked && hown_kept==1 && !hown_dropped);
    /* ...and slot 2's next seat (its take of control in its scope) makes none here. Nor slot 3's (players 2..N). */
    pstk_scope_slot=2;hown_make(c2);pstk_scope_slot=3;hown_make(c3);pstk_scope_slot=0;
    assert(test_hown_made==1 && hown_skipped==2 && test_hown_owner()==c1);
    /* With player 1 off its seat (its head dropped at its own stand-up), slot 2 sits: no head made for C_2 ... */
    test_hown_end(c1);assert(!test_hown_owner() && hown_dropped==1 && test_hown_unlinked==1 && test_hown_first());
    pstk_scope_slot=2;hown_make(c2);pstk_scope_slot=0;assert(!test_hown_owner() && hown_skipped==3);
    /* ... so player 1's own sit-down makes player 1's. */
    hown_make(c1);assert(test_hown_owner()==c1 && test_hown_made==2);
    /* Another slot's controller outside its scope (a camera change through 9fc550 there): none. Another thread's scope: the controller decides. */
    hown_make(c3);assert(hown_skipped==4 && test_hown_made==2);
    pstk_scope_slot=2;ui_thread=GetCurrentThreadId()+1;hown_make(c1);ui_thread=GetCurrentThreadId();pstk_scope_slot=0;
    assert(hown_skipped==4 && hown_made==3 && test_hown_made==2);   /* passed on to X4's: it had one already */
    /* A camera's making (no controller's end known): X4's rule, the first head off. */
    hown_drop();assert(!test_hown_owner() && hown_plain==1 && test_hown_unlinked==2);
    {char row[384];assert(hown_status(row,sizeof(row)) && strstr(row," mode=on asked=") && strstr(row," head=0 foreign=0 own=1 "));}
    /* Client 2 (its own slot 2): its own slot's sit-down in its scope makes its head; slot 3's in its scope none, nor X4's
     * own player's (slot 1's) outside every scope; slot 3's end keeps it, slot 2's end drops it. */
    hown_own_test=2;
    pstk_scope_slot=3;hown_make(c3);pstk_scope_slot=2;hown_make(c2);pstk_scope_slot=0;
    assert(test_hown_owner()==c2 && test_hown_made==3 && hown_skipped==5);
    hown_make(c1);assert(test_hown_owner()==c2 && test_hown_heads()==1 && hown_skipped==6);
    {char row[384];assert(hown_status(row,sizeof(row)) && strstr(row," head=2 foreign=0 own=2 "));}
    test_hown_end(c3);assert(test_hown_owner()==c2 && hown_kept==2);
    test_hown_end(c2);assert(!test_hown_owner() && hown_dropped==2);
    /* Client 3: slot 2's scope none, its own slot 3's made. */
    hown_own_test=3;pstk_scope_slot=2;hown_make(c2);pstk_scope_slot=3;hown_make(c3);pstk_scope_slot=0;
    assert(test_hown_owner()==c3 && test_hown_heads()==1 && hown_skipped==7);
    /* Heads on client 3's camera made before the hooks: slot 2's and X4's own player's (the load's). The row names them,
     * counted foreign; the sweep (outside every scope) takes both off and keeps its own and one of no known controller. */
    {unsigned char *const other=test_hown_link(test_hown_head_vt,c2,test_hown_first());memcpy(test_hown_camera+HOWN_CHAIN,&other,8);
     unsigned char *const load=test_hown_link(test_hown_head_vt,c1,test_hown_first());memcpy(test_hown_camera+HOWN_CHAIN,&load,8);
     unsigned char *const odd=test_hown_link(test_hown_head_vt,ship1,test_hown_first());memcpy(test_hown_camera+HOWN_CHAIN,&odd,8);
     char row[384];assert(hown_status(row,sizeof(row)) && strstr(row," swept=0 head=?+1+2+3 foreign=1 own=3 "));
     pstk_scope_slot=3;hown_sweep();pstk_scope_slot=0;assert(test_hown_heads()==4 && !hown_swept);
     InterlockedExchange(&pres_open,1);hown_sweep();InterlockedExchange(&pres_open,0);assert(test_hown_heads()==4 && !hown_swept);
     ui_thread=GetCurrentThreadId()+1;hown_sweep();ui_thread=GetCurrentThreadId();assert(test_hown_heads()==4 && !hown_swept);
     hown_sweep();assert(test_hown_heads()==2 && hown_swept==2 && test_hown_owner()==ship1);
     test_hown_unlink(test_hown_camera,odd);assert(test_hown_owner()==c3);
     assert(hown_status(row,sizeof(row)) && strstr(row," swept=2 head=3 foreign=1 own=3 "));}
    test_hown_end(c3);assert(!test_hown_heads());
    /* Observe: counted, X4 does as it does: slot 2's seat makes a head on client 1, slot 2's end drops player 1's. */
    hown_own_test=1;hown_mode=HOWN_OBSERVE;
    pstk_scope_slot=2;hown_make(c2);pstk_scope_slot=0;assert(test_hown_owner()==c2 && hown_skipped==8);
    hown_sweep();assert(test_hown_owner()==c2 && hown_swept==2);   /* observe: no sweep */
    test_hown_end(c2);assert(!test_hown_heads());
    hown_make(c1);assert(test_hown_owner()==c1);
    test_hown_end(c3);assert(!test_hown_heads() && hown_kept==3);   /* observe: dropped as X4 does, counted as kept */
    /* No universe, no camera: nothing. */
    test_hown_at=NULL;hown_mode=HOWN_ON;test_hown_end(c1);hown_drop();
    {char row[384];assert(hown_status(row,sizeof(row)) && strstr(row," head=- "));}
    test_hown_at=test_hown_universe;
    /* Arming refuses an unknown mode and a late call. */
    {const int installed=hown_installed;hown_installed=0;assert(!hown_arm(3));const uint64_t issued=stats.issued;stats.issued=5;
     assert(!hown_arm(HOWN_ON));stats.issued=issued;hown_installed=installed;}
    pilot_slots[0].object=saved_ship;pilot_slot_count=saved_count;pstk_scope_slot=saved_scope;ui_thread=saved_ui;hown_mode=saved_mode;
    memcpy(pslots,saved_slots,sizeof(pslots));hown_own_test=0;hown_universe=NULL;hown_head_vtable=0;hown_make_original=NULL;hown_unlink=NULL;
    hown_asked=hown_made=hown_skipped=hown_dropped=hown_kept=hown_plain=hown_foreign=hown_swept=0;(void)none;
    puts("head own: on client 1 another slot's end keeps player 1's head and its seat makes none (slots 2 and 3), player 1's own "
         "end drops its head and its seat makes it; on client 2 and 3 their own slot's seat makes theirs and another slot's or X4's "
         "player's none; a camera's making drops the first head as X4 does; the row names the heads and counts another slot's, "
         "the sweep takes them off outside every scope; observe lets "
         "X4 do it; arming refuses another mode and a late call PASS");
}
/* On X4 9.00's own image: the pins, the two entries' first instructions, the walk's slots in 0xd89840, the head's callers
 * (a take of control's two) and the destructor's call, and the pins of other modules through the hooks. */
static void test_head_own_native_image(const char *path) {
    unsigned char *const m=test_pmath_map(path);
    assert(hash_ok(X4B(m,HOWN_MAKE),HOWN_MAKE_PIN,HOWN_MAKE_SHA) && !memcmp(X4B(m,HOWN_MAKE),hown_make_head,5));
    assert(hash_ok(X4B(m,HOWN_DROP),HOWN_DROP_SIZE,HOWN_DROP_SHA) && !memcmp(X4B(m,HOWN_DROP),hown_drop_head,5));
    assert(hash_ok(X4B(m,HOWN_UNLINK),HOWN_UNLINK_SIZE,HOWN_UNLINK_SHA));
    /* 0xd89840: the universe's camera +0x3d0, its +0x20, IsOfClass (+0x18) with 7, the next link (+0xa0), then 0x9828a0 */
    assert(!memcmp(X4B(m,HOWN_DROP)+0x15,"\x48\x8b\xb8\xd0\x03\x00\x00",7) && !memcmp(X4B(m,HOWN_DROP)+0x26,"\x48\x8b\x5f\x20",4));
    assert(!memcmp(X4B(m,HOWN_DROP)+0x33,"\xba\x07\x00\x00\x00\x48\x8b\xcb\xff\x50\x18",11) && !memcmp(X4B(m,HOWN_DROP)+0x48,"\xff\x90\xa0\x00\x00\x00",6));
    {int32_t rel;const unsigned call=HOWN_DROP+0x6bu;assert(X4B(m,call)[0]==0xe8);memcpy(&rel,X4B(m,call)+1,4);assert(X4REL(call+5u,rel)==HOWN_UNLINK);}
    /* the class 7 head: its IsOfClass and its owner, the controller d895a0 stores at +0x90 */
    {void *const *const vt=(void *const*)(void*)(X4B(m,PWCAM_HEAD_VTABLE));assert(vt[HOWN_ISA_SLOT]==(void*)(X4B(m,0x9778e0u)));}
    /* callers: the destructor's and the camera making's drop, a take of control's two makes (0xd83550, 0xd83ae0), the camera making's */
    static const uint32_t calls[5][2]={{0xd849e3u,HOWN_DROP},{0x71a769u,HOWN_DROP},{0xd8383fu,HOWN_MAKE},{0xd83dbbu,HOWN_MAKE},{0x71a792u,HOWN_MAKE}};
    for(unsigned i=0;i<5;i++) {int32_t rel;assert(X4B(m,calls[i][0])[0]==0xe8);memcpy(&rel,X4B(m,calls[i][0])+1,4);assert(X4REL(calls[i][0]+5u,rel)==calls[i][1]);}
    /* With the hooks in, the walk and seat cameras' pin of 0xd89840 still sees X4's bytes. */
    {   unsigned char *const base=pnat_base;const int installed=hown_installed;unsigned char head[2][5];int seen=0;
        static const unsigned char jump[5]={0xe9,0x11,0x22,0x33,0x44};
        memcpy(head[0],X4B(m,HOWN_MAKE),5);memcpy(head[1],X4B(m,HOWN_DROP),5);memcpy(X4B(m,HOWN_MAKE),jump,5);memcpy(X4B(m,HOWN_DROP),jump,5);
        pnat_base=m;hown_installed=1;
        assert(!hash_ok(X4B(m,HOWN_DROP),HOWN_DROP_SIZE,HOWN_DROP_SHA) && fpcb_pin_hash(m,HOWN_DROP,HOWN_DROP_SIZE,HOWN_DROP_SHA));
        assert(fpcb_pin_hash(m,HOWN_MAKE,HOWN_MAKE_PIN,HOWN_MAKE_SHA) && !fpcb_pin_hash(m,HOWN_DROP,HOWN_DROP_SIZE,HOWN_MAKE_SHA));
        assert(fpcb_pin_hash(m,HOWN_UNLINK,HOWN_UNLINK_SIZE,HOWN_UNLINK_SHA) && !hown_pin_view(m,HOWN_UNLINK,HOWN_UNLINK_SIZE,HOWN_UNLINK_SHA,&seen));
        hown_installed=0;assert(!fpcb_pin_hash(m,HOWN_DROP,HOWN_DROP_SIZE,HOWN_DROP_SHA));
        memcpy(X4B(m,HOWN_MAKE),head[0],5);memcpy(X4B(m,HOWN_DROP),head[1],5);pnat_base=base;hown_installed=installed;
    }
    /* The judge (header): the camera's check of Player::Move as studied, the site's seven bytes in one 16-byte block, the call
     * after them to the cockpit view's setter, r15 the Move's player (mov r15,rcx at 0x711442, no other write before the site). */
    assert(hash_ok(X4B(m,HOWN_JUDGE),HOWN_JUDGE_SIZE,HOWN_JUDGE_SHA));
    assert(!memcmp(X4B(m,HOWN_JUDGE_SITE),hown_judge_head,HOWN_JUDGE_SITE_SIZE) &&
           ((HOWN_JUDGE_SITE+HOWN_JUDGE_SITE_SIZE-1u)&~15u)==(HOWN_JUDGE_SITE&~15u) && HOWN_JUDGE_SITE+HOWN_JUDGE_SITE_SIZE==HOWN_JUDGE_CALL);
    {int32_t rel;assert(X4B(m,HOWN_JUDGE_CALL)[0]==0xe8);memcpy(&rel,X4B(m,HOWN_JUDGE_CALL)+1,4);assert(X4REL(HOWN_JUDGE_CALL+5u,rel)==HOWN_JUDGE_RESET);}
    assert(!memcmp(X4B(m,0x711442u),"\x4c\x8b\xf9",3) && !memcmp(X4B(m,HOWN_JUDGE_AFTER),"\x49\x8b\xcf",3));   /* mov r15,rcx; after the call: mov rcx,r15 */
    /* the skip's target is X4's own: right after the reset's call, where both no-reset jne (anchor passes; a cinematic) go */
    assert(HOWN_JUDGE_AFTER==HOWN_JUDGE_CALL+5u && HOWN_JUDGE_RESUME_SKIP==7u);
    assert(X4B(m,0x713075u)[0]==0x75 && 0x713077u+X4B(m,0x713076u)[0]==HOWN_JUDGE_AFTER);
    assert(X4B(m,0x713083u)[0]==0x75 && 0x713085u+X4B(m,0x713084u)[0]==HOWN_JUDGE_AFTER);
    /* the check reads the camera's mode, the cutscene's camera, the anchor, then the rule 0x9fa960 */
    {int32_t rel;assert(X4B(m,0x71306eu)[0]==0xe8);memcpy(&rel,X4B(m,0x71306eu)+1,4);assert(X4REL(0x713073u,rel)==0x9fa960u);}
    assert(!memcmp(X4B(m,0x713037u),"\x41\x83\xb8\x68\x08\x00\x00\x00",8) && !memcmp(X4B(m,0x713062u),"\x49\x8b\x90\x70\x07\x00\x00",7));
    /* The blur (header): the site in one block, r15, the pause's jump to the block's end, the three stores to 0x6adfb74;
     * and the block's calls are the lookups the header names (the highway's motion blur 0x5ef060, the ship's 0x9fc6f0, the
     * boost test 0xea7600, the controller 0x9fc550). */
    hown_blur_why="-";assert(hown_blur_image_ok(m) && !strcmp(hown_blur_why,"-"));
    {   static const uint32_t calls[4][2]={{0x7114e1u,0x9fc550u},{0x71151bu,0xea7600u},{0x711639u,0x9fc6f0u},{0x711772u,0x5ef060u}};
        for(unsigned i=0;i<4;i++) {int32_t rel;assert(X4B(m,calls[i][0])[0]==0xe8);memcpy(&rel,X4B(m,calls[i][0])+1,4);assert(X4REL(calls[i][0]+5u,rel)==calls[i][1]);}
    }
    /* a changed site or store is refused (a copy of the bytes, put back) */
    {   unsigned char was=X4B(m,0x71177bu)[3];X4B(m,0x71177bu)[3]=0x0d;assert(!hown_blur_image_ok(m) && !strcmp(hown_blur_why,"stores"));
        X4B(m,0x71177bu)[3]=was;was=X4B(m,HOWN_BLUR_SITE)[0];X4B(m,HOWN_BLUR_SITE)[0]=0xe8;assert(!hown_blur_image_ok(m) && !strcmp(hown_blur_why,"site"));
        X4B(m,HOWN_BLUR_SITE)[0]=was;assert(hown_blur_image_ok(m));hown_blur_why="-";}
    VirtualFree(m,0,MEM_RELEASE);
    puts("head own native image: the pins and the two entries' first instructions, 0xd89840's walk and unlink, the head's IsOfClass, "
         "the destructor's call and the two takes of control, the walk and seat cameras' pin through the hooks, the judge's check, "
         "site, reset call and r15; the blur's site, pause jump, three stores and lookups, a changed store or site refused PASS");
}
/* The blur's stub run as X4's code meets it (synthetic: a Move's block assembled here: r15 the Move's player, the call of the
 * stub at the site, the test's two other bytes, the je on rbx (the player's +0x70), a count for each way through the block,
 * the block's end). For client 1, 2, 3 and 8. */
typedef void (*test_hown_blur_fn)(void *player,void *unused,volatile LONG *zero,volatile LONG *ran);
static void test_head_own_blur(void) {
    static unsigned char p[PILOT_SLOTS+1][0x80];
    unsigned char *page=VirtualAlloc(NULL,0x1000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);DWORD old;assert(page);
    unsigned char *f=page+0x80;
    const unsigned n=hown_blur_write(page,&hown_blur,f+23);
    assert(n==HOWN_BLUR_STUB_SIZE && HOWN_BLUR_STUB+HOWN_BLUR_STUB_SIZE<=PVIEW_PAGE && HOWN_BLUR_STUB>=HOWN_JUDGE_STUB+HOWN_JUDGE_STUB_SIZE);
    assert(!memcmp(page,hown_blur_head,4));
    /* push r15; push rbx; mov r15,rcx; call stub; [2 bytes the stub's return skips]; je +5; inc dword [r9]; jmp +3;
     * inc dword [r8]; (the end:) pop rbx; pop r15; ret */
    unsigned k=0;
    f[k++]=0x41;f[k++]=0x57;f[k++]=0x53;f[k++]=0x49;f[k++]=0x89;f[k++]=0xcf;
    {const int32_t rel=(int32_t)(page-(f+k+5));f[k++]=0xe8;memcpy(f+k,&rel,4);k+=4;}
    f[k++]=0x0f;f[k++]=0x0b;                       /* ud2: never run (the test's rest) */
    f[k++]=0x74;f[k++]=0x05;
    f[k++]=0x41;f[k++]=0xff;f[k++]=0x01;f[k++]=0xeb;f[k++]=0x03;
    f[k++]=0x41;f[k++]=0xff;f[k++]=0x00;
    assert(k==23);
    f[k++]=0x5b;f[k++]=0x41;f[k++]=0x5f;f[k++]=0xc3;
    assert(VirtualProtect(page,0x1000,PAGE_EXECUTE_READ,&old));FlushInstructionCache(GetCurrentProcess(),page,0x1000);
    const test_hown_blur_fn site=(test_hown_blur_fn)(void*)f;
    /* odd slots' players have a parent (+0x70), even ones none: the je's flags are X4's test of rbx */
    for(unsigned s=1;s<=PILOT_SLOTS;s++) {void *const parent=(s&1)?(void*)p[0]:NULL;memcpy(p[s]+0x70,&parent,8);}
    volatile LONG zero=0,ran=0;
    const unsigned clients[]={1,2,3,8};
    for(unsigned c=0;c<sizeof(clients)/sizeof(*clients);c++) {
        const unsigned own=clients[c];if(own>PILOT_SLOTS) continue;
        hown_blur.own=p[own];hown_blur.skipped=hown_blur.kept=0;zero=ran=0;
        /* every slot's Move: only this client's own player's runs the blur's block */
        for(unsigned s=1;s<=PILOT_SLOTS;s++) site(p[s],NULL,&zero,&ran);
        assert(hown_blur.kept==1 && hown_blur.skipped==(LONG64)(PILOT_SLOTS-1));
        assert((own&1)?(ran==1 && zero==0):(ran==0 && zero==1));
        /* nobody named (no player yet, observe, off): every Move runs it, as X4 does */
        hown_blur.own=NULL;zero=ran=0;hown_blur.kept=hown_blur.skipped=0;
        for(unsigned s=1;s<=PILOT_SLOTS;s++) site(p[s],NULL,&zero,&ran);
        assert(ran==(LONG)((PILOT_SLOTS+1)/2) && zero==(LONG)(PILOT_SLOTS/2) && hown_blur.kept==(LONG64)PILOT_SLOTS && !hown_blur.skipped);
    }
    VirtualFree(page,0,MEM_RELEASE);
    /* the cell follows the judge's: client 1 X4's own player, client k its P_k; empty when the blur is not installed */
    {   static unsigned char universe[0x400];unsigned char *at=universe;unsigned char *const volatile *const was_universe=hown_universe;
        const DWORD thread=ui_thread;const unsigned scope=pstk_scope_slot;const int mode=hown_mode,judge=hown_judge_installed,blur=hown_blur_installed;
        static pslot_slot saved[PILOT_SLOTS+1];memcpy(saved,pslots,sizeof(pslots));
        {unsigned char *const one=p[1];memcpy(universe+0x230,&one,8);}
        for(unsigned s=2;s<=PILOT_SLOTS;s++) pslots[s].player=p[s];
        hown_universe=(unsigned char *const volatile*)&at;ui_thread=GetCurrentThreadId();pstk_scope_slot=0;hown_mode=HOWN_ON;
        hown_judge_installed=0;hown_blur_installed=1;
        for(unsigned c=0;c<sizeof(clients)/sizeof(*clients);c++) {
            if(clients[c]>PILOT_SLOTS) continue;
            hown_own_test=clients[c];hown_blur.own=NULL;hown_judge_refresh();assert(hown_blur.own==(void*)p[clients[c]] && !hown_judge.own);
        }
        hown_own_test=2;pstk_scope_slot=2;hown_blur.own=NULL;hown_judge_refresh();assert(!hown_blur.own);pstk_scope_slot=0;
        hown_mode=HOWN_OBSERVE;hown_blur.own=p[2];hown_judge_refresh();assert(!hown_blur.own);hown_mode=HOWN_ON;
        hown_judge_installed=1;hown_blur_installed=0;hown_blur.own=p[2];hown_judge_refresh();assert(!hown_blur.own && hown_judge.own==(void*)p[2]);
        {char row[512];hown_blur_installed=1;hown_blur.skipped=4;hown_blur.kept=2;hown_blur_why="-";
         assert(hown_status(row,sizeof(row)) && strstr(row," blur=1/4/2 blur_why=-"));}
        memcpy(pslots,saved,sizeof(pslots));hown_universe=was_universe;ui_thread=thread;pstk_scope_slot=scope;hown_mode=mode;
        hown_judge_installed=judge;hown_blur_installed=blur;hown_own_test=0;hown_judge.own=hown_blur.own=NULL;
        hown_blur.skipped=hown_blur.kept=0;hown_judge.skipped=hown_judge.kept=0;
    }
    puts("head own blur: the stub does X4's mov and test (the je follows the player's parent), then for clients 1, 2, 3 and 8 "
         "only the own player's Move runs the speed blur's block, every other slot's leaves at the block's end; an empty cell "
         "lets every Move run it as X4 does; the cell is client 1's X4 player and client k's P_k, empty in a scope, observing "
         "or uninstalled; the row counts it PASS");
}
/* The judge's stub run as X4's code meets it (synthetic: a Move's site assembled here as the arm writes it into X4: r15 the
 * Move's player, the site's seven bytes (the call of the stub and its 2-byte nop, hown_judge_site), then a real 5-byte call
 * in place of X4's call of 0x9f9fe0 (it counts a reset), then X4's no-reset target, which counts every landing). A skip
 * that returns anywhere but that target (11 Dec: +5, into the call's rel32, faulted X4) fails the landing count or faults
 * here. For client 1, 2, 3 and 8. */
typedef void (*test_hown_site_fn)(void *player,void *unused,void *unused2,volatile LONG *counts);
static void test_head_own_judge(void) {
    static unsigned char p[PILOT_SLOTS+1][16];
    unsigned char *page=VirtualAlloc(NULL,0x1000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);DWORD old;assert(page);
    const unsigned n=hown_judge_write(page,&hown_judge);assert(n==HOWN_JUDGE_STUB_SIZE && !memcmp(page,hown_judge_head,HOWN_JUDGE_SITE_SIZE));
    assert(n<=0x40u);
    /* the reset's stand-in at page+0x40: lock inc dword [r9] (counts[0]); ret */
    {static const unsigned char reset[]={0xf0,0x41,0xff,0x01,0xc3};memcpy(page+0x40,reset,sizeof(reset));}
    /* push r15; mov r15,rcx; the site (call stub; nop); call reset; (the target:) lock inc dword [r9+4] (counts[1]);
     * pop r15; ret */
    unsigned char *f=page+0x80;unsigned k=0;
    f[k++]=0x41;f[k++]=0x57;f[k++]=0x49;f[k++]=0x89;f[k++]=0xcf;
    {const int32_t rel=(int32_t)(page-(f+k+5));hown_judge_site(f+k,rel);k+=HOWN_JUDGE_SITE_SIZE;}
    {const int32_t rel=(int32_t)((page+0x40)-(f+k+5));f[k++]=0xe8;memcpy(f+k,&rel,4);k+=4;}
    /* as in X4: the reset's call right after the site, the target right after the call, RESUME_SKIP past the stub's return */
    assert(k==5u+(HOWN_JUDGE_CALL-HOWN_JUDGE_SITE)+5u && k-(5u+5u)==HOWN_JUDGE_RESUME_SKIP);
    f[k++]=0xf0;f[k++]=0x41;f[k++]=0xff;f[k++]=0x41;f[k++]=0x04;
    f[k++]=0x41;f[k++]=0x5f;f[k++]=0xc3;
    assert(VirtualProtect(page,0x1000,PAGE_EXECUTE_READ,&old));FlushInstructionCache(GetCurrentProcess(),page,0x1000);
    const test_hown_site_fn site=(test_hown_site_fn)(void*)f;
    static volatile LONG counts[2];   /* resets, landings at X4's no-reset target */
    const unsigned clients[]={1,2,3,8};
    for(unsigned c=0;c<sizeof(clients)/sizeof(*clients);c++) {
        const unsigned own=clients[c];if(own>PILOT_SLOTS) continue;
        hown_judge.own=p[own];hown_judge.skipped=hown_judge.kept=0;counts[0]=counts[1]=0;
        /* every slot's Move: only this client's own player's resets this client's camera; every Move lands at the target */
        for(unsigned s=1;s<=PILOT_SLOTS;s++) site(p[s],NULL,NULL,counts);
        assert(counts[0]==1 && counts[1]==(LONG)PILOT_SLOTS && hown_judge.kept==1 && hown_judge.skipped==(LONG64)(PILOT_SLOTS-1));
        /* nobody named (no player yet, observe, off): every Move resets, as X4 does (the stub counts each as kept) */
        hown_judge.own=NULL;counts[0]=counts[1]=0;hown_judge.kept=0;
        for(unsigned s=1;s<=PILOT_SLOTS;s++) site(p[s],NULL,NULL,counts);
        assert(counts[0]==(LONG)PILOT_SLOTS && counts[1]==(LONG)PILOT_SLOTS && hown_judge.kept==(LONG64)PILOT_SLOTS &&
               hown_judge.skipped==(LONG64)(PILOT_SLOTS-1));
    }
    VirtualFree(page,0,MEM_RELEASE);
    /* the cell: client 1 X4's own player outside the scopes, client k its slot's player; inside a scope, on another thread,
     * observing or uninstalled: left alone or empty */
    {   static unsigned char universe[0x400];unsigned char *at=universe;unsigned char *const volatile *const was_universe=hown_universe;
        const DWORD thread=ui_thread;const unsigned scope=pstk_scope_slot;const int mode=hown_mode,installed=hown_judge_installed;
        static pslot_slot saved[PILOT_SLOTS+1];memcpy(saved,pslots,sizeof(pslots));
        {unsigned char *const one=p[1];memcpy(universe+0x230,&one,8);}
        for(unsigned s=2;s<=PILOT_SLOTS;s++) pslots[s].player=p[s];
        hown_universe=(unsigned char *const volatile*)&at;ui_thread=GetCurrentThreadId();pstk_scope_slot=0;hown_mode=HOWN_ON;hown_judge_installed=1;
        for(unsigned c=0;c<sizeof(clients)/sizeof(*clients);c++) {
            if(clients[c]>PILOT_SLOTS) continue;
            hown_own_test=clients[c];hown_judge.own=NULL;hown_judge_refresh();assert(hown_judge.own==(void*)p[clients[c]]);
        }
        hown_own_test=2;hown_judge.own=NULL;pstk_scope_slot=2;hown_judge_refresh();assert(!hown_judge.own);pstk_scope_slot=0;
        ui_thread=GetCurrentThreadId()+1;hown_judge_refresh();assert(!hown_judge.own);ui_thread=GetCurrentThreadId();
        hown_mode=HOWN_OBSERVE;hown_judge.own=p[2];hown_judge_refresh();assert(!hown_judge.own);hown_mode=HOWN_ON;
        hown_judge_installed=0;hown_judge_refresh();assert(!hown_judge.own);hown_judge_installed=1;
        pslots[2].player=NULL;hown_judge_refresh();assert(!hown_judge.own);   /* no player for its slot yet: X4's check */
        {char row[384];hown_judge.skipped=3;hown_judge.kept=1;assert(hown_status(row,sizeof(row)) && strstr(row," judge=1/3/1 judge_why=-"));}
        memcpy(pslots,saved,sizeof(pslots));hown_universe=was_universe;ui_thread=thread;pstk_scope_slot=scope;hown_mode=mode;hown_judge_installed=installed;
        hown_own_test=0;hown_judge.own=NULL;hown_judge.skipped=hown_judge.kept=0;
    }
    puts("head own judge: the stub does X4's two instructions at the site as written (call and nop), then for clients 1, 2, 3 "
         "and 8 only the own player's Move resets the camera, every other slot's skips the call and lands at X4's no-reset "
         "target; an empty cell lets every Move reset as X4 does; the cell is client 1's "
         "X4 player and client k's P_k, left empty in a scope, on another thread, observing, uninstalled or without a player PASS");
}
