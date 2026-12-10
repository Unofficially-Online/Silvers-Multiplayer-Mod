/* lockstep_talk_look.h: the box the target's point gets (synthetic NPC, vtable and boxes), the stub's own bytes RUN in a
 * frame laid out as X4's at the site (rbx the NPC, rbp-0x70 the place, rsi the controller; back to a label that reads rax
 * and rdi), and the pins, the site and its patch on the image below. */
static const float test_tlook_x4_box[8] __attribute__((aligned(16)))={0.1f,0.85f,0.1f,0.0f,0.02f,0.93f,-0.01f,0.0f};
static unsigned test_tlook_slot_calls;
static const float *test_tlook_slot(void *npc) {(void)npc;++test_tlook_slot_calls;return test_tlook_x4_box;}
/* Runs `stub` as X4's code reaches it: rbx = npc, rbp = at + 0x70, rsi = fpc; the stub's way back is this thunk's label,
 * which stores rdi in *rdi_out and returns rax. */
typedef const float *(*test_tlook_thunk_fn)(void *npc,float *at,void *fpc,const float **rdi_out);
static unsigned char *test_tlook_thunk(unsigned char *p,unsigned char **back) {
    static const unsigned char in[24]={0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x28,0x4c,0x89,0x4c,0x24,0x20,0x48,0x8b,0xd9,0x48,0x8d,0x6a,0x70,0x49,0x8b,0xf0,0x48};
    static const unsigned char out[17]={0x48,0x8b,0x4c,0x24,0x20,0x48,0x89,0x39,0x48,0x83,0xc4,0x28,0x5f,0x5e,0x5d,0x5b,0xc3};
    memcpy(p,in,24);p[24]=0xb8;          /* mov rax,<stub> (filled by the caller at p+25) */
    p[33]=0xff;p[34]=0xe0;               /* jmp rax */
    memcpy(p+35,out,17);*back=p+35;return p;
}
static void test_talk_look(void) {
    unsigned char *code=VirtualAlloc(NULL,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);assert(code);
    unsigned char *back=NULL,*const thunk=test_tlook_thunk(code,&back),*const stub=code+0x100;
    const unsigned size=tlook_stub_write(stub,back);assert(size<=TLOOK_STUB_SIZE);
    {const void *s=stub;memcpy(code+25,&s,8);}
    FlushInstructionCache(GetCurrentProcess(),code,0x1000);
    /* the stub's bytes: X4's three registers into the call's arguments, the call, the box into rdi, the way back */
    {static const unsigned char head[10]={0x48,0x8b,0xcb,0x48,0x8d,0x55,0x90,0x4c,0x8b,0xc6};assert(!memcmp(stub,head,10) && stub[10]==0x48 && stub[11]==0xb8);
     const void *fn=NULL;memcpy(&fn,stub+12,8);assert(fn==(const void*)tlook_box_for);
     static const unsigned char call[5]={0xff,0xd0,0x48,0x8b,0xf8};assert(!memcmp(stub+20,call,5) && stub[25]==0xff && stub[26]==0x25);}
    /* a synthetic NPC: its vtable's slot 664 answers X4's box; its ID at +8; a universe whose player's controller is `fpc` */
    static void *vtable[0x14c0/8+1];static unsigned char npc[0x20],fpc[0x80],universe[0x240],player[0x210];static const float empty[8] __attribute__((aligned(16)));
    unsigned char *at_universe=universe,*p=player,*f=fpc;
    vtable[0x14c0/8]=(void*)test_tlook_slot;{void **v=vtable;memcpy(npc,&v,8);}{const uint64_t id=0x80008219624d4e47ULL;memcpy(npc+8,&id,8);}
    memcpy(universe+0x230,&p,8);memcpy(player+0x200,&f,8);
    {const float z[3]={0.6f,0.1f,0.79f};memcpy(fpc+0x50,z,12);}
    const float *saved_empty=tlook_empty;unsigned char *const volatile *saved_universe=tlook_universe;const int saved_mode=tlook_mode,saved_rows=tlook_rows_on;
    const uint64_t issued=stats.issued;
    tlook_empty=empty;tlook_universe=(unsigned char *const volatile*)&at_universe;
    tlook_calls=tlook_npc=tlook_empties=tlook_held=tlook_first=tlook_last=0;tlook_row_seq=0;tlook_row_tick=0;tlook_row_fpc=NULL;tlook_rows_on=1;
    __attribute__((aligned(16))) float place[4]={-1.5f,0.02f,-12.6f,0.0f};const float *rdi=NULL,*rax;
    const test_tlook_thunk_fn run=(test_tlook_thunk_fn)(void*)thunk;
    /* on: the standing figure's box, whatever X4's is; X4's asked once a call */
    tlook_mode=TLOOK_ON;stats.issued=4415;
    rax=run(npc,place,fpc,&rdi);
    assert(rax==tlook_box && rdi==tlook_box && ((uintptr_t)rdi&15u)==0 && test_tlook_slot_calls==1 && tlook_calls==1 && tlook_held==1 && !tlook_empties);
    assert(tlook_box[1]-0.3f+tlook_box[5]>1.49f && tlook_box[1]-0.3f+tlook_box[5]<1.51f && tlook_box[4]==0 && tlook_box[6]==0 && tlook_box[7]==0);
    /* observe: X4's box through, counted; an empty box (no body) counted as such */
    tlook_mode=TLOOK_OBSERVE;stats.issued=4420;rax=run(npc,place,fpc,&rdi);
    assert(rax==test_tlook_x4_box && rdi==test_tlook_x4_box && tlook_calls==2 && tlook_held==1);
    vtable[0x14c0/8]=NULL;stats.issued=4425;rax=run(npc,place,fpc,&rdi);assert(rax==empty && tlook_empties==1);
    tlook_mode=TLOOK_ON;stats.issued=4426;rax=run(npc,place,fpc,&rdi);assert(rax==tlook_box && tlook_empties==2 && tlook_held==2);
    vtable[0x14c0/8]=(void*)test_tlook_slot;
    /* rows: the first call, then every 5th tick; one a tick and controller */
    stats.issued=4430;(void)run(npc,place,fpc,&rdi);(void)run(npc,place,fpc,&rdi);
    assert(tlook_row_seq==4);   /* 4415 (first), 4420, 4425, 4430 once; 4426 not */
    {char row[400];uint64_t next=0;
     assert(tlook_row_text(0,row,sizeof(row),&next) && next==1 && strstr(row,"seq=0 tick=4415 slot=1 npc=80008219624d4e47 at=-1.500000,0.020000,-12.600000 "));
     assert(strstr(row," x4=0.100000,0.850000,0.100000,0.020000,0.930000,-0.010000 empty=0 used=on yaw=0.649"));
     assert(tlook_row_text(2,row,sizeof(row),&next) && strstr(row,"tick=4425 ") && strstr(row," empty=1 used=x4 "));
     assert(!tlook_row_text(4,row,sizeof(row),&next));
     assert(tlook_status(row,sizeof(row)) && strstr(row," calls=6 npc=6 empty=2 held=4 first=4415 last=4430 rows=4 "));}
    /* arming refuses another mode and a late call */
    {const int installed=tlook_installed;tlook_installed=0;assert(!tlook_arm(3) && !strcmp(tlook_why,"mode"));stats.issued=5;
     assert(!tlook_arm(TLOOK_ON) && !strcmp(tlook_why,"late"));tlook_installed=installed;tlook_why="-";}
    tlook_empty=saved_empty;tlook_universe=saved_universe;tlook_mode=saved_mode;tlook_rows_on=saved_rows;stats.issued=issued;
    tlook_calls=tlook_npc=tlook_empties=tlook_held=tlook_first=tlook_last=0;tlook_row_seq=0;tlook_row_tick=0;tlook_row_fpc=NULL;
    VirtualFree(code,0,MEM_RELEASE);
    puts("talk look: the stub RUN in a frame laid out as X4's at the site (the NPC, the place, the controller into the call; the box "
         "back in rax and rdi, 16-byte aligned); on: the standing figure's box (point 1.5 m up), X4's asked and counted; observe: "
         "X4's; an empty box counted; rows at the first call and every 5th tick with X4's box, the place, the slot and the "
         "controller's yaw; status; arming refuses another mode and a late call PASS");
}
/* On the image (9.00 or the hotfix, as mapped): the pins (the class test, both calls, the place's lea, the box's use), a
 * changed byte refused, and the site patched to a stub and back by the arming's own code (5 bytes in one 16-byte block). */
