/* Own companies (factions mode): a player's own company keeps its money as player 1's does, ON BY DEFAULT in sessions
 * (native_gate_company_accounts; Windows gate). Report: reports/OWN-COMPANIES-AUDIT-20261130.txt item 1.
 *
 *   X4      [F 9.00] A container (ship, station) may hold an account of its own (+0x700 its handle, +0x708 "own"). Money
 *           paid to a container (0x400540: a sale's income among others) goes into that account when it has one
 *           (0x173c80), else into its owner faction's (0x9dc550). An NPC ship carries one; when a container becomes the
 *           player faction's, X4 drops it, hands its money to the player faction and points the container at the owner's
 *           account (0x3f8a00 / 0x3f88e0). It asks "is the owner the player faction" (g_PlayerFaction 0x38f4bd0) at two
 *           places: 0x3f6464 (the container's owner update: owner call 0x3f646a, cmp, then 0x3f64a3 passes
 *           g_PlayerFaction to 0x3f8a00) and 0x412461 (the account's hand-over: owner call 0x412464, cmp, cmove
 *           rbx = g_PlayerFaction at 0x412474, then 0x3f8a00(container, rbx)). For a player 2..N's own faction
 *           (x4lan_player<k>) both answer "an NPC's": its ship keeps an NPC account and what it earns stays in the ship
 *           (live run trade-factions, 30 Nov: player 2's sale paid nothing to player 2's account).
 *           The sale itself (breakpoint trace tr1, 1 Dec): the station pays the seller ship's own account (0x173c80 from
 *           0x40ed80, created when needed); 0x4123c9 then hands what the ship holds beyond what its trades need back to
 *           its owner, ONLY when the owner is g_PlayerFaction (owner call 0x4123cf, mov rcx,g at 0x4123d5, cmp rax,rcx,
 *           then 0x3f8320(container, amount, rcx, 0x16) or the commander's account): player 1's 373 Cr went to its
 *           account 3 s later; player 2's stayed in its ship. The same test decides a station's surplus.
 *   here    the two owner calls answer X4's player faction of the moment when the owner is a player's own faction, and
 *           the two places that then name the player faction as the money's destination name the owner instead: so a
 *           player's own company drops a ship's NPC account and receives its money exactly as player 1's company does.
 *           At the surplus hand-over the owner call answers X4's own owner and the player faction X4 reads for the compare
 *           and the destination is that owner when it is a player's own faction (X4's player faction otherwise): the
 *           surplus goes to player k's company as player 1's goes to player 1's.
 *           The answer depends on the owner alone (the same on every client). Coop: no container is a pool faction's,
 *           nothing changes. Status COMPANY_ACCOUNTS armed= company=<answers as a player company> same=<player 1's own>.
 * Fail closed: both regions pinned by their bytes (the calls, the compares and g_PlayerFaction's displacements); a refused
 * arming leaves X4 as it is and the status says why (the probe stops the session: a company's income would be lost). */
#define CACC_A 0x3f6464u                 /* mov rax,[rsi]; mov rcx,rsi; call [rax+0x1620]; cmp rax,[g]; jne; ...; mov rdx,[g]; call 0x3f8a00 */
#define CACC_A_OWNER 0x3f646au
#define CACC_A_DEST 0x3f64a3u
#define CACC_B 0x412461u                 /* mov rax,[rdi]; call [rax+0x1620]; cmp rax,[g]; mov rcx,rdi; cmove rbx,[g]; mov rdx,rbx */
#define CACC_B_OWNER 0x412464u
#define CACC_B_DEST 0x412474u
#define CACC_C 0x4123c9u                 /* mov rdx,[rdi]; mov rcx,rdi; call [rdx+0x1620]; mov rcx,[g]; cmp rax,rcx; jne */
#define CACC_C_OWNER 0x4123cfu           /* crosses a 16-byte block: written whole before the first tick (no CAS) */
#define CACC_C_DEST 0x4123d5u
#define CACC_STUB_DEST_RDX 0x20u
#define CACC_STUB_DEST_RBX 0x40u
#define CACC_STUB_OWNER_REAL 0x60u
#define CACC_STUB_DEST_RCX 0x80u
static const unsigned char cacc_a_bytes[]={0x48,0x8b,0x06,0x48,0x8b,0xce,0xff,0x90,0x20,0x16,0x00,0x00,0x48,0x3b,0x05,0x59,0xe7,0x4f,0x03,
    0x75,0x36,0x45,0x33,0xc0,0x48,0x8d,0x94,0x24,0xb0,0x00,0x00,0x00,0x48,0x8b,0xce,0xe8,0xb4,0x20,0x00,0x00,0x48,0x8b,0x94,0x24,0xb0,
    0x00,0x00,0x00,0x48,0x8b,0xce,0x48,0x85,0xd2,0x74,0x07,0xe8,0x3f,0x24,0x00,0x00,0xeb,0x0c,0x48,0x8b,0x15,0x26,0xe7,0x4f,0x03,0xe8,
    0x51,0x25,0x00,0x00};
