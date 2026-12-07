/* The simulation tick rate, shared by the Windows and the Linux gate.
 *
 * native_gate_tick_hz (gate.tick_rate before the start; default 60, any whole rate 20..60):
 * every admitted frame advances game and real time by exactly dt = 1/hz, the bits of the
 * double division, the same on every client. The world runs at real time when a tick
 * costs at most 1/hz, and the display rate equals the tick rate (one render per tick).
 * What depends on the rate takes it from here: the patched dt, the gate's clock checks,
 * the modules' "one frame ago" deadlines, the pilot throttle ramp and the prediction step.
 * The relay checks the same step (native_gate_relay.py --tick-hz). Everything counted in
 * ticks stays counted in ticks: see reports/LOCKSTEP-TICK-RATE-20261030.txt.
 *
 * Pacing (with an explicit rate, unless native_gate_tick_pace = false): a tick cheaper than
 * 1/hz would run the world faster than real time, so each client holds FrameTick until its
 * own schedule origin + n/hz, after the permit and after its report left, so no other
 * client waits for the sleep. A late client runs at once and catches up to
 * GATE_PACE_CATCHUP_MS; further behind it re-bases and does not burst. Pacing changes no
 * simulated value: it only moves when a frame starts, as the wait for a permit does. */
#ifndef LOCKSTEP_TICK_H
#define LOCKSTEP_TICK_H
#include <math.h>
#include <stdint.h>
#define GATE_TICK_HZ_DEFAULT 60u
#define GATE_PACE_CATCHUP_MS 250
#define GATE_PACE_SPIN_US 1000
static unsigned gate_tick_hz=GATE_TICK_HZ_DEFAULT;      /* the rate of the step that runs now (lockstep_tick_rate.h may change it at a step) */
static unsigned gate_tick_base=GATE_TICK_HZ_DEFAULT;    /* the configured one, the session's start rate */
static int gate_tick_pace;
#define GATE_TICK_HZ_MIN 20u
#define GATE_TICK_HZ_MAX 60u
/* Any whole rate from 20 to 60: dt = 1/hz is one double division, the same bits on every client for any integer, and
 * nothing counts on hz dividing 60 (the pace deadlines are count*freq/hz, the rest takes gate_tick_dt()). */
static int gate_tick_hz_valid(unsigned hz) {return hz>=GATE_TICK_HZ_MIN && hz<=GATE_TICK_HZ_MAX;}
static double gate_tick_dt(void) {return 1.0/(double)gate_tick_hz;}
/* SETA (lockstep_seta.h, Windows gate): the speed factor of the step the simulation runs now, 1 without SETA. FrameTick
 * advances game time by dt * speed, so a step's game time is gate_step_dt(); the real time and the step clock stay
 * gate_tick_dt(). With speed 1 both are the same bits. */
static __attribute__((unused)) double gate_step_speed=1.0;
static __attribute__((unused)) double gate_step_dt(void) {return gate_tick_dt()*gate_step_speed;}
/* Before the start only; afterwards (a reloaded UI state) only the same values pass. */
static int gate_tick_configure(double hz,double pace,int started) {
    if(!isfinite(hz) || floor(hz)!=hz || hz<1 || hz>1000 || !gate_tick_hz_valid((unsigned)hz) || (pace!=0 && pace!=1)) return 0;
    if(started) return gate_tick_base==(unsigned)hz && gate_tick_pace==(int)pace;
    gate_tick_hz=gate_tick_base=(unsigned)hz;gate_tick_pace=(int)pace;return 1;
}
/* The simulation thread's own frame: from its pathing kick to its next wait for FrameTick
 * (needs the mass traffic module's wait hook). Against outside_us it tells whether the
 * tick is limited by the simulation or by the main thread and the renderer. */
