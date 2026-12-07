/* No turret weapon-mode update before the first admitted step (native_gate_turret_boot, a session default; Windows gate;
 * stop 257).
 *
 * Seen 4-5 Dec 2026, a friend's busy 38-hour save (two clients, 150 ms, players far apart; runs q1d, r1..r4, fsw2/fsw3 on a
 * second test PC): the destroyer escorting player 1's ship parted in the census's timing domain (its navigation parameter
 * deadline +0xd0, 0.7 s apart from tick 43) in most runs. The ship-scope draw watch (r3) named the cause: inside the keyed
 * ship scopes of player 1's ship, the destroyer and a corvette in the same zone, one client made the weapon-mode update's
 * draw a tick before the other from tick 32 on (ACTOR_RNG_ALL ship_drawset apart from 32 in every run, including the one
 * that stayed in step by luck), and each such draw moved the scope's keyed word for the nav 'far' draw after it. The
 * object watch (r4) showed why: at tick 1 every turret's next update time (+0x360) already differed between the clients
 * (138349.902 against 138349.961 and so on: the load's time + 1 + a draw).
 *
 * What X4 does [X4.exe 9.00, read in the image]. A ship's update (Container::Move 0x41a430 at 0x41a88a, Defensible's
 * 0x4ce370) runs 0x4f0bc0, which walks up to 25 of the ship's class-7 children (turrets, weapons) and, for each whose
 * kind the ship's current mode allows, calls the weapon-mode update 0x4ef380 at 0x4f0d7b (the image's only call of it).
 * That update returns at once while the turret's next time +0x360 lies ahead; otherwise it sets
 * +0x360 = now + 1 + FloatState(the thread's word, 0.5) (0x4ef3ef) and picks by the turret's mode. +0x360 is not in the
 * save. Seven ShipMedium/ShipLarge Moves run before the first admitted step (ACTOR_RNG_ML native=7 in every run, both
 * clients), outside any keyed scope: there each turret got its next time from that client's own word.
 *
 * Here: the call at 0x4f0d7b goes to this module (a jump on its own page near the image, data only). While the session
 * is active and no step was admitted yet (boot_phase below 3, or no step issued), the update is skipped and counted
 * (skipped=): the turret keeps the next time it was built with, the same on every client, and its first update comes in
 * an admitted step inside its ship's keyed scope. Every other call runs X4's update as it is (run=; foreign= counts those
 * off the simulation thread, expected 0). The caller's loop advances its iterator and the manager's cursor after the call
 * either way. Pins (refuse the arming): the site's X4 call and the ten bytes before it (mov rcx,[rbx+0x6b0];
 * mov rdx,rdi). Installed before the snapshot load (CAS of the call); every gate tick checks the site (stop 257 'turret
 * boot', why site_lost); the stop restores by CAS.
 * Not covered: a hot joiner (its turrets' next times are not in the join package either, before or after this module:
 * an open item), the Linux gate (no twin). */