static const unsigned char cacc_b_bytes[]={0x48,0x8b,0x07,0xff,0x90,0x20,0x16,0x00,0x00,0x48,0x3b,0x05,0x5f,0x27,0x4e,0x03,0x48,0x8b,0xcf,
    0x48,0x0f,0x44,0x1d,0x54,0x27,0x4e,0x03,0x48,0x8b,0xd3};
static const unsigned char cacc_c_bytes[]={0x48,0x8b,0x17,0x48,0x8b,0xcf,0xff,0x92,0x20,0x16,0x00,0x00,0x48,0x8b,0x0d,0xf4,0x27,0x4e,0x03,
    0x48,0x3b,0xc1,0x75,0x28};
static const unsigned char cacc_owner_call[6]={0xff,0x90,0x20,0x16,0x00,0x00};
static const unsigned char cacc_c_owner_call[6]={0xff,0x92,0x20,0x16,0x00,0x00};
static const unsigned char cacc_c_dest_bytes[7]={0x48,0x8b,0x0d,0xf4,0x27,0x4e,0x03};
static const unsigned char cacc_a_dest_bytes[7]={0x48,0x8b,0x15,0x26,0xe7,0x4f,0x03};
static const unsigned char cacc_b_dest_bytes[8]={0x48,0x0f,0x44,0x1d,0x54,0x27,0x4e,0x03};
/* the running build's bytes (lockstep_builds.h X4EXPECT; the macro names the array inside itself) */
#define cacc_c_dest_bytes ((const unsigned char *)X4EXPECT(CACC_C_DEST,cacc_c_dest_bytes,7))
#define cacc_a_dest_bytes ((const unsigned char *)X4EXPECT(CACC_A_DEST,cacc_a_dest_bytes,7))
#define cacc_b_dest_bytes ((const unsigned char *)X4EXPECT(CACC_B_DEST,cacc_b_dest_bytes,8))
static int cacc_armed,cacc_installed;
static const char *cacc_why="-";
static unsigned char *cacc_page;
static unsigned char cacc_a_owner_patched[6],cacc_a_dest_patched[7],cacc_b_owner_patched[6],cacc_b_dest_patched[8],cacc_c_owner_patched[6],
                     cacc_c_dest_patched[7];
/* What the place after the owner call names as the money's destination: the owner when it is a player's own faction,
 * else X4's player faction of the moment (what X4 reads there itself). Written by every owner call, read by the stubs. */
static void *volatile cacc_dest;
static volatile LONG64 cacc_company,cacc_same,cacc_asked;
/* tests replace these: the owner, X4's player faction cell, a faction's "is a player's own" */
static void *(*cacc_owner_test)(void *container);
static void *volatile *(*cacc_cell_test)(void);
static int (*cacc_pool_test)(const unsigned char *faction);
/* The owner calls: X4's owner, or X4's player faction of the moment when the owner is a player's own faction. */
static __attribute__((noinline)) void *cacc_owner(void *container) {
    void *owner=cacc_owner_test?cacc_owner_test(container):uitrade_owner(container);
    void *volatile *cell=cacc_cell_test?cacc_cell_test():uitrade_player_faction();
    void *now=cell?*cell:NULL;
    InterlockedIncrement64(&cacc_asked);
    cacc_dest=now;
    if(!owner || !now) return owner;
    if(owner==now) {InterlockedIncrement64(&cacc_same);return owner;}
    if(!(cacc_pool_test?cacc_pool_test((const unsigned char*)owner):fpres_pool_faction((const unsigned char*)owner))) return owner;
    cacc_dest=owner;InterlockedIncrement64(&cacc_company);
    return now;
}
/* The surplus hand-over's owner call: X4's own owner; the destination (and the player faction X4 compares with) is the
 * owner when it is a player's own faction, else X4's player faction of the moment. */
