/* Performance option, DEFAULT OFF. Gate helpers (Gravidar ready waits, spline
 * result waits) poll with Sleep(1), which sleeps a whole default timer period
 * (15.625 ms) per call; census perf-Pmin frames were quantised to 47/78 ms.
 * While the gate is active, request a 1 ms process timer period through
 * winmm's timeBeginPeriod (loaded dynamically, no link change) and release it
 * when the gate finishes. Wall-clock waits only; simulated time stays gated. */
typedef unsigned (WINAPI *timer_period_fn)(unsigned);
static timer_period_fn timer_end_period;
static unsigned timer_period_ms;
static int timer_period_active;
static int timer_resolution_arm(unsigned ms) {
    if(timer_period_active) return timer_period_ms==ms;
    if(!stats.active || ms<1 || ms>15 || GetCurrentThreadId()!=ui_thread) return 0;
    HMODULE winmm=LoadLibraryW(L"winmm.dll");if(!winmm) return 0;
    timer_period_fn begin=(timer_period_fn)(void *)GetProcAddress(winmm,"timeBeginPeriod");
    timer_end_period=(timer_period_fn)(void *)GetProcAddress(winmm,"timeEndPeriod");
    if(!begin || !timer_end_period || begin(ms)) return 0; /* TIMERR_NOERROR is 0 */
    timer_period_ms=ms;timer_period_active=1;return 1;
}
static void timer_resolution_restore(void) {
    if(timer_period_active && timer_end_period && !timer_end_period(timer_period_ms)) timer_period_active=0;
}
/* Process power throttling off (native_gate_full_speed, a session default). Windows 11 runs a process whose windows are in
 * the background, covered or minimized under EcoQoS (lower clocks, efficient cores) and may ignore its timer resolution
 * requests. In the two-PC games the laptop host did the same work 1.2-1.3x as slow as the desktop in three games, flat over
 * 40,000 ticks, and 2.0x in a fourth from its first tick (a state of the machine for the whole session). X4 started by Steam
 * gets this here; the launcher sets it for the clients it starts. SetProcessInformation(ProcessPowerThrottling) on this
 * process: execution speed and timer resolution controlled and off (only execution speed before Windows 11). Process-local
 * and wall-clock only: no simulated value depends on it. Returns the flags set (5, 1) or 0. */
typedef struct {ULONG Version,ControlMask,StateMask;} full_speed_state;
typedef BOOL (WINAPI *full_speed_set_fn)(HANDLE,int,LPVOID,DWORD);
static unsigned full_speed_flags;
static unsigned full_speed_arm(void) {
    if(full_speed_flags) return full_speed_flags;
    full_speed_set_fn set=(full_speed_set_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"SetProcessInformation");
    if(!set) return 0;
    const unsigned masks[2]={0x1u|0x4u,0x1u};   /* PROCESS_POWER_THROTTLING_EXECUTION_SPEED, _IGNORE_TIMER_RESOLUTION */
    for(unsigned i=0;i<2;i++) {
        full_speed_state s={1u,masks[i],0u};    /* version 1; controlled and off: never throttled */
        if(set(GetCurrentProcess(),4 /* ProcessPowerThrottling */,&s,sizeof(s))) return full_speed_flags=masks[i];
    }
    return 0;
}
static int timer_resolution_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"active=%d ms=%u",timer_period_active,timer_period_ms);
    return n>0 && (size_t)n<capacity?n:0;
}
