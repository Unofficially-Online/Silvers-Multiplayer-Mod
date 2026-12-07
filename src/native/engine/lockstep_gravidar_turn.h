/* The radar's turn through the sectors without a player, slower. DEFAULT OFF: native_gate_gravidar_turn = 20 | 40 (Windows; every
 * client of a session alike; needs native_gate_ai_schedule's cursor and the gated radar frame).
 *
 * X4's radar pass (Gravidar::Run 0x10ae0e0) scans the player's sector and max(1, count/10) of the others in turn, so each of those
 * every tenth pass. They are most of its work: 14 of the radar thread's 18 ms a step in a busy save (6 Dec, stack samples), and the
 * step waits for that thread. Here the turn takes count/20 (or /40): a radar unit there, due again 0.5 s plus a draw after its
 * last scan, is served by its sector's next scan, up to 20 passes away instead of 10. The sectors of players are scanned in every pass
 * (player 1's by X4, the others' by native_gate_gravidar_players), so what the players see around them is not touched.
 *
 * One byte: the shift of X4's division (0x10aefe5, shr rsi,3: 48 c1 ee 03; the product's high half >> 3 is count/10, >> 4 count/20).
 * Written by the MoveWorker in ai_sched_frame, when the worker has just been seen idle, before the publish that kicks its pass;
 * lockstep_ai_schedule.h's model of the cursor takes the same divisor from that pass on (a hot joiner too: its saver's cursor comes
 * with the package, the divisor with the session). Run is pinned; the byte is checked at every gate tick with
 * lockstep_gravidar_players.h's sites. native_gate_gravidar_turn_test = N: for N ticks, then X4's for N (a measurement). */
#define GTURN_SHIFT 0x10aefe5u
#define GTURN_AT (GTURN_SHIFT+3u)
static const unsigned char gturn_expect[4]={0x48,0xc1,0xee,0x03};
static unsigned gturn_divisor,gturn_every;   /* 0: not armed */
static volatile LONG gturn_any;static unsigned char gturn_now=3;static uint64_t gturn_writes;
static int gturn_write(unsigned char shift) {
    unsigned char *at=X4P(GTURN_SHIFT)+3;DWORD old,ignored;
    if(shift==gturn_now) return 1;
    if(*(volatile unsigned char*)at!=gturn_now || !VirtualProtect(at,1,PAGE_EXECUTE_READWRITE,&old)) return 0;
    InterlockedExchange(&gturn_any,1);
    *(volatile unsigned char*)at=shift;gturn_now=shift;++gturn_writes;
    const int ok=VirtualProtect(at,1,old,&ignored) && FlushInstructionCache(GetCurrentProcess(),at,1);
    if(shift==3) InterlockedExchange(&gturn_any,0);
    return ok;
}
/* ai_sched_frame, the worker idle and its cursor checked: the divisor of the pass about to be kicked. */
static int gturn_frame(void) {
    if(!gturn_divisor) return 1;
    const unsigned divisor=gturn_every && (stats.issued/gturn_every)&1u?10u:gturn_divisor;
    if(!gturn_write(divisor==40?5:divisor==20?4:3)) return 0;
    ai_sched_divisor=divisor;return 1;
}
static int gturn_owned(void) {return !gturn_divisor || *(volatile unsigned char*)(X4P(GTURN_SHIFT)+3)==gturn_now;}
static int gturn_overlaps(const void *source,size_t bytes) {
    if(!*(volatile LONG*)&gturn_any || !image || !source || !bytes) return 0;
    const unsigned char *p=source,*at=X4P(GTURN_SHIFT)+3;return p<=at && p+bytes>at;
}
static void gturn_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!gturn_overlaps(source,bytes)) return;
    unsigned char *c=(unsigned char*)copy+(X4P(GTURN_SHIFT)+3-(const unsigned char*)source);
    if(*c==4 || *c==5) *c=3;
}
static void gturn_restore(void) {   /* a pass that still runs has made its division or makes X4's: the gate's model is over */
    if(!gturn_divisor) return;
    gturn_write(3);ai_sched_turn=NULL;ai_sched_divisor=10;gturn_divisor=0;
}
/* gate.gravidar_turn(divisor[, N]): the UI thread before the first admitted frame. */
static int gturn_arm(unsigned divisor,unsigned every) {
    if(gturn_divisor) return stats.active && gturn_divisor==divisor && gturn_every==every;
    if((divisor!=20 && divisor!=40) || !stats.active || stats.issued || GetCurrentThreadId()!=ui_thread || gturn_now!=3) return 0;
    if(!hash_ok(X4P(GPLAY_RUN),GPLAY_RUN_SIZE,GPLAY_RUN_SHA) || memcmp(X4P(GTURN_SHIFT),gturn_expect,4)) return 0;
    gturn_every=every;gturn_divisor=divisor;ai_sched_turn=gturn_frame;return 1;
}
