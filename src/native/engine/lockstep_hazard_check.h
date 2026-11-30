/* The player's hazard check and its warning click on the tick grid (native_gate_hazard_check, a session default on
 * Windows; needs native_gate_player_timer, whose Move wrapper calls it; stop reason 253).
 *
 * Seen 27 Nov (showcase take tide0, run 20261127-152812, two clients in Avarice IV while the Tide of Avarice's damage
 * ran): DESYNC from 4460 in bursts of 20 mismatching ticks out of every 31 until 6246. The part was the shared runtime
 * ID word: client 1 one ID ahead in the bursts. The hull and shield values agreed (census at 5400, a burst tick, equal).
 * The extra ID was md.Notifications BettyNotifications' instance (RUNTIME_IDS_CALLER cue=BettyNotifications, stack
 * ..99a4ed<-711e63<-748656), on client 1 at 4459+31k, on client 2 at 4479+31k: the engine's signal
 * 'entering_hazardous_region' to player.computer, which also sets the cue's $LastHazardRegionTime and speaks Betty's
 * "Danger! Hazardous region detected" (line 708). The player scope's draws parted as well (MOVE_RNG player= 382
 * against 392 draws after the Tide): the warning click's.
 *
 * What X4 does [F, X4 9.00, U::Player::vfunc674 0x7113e0, the Move X4 runs for every player object each frame]:
 *   clock   0x711cbc: xmm6 = 0xe9f90(), TimerBase's REAL time (0x6b60e40 under its lock 0x6b60e10). Under the gate it
 *           advances by the session's fixed step, but from each process's own boot time (lockstep_pilot_foot.h).
 *   check   real > Player+0x8a4e0 (comisd/jbe 0x711ccb): the player's transform in its space (0x3dde10) and the region
 *           query 0x3bd520 (the hazardous regions within [settings+0x52e4] = 1000 m, parameters.xml hazardwarning: any
 *           region the engine counts as hazardous, the Tide's wave_active damage field, the base game's radiation,
 *           electrostatic and scrap fields alike). Inside: EventSource::PostEvent of the signal
 *           'entering_hazardous_region' (0x711ded, post 0x711e5e) to the player's computer (0x703ac0) at the TLS game
 *           time, and the click interval +0x8a4f0 = lerp of the sound's mindelay/maxdelay (0.25 s, 2 s) by strength (else
 *           -1); the region's music by a hold deadline +0x8a4f8 (compared with real time at 0x711eba and 0x711fa0, set
 *           to hold + real at 0x711f55); then the re-arm +0x8a4e0 = real + 1.0 (0x71201a). So once a real second (31
 *           ticks of 1/30 s), at a phase set by the first check, which runs in the loading frames (the constructor's
 *           -1.0 at 0x6fae2c, not restored by the import): the phase is each client's own.
 *   click   +0x8a4f0 > -0.9999 and real > +0x8a4e8 (0x712061): the warning sound (region_radiation_01, 0x14e94f0; its
 *           own draws are region_camera's sound_rng) and the next click at real + Random::FloatState(TLS+0x318, +0x8a4f0)
 *           (0x7120e8): a draw on the word the player scope keys (lockstep_move_rng.h mrng_player), so a click on one
 *           client only moves every later draw of that Move (the fleet rebuild re-arm 0x7133e0, the body's animation
 *           picks).
 * A slot player's check posts to its own computer, which no MD cue hears (lockstep_pilot_death.h: not forwarded), but
 * its click draws in its Move as X4's own player's does.
 *
 * Fix (data only, in lockstep_player_timer.h's wrapper of that Move, for every player object): before each call the
 * check's deadline is -1.0 (X4's own "check now") on the ticks where tick % tick_hz == 0 (once a game second; one call
 * per object and tick, its place in the timer's table) and real + 1.0 on every other call (real time does not move
 * within a frame, so the comparison fails); the click's deadline the same, so a click (and its draw) comes only right
 * after a check, on the same tick on every client: once a second while the player is within warning distance of a
 * hazard (X4: every 0.25 to 2 s of real time). Both rules read only the session tick: a hot joiner checks and clicks on
 * the same ticks as everybody from its first frame (stateless). On a check tick a music hold within HZC_TIE of the real
 * time is set to the real time (held: the same answer on every client where X4 would compare two equal sums of
 * different bases). Calls outside an admitted tick (boot phases, before the first tick, an unreadable TLS) get the
 * blocking values: no check and no click before the session ticks. After a call the module counts a check (the check
 * deadline no longer what it wrote: X4 re-armed it), a warning (+0x8a4f0 > -0.9999 after a check) and a click.
 * Finite values only: once the gate stops, X4's own schedule goes on within a second.
 * Left on real time (presentation, no event, ID or simulation draw): the music hold set by the music system
 * (0x713187, 0x70d070, 0x70d210, 0x70db48), the fade of an on-foot teleport (0x713c18, lockstep_pilot_teleport.h),
 * the click's sound. Not handled: SETA's ramp (0x72dac0 reads real time and posts its start/stop events; SETA is not
 * supported under the gate, whose step is fixed), the statistic time_seta_saved (0x71f2e0, no update at a fixed step).
 * Pins: the block 0x711cbc..0x712101 whole, the constructor's -1.0 stores, the clock 0xe9f90. A pin or the timer's
 * wrapper lost at a gate tick stops the gate with 253 (why block_changed, timer_lost). Status HAZARD_CHECK: calls,
 * admitted, blocked, checks, warnings, clicks, held music holds, the last check tick, a rolling set of (tick, index,
 * check, warning, click) for the census to compare, per-index check and click counts. */