static void test_talk_look_native_image(const char *path) {
    unsigned char *const m=test_pmath_map(path);
    assert(tlook_pins(m));
    {unsigned char *const b=X4B(m,TLOOK_PIN)+0x1d;const unsigned char was=*b;assert(was==0xc0);*b^=1;assert(!tlook_pins(m));*b=was;assert(tlook_pins(m));}
    assert(X4B(m,TLOOK_BACK)[0]==0x0f && X4B(m,TLOOK_BACK)[1]==0x10 && X4B(m,TLOOK_BACK)[2]==0x08);   /* movups xmm1,[rax] */
    {unsigned char *const saved_base=pnat_base;unsigned char *const stub=X4B(m,TLOOK_SITE)+0x2000;pnat_base=m;
     unsigned char before[32],now[32];int32_t rel;memcpy(before,X4B(m,TLOOK_SITE)-8,32);
     assert((TLOOK_SITE&~15u)==((TLOOK_SITE+4u)&~15u) && (x4_rva(TLOOK_SITE)&~(size_t)15)==((x4_rva(TLOOK_SITE)+4)&~(size_t)15));
     assert(!tlook_site_set(stub,0));                                   /* not ours: back refuses */
     assert(tlook_site_set(stub,1) && !tlook_pins(m));memcpy(&rel,X4B(m,TLOOK_SITE)+1,4);memcpy(now,X4B(m,TLOOK_SITE)-8,32);
     assert(X4B(m,TLOOK_SITE)[0]==0xe9 && X4B(m,TLOOK_SITE)+5+rel==stub && !memcmp(now,before,8) && !memcmp(now+13,before+13,19));
     assert(!tlook_site_set(stub,1));                                   /* already ours: a second patch refuses */
     assert(tlook_site_set(stub,0) && !memcmp(X4B(m,TLOOK_SITE)-8,before,32) && tlook_pins(m));
     pnat_base=saved_base;}
    VirtualFree(m,0,MEM_RELEASE);
    puts("talk look native image: the pins (the class test and both slot 664 calls, the place's lea, the box's use), a changed call "
         "refused, the way back at the box's use; the site's 5 bytes in one 16-byte block, patched to a stub and back by the "
         "arming's own code, the bytes around unchanged PASS");
}