#define TBOOT_STOP_REASON 257u
#define TBOOT_SITE 0x4f0d7bu      /* the ship update 0x4f0bc0: call 0x4ef380 */
#define TBOOT_UPDATE 0x4ef380u    /* the weapon-mode update (the ship's turret manager, the turret) */
#define TBOOT_HEAD 0x4f0d71u      /* mov rcx,[rbx+0x6b0]; mov rdx,rdi */
#define TBOOT_PAGE 0x1000u
typedef void (*tboot_update_fn)(void *,void *);
static const unsigned char tboot_head[10]={0x48,0x8b,0x8b,0xb0,0x06,0x00,0x00,0x48,0x8b,0xd7};
static int tboot_armed,tboot_installed;
static const char *tboot_why="-",*tboot_check_why="-";
static unsigned char *tboot_page;
static unsigned char tboot_patched[5];
static volatile LONG64 tboot_calls,tboot_run,tboot_skipped,tboot_foreign;
static tboot_update_fn tboot_original_test;   /* tests: X4's update */
/* Before the first admitted step: the boot frames and the load. */
static int tboot_before_steps(void) {return stats.active && (boot_phase!=3 || !stats.issued);}
/* The site's target (the trampoline jumps here with X4's arguments). */
static void tboot_update(void *manager,void *turret) {
    const tboot_update_fn original=tboot_original_test?tboot_original_test:(tboot_update_fn)(void*)(X4P(TBOOT_UPDATE));
    InterlockedIncrement64(&tboot_calls);
    if(tboot_installed && tboot_before_steps()) {InterlockedIncrement64(&tboot_skipped);return;}
    if(tboot_installed && stats.active && GetCurrentThreadId()!=ui_thread) InterlockedIncrement64(&tboot_foreign);
    else InterlockedIncrement64(&tboot_run);
    original(manager,turret);
}
/* jmp [rip]; abs64 tboot_update */
static void tboot_write_trampoline(unsigned char *p) {
    static const unsigned char code[6]={0xff,0x25,0,0,0,0};void *t=(void*)tboot_update;
    memcpy(p,code,6);memcpy(p+6,&t,8);
}
static void tboot_original(unsigned char out[5]) {
    const int32_t rel=(int32_t)((intptr_t)(X4P(TBOOT_UPDATE))-(intptr_t)(X4P(TBOOT_SITE)+5));out[0]=0xe8;memcpy(out+1,&rel,4);
}
static int tboot_pins(void) {
    unsigned char want[5],now[5],head[10];tboot_original(want);
    if(!read_local(X4P(TBOOT_HEAD),head,10) || memcmp(head,tboot_head,10)) {pin_failed_rva=TBOOT_HEAD;return 0;}
    if(!read_local(X4P(TBOOT_SITE),now,5) || memcmp(now,want,5)) {pin_failed_rva=TBOOT_SITE;return 0;}
    return 1;
}
static unsigned char *tboot_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(TBOOT_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),TBOOT_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(TBOOT_SITE)+5);
            if(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* The trampoline and the site (CAS of the call). 0 refused, nothing written. */
static int tboot_install(void) {
    if(tboot_installed) return 1;
    if(!tboot_page) tboot_page=tboot_alloc_page();
    if(!tboot_page) {tboot_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(tboot_page,TBOOT_PAGE,PAGE_READWRITE,&old)) {tboot_why="page";return 0;}
    memset(tboot_page,0xcc,64);tboot_write_trampoline(tboot_page);
    if(!VirtualProtect(tboot_page,TBOOT_PAGE,PAGE_EXECUTE_READ,&ignored)) {tboot_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),tboot_page,TBOOT_PAGE);
    unsigned char original[5];tboot_original(original);
    const int32_t rel=(int32_t)((intptr_t)tboot_page-(intptr_t)(X4P(TBOOT_SITE)+5));
    tboot_patched[0]=0xe8;memcpy(tboot_patched+1,&rel,4);
    tboot_installed=1;   /* before the site: a call that reaches it already decides */
    if(!view_cas_bytes(TBOOT_SITE,original,tboot_patched,5)) {tboot_installed=0;tboot_why="site";return 0;}
    return 1;
}
static void tboot_uninstall(void) {
    if(!tboot_installed) return;
    tboot_installed=0;   /* every call runs X4's update from here on */
    unsigned char original[5];tboot_original(original);
    if(!view_cas_bytes(TBOOT_SITE,tboot_patched,original,5)) tboot_why="restore";
}
/* Every gate tick (lockstep_gate.c, stop 257). */
static int tboot_check(void) {
    if(!tboot_installed) return 1;
    unsigned char now[5];
    if(read_local(X4P(TBOOT_SITE),now,5) && !memcmp(now,tboot_patched,5)) return 1;
    if(!strcmp(tboot_check_why,"-")) tboot_check_why="site_lost";
    return 0;
}
/* gate.turret_boot(): before the snapshot load and the first admitted step, on the UI thread; 1 armed. */
static int tboot_arm(void) {
    if(tboot_installed) return stats.active!=0;
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {tboot_why="late";return 0;}
    if(!tboot_pins()) {tboot_why="pins";return 0;}
    if(!tboot_install()) return 0;
    tboot_armed=1;return 1;
}
static int tboot_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d calls=%lld run=%lld skipped=%lld foreign=%lld why=%s check=%s",tboot_installed,
                         (long long)tboot_calls,(long long)tboot_run,(long long)tboot_skipped,(long long)tboot_foreign,tboot_why,tboot_check_why);
    return n>0 && (size_t)n<capacity?n:0;
}
