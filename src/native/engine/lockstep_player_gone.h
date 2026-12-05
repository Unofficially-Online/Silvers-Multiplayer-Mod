/* A player's flush with X4's player gone (4 Dec, a live 2-client game: player 2's X4 crashed when its window was closed,
 * c0000005 at 0x719f77 reading [0+0x6db0] on the MoveWorker, under its exit path's world teardown).
 *
 * X4.exe 9.00, read in the binary: the world's teardown 0x9ec1d0 (Exit to main menu, a load, and the MoveWorker's exit
 * path 0xef4940 when X4 quits) calls 0x8d5090 with g_Universe (0x9ecc61). That releases the universe's player singleton
 * first (0x8d5152: g_Universe+0x230 = 0) and then runs two updates of the objects still there (0x8d52a6 and 0x8d52b3:
 * 0x8e7c90). A U::Player's member flushes (0x725ae0, 0x727330, 0x728170, 0x7293a0: each looks up the objects its map
 * collected and clears the map) hand those objects to 0x719e90 with *(g_Universe+0x230), and 0x719e90 reads that player
 * without a check once it has an object to hand (0x719f77: cmp [r14+0x6db0]). X4 alone has one player, the singleton, so
 * nothing flushes after it is gone. The gate's players 2..N are U::Player objects as well and outlive it; one whose map
 * holds objects at the teardown (player 2 on foot in a station, with its inventory and cargo views about) crashes X4.
 *
 * The guard: the four calls (e8 rel32, each after lea rcx,[rax+0x230] / jne / lea rcx,[the no-universe stand-in] /
 * lea rdx,[rsp+0x20] / mov rcx,[rcx]) go through a near stub into pgone_call, which hands nothing while the singleton is
 * gone (the world is being torn down and the objects go with it; the caller frees its list as ever) and calls 0x719e90
 * unchanged otherwise. Installed with the crash note (native_gate_crash_note, a session default) at the gate's start,
 * once X4 is verified, for X4's whole life, never taken back: the players outlive a gate stop, and a teardown after one
 * meets them as well. A site that is not the expected call leaves all four X4's (stage=site). The stage and the calls
 * passed/skipped close the MASS_TRAFFIC row (player_gone=); the first PGONE_NOTES skips write EXIT_NOTE
 * what=player_gone to the crash note (the world's end, no crash). */
