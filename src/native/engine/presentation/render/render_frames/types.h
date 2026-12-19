/* Render frames, part: the constants, the planner's input and the pacing modes; it defines no variable
 * and no function. */

/* ---- Constants ---- */
#define RF_TLS_TIME X4_OFF_THREAD_STATE_GAME_TIME
#define RF_TLS_PREVIOUS X4_OFF_THREAD_STATE_PREVIOUS_TIME
#define RF_TLS_SPAN 1.0

#define RF_STOP_REASON 182u
/* rf_quit_pay: no render-only kick owed (or X4's pathing manager not waiting for it), its done token
 * given, its release failed */
#define RF_QUIT_UNOWED 0
#define RF_QUIT_PAID 1
#define RF_QUIT_PAY_FAILED 2
#define RF_SLOTS 17u
#define RF_RENDER_SLOT 10u
#define RF_FPS_MAX 360u
#define RF_DT_WORD 0x6adfc60u          /* FrameTick's dt with the gate's patch (g_movieCaptureFrameTime) */
#define RF_UNPAUSED 0x6b60e48u         /* TimerBase unpaused real time */
#define RF_LIMIT_ENABLED 0x6adfbb0u    /* X4's frame-rate limit on (PresentAndFrameLimit 0xfa2ca1) */
#define RF_LIMIT_FPS 0x6adfbb4u        /* its target, 0 = 60 */
#define RF_LOADING 0x130u              /* g_VbiTable: loading */
#define RF_PARK_MS 5000u
#define RF_MARGIN_US 1000u
#define RF_ESTIMATE_MIN_US 3000 /* a frame's estimate fades to this while no frame is drawn (and measured) */
#define RF_ESTIMATE_FADE 64
#define RF_STARTED 0x10000u /* rf_admit: a render-only frame ran, the gap is open */

/* ---- The planner's input ---- */

enum {
    RF_PLAN_STEP,
    RF_PLAN_RENDER
};
/* What the gate knows when it plans (performance counter units): the permit for the next step, the step's
 * pace deadline (due; now when nothing holds it), the previous frame's start, the frame interval and the
 * expected cost of one render-only frame. */
typedef struct {
    int held;
    int64_t now, due, last_start, interval, estimate, late_interval;
} rf_plan_in;

/* ---- Pacing (native_gate_render_pacing; docs/PIPELINING.md "Frames and steps") ---- */

/* 'even': the cap is also the display's refresh rate (RF_BACKGROUND_FPS behind other windows), and a frame is
 * drawn for the time its picture is shown. 'classic': the earlier rule, for an A/B. 'frames': 'even' with the
 * midstep also on the PC that holds the session back (a measurement). */
enum {
    RF_PACING_CLASSIC,
    RF_PACING_EVEN,
    RF_PACING_FRAMES,
    RF_PACING_FRONT
}; /* 'front': 'even', and the front window's midstep on the PC that holds the session back */
#define RF_BACKGROUND_FPS 60u
#define RF_REFRESH_MIN 50u /* a display that reports less (0, 1, a remote session's) sets no cap */
#define RF_REFRESH_MS 2000u
/* 'even' / 'frames': a step period of up to this many ticks is a period (3.75 steps a second at 30 Hz), a
 * longer one a stall (a save, a load, a join). 'classic' keeps 2. */
#define RF_PERIOD_TICKS 8