#define HZC_BLOCK 0x711cbcu       /* U::Player::vfunc674: the clock call .. the click's re-arm (through 0x712101) */
#define HZC_BLOCK_SIZE 0x445u
#define HZC_BLOCK_SHA "510c7ff5166651773abafa2100dceb0d572e5c5a616c05f672ef66251b2cf51d"
#define HZC_INIT 0x6fae1bu        /* the constructor: -1.0 into +0x8a4d8, +0x8a4e0, +0x8a4f0, +0x8a4f8 */
#define HZC_INIT_SIZE 0x26u
#define HZC_INIT_SHA "03435aee53a1f81a10fa418ab7506f5e5cb8b6c0ab702033f9b7811b8ef0a57d"
#define HZC_CLOCK 0xe9f90u        /* TimerBase's real time under its lock */
#define HZC_CLOCK_SIZE 0x39u
#define HZC_CLOCK_SHA "ae6892af6cb95a48d9756135fc891531d4f3aefceb69dc7b9f6d88a965f1cf19"
#define HZC_DUE 0x8a4e0u          /* Player: the hazard check's deadline (real time) */
#define HZC_CLICK_DUE 0x8a4e8u    /* Player: the warning click's deadline (real time) */
#define HZC_INTERVAL 0x8a4f0u     /* Player: the click interval of the last check, -1.0 outside warning distance */
#define HZC_HOLD 0x8a4f8u         /* Player: the region music's hold (real time) */
#define HZC_NOW (-1.0)            /* X4's own value for "check now" (the constructor's) */
#define HZC_TIE 1e-6
#define HZC_INDEXES 10u           /* 0 (no place) and the timer's table (PT_OBJECTS) */
#define HZC_STOP_REASON 253u
typedef double (*hzc_clock_fn)(void);
static int hzc_installed,hzc_restored;
static volatile LONG64 hzc_failures;
static uint64_t hzc_calls,hzc_admitted,hzc_blocked,hzc_checks,hzc_warnings,hzc_clicks,hzc_held,hzc_unreadable,hzc_last_check,hzc_set;
static uint64_t hzc_index_checks[HZC_INDEXES],hzc_index_clicks[HZC_INDEXES],hzc_index_tick[HZC_INDEXES];
static double hzc_wrote_due,hzc_wrote_click;   /* what the last before wrote (one call at a time: the UI thread) */
static int hzc_wrote,hzc_wrote_due_tick;
static hzc_clock_fn hzc_clock_override;   /* tests only; NULL reads X4's clock */
static const char *hzc_stage="idle";
/* Two sites of the block are re-pointed for players 2..N (lockstep_pilot_death.h, the computer's player signals and the
 * warning's click): the six bytes before the signal post's call (mov rdx,rsi; mov rcx,rdi at HZC_POST_MOVS) become a
 * jump to a stub of that module, and the click's sound call (HZC_CLICK_CALL) a call of its wrapper. The block's hash
 * reads each as X4's while it is exactly that patch (hzc_post_patched / hzc_click_patched, set when it is made). */