static LARGE_INTEGER gate_sim_started;
static uint64_t gate_sim_us;
static __attribute__((unused)) void gate_sim_begin(void) {QueryPerformanceCounter(&gate_sim_started);}
static __attribute__((unused)) void gate_sim_end(void) {
    LARGE_INTEGER now,f;
    if(!gate_sim_started.QuadPart) return;
    QueryPerformanceCounter(&now);QueryPerformanceFrequency(&f);
    gate_sim_us=f.QuadPart?(uint64_t)((now.QuadPart-gate_sim_started.QuadPart)*1000000/f.QuadPart):0;gate_sim_started.QuadPart=0;
}
typedef struct {int64_t origin;uint64_t count,rebases,slips;int64_t slipped;} gate_pace_state;
static gate_pace_state gate_pace;
static uint64_t gate_pace_us,gate_pace_sum_us;
/* The next step's inputs first held (performance counter), 0 unknown: set by the render-only gap (lockstep_render_frames.h). */
static int64_t gate_pace_inputs_at;
#define GATE_PACE_SLIP_CUSHION_US 2000
/* The inputs' phase (3 Dec, relay forwarding): each client's origin is its first frame, when the first permit reached it, so
 * a client nearer the relay starts up to a one-way trip ahead of a far one. Under the permits the lag covered that; with
 * forwarding the shorter lag does not, and the near client waited at the gate before nearly every step (the live pair at
 * 200 ms: 1,311 late frames in 3,000 steps against 159, its turn jerk 66 against 1.8 rms). When the next step's inputs
 * were first held after its deadline, the origin moves once by the difference plus a 2 ms cushion: the clock takes the
 * inputs' phase and keeps the rate. A frame that was late through the game's own work (the inputs held in time) still
 * catches up, and further than the catch-up limit the deadline re-bases as before. Pure, in the counter's unit. */
static int gate_pace_slip(gate_pace_state *p,int64_t inputs_at,int64_t freq,unsigned hz) {
    if(!p->origin || !inputs_at || !hz) return 0;
    const int64_t deadline=p->origin+(int64_t)(p->count+1)*freq/(int64_t)hz;
    if(inputs_at<=deadline || inputs_at-deadline>freq*GATE_PACE_CATCHUP_MS/1000) return 0;
    const int64_t slip=inputs_at-deadline+freq*GATE_PACE_SLIP_CUSHION_US/1000000;
    p->origin+=slip;++p->slips;p->slipped+=slip;
    return 1;
}
/* The time to hold until, or 0: the first frame sets the origin, and a frame more than
 * the catch-up limit late sets it again. Pure, in the performance counter's unit. */
static int64_t gate_pace_deadline(gate_pace_state *p,int64_t now,int64_t freq,unsigned hz) {
    if(!p->origin) {p->origin=now;p->count=0;return 0;}
    ++p->count;
    int64_t deadline=p->origin+(int64_t)p->count*freq/(int64_t)hz;
    if(now-deadline>freq*GATE_PACE_CATCHUP_MS/1000) {p->origin=now;p->count=0;++p->rebases;return 0;}
    return now<deadline?deadline:0;
}
/* The deadline the next gate_pace_deadline call would hold until, without taking it: 0 when
 * that call holds nothing (no origin yet, or so late that it re-bases). Pure; read by the
 * render-only frames (lockstep_render_frames.h) to fill the time before the next step. */
static __attribute__((unused)) int64_t gate_pace_peek(const gate_pace_state *p,int64_t now,int64_t freq,unsigned hz) {
    if(!p->origin || !hz) return 0;
    int64_t deadline=p->origin+(int64_t)(p->count+1)*freq/(int64_t)hz;
    if(now-deadline>freq*GATE_PACE_CATCHUP_MS/1000) return 0;
    return deadline;
}
#ifdef _WIN32
/* A high-resolution timer when the system has one (Windows 10 1803+), else a short
 * Sleep only when it cannot overshoot much; the last stretch spins. */