#pragma once
#define PGONE_TARGET 0x719e90u
#define PGONE_SITES 4u
#define PGONE_STUB 16u
#define PGONE_PAGE 0x1000u
#define PGONE_NOTES 4
static const unsigned pgone_sites[PGONE_SITES]={0x725d13u,0x727533u,0x7283a3u,0x7294e1u};
/* From site-0x18: lea rcx,[rax+0x230]; jne +7 | lea rcx,[rip+d32] | lea rdx,[rsp+0x20]; mov rcx,[rcx] | call rel32. */
static const unsigned char pgone_head[9]={0x48,0x8d,0x88,0x30,0x02,0x00,0x00,0x75,0x07};
static const unsigned char pgone_mid[8]={0x48,0x8d,0x54,0x24,0x20,0x48,0x8b,0x09};
typedef void (*pgone_fn)(void *player,void *objects);
static pgone_fn pgone_original;   /* 0x719e90 */
static unsigned char *pgone_stubs;
static int pgone_installed;
static const char *pgone_stage="idle";
static volatile LONG64 pgone_passed,pgone_skipped;
static unsigned char *pgone_stub(unsigned i) {return pgone_stubs+PGONE_STUB*i;}
static int32_t pgone_rel_to(unsigned i,const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(X4P(pgone_sites[i])+5));}
/* 0 X4's call, 1 ours (its stub), -1 anything else (or not the expected code before it). */
static int pgone_site_state(unsigned i) {
    unsigned char now[0x18+5];
    if(!read_local(X4P(pgone_sites[i]-0x18u),now,sizeof(now))) return -1;
    if(memcmp(now,pgone_head,sizeof(pgone_head)) || memcmp(now+9,"\x48\x8d\x0d",3) || memcmp(now+16,pgone_mid,sizeof(pgone_mid)) ||
       now[24]!=0xe8) return -1;
    int32_t d;memcpy(&d,now+25,4);
    if(d==pgone_rel_to(i,X4P(PGONE_TARGET))) return 0;
    return pgone_stubs && d==pgone_rel_to(i,pgone_stub(i))?1:-1;
}
/* X4's call, or nothing while the universe's player is gone. Any thread (the teardown runs on the MoveWorker). */
static void pgone_call(void *player,void *objects) {
    if(player) {InterlockedIncrement64(&pgone_passed);pgone_original(player,objects);return;}
    const LONG64 skipped=InterlockedIncrement64(&pgone_skipped);
    if(skipped>PGONE_NOTES) return;
    const uintptr_t back=(uintptr_t)__builtin_return_address(0);unsigned site=0;
    for(unsigned i=0;i<PGONE_SITES;i++) if(back==(uintptr_t)(X4P(pgone_sites[i])+5)) site=pgone_sites[i];
    uintptr_t range[2]={0,0};long long count=-1;
    if(objects && read_local(objects,range,sizeof(range)) && range[1]>=range[0]) count=(long long)((range[1]-range[0])/8);
    char line[256];
    const int n=snprintf(line,sizeof(line),"[X4LAN] NATIVE_GATE EXIT_NOTE what=player_gone tick=%llu site=%x objects=%lld skipped=%lld "
        "thread=%lu\r\n",(unsigned long long)stats.issued,site,count,(long long)skipped,(unsigned long)GetCurrentThreadId());
    if(n>0 && (size_t)n<sizeof(line)) crash_note_write(line,n);
}
/* The rel32 of site i by one 16-byte CAS of its aligned block (the four fields never cross one). */
static int pgone_cas(unsigned i,int32_t expected,int32_t value) {
    unsigned char *at=X4P(pgone_sites[i])+1,*block=(unsigned char*)((uintptr_t)at&~(uintptr_t)15);const unsigned off=(unsigned)(at-block);
    DWORD old,ignored;
    if(off>12u || !VirtualProtect(block,16,PAGE_EXECUTE_READWRITE,&old)) return 0;
    unsigned __int128 current,desired;memcpy(&current,(const void*)block,16);desired=current;
    int ok=!memcmp((unsigned char*)&current+off,&expected,4);
    if(ok) {memcpy((unsigned char*)&desired+off,&value,4);ok=__sync_val_compare_and_swap((unsigned __int128*)block,current,desired)==current;}
    VirtualProtect(block,16,old,&ignored);FlushInstructionCache(GetCurrentProcess(),block,16);
    return ok;
}
static unsigned char *pgone_alloc_near(void) {
    const uintptr_t at=(uintptr_t)(X4P(pgone_sites[0]))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),PGONE_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int fits=1;
            for(unsigned i=0;fits && i<PGONE_SITES;i++) {
                const intptr_t lo=(intptr_t)p-(intptr_t)(X4P(pgone_sites[i])+5),hi=(intptr_t)(p+PGONE_PAGE)-(intptr_t)(X4P(pgone_sites[i])+5);
                fits=lo>=INT32_MIN && hi<=INT32_MAX;
            }
            if(fits) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* Every stub: jmp [rip+0] to pgone_call. */
static int pgone_write_stubs(void) {
    DWORD old,ignored;if(!VirtualProtect(pgone_stubs,PGONE_PAGE,PAGE_READWRITE,&old)) return 0;
    for(unsigned i=0;i<PGONE_SITES;i++) {
        static const unsigned char jump[6]={0xff,0x25,0,0,0,0};void *target=(void*)pgone_call;
        memcpy(pgone_stub(i),jump,6);memcpy(pgone_stub(i)+6,&target,8);
    }
    const int ok=VirtualProtect(pgone_stubs,PGONE_PAGE,PAGE_EXECUTE_READ,&ignored)!=0;
    FlushInstructionCache(GetCurrentProcess(),pgone_stubs,PGONE_PAGE);return ok;
}
/* Back to X4's calls (a site no longer ours stays as it is); 1 when none is ours. Tests only: the guard stays for X4's life. */
static __attribute__((unused)) int pgone_remove(void) {
    int all=1;
    for(unsigned i=0;i<PGONE_SITES;i++) {
        const int state=pgone_site_state(i);
        if(state<0 || (state==1 && !pgone_cas(i,pgone_rel_to(i,pgone_stub(i)),pgone_rel_to(i,X4P(PGONE_TARGET))))) all=0;
    }
    if(all) {pgone_installed=0;pgone_stage="removed";}
    return all;
}
/* Once, from the crash note's arming: all four sites or none. */
static int pgone_install(void) {
    if(pgone_installed) return 1;
    if(!image) {pgone_stage="image";return 0;}
    for(unsigned i=0;i<PGONE_SITES;i++) if(pgone_site_state(i)!=0) {pgone_stage="site";return 0;}
    if(!pgone_stubs && !(pgone_stubs=pgone_alloc_near())) {pgone_stage="page";return 0;}
    pgone_original=(pgone_fn)(void*)X4P(PGONE_TARGET);
    if(!pgone_write_stubs()) {pgone_stage="stubs";return 0;}
    for(unsigned i=0;i<PGONE_SITES;i++)
        if(!pgone_cas(i,pgone_rel_to(i,X4P(PGONE_TARGET)),pgone_rel_to(i,pgone_stub(i)))) {pgone_remove();pgone_stage="cas";return 0;}
    pgone_installed=1;pgone_stage="installed";return 1;
}