#define HZC_POST_MOVS 0x711e58u
#define HZC_CLICK_CALL 0x7120c5u
static const unsigned char hzc_post_original[6]={0x48,0x8b,0xd6,0x48,0x8b,0xcf};
static unsigned char hzc_post_patched[6],hzc_click_original[5],hzc_click_patched[5];
static int hzc_post_ours,hzc_click_ours;
static int hzc_block_ok(void) {
    if(!hzc_post_ours && !hzc_click_ours) return hash_ok(image+HZC_BLOCK,HZC_BLOCK_SIZE,HZC_BLOCK_SHA);
    unsigned char copy[HZC_BLOCK_SIZE];
    if(!read_local(image+HZC_BLOCK,copy,HZC_BLOCK_SIZE)) return 0;
    unsigned char *const post=copy+(HZC_POST_MOVS-HZC_BLOCK),*const click=copy+(HZC_CLICK_CALL-HZC_BLOCK);
    if(hzc_post_ours && !memcmp(post,hzc_post_patched,sizeof(hzc_post_patched))) memcpy(post,hzc_post_original,sizeof(hzc_post_original));
    if(hzc_click_ours && !memcmp(click,hzc_click_patched,sizeof(hzc_click_patched))) memcpy(click,hzc_click_original,sizeof(hzc_click_original));
    return hash_ok(copy,HZC_BLOCK_SIZE,HZC_BLOCK_SHA);
}
/* The player object whose Move runs now (the timer's wrapper, below; NULL between them): the click's wrapper asks. */
static void *hzc_moving;
static int hzc_pins(void) {
    return hzc_block_ok() && hash_ok(image+HZC_INIT,HZC_INIT_SIZE,HZC_INIT_SHA) && hash_ok(image+HZC_CLOCK,HZC_CLOCK_SIZE,HZC_CLOCK_SHA);
}
static unsigned hzc_hz(void) {return gate_tick_hz?gate_tick_hz:30u;}
/* A check tick for this object: once a game second, once per object (index 0: no place, no once-rule). */
static int hzc_due(uint64_t tick,unsigned index) {
    if(!tick || tick%hzc_hz()) return 0;
    return index>=HZC_INDEXES || !index || hzc_index_tick[index]!=tick;
}
static void hzc_before(void *self,uint64_t tick,unsigned index) {
    ++hzc_calls;hzc_wrote=0;hzc_moving=self;
    unsigned char *p=(unsigned char*)self;double due=0,click=0,hold=0;
    if(!p || !read_local(p+HZC_DUE,&due,8) || !read_local(p+HZC_CLICK_DUE,&click,8) || !read_local(p+HZC_HOLD,&hold,8)) {++hzc_unreadable;return;}
    const double real=(hzc_clock_override?hzc_clock_override:(hzc_clock_fn)(void*)(image+HZC_CLOCK))();
    if(!isfinite(real)) {++hzc_unreadable;return;}
    const int now=hzc_due(tick,index);
    if(tick) ++hzc_admitted;else ++hzc_blocked;
    hzc_wrote_due=hzc_wrote_click=now?HZC_NOW:real+1.0;
    if(now && isfinite(hold) && fabs(real-hold)<=HZC_TIE && hold!=real) {memcpy(p+HZC_HOLD,&real,8);++hzc_held;}
    memcpy(p+HZC_DUE,&hzc_wrote_due,8);memcpy(p+HZC_CLICK_DUE,&hzc_wrote_click,8);
    hzc_wrote=1;hzc_wrote_due_tick=now;
}
static void hzc_after(void *self,uint64_t tick,unsigned index) {
    hzc_moving=NULL;
    if(!hzc_wrote) return;
    hzc_wrote=0;
    unsigned char *p=(unsigned char*)self;double due=0,click=0,interval=-1.0;
    if(!read_local(p+HZC_DUE,&due,8) || !read_local(p+HZC_CLICK_DUE,&click,8) || !read_local(p+HZC_INTERVAL,&interval,8)) {++hzc_unreadable;return;}
    const int checked=memcmp(&due,&hzc_wrote_due,8)!=0,clicked=memcmp(&click,&hzc_wrote_click,8)!=0;
    const int warned=checked && interval>-0.9999;
    const unsigned slot=index<HZC_INDEXES?index:0;
    if(hzc_wrote_due_tick && tick && slot) hzc_index_tick[slot]=tick;
    if(checked) {++hzc_checks;++hzc_index_checks[slot];hzc_last_check=tick;}
    if(warned) ++hzc_warnings;
    if(clicked) {++hzc_clicks;++hzc_index_clicks[slot];}
    if(tick && (checked || clicked))
        hzc_set=lockstep_mix(hzc_set^lockstep_mix(tick^((uint64_t)slot<<40)^((uint64_t)checked<<48)^((uint64_t)warned<<49)^((uint64_t)clicked<<50)));
}
static void hzc_reset(void) {
    hzc_calls=hzc_admitted=hzc_blocked=hzc_checks=hzc_warnings=hzc_clicks=hzc_held=hzc_unreadable=hzc_last_check=hzc_set=0;
    memset(hzc_index_checks,0,sizeof(hzc_index_checks));memset(hzc_index_clicks,0,sizeof(hzc_index_clicks));
    memset(hzc_index_tick,0,sizeof(hzc_index_tick));hzc_wrote=0;hzc_failures=0;
}
/* Before the first admitted frame, on the UI thread, after the player timer. */
static int hzc_arm(void) {
    if(hzc_installed) return stats.active && pt_installed; /* Identical rerun after a loading-UI reload. */
    if(!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId()!=ui_thread) return 0;
    if(!pt_installed) {hzc_stage="timer";return 0;}
    if(!hzc_pins()) {hzc_stage="pins";return 0;}
    hzc_reset();
    pt_hazard_after=hzc_after;pt_hazard_before=hzc_before;
    hzc_installed=1;hzc_restored=0;hzc_stage="armed";return 1;
}
/* Main-thread tick check; any failure stops the gate with reason 253. */
static int hzc_check(void) {
    if(InterlockedCompareExchange64(&hzc_failures,0,0)) return 0;
    const char *why=!pt_installed || pt_hazard_before!=hzc_before || pt_hazard_after!=hzc_after?"timer_lost":!hzc_pins()?"block_changed":NULL;
    if(why) {hzc_stage=why;InterlockedIncrement64(&hzc_failures);return 0;}
    return 1;
}
static void hzc_restore(void) {
    if(!hzc_installed) return;
    pt_hazard_before=NULL;pt_hazard_after=NULL;
    hzc_installed=0;hzc_restored=1;
}
static int hzc_status(char *out,size_t capacity) {
    char checks[256],clicks[256];size_t a=0,b=0;
    for(unsigned i=0;i<HZC_INDEXES;i++) {
        int n=snprintf(checks+a,sizeof(checks)-a,"%s%llu",i?",":"",(unsigned long long)hzc_index_checks[i]);
        int m=snprintf(clicks+b,sizeof(clicks)-b,"%s%llu",i?",":"",(unsigned long long)hzc_index_clicks[i]);
        if(n<0 || m<0 || (size_t)n>=sizeof(checks)-a || (size_t)m>=sizeof(clicks)-b) return 0;
        a+=(size_t)n;b+=(size_t)m;
    }
    int n=snprintf(out,capacity,"installed=%d calls=%llu admitted=%llu blocked=%llu checks=%llu warnings=%llu clicks=%llu held=%llu "
        "last_check=%llu set=%016llx unreadable=%llu by_index=%s clicks_by_index=%s period=%u restored=%d stage=%s failures=%lld",
        hzc_installed,(unsigned long long)hzc_calls,(unsigned long long)hzc_admitted,(unsigned long long)hzc_blocked,
        (unsigned long long)hzc_checks,(unsigned long long)hzc_warnings,(unsigned long long)hzc_clicks,(unsigned long long)hzc_held,
        (unsigned long long)hzc_last_check,(unsigned long long)hzc_set,(unsigned long long)hzc_unreadable,checks,clicks,hzc_hz(),
        hzc_restored,hzc_stage,(long long)hzc_failures);
    return n>0 && (size_t)n<capacity?n:0;
}