static void gate_pace_nap(int64_t left_us) {
    static HANDLE timer;static int tried;
    if(!tried) {tried=1;timer=CreateWaitableTimerExW(NULL,NULL,0x00000002u /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */,0x1F0003u /* TIMER_ALL_ACCESS */);}
    if(left_us<=GATE_PACE_SPIN_US) {YieldProcessor();return;}
    if(timer) {
        LARGE_INTEGER due;due.QuadPart=-(LONGLONG)(left_us-GATE_PACE_SPIN_US)*10;
        if(SetWaitableTimer(timer,&due,0,NULL,NULL,FALSE)) {WaitForSingleObject(timer,100);return;}
    }
    if(left_us>20000) Sleep(1);else SwitchToThread();
}
/* Between two looks at another thread's ready flag (the Gravidar worker, the traffic and region passes): for the first
 * GATE_WAIT_YIELD_US the processor's pause and a yield, then naps of GATE_WAIT_NAP_US on a high-resolution timer (one per
 * thread) up to GATE_WAIT_SPIN_US, then Sleep(1). Sleep(1) rounded every look up to a whole timer period (1 ms with
 * native_gate_timer_resolution, else up to 15.6 ms), so a pass that ended just after a look held the step that much longer;
 * naps keep the wait within about 0.1 ms of the pass's end without spinning a core for it. The looks, their locks and their
 * order stay as they were: only wall-clock time changes. */
#define GATE_WAIT_YIELD_US 200
#define GATE_WAIT_NAP_US 100
#define GATE_WAIT_SPIN_US 20000
static __attribute__((unused)) _Thread_local HANDLE gate_wait_timer;
static __attribute__((unused)) _Thread_local int gate_wait_timer_tried;
static __attribute__((unused)) void gate_wait_pause(const LARGE_INTEGER *since) {
    LARGE_INTEGER now,f;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&f);
    const int64_t us=f.QuadPart?(int64_t)((now.QuadPart-since->QuadPart)*1000000/f.QuadPart):GATE_WAIT_SPIN_US;
    if(us<GATE_WAIT_YIELD_US) {for(unsigned i=0;i<64;i++) YieldProcessor();SwitchToThread();return;}
    if(us<GATE_WAIT_SPIN_US) {
        if(!gate_wait_timer_tried) {
            gate_wait_timer_tried=1;
            gate_wait_timer=CreateWaitableTimerExW(NULL,NULL,0x00000002u /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */,0x1F0003u /* TIMER_ALL_ACCESS */);
        }
        LARGE_INTEGER due;due.QuadPart=-(LONGLONG)GATE_WAIT_NAP_US*10;
        if(gate_wait_timer && SetWaitableTimer(gate_wait_timer,&due,0,NULL,NULL,FALSE)) {WaitForSingleObject(gate_wait_timer,10);return;}
        SwitchToThread();return;
    }
    Sleep(1);
}
#else
static void gate_pace_nap(int64_t left_us) {
    if(left_us<=GATE_PACE_SPIN_US) {__builtin_ia32_pause();return;}
    struct timespec pause={0,(long)(left_us-GATE_PACE_SPIN_US)*1000};nanosleep(&pause,NULL);
}
#endif
/* On the gate's thread, after the permit, before FrameTick. */
static void gate_pace_wait(void) {
    gate_pace_us=0;
    if(!gate_tick_pace) return;
    LARGE_INTEGER now,start,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&now);start=now;
    if(gate_pace_inputs_at) {gate_pace_slip(&gate_pace,gate_pace_inputs_at,f.QuadPart,gate_tick_hz);gate_pace_inputs_at=0;}
    int64_t deadline=gate_pace_deadline(&gate_pace,now.QuadPart,f.QuadPart,gate_tick_hz);
    if(!deadline) return;
    while(now.QuadPart<deadline) {
        gate_pace_nap((deadline-now.QuadPart)*1000000/f.QuadPart);
        QueryPerformanceCounter(&now);
    }
    gate_pace_us=(uint64_t)((now.QuadPart-start.QuadPart)*1000000/f.QuadPart);gate_pace_sum_us+=gate_pace_us;
}
#include "lockstep_tick_rate.h"   /* the dynamic step rate (native_gate_tick_dynamic) */
#endif