static __attribute__((noinline)) void *cacc_owner_real(void *container) {
    void *now=NULL,*owner=cacc_owner(container);
    void *volatile *cell=cacc_cell_test?cacc_cell_test():uitrade_player_faction();
    now=cell?*cell:NULL;
    return owner==now && cacc_dest!=now?cacc_dest:owner;
}
static int cacc_pins(void) {
    if(!pnat_base) return 0;
    return !memcmp(X4B(pnat_base,CACC_A),X4EXPECT(CACC_A,cacc_a_bytes,sizeof(cacc_a_bytes)),sizeof(cacc_a_bytes)) &&
           !memcmp(X4B(pnat_base,CACC_B),X4EXPECT(CACC_B,cacc_b_bytes,sizeof(cacc_b_bytes)),sizeof(cacc_b_bytes)) &&
           !memcmp(X4B(pnat_base,CACC_C),X4EXPECT(CACC_C,cacc_c_bytes,sizeof(cacc_c_bytes)),sizeof(cacc_c_bytes));
}
static void cacc_call_bytes(unsigned char *out,unsigned rva,const unsigned char *target,unsigned size) {
    const int32_t rel=(int32_t)((intptr_t)target-(intptr_t)(X4B(pnat_base,rva)+5));
    out[0]=0xe8;memcpy(out+1,&rel,4);memset(out+5,0x90,size-5);
}
/* A site that crosses a 16-byte block: one write, before the first tick or at the session's end (nothing runs there then). */
static int cacc_write(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n) {
    unsigned char *at=X4B(pnat_base,rva);DWORD old,ignored;
    if(memcmp(at,expected,n) || !VirtualProtect(at,n,PAGE_EXECUTE_READWRITE,&old)) return 0;
    memcpy(at,value,n);VirtualProtect(at,n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),at,n);return 1;
}
static void cacc_uninstall(void) {
    if(!cacc_installed) return;
    int ok=1;
    if(!memcmp(X4B(pnat_base,CACC_C_OWNER),cacc_c_owner_patched,6) && !cacc_write(CACC_C_OWNER,cacc_c_owner_patched,cacc_c_owner_call,6)) ok=0;
    if(!memcmp(X4B(pnat_base,CACC_C_DEST),cacc_c_dest_patched,7) && !pview_cas(CACC_C_DEST,cacc_c_dest_patched,cacc_c_dest_bytes,7)) ok=0;
    if(!memcmp(X4B(pnat_base,CACC_A_OWNER),cacc_a_owner_patched,6) && !pview_cas(CACC_A_OWNER,cacc_a_owner_patched,cacc_owner_call,6)) ok=0;
    if(!memcmp(X4B(pnat_base,CACC_B_OWNER),cacc_b_owner_patched,6) && !pview_cas(CACC_B_OWNER,cacc_b_owner_patched,cacc_owner_call,6)) ok=0;
    if(!memcmp(X4B(pnat_base,CACC_A_DEST),cacc_a_dest_patched,7) && !pview_cas(CACC_A_DEST,cacc_a_dest_patched,cacc_a_dest_bytes,7)) ok=0;
    if(!memcmp(X4B(pnat_base,CACC_B_DEST),cacc_b_dest_patched,8) && !pview_cas(CACC_B_DEST,cacc_b_dest_patched,cacc_b_dest_bytes,8)) ok=0;
    if(ok) cacc_installed=0;else cacc_why="restore_refused";
}
/* On the frame thread before the first tick (no simulation code runs inside the regions now). */
static int cacc_install(void) {
    DWORD old,ignored;
    if(cacc_installed) return 1;
    if(GetCurrentThreadId()!=ui_thread) {cacc_why="thread";return 0;}
    if(!cacc_pins()) {cacc_why="pins";return 0;}
    if(!cacc_page) {
        const uintptr_t at=(uintptr_t)(X4B(pnat_base,CACC_A))&~(uintptr_t)65535;
        for(uintptr_t distance=65536;distance<0x70000000 && !cacc_page;distance+=65536)
            for(int sign=-1;sign<=1 && !cacc_page;sign+=2) {
                unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
                if(!p) continue;
                const intptr_t d=(intptr_t)p-(intptr_t)(X4B(pnat_base,CACC_A)),e=(intptr_t)p-(intptr_t)(X4B(pnat_base,CACC_B));   /* C lies beside B */
                if(d>INT32_MIN+0x1000000 && d<INT32_MAX-0x1000000 && e>INT32_MIN+0x1000000 && e<INT32_MAX-0x1000000) cacc_page=p;
                else VirtualFree(p,0,MEM_RELEASE);
            }
        if(!cacc_page) {cacc_why="page";return 0;}
    }
    if(!VirtualProtect(cacc_page,0x1000,PAGE_READWRITE,&old)) {cacc_why="page_protect";return 0;}
    memset(cacc_page,0xcc,0xa0);
    pview_abs_jump(cacc_page,(void*)cacc_owner);   /* the owner calls: a call site, so X4 expects the call's registers gone */
    pview_abs_jump(cacc_page+CACC_STUB_OWNER_REAL,(void*)cacc_owner_real);
    {   /* mov rcx, imm64 (&cacc_dest); mov rcx, [rcx]; ret: the player faction X4 compares with and pays */
        unsigned char *s=cacc_page+CACC_STUB_DEST_RCX;void *volatile *cell=&cacc_dest;
        s[0]=0x48;s[1]=0xb9;memcpy(s+2,&cell,8);s[10]=0x48;s[11]=0x8b;s[12]=0x09;s[13]=0xc3;
    }
    {   /* mov rdx, imm64 (&cacc_dest); mov rdx, [rdx]; ret: the destination X4 passed as g_PlayerFaction */
        unsigned char *s=cacc_page+CACC_STUB_DEST_RDX;void *volatile *cell=&cacc_dest;
        s[0]=0x48;s[1]=0xba;memcpy(s+2,&cell,8);s[10]=0x48;s[11]=0x8b;s[12]=0x12;s[13]=0xc3;
    }
    {   /* jne +13; mov rbx, imm64 (&cacc_dest); mov rbx, [rbx]; ret: the cmove on the compare's flags */
        unsigned char *s=cacc_page+CACC_STUB_DEST_RBX;void *volatile *cell=&cacc_dest;
        s[0]=0x75;s[1]=0x0d;s[2]=0x48;s[3]=0xbb;memcpy(s+4,&cell,8);s[12]=0x48;s[13]=0x8b;s[14]=0x1b;s[15]=0xc3;
    }
    if(!VirtualProtect(cacc_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {cacc_why="page_protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),cacc_page,0x1000);
    cacc_call_bytes(cacc_a_owner_patched,CACC_A_OWNER,cacc_page,6);
    cacc_call_bytes(cacc_b_owner_patched,CACC_B_OWNER,cacc_page,6);
    cacc_call_bytes(cacc_a_dest_patched,CACC_A_DEST,cacc_page+CACC_STUB_DEST_RDX,7);
    cacc_call_bytes(cacc_b_dest_patched,CACC_B_DEST,cacc_page+CACC_STUB_DEST_RBX,8);
    cacc_call_bytes(cacc_c_owner_patched,CACC_C_OWNER,cacc_page+CACC_STUB_OWNER_REAL,6);
    cacc_call_bytes(cacc_c_dest_patched,CACC_C_DEST,cacc_page+CACC_STUB_DEST_RCX,7);
    cacc_installed=1;
    /* the destinations first: with them in and the owner calls still X4's, the destination is X4's player faction (the
     * owner call is ours before any of them can run, as nothing runs in the regions while we write) */
    if(!pview_cas(CACC_A_DEST,cacc_a_dest_bytes,cacc_a_dest_patched,7) || !pview_cas(CACC_B_DEST,cacc_b_dest_bytes,cacc_b_dest_patched,8) ||
       !pview_cas(CACC_C_DEST,cacc_c_dest_bytes,cacc_c_dest_patched,7) ||
       !pview_cas(CACC_A_OWNER,cacc_owner_call,cacc_a_owner_patched,6) || !pview_cas(CACC_B_OWNER,cacc_owner_call,cacc_b_owner_patched,6) ||
       !cacc_write(CACC_C_OWNER,cacc_c_owner_call,cacc_c_owner_patched,6)) {
        cacc_why="site_write";cacc_uninstall();return 0;
    }
    return 1;
}
/* gate.company_accounts(1): before the first tick, once the trade family's helpers can read owners. 1 = armed. */
static int cacc_arm(void) {
    if(cacc_armed) return 1;
    if(!pnat_base) {cacc_why="no_image";return 0;}
    cacc_company=cacc_same=cacc_asked=0;
    if(!cacc_install()) return 0;
    cacc_armed=1;cacc_why="-";return 1;
}
static void cacc_restore(void) {
    if(!cacc_armed) return;
    cacc_uninstall();
    if(!cacc_installed) cacc_armed=0;
}
static int cacc_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"armed=%d installed=%d company=%lld same=%lld asked=%lld why=%s",cacc_armed,cacc_installed,
                   (long long)cacc_company,(long long)cacc_same,(long long)cacc_asked,cacc_why);
    return n>0 && (size_t)n<capacity?n:0;
}
