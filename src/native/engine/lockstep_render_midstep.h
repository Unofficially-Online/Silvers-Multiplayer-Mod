/* A frame drawn in the middle of each step (native_gate_render_midstep, a session default, stop reason 241; Windows gate;
 * needs native_gate_render_fps and every requirement of its render-only frames). docs/PIPELINING.md.
 *
 * Why. In a busy scene the MoveWorker needs about the whole tick for a step, so X4 shows one frame per step: a
 * render-only frame (lockstep_render_frames.h) needs the MoveWorker free for a whole frame interval between two steps,
 * which never happens. Here the MoveWorker builds one more picture inside the step, at the one point where nothing
 * else runs, and the main thread draws and presents it beside the rest of the step.
 *
 * X4.exe 9.00, read in the binary:
 *   main loop 0x12ae880: while frameInFlight (0x31c20cc) WaitForSingleObject(g_semSimDone [0x3d79108], 16) at 0x12ae895
 *     (ff 15: the import slot 0x1bc14b0); a timeout (0x102) pumps window messages and waits again; signalled, FrameTick
 *     0xfa2d70 runs at 0x12ae9d2 (the gate's frame hook).
 *   FrameTick's step path: the time advance (dt > 0), 0xef41e0 (the main thread's side: under the lock 0x3d79118 it
 *     waits until the off-MoveWorker readers 0x3d79110 are out and copies the MoveWorker's view-bank indices 0x38f4ee0 /
 *     0x2f4b71c into the published ones 0x38f4eb4 / 0x2f4b718; the MoveWorker swaps its own pair in slot 3), then
 *     [[0x6cf1578]+0x1e8] = 0 and, when [frame+0x1e4] and not (0x6adfbc0 & 0x40000): FlushDynamicMeshUploads 0x1034530,
 *     RenderFrameData_Reset 0xf46e20 (0x3d7cf10 + idx*0x16a9af0: the half the main thread drew last, idx = 0x6b66280),
 *     idx ^= 1 (the half the MoveWorker's slot 10 just wrote is the one drawn now; slot 10 always writes idx ^ 1);
 *     ProcessDestroyQueue 0x104cef0 ([0x6cf2a80]+0x2520); 0xfa3690 (graphics state changes); ReleaseSemaphore(g_semSimStart);
 *     then beside the MoveWorker's frame, with g_MoveWorker [0x38f4ee8] and [frame+0x1e4]: 0xfa23a0, 0xf9ff40(frame, 1)
 *     (the lists' draw), 0xfa2ba0(frame, al, 0) (present, X4's frame limit; [frame+0x228] = ms since the last present).
 *   MoveWorker::Run 0xef4400: the wait for g_semSimStart (0xef45ea), the pathing kick (0xef4614: the gate's path_release,
 *     with serial pathing the pass is joined inside it), SyncThreadGameTime 0x14b8e20, 0x391d150..0x391d19f zeroed, the
 *     camera pre-pass 0x97a160 for each camera of g_Universe (+0x2c0, count +0x3c0 + 0x58), VBI slots 0..16.
 *
 * Where the extra slot 10 runs: inside path_release, right after the pathing join (and the gate's join work), before
 * SyncThreadGameTime and slot 3. Not during the pathing pass: the pass's batch jobs read the published view caches
 * (lockstep_path_transforms.h: the formation site's composition, the nav= and spaces cases, the velocity variant, the
 * inline parent walks), the same bank the render's display layers swap pose blocks in (stage 3, own-ship prediction)
 * and the presentation scope writes the canonical player in. At the join point no other thread runs gate or simulation
 * code: the pass is joined, mass traffic and region were joined at the gate tick, the main thread is parked in the wait
 * below (the module takes it by compare-and-swap first). That is the environment of a render-only frame between two
 * steps: the MoveWorker reads the view bank step N's slot 3 published, its thread game time is still N
 * (SyncThreadGameTime comes after), and the render-only frame's guards all apply (render RNG split, local runtime IDs,
 * presentation scope, anim-listener holds, display offset, own-ship prediction: rf_frame_open is set for the call, and
 * the display offset is the midstep's own). Two differences, both handled: the global game time already holds N+1
 * (FrameTick N+1 advanced it; display only), and the gate's tick counter is N+1, so stats.issued reads N for the length
 * of the call (the step's samples are N's; only the MoveWorker runs gate code then).
 *
 * The handshake (X4's own frame handshake, without the step boundary):
 *   MoveWorker  state PARKED -> RENDER (CAS; else skipped: main_busy=), 0x391d150.. zeroed and the camera pre-pass as its
 *               frame does, VBI slot 10 through its vtable (the render RNG wrapper), state READY, our event; it waits
 *               until the main thread has taken the lists (FLIPPED, at most RMID_FLIP_MS, else stop 241) and goes on.
 *   main thread its wait (0x12ae895 re-pointed: ff 15 into a pointer slot on a private page) waits on {g_semSimDone,
 *               ready}; on ready: [[0x6cf1578]+0x1e8] = 0, 0x1034530, 0xf46e20 on the drawn half, idx ^= 1, 0x104cef0
 *               (FrameTick's part, with the MoveWorker parked), FLIPPED; then at the due time (one frame interval after
 *               the step's FrameTick started) 0xfa23a0, 0xf9ff40(frame, 1), 0xfa2ba0(frame, al, 0) and X4's frame count
 *               [frame+0x238] + 1, and back to the main loop with WAIT_TIMEOUT: frameInFlight stays 1, the next FrameTick
 *               comes with g_semSimDone as before. g_semSimDone signalled while a draw is due: drawn first, then returned.
 * The step's own slot 10 writes the other half as ever (the flip happened before the MoveWorker went on).
 * Skipped (counted): a synced traffic or region pass still running (pass_live in the RENDER_FRAMES row; its place rules
 * it out, the check is rf_pass_running), render-only frames not ready (rf_ready), a joiner catching up, the main thread not parked, a midstep
 * this step already, Streamline's Reflex sleep / DLSS-G paths (bytes 0, 4, 3 of [[0x6cf1908]+0x30]; Streamline merely on
 * gets a new frame token for the midstep's frame, as FrameTick's start does) or frame generation ([0x6cf2bc8]+0x25e71a), X4's
 * background CPU throttle (0x2f4b9d2 and not 0x38f52ed or 0x38f52ee), no rendering or a graphics change pending
 * ([frame+0x1e4], 0x6adfbc0 & 0x40000, g_MoveWorker), and a frame that would present less than half a frame interval
 * before the next step is due (late=).
 * Adaptive (rk22): the midstep frame is drawn unless the game is clearly behind. The main thread notes at each step's start
 * the last step's period (FrameTick start to FrameTick start) in a window of the last second (gate_tick_hz periods; a stall
 * of two ticks or more is no period) and that step's own busy time: the period less the pace hold and the relay permit
 * wait before the new FrameTick (both idle) and less its own midstep's MoveWorker cost. At the join the MoveWorker skips
 * the midstep only while the window's step rate is more than RMID_BEHIND_PCT under the tick rate (below 28.5 steps per
 * second at 30 Hz: behind=) or when the last step's busy time alone was over RMID_STALL_PCT of the tick (41.7 ms at 30 Hz: a
 * stall step, budget=); counted. A step a little over the tick is no stall: on the rk9 save 21% of the steps were (about
 * 31 ms on average, often a little over 33.3), and skipping them cost client 2 a quarter of its midstep frames.
 * The row keeps the estimates: the busy time (last and a moving mean of a quarter), the window's rate, and predict_us =
 * busy + the midstep's measured cost + RMID_MARGIN_US (the room it would need; information only). No data: drawn.
 * Display offset s (rdisp): (due - the step's FrameTick start) / T, clamped to 0..1: about 0.5 at 60 fps and 30 Hz.
 * Cost: slot 10 (render preparation) and the flip are on the MoveWorker's path (mw_us); the draw and the present are not.
 * Frame times: the main thread notes the end of every present (step frames, render-only frames, midstep frames) whether
 * or not the key is on (gate.render_present_status: present-to-present intervals p50/p90/p99/max, frames per step).
 * Fail closed: pins of every site it relies on (checked at the install, on the main thread, before the first one);
 * the site is checked every gate tick; a flip that does not come stops the gate (241); finish() restores the site by CAS
 * (the pointer page stays mapped: a wait in progress returns through it). */
#define RMID_STOP_REASON 241u
#define RMID_WAIT_SITE 0x12ae895u        /* main loop: call [WaitForSingleObject] (ff 15 d32), g_semSimDone, 16 ms */
#define RMID_WAIT_IAT 0x1bc14b0u
#define RMID_SEM_DONE 0x3d79108u
#define RMID_FRAME 0x6cf1578u            /* the frame object FrameTick takes */
#define RMID_FRAME_FLAG 0x1e8u
#define RMID_FRAME_RENDER 0x1e4u
#define RMID_FRAME_COUNT 0x238u
#define RMID_FRAME_MS 0x228u
#define RMID_GFX_FLAGS 0x6adfbc0u
#define RMID_GFX_PENDING 0x40000u
#define RMID_LISTS 0x3d7cf10u
#define RMID_LISTS_STRIDE 0x16a9af0u
#define RMID_LIST_INDEX 0x6b66280u
#define RMID_VIDEO 0x6cf2a80u
#define RMID_VIDEO_QUEUE 0x2520u
#define RMID_MOVEWORKER 0x38f4ee8u
#define RMID_STREAMLINE 0x6cf1908u        /* g_StreamlineHelper: [+0x30] its state, byte 0 on, 3 and 4 Reflex / DLSS-G */
#define RMID_SL_NEW_TOKEN 0x6b662e0u      /* slGetNewFrameToken (FrameTick 0xfa2db1: state+0x38, NULL) */
#define RMID_SL_TOKEN 0x38u
#define RMID_SL_FRAME 0x1060u             /* set with each new token; RenderView tags the frame's resources and clears it */
#define RMID_FRAMEGEN 0x6cf2bc8u
#define RMID_FRAMEGEN_ON 0x25e71au
#define RMID_THROTTLE 0x2f4b9d2u
#define RMID_APP_ACTIVE 0x38f52edu
#define RMID_SUSPENDED 0x38f52eeu
#define RMID_UNIVERSE 0x3d198f8u
#define RMID_CAMERAS 0x2c0u
#define RMID_CAMERA_COUNT 0x3c0u
#define RMID_SCRATCH 0x391d150u          /* zeroed by the MoveWorker frame before the camera pre-pass (5 x 16 bytes) */
#define RMID_SCRATCH_BYTES 0x50u
#define RMID_FLUSH 0x1034530u
#define RMID_RESET 0xf46e20u
#define RMID_DESTROY 0x104cef0u
#define RMID_BEGIN 0xfa23a0u
#define RMID_DRAW 0xf9ff40u
#define RMID_PRESENT 0xfa2ba0u
#define RMID_PREPASS 0x97a160u
#define RMID_FLIP_MS 2000u
#define RMID_CAMERAS_MAX 64u
#define RMID_MARGIN_US 1000u             /* adaptive: the room estimate's margin (predict_us; information only) */
#define RMID_BEHIND_PCT 5u               /* adaptive: the last second's step rate this much under the tick rate: behind */
#define RMID_RATE_MAX 64u                /* adaptive: the rate window, gate_tick_hz periods (one second), at most this many */
#define RMID_RATE_MIN 8u                 /* adaptive: periods the window needs before it can say behind */
#define RMID_STALL_PCT 125u              /* adaptive: a step whose own busy time is over this share of the tick: a stall step */
#define RMID_BINS 400u                   /* present intervals: 0.25 ms bins up to 100 ms */
#define RMID_BIN_US 250u
enum {RMID_IDLE,RMID_PARKED,RMID_RENDER,RMID_READY,RMID_FLIPPED,RMID_DRAWING};
typedef void (*rmid_void_fn)(void);
typedef void (*rmid_ptr_fn)(void*);
typedef unsigned char (*rmid_draw_fn)(void*,unsigned char);
typedef void (*rmid_present_fn)(void*,unsigned char,int);
/* X4's functions the module calls (resolved at the install; the tests put their own in). */
static struct {rmid_void_fn flush,begin;rmid_ptr_fn reset,destroy,prepass;rmid_draw_fn draw;rmid_present_fn present;} rmid_fn;
static void rmid_resolve(void) {
    rmid_fn.flush=(rmid_void_fn)(X4P(RMID_FLUSH));rmid_fn.begin=(rmid_void_fn)(X4P(RMID_BEGIN));
    rmid_fn.reset=(rmid_ptr_fn)(X4P(RMID_RESET));rmid_fn.destroy=(rmid_ptr_fn)(X4P(RMID_DESTROY));rmid_fn.prepass=(rmid_ptr_fn)(X4P(RMID_PREPASS));
    rmid_fn.draw=(rmid_draw_fn)(X4P(RMID_DRAW));rmid_fn.present=(rmid_present_fn)(X4P(RMID_PRESENT));
}
static const struct {unsigned rva,size;const char *sha;} rmid_pin_table[]={
    {0x12ae880u,0x3bu,"02748ba22d4c53a82384140c4ee44690a0c3212bf547da92c82865cd6b490cf3"},   /* main loop: frameInFlight, the wait, the timeout test */
    {0xfa3384u,0x105u,"825536b77cc392d6778abbf78535dbb8802b35cbd6a94e0c8920e9241dd0a40f"},   /* FrameTick: publish, flip, destroy queue, release, draw, present */
    {0xef461au,0x67u,"ad944ff0be6943247e98465b048a2558cb489b56d175d5c91649130f010f162c"},    /* MoveWorker: game time sync, scratch, camera pre-pass */
    {0x97a160u,0xdeu,"2c9ca21614cb973bf3dbf263aeda926d5709fb084e0acc29f0930a24715b56f6"},    /* the camera pre-pass */
    {0xfa2d9bu,0x4eu,"7e94f1a8acd60dadbf6d602a33878f8436c69f7ee5ab174e224cae0ab065251b"}};   /* FrameTick: Streamline's frame token */
static int rmid_armed,rmid_installed,rmid_restored=1,rmid_pins_checked,rmid_failed;
static volatile LONG rmid_active,rmid_state,rmid_failures;
static unsigned char *rmid_page;
static HANDLE rmid_ready_event,rmid_flipped_event,rmid_timer;
static const char *rmid_stage="off",*rmid_why="-",*rmid_skip="-";
/* MoveWorker side */
static uint64_t rmid_tick=UINT64_MAX;                     /* the step of the last midstep (one per step) */
static int64_t rmid_step_start;                           /* the step's FrameTick start (main thread, before the release) */
/* rmid_period (the steps' period, a moving mean, QPC units; the main thread writes): lockstep_gate.c, read by the display clock. */
static int64_t rmid_due,rmid_estimate;                    /* the draw's due time; the MoveWorker's cost (moving mean) */
static uint64_t rmid_steps,rmid_frames,rmid_cancels;
static uint64_t rmid_skip_ready,rmid_skip_join,rmid_skip_busy,rmid_skip_streamline,rmid_skip_throttle,rmid_skip_gfx,rmid_skip_late,rmid_skip_off;
/* adaptive: the steps' own busy time (main thread writes at the step's start), the midstep's cost in the step (MoveWorker) */
static volatile LONG64 rmid_busy_us,rmid_busy_mean_us,rmid_step_mid_us;   /* rmid_window_mean_us: lockstep_gate.c (the display clock reads it) */
static uint64_t rmid_skip_budget,rmid_skip_behind,rmid_predict_us,rmid_busy_notes;
static uint64_t rmid_slack_frames,rmid_behind_frames,rmid_due_gap,rmid_anchor_gap;   /* pacing 'even' / 'frames' (rmid_fits_paced, rmid_due_plan) */
static uint64_t rmid_front_frames;                        /* 'front': drawn by the window in front on the PC that holds the session back */
static uint64_t rmid_window[RMID_RATE_MAX],rmid_window_sum_us;   /* the last second's step periods (main thread) */
static unsigned rmid_window_n,rmid_window_at,rmid_window_size;
static uint64_t rmid_mw_us,rmid_mw_sum_us,rmid_mw_max_us,rmid_slot10_us,rmid_slot10_sum_us,rmid_park_us,rmid_park_sum_us,rmid_park_max_us;
static unsigned rmid_cameras;
static double rmid_s_last,rmid_s_sum;
/* main thread side */
static int rmid_draw_pending;
/* The step ended before its midstep picture was due: the picture stays flipped and is drawn at its due time by the gate's
 * waits on the main thread (rmid_draw_due: the pass join, the permit wait), at the latest before the next FrameTick.
 * Before 4 Dec the main thread slept here until the due time, up to 60 ms, with the step's report unsent and the gate's
 * work for the step not begun (early_done: 22 to 35% of the midsteps in the far-apart battle). */
static int rmid_deferred;
static uint64_t rmid_deferred_draws,rmid_deferred_forced;
/* The stride's phases. With native_gate_pass_stride 2 the traffic and region passes run every second tick, and their
 * join can be most of that step's period (the far-apart battle, 4 Dec: about 100 ms with the passes, 40 without). The
 * mean period (70) put a short step's midstep 5 ms before the next picture and a long step's at a third of its hole,
 * and spread one step's motion over a time neither step has. So the period and the display unit are kept per phase of
 * the stride (the steps counted from the first: one step a tick), and the step that begins takes its own phase's; the
 * render-only frames of the gap after it take the next phase's (rmid_unit_gap). One phase (no stride): as before. */
#define RMID_PHASES 4u
static int64_t rmid_period_ph[RMID_PHASES],rmid_unit_ph[RMID_PHASES];   /* main thread */
static volatile LONG64 rmid_period_cur;                                  /* the running step's own phase's period (0: the mean) */
static uint64_t rmid_step_index;
static unsigned rmid_phases(void) {return mt_stride>1 && mt_stride<=RMID_PHASES?mt_stride:1;}

static uint64_t rmid_flips,rmid_draws,rmid_draw_late,rmid_draw_late_us_max,rmid_flip_us,rmid_flip_sum_us,rmid_draw_us,rmid_draw_sum_us,rmid_early_done;
static uint64_t rmid_waits,rmid_wait_ready,rmid_wait_done,rmid_wait_timeout,rmid_wait_foreign;
/* presents (main thread) */
static int64_t rmid_last_present;
static uint64_t rmid_presents[3],rmid_hist[RMID_BINS+1],rmid_hist_win[RMID_BINS+1],rmid_interval_max_us,rmid_interval_win_max_us,rmid_interval_n,rmid_interval_win_n;
static uint64_t rmid_interval_sum_us,rmid_interval_win_sum_us,rmid_win_steps,rmid_win_frames;
static uint64_t rmid_step_period_sum_us,rmid_step_period_n,rmid_step_period_max_us;
static int64_t rmid_last_step_start;
static SRWLOCK rmid_present_lock=SRWLOCK_INIT;   /* the main thread notes, the probe (MoveWorker) reads and resets the window */
static int rmid_fail(const char *why) {
    if(!strcmp(rmid_why,"-")) rmid_why=why;
    rmid_stage="failed";rmid_failed=1;InterlockedIncrement(&rmid_failures);return 0;
}
static int rmid_pins(void) {
    if(!rmid_pins_checked) {
        int ok=1;
        for(unsigned i=0;ok && i<sizeof(rmid_pin_table)/sizeof(*rmid_pin_table);i++) {
            ok=hash_ok(X4P(rmid_pin_table[i].rva),rmid_pin_table[i].size,rmid_pin_table[i].sha);
            if(!ok) rmid_why=i==0?"pin_main_loop":i==1?"pin_frametick":i==2?"pin_moveworker":i==3?"pin_prepass":"pin_frame_token";
        }
        rmid_pins_checked=ok?1:-1;
    }
    return rmid_pins_checked==1;
}
/* gate.render_midstep(on): before the start (after gate.render_frames); afterwards the same value only. */
static int rmid_configure(int on,int started) {
    if(on!=0 && on!=1) return 0;
    if(started) return rmid_armed==on;
    if(on && !rf_fps) return 0;
    rmid_armed=on;rmid_stage=on?"armed":"off";return 1;
}
/* ---- the site: ff 15 d32 into our pointer slot ---- */
static int32_t rmid_disp_to(const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(X4P(RMID_WAIT_SITE)+6));}
static int rmid_disp_fits(const void *target) {
    intptr_t d=(intptr_t)target-(intptr_t)(X4P(RMID_WAIT_SITE)+6);return d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000;
}
/* 0 original (the import slot), 1 ours, -1 anything else. */
static int rmid_site_state(void) {
    unsigned char now[6];
    if(!read_local(X4P(RMID_WAIT_SITE),now,6) || now[0]!=0xff || now[1]!=0x15) return -1;
    int32_t d;memcpy(&d,now+2,4);
    if(d==rmid_disp_to(X4P(RMID_WAIT_IAT))) return 0;
    if(rmid_page && d==rmid_disp_to(rmid_page)) return 1;
    return -1;
}
/* One 16-byte CAS of the aligned block that holds the displacement (0x12ae897..0x12ae89a lie in 0x12ae890..0x12ae89f). */
static int rmid_site_swap(int32_t expected,int32_t value) {
    unsigned char *block=X4P(((RMID_WAIT_SITE+2)&~15u));const unsigned at=(RMID_WAIT_SITE+2)&15u;DWORD old,ignored;
    if(at+4>16 || !VirtualProtect(block,16,PAGE_EXECUTE_READWRITE,&old)) return 0;
    unsigned __int128 current,desired;memcpy(&current,(const void*)block,16);desired=current;
    int ok=!memcmp((unsigned char*)&current+at,&expected,4);
    if(ok) {memcpy((unsigned char*)&desired+at,&value,4);ok=__sync_val_compare_and_swap((unsigned __int128*)block,current,desired)==current;}
    VirtualProtect(block,16,old,&ignored);FlushInstructionCache(GetCurrentProcess(),block,16);
    return ok;
}
static DWORD WINAPI rmid_wait(HANDLE handle,DWORD ms);
static unsigned char *rmid_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(RMID_WAIT_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            if(rmid_disp_fits(p)) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* Main thread, gate tick, before the first midstep: pins, events, the page, the site. */
static int rmid_install(void) {
    if(rmid_installed) return 1;
    if(rmid_failed) return 0;
    if(GetCurrentThreadId()!=main_thread) return 0;
    if(!rmid_pins()) return rmid_fail(strcmp(rmid_why,"-")?rmid_why:"pins");
    if(rmid_site_state()!=0) return rmid_fail("site");
    if(!rmid_ready_event && !(rmid_ready_event=CreateEventW(NULL,FALSE,FALSE,NULL))) return rmid_fail("event");
    if(!rmid_flipped_event && !(rmid_flipped_event=CreateEventW(NULL,FALSE,FALSE,NULL))) return rmid_fail("event");
    if(!rmid_timer) {   /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION (Windows 10 1803), else an ordinary timer, else millisecond waits */
        rmid_timer=CreateWaitableTimerExW(NULL,NULL,0x00000002u,TIMER_ALL_ACCESS);
        if(!rmid_timer) rmid_timer=CreateWaitableTimerExW(NULL,NULL,0,TIMER_ALL_ACCESS);
    }
    if(!rmid_page && !(rmid_page=rmid_alloc_page())) return rmid_fail("page");
    if(!rmid_fn.flush) rmid_resolve();
    void *target=(void*)rmid_wait;DWORD old,ignored;
    if(!VirtualProtect(rmid_page,4096,PAGE_READWRITE,&old)) return rmid_fail("page");
    memcpy(rmid_page,&target,8);
    if(!VirtualProtect(rmid_page,4096,PAGE_READONLY,&ignored)) return rmid_fail("page");
    InterlockedExchange(&rmid_state,RMID_IDLE);
    InterlockedExchange(&rmid_active,1);
    if(!rmid_site_swap(rmid_disp_to(X4P(RMID_WAIT_IAT)),rmid_disp_to(rmid_page))) {InterlockedExchange(&rmid_active,0);return rmid_fail("site_swap");}
    rmid_installed=1;rmid_restored=0;rmid_stage="installed";return 1;
}
/* Main-thread gate tick: the site still ours, no failure. */
static int rmid_check(void) {
    if(!rmid_installed) return !InterlockedCompareExchange(&rmid_failures,0,0);
    if(InterlockedCompareExchange(&rmid_failures,0,0)) return 0;
    if(rmid_site_state()!=1) return rmid_fail("site_changed");
    return 1;
}
/* Main-thread gate tick: installed once the render-only frames are ready, then checked. */
static int rmid_tick_check(void) {
    if(!rmid_armed) return 1;
    if(!rmid_installed && !rmid_failed && InterlockedCompareExchange(&rf_ready_flag,0,0) && !rmid_install()) return 0;
    return rmid_check();
}
/* finish(): new midsteps end; the site back by CAS (a foreign value stays). A wait in progress finishes its duty. */
static void rmid_restore(void) {
    InterlockedExchange(&rmid_active,0);rmid_deferred=0;
    if(!rmid_installed) return;
    if(rmid_site_state()==1 && rmid_site_swap(rmid_disp_to(rmid_page),rmid_disp_to(X4P(RMID_WAIT_IAT)))) {rmid_installed=0;rmid_restored=1;}
    if(rmid_armed && strcmp(rmid_stage,"failed")) rmid_stage="stopped";
}
/* ---- presents (main thread) ---- */
static void rmid_interval_note(uint64_t us) {
    unsigned bin=(unsigned)(us/RMID_BIN_US);if(bin>RMID_BINS) bin=RMID_BINS;
    ++rmid_hist[bin];++rmid_hist_win[bin];++rmid_interval_n;++rmid_interval_win_n;rmid_interval_sum_us+=us;rmid_interval_win_sum_us+=us;
    if(us>rmid_interval_max_us) rmid_interval_max_us=us;
    if(us>rmid_interval_win_max_us) rmid_interval_win_max_us=us;
}
static uint64_t rmid_last_mid_us;   /* the last ended step's midstep MoveWorker cost (0: none) */
/* The end of a present: a step frame's FrameTick, a render-only frame's, a midstep's draw. */
static void rmid_present_mark(int kind) {
    if(kind<0 || kind>2) return;
    int64_t now=rf_qpc();
    AcquireSRWLockExclusive(&rmid_present_lock);
    ++rmid_presents[kind];++rmid_win_frames;
    if(rmid_last_present) rmid_interval_note(rf_us(now-rmid_last_present));
    rmid_last_present=now;
    ReleaseSRWLockExclusive(&rmid_present_lock);
    if(wsm_armed) {   /* even presenting (lockstep_walk_smooth.h): the step's picture after its FrameTick, the midstep's after its due time */
        const int64_t step=gate_tick_hz?rf_freq()/(int64_t)gate_tick_hz:0,from=kind==RMID_PRESENT_STEP?rmid_step_start:kind==RMID_PRESENT_MID?rmid_present:0;
        volatile LONG64 *lag=kind==RMID_PRESENT_STEP?&wsm_even_step_lag:&wsm_even_mid_lag;
        if(step>0 && from>0 && now>=from && now-from<step) {
            const int64_t was=InterlockedCompareExchange64(lag,0,0);
            InterlockedExchange64(lag,was?was+(now-from-was)/8:now-from);
        }
        if(kind==RMID_PRESENT_STEP) InterlockedExchange64(&wsm_even_step_present,now);
    }
    rpace_present(kind==RMID_PRESENT_MID,now);   /* lockstep_render_display.h: the drawn time this present shows */
}
/* Adaptive: one step's own busy time (us) from its period, the idle holds before the next FrameTick (the pace hold and the
 * relay permit wait) and the midstep's MoveWorker cost in it; the last value and a moving mean (1/4). Main thread. */
static void rmid_busy_note(uint64_t period_us,uint64_t pace_us,uint64_t wait_us,uint64_t mid_us) {
    const uint64_t idle=pace_us+wait_us+mid_us,busy=period_us>idle?period_us-idle:0;
    const uint64_t was=(uint64_t)InterlockedCompareExchange64(&rmid_busy_mean_us,0,0);
    InterlockedExchange64(&rmid_busy_us,(LONG64)busy);
    InterlockedExchange64(&rmid_busy_mean_us,(LONG64)(was?(3*was+busy)/4:busy));
    ++rmid_busy_notes;
}
/* Adaptive: one step period into the last second's window (main thread; the window is gate_tick_hz periods, at most
 * RMID_RATE_MAX); its mean published for the MoveWorker once the window has RMID_RATE_MIN periods. */
static void rmid_window_note(uint64_t period_us,unsigned hz) {
    unsigned size=hz<RMID_RATE_MAX?hz:RMID_RATE_MAX;
    if(!size) return;
    if(size!=rmid_window_size) {rmid_window_n=rmid_window_at=0;rmid_window_sum_us=0;rmid_window_size=size;}   /* the tick rate changed: anew */
    if(rmid_window_n==size) {rmid_window_sum_us-=rmid_window[rmid_window_at];} else ++rmid_window_n;
    rmid_window[rmid_window_at]=period_us;rmid_window_sum_us+=period_us;rmid_window_at=(rmid_window_at+1)%size;
    InterlockedExchange64(&rmid_window_mean_us,rmid_window_n>=RMID_RATE_MIN?(LONG64)(rmid_window_sum_us/rmid_window_n):0);
}
/* Adaptive (pure): 1 when the midstep frame is drawn, else 0 and *why: "behind" while the last second's mean step period is
 * more than RMID_BEHIND_PCT slower than the tick's rate (period * (100 - pct) > tick * 100: below 28.5 steps per second at
 * 30 Hz), "budget" when the last step's busy time alone is over RMID_STALL_PCT of the tick (41.7 ms at 30 Hz: a stall
 * step). No tick or no data: 1. */
static int rmid_fits(uint64_t busy_us,uint64_t tick_us,uint64_t window_mean_us,const char **why) {
    if(!tick_us) return 1;
    if(window_mean_us && window_mean_us*(100-RMID_BEHIND_PCT)>tick_us*100) {*why="behind";return 0;}
    if(busy_us*100>tick_us*RMID_STALL_PCT) {*why="budget";return 0;}
    return 1;
}
/* The same with the pacing (lockstep_render_frames.h; pure). 'classic': rmid_fits. 'even': while the session is behind the
 * midstep is still drawn on a PC that is not the one holding it back: its own work for a step (busy_us: the larger of the
 * last step's and the moving mean, without the pace hold, the permit wait and the midstep), the midstep's cost (mid_us; none
 * measured: RMID_COST_US) and RMID_MARGIN_US together within RMID_SLACK_PCT of the session's step period. Such a PC waits
 * for the others' inputs that long each step, so the midstep's MoveWorker time comes out of its wait and its report still
 * leaves before the slow PC's: the session's rate is the slow PC's as before (*why "slack", counted). The PC that holds the
 * session back keeps its rule: behind. 'frames': drawn while behind whatever the cost (a measurement), stall steps apart.
 * 'front' (an option, not the gate's pacing): 'even' plus a rule for the window in front. Found 4 Dec in the user's own
 * test of 'even' (two clients on one PC, 14 to 29 steps a second: the frame rate was poor): the user's
 * window was the slightly slower client of the two and drew one picture per step, 14 to 22 a second, while the window
 * nobody looked at had the slack and drew two. With 'front' the window in front draws the midstep on the PC that holds the
 * session back too, while its cost stays within RMID_FRONT_PCT of the session's step period (*why "front", counted); a
 * window that is not in front does not pay for a picture nobody sees. Why it is not the gate's pacing: the midstep's slot
 * 10 runs on the MoveWorker inside the step, so on the PC that sets the session's rate every such picture is step time:
 * measured 4 Dec in the far-apart battle (2 clients, 150 ms): 14.25 -> 13.32 steps a second (-6.5%) for 21 and 15 -> 26.6
 * and 26.3 pictures a second. The step rate comes first; 'front' stays for the measurements that may change that. */
#define RMID_SLACK_PCT 85u
#define RMID_FRONT_PCT 8u
#define RMID_COST_US 3000u
static int rmid_fits_paced(uint64_t busy_us,uint64_t tick_us,uint64_t window_mean_us,uint64_t mid_us,int pacing,const char **why) {
    if(pacing==RF_PACING_CLASSIC || !tick_us) return rmid_fits(busy_us,tick_us,window_mean_us,why);
    const int behind=window_mean_us && window_mean_us*(100-RMID_BEHIND_PCT)>tick_us*100;
    if(!behind) return rmid_fits(busy_us,tick_us,window_mean_us,why);
    if(pacing==RF_PACING_FRAMES) {
        if(busy_us>tick_us*RF_PERIOD_TICKS) {*why="budget";return 0;}
        *why="frames";return 1;
    }
    const uint64_t cost=mid_us?mid_us:RMID_COST_US;
    if(busy_us && (busy_us+cost+RMID_MARGIN_US)*100<=window_mean_us*RMID_SLACK_PCT) {*why="slack";return 1;}
    if(pacing==RF_PACING_FRONT && busy_us && busy_us<=tick_us*RF_PERIOD_TICKS && cost*100<=window_mean_us*RMID_FRONT_PCT) {*why="front";return 1;}
    *why="behind";return 0;
}
/* The pacing a window's midstep goes by (pure): 'front' is the window in front; with it a window that is not in front (the
 * player looks elsewhere; on one PC with two clients, the client nobody plays) draws no midstep at all while the session
 * is behind ('classic's rule): its picture is not seen, and its preparation and draw would take the processor from the
 * window in front on the same PC. Every other pacing as it is ('even': the slack rule in front or not). */
static int rmid_pacing_for(int pacing,int focused) {return pacing==RF_PACING_FRONT && !focused?RF_PACING_CLASSIC:pacing;}
/* The display clock's unit (rdisp_unit) after one more step period: a moving mean (1/4), a period never under the tick. Pure. */
static int64_t rmid_unit_next(int64_t was,int64_t period,int64_t tick) {
    if(tick<=0 || period<=0) return was;
    if(period<tick) period=tick;
    return was>0?(3*was+period)/4:period;
}
/* The step's FrameTick is about to run (main thread, gate_step, after the pace hold). */
static void rmid_step_begin(int64_t at) {
    rmid_step_start=at;
    const unsigned phases=rmid_phases(),ended=(unsigned)(rmid_step_index%phases);   /* the phase of the step that ends here */
    ++rmid_step_index;
    AcquireSRWLockExclusive(&rmid_present_lock);++rmid_win_steps;ReleaseSRWLockExclusive(&rmid_present_lock);
    const uint64_t mid_us=(uint64_t)InterlockedExchange64(&rmid_step_mid_us,0);   /* the last step's midstep (0: none) */
    rmid_last_mid_us=mid_us;   /* the dynamic rate's load (lockstep_tick_rate.h trate_load_note) */
    if(rmid_last_step_start) {
        const int64_t period=at-rmid_last_step_start;
        uint64_t us=rf_us(period);rmid_step_period_sum_us+=us;++rmid_step_period_n;
        if(us>rmid_step_period_max_us) rmid_step_period_max_us=us;
        /* a stall (a pause, a load, a join) is not a period: up to twice the tick */
        const int64_t tick=gate_tick_hz?rf_freq()/(int64_t)gate_tick_hz:0,was=InterlockedCompareExchange64(&rmid_period,0,0);
        if(tick>0 && period>0 && period<(rf_pacing==RF_PACING_CLASSIC?2:RF_PERIOD_TICKS)*tick) {
            InterlockedExchange64(&rmid_period,was?(15*was+period)/16:period);
            if(phases>1) {
                rmid_period_ph[ended]=rmid_period_ph[ended]?(3*rmid_period_ph[ended]+period)/4:period;
                rmid_unit_ph[ended]=rmid_unit_next(rmid_unit_ph[ended],period,tick);
            } else InterlockedExchange64(&rmid_unit,rmid_unit_next(InterlockedCompareExchange64(&rmid_unit,0,0),period,tick));
            /* adaptive: the last second's step rate, and the last step's own work (without the idle holds before this
             * FrameTick and without its midstep) */
            rmid_window_note(us,gate_tick_hz);
            rmid_busy_note(us,gate_pace_us,ft_wait,mid_us);
        }
    }
    if(phases>1) {   /* the step that begins: its own phase; the gap after it: the next one */
        const unsigned now=(unsigned)(rmid_step_index%phases),next=(unsigned)((rmid_step_index+1)%phases);
        if(rmid_unit_ph[now]>0) InterlockedExchange64(&rmid_unit,rmid_unit_ph[now]);
        InterlockedExchange64(&rmid_period_cur,rmid_period_ph[now]);InterlockedExchange64(&rmid_unit_gap,rmid_unit_ph[next]);
    } else {InterlockedExchange64(&rmid_period_cur,0);InterlockedExchange64(&rmid_unit_gap,0);}
    rmid_last_step_start=at;
}
static uint64_t rmid_percentile(const uint64_t *hist,uint64_t n,unsigned per_mille) {
    if(!n) return 0;
    uint64_t want=(n*per_mille+999)/1000,seen=0;
    for(unsigned i=0;i<=RMID_BINS;i++) {seen+=hist[i];if(seen>=want) return (uint64_t)(i+1)*RMID_BIN_US;}
    return (uint64_t)(RMID_BINS+1)*RMID_BIN_US;
}
/* Since the last call (win_) and since the start; the window resets. */
static int rmid_present_status(char *out,size_t capacity) {
    AcquireSRWLockExclusive(&rmid_present_lock);
    const uint64_t steps=rf_steps?rf_steps:rmid_step_period_n+1;
    int n=snprintf(out,capacity,
        "steps=%llu presents=%llu/%llu/%llu per_step_x100=%llu p50_us=%llu p90_us=%llu p99_us=%llu max_us=%llu mean_us=%llu "
        "win_n=%llu win_per_step_x100=%llu win_p50_us=%llu win_p90_us=%llu win_p99_us=%llu win_max_us=%llu win_mean_us=%llu "
        "step_mean_us=%llu step_max_us=%llu",
        (unsigned long long)steps,(unsigned long long)rmid_presents[0],(unsigned long long)rmid_presents[1],(unsigned long long)rmid_presents[2],
        (unsigned long long)(steps?(rmid_presents[0]+rmid_presents[1]+rmid_presents[2])*100/steps:0),
        (unsigned long long)rmid_percentile(rmid_hist,rmid_interval_n,500),(unsigned long long)rmid_percentile(rmid_hist,rmid_interval_n,900),
        (unsigned long long)rmid_percentile(rmid_hist,rmid_interval_n,990),(unsigned long long)rmid_interval_max_us,
        (unsigned long long)(rmid_interval_n?rmid_interval_sum_us/rmid_interval_n:0),
        (unsigned long long)rmid_interval_win_n,(unsigned long long)(rmid_win_steps?rmid_win_frames*100/rmid_win_steps:0),
        (unsigned long long)rmid_percentile(rmid_hist_win,rmid_interval_win_n,500),(unsigned long long)rmid_percentile(rmid_hist_win,rmid_interval_win_n,900),
        (unsigned long long)rmid_percentile(rmid_hist_win,rmid_interval_win_n,990),(unsigned long long)rmid_interval_win_max_us,
        (unsigned long long)(rmid_interval_win_n?rmid_interval_win_sum_us/rmid_interval_win_n:0),
        (unsigned long long)(rmid_step_period_n?rmid_step_period_sum_us/rmid_step_period_n:0),(unsigned long long)rmid_step_period_max_us);
    memset(rmid_hist_win,0,sizeof(rmid_hist_win));rmid_interval_win_n=rmid_interval_win_sum_us=rmid_interval_win_max_us=0;rmid_win_steps=rmid_win_frames=0;
    ReleaseSRWLockExclusive(&rmid_present_lock);
    return n>0 && (size_t)n<capacity?n:0;
}
/* ---- the conditions X4 draws under ---- */
static unsigned char rmid_byte(unsigned rva) {unsigned char b=0;read_local(X4P(rva),&b,1);return b;}
static unsigned char *rmid_frame_object(void) {unsigned char *f=NULL;read_local(X4P(RMID_FRAME),&f,8);return f;}
/* 1 when X4 would draw this frame the way the midstep replays: rendering on, no graphics change pending, a MoveWorker. */
static int rmid_gfx_ok(unsigned char *frame) {
    uint32_t flags=0;unsigned char render=0;void *worker=NULL;
    return frame && read_local(frame+RMID_FRAME_RENDER,&render,1) && render && read_local(X4P(RMID_GFX_FLAGS),&flags,4) &&
        !(flags&RMID_GFX_PENDING) && read_local(X4P(RMID_MOVEWORKER),&worker,8) && worker;
}
/* Streamline's state (its bytes 0, 3, 4, 5 for the status) or NULL. */
static unsigned char rmid_sl_bytes[4];
static unsigned char *rmid_streamline(void) {
    unsigned char *helper=NULL,*inner=NULL;
    if(!read_local(X4P(RMID_STREAMLINE),&helper,8) || !helper || !read_local(helper+0x30,&inner,8) || !inner) return NULL;
    unsigned char b[6]={0};if(!read_local(inner,b,6)) return NULL;
    rmid_sl_bytes[0]=b[0];rmid_sl_bytes[1]=b[3];rmid_sl_bytes[2]=b[4];rmid_sl_bytes[3]=b[5];
    return inner;
}
/* FrameTick's Reflex sleep and DLSS-G paths (state bytes 0, 4 and 3) or AMD frame generation: no midstep frame. Streamline
 * merely on (byte 0) is fine: the midstep's draw takes a new frame token first, as FrameTick does. */
static int rmid_streamline_on(void) {
    unsigned char *inner=rmid_streamline(),*fg=NULL,gen=0;
    if(inner && rmid_sl_bytes[0] && rmid_sl_bytes[1] && rmid_sl_bytes[2]) return 1;
    return read_local(X4P(RMID_FRAMEGEN),&fg,8) && fg && read_local(fg+RMID_FRAMEGEN_ON,&gen,1) && gen;
}
/* FrameTick's start (0xfa2d9b..0xfa2de9) for the midstep's frame: with Streamline on, a new frame token
 * (slGetNewFrameToken(state+0x38, NULL); an error is only counted, as FrameTick only logs it), the token's first virtual
 * as X4 calls it, and the byte +0x1060 that has RenderView tag this frame's resources. Main thread. */
static uint64_t rmid_tokens,rmid_token_errors;
static void rmid_frame_token(void) {
    unsigned char *inner=rmid_streamline();
    if(!inner || !rmid_sl_bytes[0]) return;
    typedef int (*new_token_fn)(void*,const void*);
    new_token_fn fn=NULL;
    if(!read_local(X4P(RMID_SL_NEW_TOKEN),&fn,8) || !fn) {++rmid_token_errors;return;}
    if(fn(inner+RMID_SL_TOKEN,NULL)) ++rmid_token_errors;
    void *token=*(void**)(inner+RMID_SL_TOKEN);
    if(token) {void (**vt)(void*)=*(void(***)(void*))token;if(vt && vt[0]) vt[0](token);}
    inner[RMID_SL_FRAME]=1;++rmid_tokens;
}
static int rmid_throttled(void) {return rmid_byte(RMID_THROTTLE) && (!rmid_byte(RMID_APP_ACTIVE) || rmid_byte(RMID_SUSPENDED));}
/* ---- MoveWorker side (path_release, after the pathing join) ---- */
static int rmid_skip_why(const char *why,uint64_t *counter) {rmid_skip=why;++*counter;return 0;}
static int rmid_due_plan(int64_t now) {
    const int64_t step=gate_tick_hz?rf_freq()/(int64_t)gate_tick_hz:0,interval=rf_interval>0?rf_interval:step/2;
    if(step<=0 || !rmid_step_start) return 0;
    /* Half way to the next step's picture: the steps' measured period when it is longer than the tick (a busy scene runs
     * below the tick rate), never less than one frame interval after the step's. */
    const int64_t own=InterlockedCompareExchange64(&rmid_period_cur,0,0);   /* this step's phase of the pass stride, when kept */
    const int64_t period=own>0?own:InterlockedCompareExchange64(&rmid_period,0,0),half=period>step?period/2:step/2;
    int64_t offset=half,next=rmid_step_start+(period>step?period:step),anchor=rmid_step_start;
    if(rf_pacing!=RF_PACING_CLASSIC) {
        /* 'even' (lockstep_render_frames.h). The next picture: when this step's own work is expected to end early enough
         * for a render-only frame before the next step is due (the planner's rule, with the steps on time), the next
         * FrameTick is that frame, at the end of the step's work, and the hole to fill is the step's work alone: its
         * middle. The anchor: the picture this frame continues (step N's, issued reads N for the call) was first shown by
         * the previous gap's first render-only frame when there was one (rf_gap_first: the render-only frames' own
         * anchor), else by this step's FrameTick. One anchor for every extra frame of a step: the drawn time never runs
         * back between a gap's last frame and the midstep (it did with both kinds in one step: the midstep counted from
         * the FrameTick, up to a whole gap later than the gap's frames). */
        const int64_t busy=(int64_t)InterlockedCompareExchange64(&rmid_busy_mean_us,0,0)*rf_freq()/1000000;
        const int64_t margin=(int64_t)RF_MARGIN_US*rf_freq()/1000000;
        if(busy>0 && rf_estimate>0 && busy+(rmid_estimate>0?rmid_estimate:0)+rf_estimate+margin<=(period>step?period:step)) {
            offset=busy/2;next=rmid_step_start+busy;++rmid_due_gap;
        }
        if(rf_last_gap && rf_gap_first>0 && rf_gap_first<rmid_step_start && rmid_step_start-rf_gap_first<2*rdisp_unit(step)) {anchor=rf_gap_first;++rmid_anchor_gap;}
    }
    int64_t due=rmid_step_start+(offset>interval?offset:interval),ready=now+(rmid_estimate?rmid_estimate:rf_freq()/500);
    if(due<ready) due=ready;
    if(due>next-interval/2) return 0;   /* too close to the next picture */
    InterlockedExchange(&wsm_even_shift_us,0);
    if(wsm_armed && wsm_mode!=WSM_OFF && offset==half) {   /* even presenting (lockstep_walk_smooth_clock.h wsm_mid_due): not in a short step's gap */
        /* The anchor: the step's picture as presented (this step's FrameTick drew it), else the FrameTick's start plus that
         * picture's measured lag. The hold: at most half a display refresh (the latency it adds), half a frame interval
         * without a known refresh. */
        const int64_t seen=InterlockedCompareExchange64(&wsm_even_step_present,0,0),lag_s=InterlockedCompareExchange64(&wsm_even_step_lag,0,0);
        const int64_t anchor=seen>=rmid_step_start?seen:rmid_step_start+lag_s,lag_m=InterlockedCompareExchange64(&wsm_even_mid_lag,0,0);
        const int64_t cap=rf_refresh>=RF_REFRESH_MIN?rf_freq()/(2*(int64_t)rf_refresh):interval/2;
        int64_t shift=0;const int64_t held=wsm_mid_due(due,anchor,half,lag_m,cap,&shift);
        ++wsm_even_plans;
        if(shift>0) {
            if(held>next-interval/2) ++wsm_even_capped;   /* too close to the next picture: as planned */
            else {
                const uint64_t us=rf_us(shift);
                ++wsm_even_held;wsm_even_sum_us+=us;if(us>wsm_even_max_us) wsm_even_max_us=us;
                InterlockedExchange(&wsm_even_shift_us,(LONG)us);
                if(wsm_mode==WSM_ON) due=held;
            }
        }
    }
    rmid_due=due;
    double s=(double)(due-anchor)/(double)rdisp_unit(step);   /* lockstep_render_display.h: the tick, or the steps' period below the tick rate */
    rmid_s=s<0?0:s>1?1:s;rmid_present=due;
    return 1;
}
static void rmid_render_slot10(void) {
    unsigned char *table=*(unsigned char**)(X4P(TABLE_RVA));void *slot=table?((void**)table)[RF_RENDER_SLOT]:NULL;
    if(!slot) return;
    memset(X4P(RMID_SCRATCH),0,RMID_SCRATCH_BYTES);
    unsigned char *universe=*(unsigned char**)(X4P(RMID_UNIVERSE));rmid_cameras=0;
    if(universe) {
        uint64_t count=*(uint64_t*)(universe+RMID_CAMERA_COUNT);
        unsigned char **at=(unsigned char**)(universe+RMID_CAMERAS),**end=(unsigned char**)(universe+(count+0x58)*8);
        for(;at<end && rmid_cameras<RMID_CAMERAS_MAX;++at,++rmid_cameras) rmid_fn.prepass(*at);
    }
    rmid_ptr_fn move=(rmid_ptr_fn)(*(void***)slot)[1];
    move(slot);
}
/* Called at the end of path_release (MoveWorker) for every admitted step with serial pathing. */
static void rmid_after_join(void) {
    if(!InterlockedCompareExchange(&rmid_active,0,0) || GetCurrentThreadId()!=ui_thread || !stats.active) return;
    if(rmid_tick==stats.issued) {rmid_skip="once";return;}
    rmid_tick=stats.issued;++rmid_steps;
    if(!InterlockedCompareExchange(&rf_ready_flag,0,0) || boot_phase!=3) {rmid_skip_why("ready",&rmid_skip_ready);return;}
    if(join_catching_up()) {rmid_skip_why("join",&rmid_skip_join);return;}
    if(rmid_streamline_on()) {rmid_skip_why("streamline",&rmid_skip_streamline);return;}
    if(rmid_throttled()) {rmid_skip_why("throttle",&rmid_skip_throttle);return;}
    if(!rmid_gfx_ok(rmid_frame_object())) {rmid_skip_why("gfx",&rmid_skip_gfx);return;}
    {   /* adaptive: unless the game is clearly behind (the last second's step rate) or the last step was a stall */
        const char *why="-";
        const uint64_t tick_us=gate_tick_hz?1000000u/gate_tick_hz:0,busy=(uint64_t)InterlockedCompareExchange64(&rmid_busy_us,0,0);
        rmid_predict_us=busy?busy+(rmid_estimate>0?rf_us(rmid_estimate):0)+RMID_MARGIN_US:0;   /* the room it would need (the row) */
        const uint64_t busy_mean=(uint64_t)InterlockedCompareExchange64(&rmid_busy_mean_us,0,0);
        if(!rmid_fits_paced(rf_pacing==RF_PACING_CLASSIC || busy>busy_mean?busy:busy_mean,tick_us,(uint64_t)InterlockedCompareExchange64(&rmid_window_mean_us,0,0),
                            rmid_estimate>0?rf_us(rmid_estimate):0,rmid_pacing_for(rf_pacing,(int)rf_focused),&why)) {
            rmid_skip_why(why,!strcmp(why,"behind")?&rmid_skip_behind:&rmid_skip_budget);return;
        }
        if(!strcmp(why,"slack")) ++rmid_slack_frames;else if(!strcmp(why,"frames")) ++rmid_behind_frames;else if(!strcmp(why,"front")) ++rmid_front_frames;
    }
    if(rf_pass_running()) {rmid_skip_why("pass",&rf_pass_live);return;}   /* never beside a running pass (lockstep_render_frames.h) */
    const int64_t begin=rf_qpc();
    if(!rmid_due_plan(begin)) {rmid_skip_why("late",&rmid_skip_late);return;}
    if(InterlockedCompareExchange(&rmid_state,RMID_RENDER,RMID_PARKED)!=RMID_PARKED) {rmid_skip_why("main_busy",&rmid_skip_busy);return;}
    /* The main thread is parked in rmid_wait and stays there until FLIPPED: only this thread runs gate code. */
    int64_t slot_begin=0,slot_end=0;
    __try {
        --stats.issued;
        InterlockedExchange(&rf_frame_open,1);InterlockedExchange(&rmid_open,1);
        slot_begin=rf_qpc();
        rmid_render_slot10();
        slot_end=rf_qpc();
    } __finally {
        InterlockedExchange(&rmid_open,0);InterlockedExchange(&rf_frame_open,0);
        ++stats.issued;
        ResetEvent(rmid_flipped_event);
        InterlockedExchange(&rmid_state,RMID_READY);SetEvent(rmid_ready_event);
    }
    const int64_t parked=rf_qpc();
    DWORD waited=WaitForSingleObject(rmid_flipped_event,RMID_FLIP_MS);
    const int64_t end=rf_qpc();
    if(waited!=WAIT_OBJECT_0) {rmid_fail("flip_timeout");finish(RMID_STOP_REASON);return;}
    ++rmid_frames;rmid_s_last=rmid_s;rmid_s_sum+=rmid_s;
    rmid_slot10_us=rf_us(slot_end-slot_begin);rmid_slot10_sum_us+=rmid_slot10_us;
    rmid_park_us=rf_us(end-parked);rmid_park_sum_us+=rmid_park_us;if(rmid_park_us>rmid_park_max_us) rmid_park_max_us=rmid_park_us;
    rmid_mw_us=rf_us(end-begin);rmid_mw_sum_us+=rmid_mw_us;if(rmid_mw_us>rmid_mw_max_us) rmid_mw_max_us=rmid_mw_us;
    InterlockedExchange64(&rmid_step_mid_us,(LONG64)rmid_mw_us);   /* the step's busy note leaves it out (rmid_busy_note) */
    rmid_estimate=rmid_estimate?(7*rmid_estimate+(end-begin))/8:(end-begin);
    rmid_skip="-";rmid_stage="running";
}
/* ---- main thread side ---- */
/* FrameTick's part 3 for the midstep's lists, with the MoveWorker parked. */
static void rmid_flip(void) {
    const int64_t t0=rf_qpc();
    unsigned char *frame=rmid_frame_object();
    if(frame) *(uint32_t*)(frame+RMID_FRAME_FLAG)=0;
    if(rmid_gfx_ok(frame)) {
        rmid_fn.flush();
        int32_t index=*(volatile int32_t*)(X4P(RMID_LIST_INDEX));
        rmid_fn.reset(X4P(RMID_LISTS)+(int64_t)index*RMID_LISTS_STRIDE);
        *(volatile int32_t*)(X4P(RMID_LIST_INDEX))=index^1;
        rmid_draw_pending=1;++rmid_flips;
    } else {   /* X4 would not draw now: the midstep's lists go (the MoveWorker is parked, its slot 10 writes this half next) */
        int32_t index=*(volatile int32_t*)(X4P(RMID_LIST_INDEX));
        rmid_fn.reset(X4P(RMID_LISTS)+(int64_t)(index^1)*RMID_LISTS_STRIDE);
        ++rmid_cancels;
    }
    unsigned char *video=NULL;
    if(read_local(X4P(RMID_VIDEO),&video,8) && video) rmid_fn.destroy(*(void**)(video+RMID_VIDEO_QUEUE));
    rmid_flip_us=rf_us(rf_qpc()-t0);rmid_flip_sum_us+=rmid_flip_us;
}
/* FrameTick's part 6 for the midstep's lists, beside the step. */
static void rmid_draw(void) {
    rmid_draw_pending=0;rmid_deferred=0;
    unsigned char *frame=rmid_frame_object();
    if(!frame || !rmid_gfx_ok(frame)) {++rmid_cancels;return;}
    const int64_t t0=rf_qpc();
    if(t0>rmid_due) {uint64_t late=rf_us(t0-rmid_due);++rmid_draw_late;if(late>rmid_draw_late_us_max) rmid_draw_late_us_max=late;}
    if(rf_fps) rf_last_start=t0;   /* the render-only frames' planner: the next frame no earlier than one interval after this one */
    rmid_frame_token();
    rmid_fn.begin();
    unsigned char drawn=rmid_fn.draw(frame,1);
    rmid_fn.present(frame,drawn,0);
    ++*(uint32_t*)(frame+RMID_FRAME_COUNT);   /* X4's own frame count (its fps figure) */
    rmid_present_mark(RMID_PRESENT_MID);++rmid_draws;
    rmid_draw_us=rf_us(rf_qpc()-t0);rmid_draw_sum_us+=rmid_draw_us;
}
/* A picture left by rmid_wait when its step ended first (main thread: the gate's waits, force 0; before a FrameTick, 1). */
static void rmid_draw_due(int force) {
    if(!rmid_deferred || GetCurrentThreadId()!=main_thread) return;
    const int early=rf_qpc()<rmid_due;
    if(early && !force) return;
    if(early) ++rmid_deferred_forced;
    rmid_draw();++rmid_deferred_draws;
    InterlockedCompareExchange(&rmid_state,RMID_IDLE,RMID_DRAWING);
}
/* The draw's due time on a high-resolution waitable timer (a millisecond wait wakes up to 2 ms late), else 0. */
static HANDLE rmid_timer_at(int64_t at) {
    if(!rmid_timer) return NULL;
    int64_t left=at-rf_qpc();if(left<0) left=0;
    LARGE_INTEGER due;due.QuadPart=-(LONGLONG)((left*10000000+rf_freq()-1)/rf_freq());if(!due.QuadPart) due.QuadPart=-1;   /* rounded up: never before due */
    return SetWaitableTimer(rmid_timer,&due,0,NULL,NULL,FALSE)?rmid_timer:NULL;
}
static DWORD rmid_ms_until(int64_t at,DWORD cap) {
    int64_t left=at-rf_qpc();if(left<=0) return 0;
    uint64_t ms=(rf_us(left)+999)/1000;return ms<cap?(DWORD)ms:cap;
}
/* The main loop's wait (0x12ae895): X4's wait on g_semSimDone with the midstep's lists as a second event. The state is
 * the truth; the ready event only wakes this thread (a wake with nothing to do waits again). */
static DWORD WINAPI rmid_wait(HANDLE handle,DWORD ms) {
    HANDLE done=*(HANDLE*)(X4P(RMID_SEM_DONE));
    if(GetCurrentThreadId()==main_thread) {
        mt_teardown_watch();   /* a world teardown inside a frame with held passes (lockstep_mass_traffic.h) */
        rc_teardown_watch();   /* and the region camera's stand-ins off before X4 frees the world (lockstep_region_camera.h) */
        leave_watch();         /* and the gate's next frame stops it (lockstep_leave.h) */
    }
    if(handle!=done || GetCurrentThreadId()!=main_thread || !rmid_ready_event) {++rmid_wait_foreign;return WaitForSingleObject(handle,ms);}
    ++rmid_waits;
    const ULONGLONG entered=GetTickCount64();
    InterlockedCompareExchange(&rmid_state,RMID_PARKED,RMID_IDLE);
    for(;;) {
        LONG state=InterlockedCompareExchange(&rmid_state,0,0);
        if(state==RMID_RENDER) {   /* the MoveWorker is drawing: its lists come next (g_semSimDone cannot) */
            if(WaitForSingleObject(rmid_ready_event,RMID_FLIP_MS)!=WAIT_OBJECT_0 && InterlockedCompareExchange(&rmid_state,0,0)==RMID_RENDER) {
                rmid_fail("ready_timeout");return WAIT_TIMEOUT;   /* the MoveWorker's flip wait ends in stop 241 */
            }
            continue;
        }
        if(state==RMID_READY) {
            ++rmid_wait_ready;rmid_flip();
            InterlockedExchange(&rmid_state,rmid_draw_pending?RMID_DRAWING:RMID_IDLE);SetEvent(rmid_flipped_event);
            continue;
        }
        if(state==RMID_DRAWING) {
            DWORD wait=rmid_ms_until(rmid_due,ms);
            HANDLE timer=wait && wait<ms?rmid_timer_at(rmid_due):NULL,with_timer[2]={handle,timer};
            DWORD got=!wait?WAIT_TIMEOUT:timer?WaitForMultipleObjects(2,with_timer,FALSE,wait+1):WaitForSingleObject(handle,wait);
            if(got==WAIT_OBJECT_0+1) got=WAIT_TIMEOUT;   /* the timer: due */
            if(got==WAIT_OBJECT_0) {   /* the step ended first: the gate's work for it starts now, the picture is drawn at its due time by the gate's waits (rmid_draw_due) */
                if(rf_qpc()>=rmid_due) {rmid_draw();InterlockedExchange(&rmid_state,RMID_IDLE);}
                else rmid_deferred=1;   /* the state stays DRAWING until then */
                ++rmid_early_done;++rmid_wait_done;return WAIT_OBJECT_0;
            }
            if(got!=WAIT_TIMEOUT) {rmid_draw_pending=0;InterlockedExchange(&rmid_state,RMID_IDLE);return got;}
            if(rf_qpc()<rmid_due) {++rmid_wait_timeout;return WAIT_TIMEOUT;}   /* pump the messages, come back */
            rmid_draw();InterlockedExchange(&rmid_state,RMID_IDLE);return WAIT_TIMEOUT;
        }
        /* PARKED (IDLE once the module stopped): X4's wait, the lists as a second event. */
        if(state==RMID_IDLE) {
            if(!InterlockedCompareExchange(&rmid_active,0,0)) return WaitForSingleObject(handle,ms);
            InterlockedCompareExchange(&rmid_state,RMID_PARKED,RMID_IDLE);continue;
        }
        ULONGLONG spent=GetTickCount64()-entered;DWORD wait=ms==INFINITE?INFINITE:spent>=ms?0:ms-(DWORD)spent;
        HANDLE both[2]={handle,rmid_ready_event};
        DWORD got=WaitForMultipleObjects(2,both,FALSE,wait);
        if(got==WAIT_OBJECT_0) {
            if(InterlockedCompareExchange(&rmid_state,RMID_IDLE,RMID_PARKED)!=RMID_PARKED) rmid_fail("done_while_drawing");
            ++rmid_wait_done;return WAIT_OBJECT_0;
        }
        if(got==WAIT_OBJECT_0+1) continue;   /* look at the state */
        if(got==WAIT_TIMEOUT) {
            if(InterlockedCompareExchange(&rmid_state,RMID_IDLE,RMID_PARKED)==RMID_PARKED) {++rmid_wait_timeout;return WAIT_TIMEOUT;}
            continue;   /* taken by the MoveWorker meanwhile: its lists come next */
        }
        InterlockedCompareExchange(&rmid_state,RMID_IDLE,RMID_PARKED);
        return got;   /* WAIT_FAILED or abandoned: as X4's own wait would */
    }
}
static int rmid_status(char *out,size_t capacity) {
    const uint64_t frames=rmid_frames?rmid_frames:1;
    int n=snprintf(out,capacity,
        "armed=%d installed=%d stage=%s why=%s skip=%s steps=%llu frames=%llu draws=%llu flips=%llu cancels=%llu "
        "skips=ready:%llu/join:%llu/busy:%llu/streamline:%llu/throttle:%llu/gfx:%llu/late:%llu "
        "s_last_x1000=%lld s_mean_x1000=%lld mw_us=%llu mw_mean_us=%llu mw_max_us=%llu slot10_us=%llu slot10_mean_us=%llu "
        "park_us=%llu park_mean_us=%llu park_max_us=%llu flip_us=%llu flip_mean_us=%llu draw_us=%llu draw_mean_us=%llu "
        "draw_late=%llu draw_late_max_us=%llu early_done=%llu cameras=%u waits=%llu ready=%llu done=%llu timeouts=%llu foreign=%llu "
        "sl=%u%u%u%u tokens=%llu token_errors=%llu "
        "failures=%ld restored=%d budget_skips=%llu behind_skips=%llu busy_us=%llu busy_mean_us=%llu predict_us=%llu busy_notes=%llu rate_x100=%llu window_n=%u "
        "slack_frames=%llu behind_frames=%llu due_gap=%llu anchor_gap=%llu unit_us=%llu front_frames=%llu deferred=%llu/%llu phases=%u period_ph_us=%llu/%llu",
        rmid_armed,rmid_installed,rmid_stage,rmid_why,rmid_skip,(unsigned long long)rmid_steps,(unsigned long long)rmid_frames,
        (unsigned long long)rmid_draws,(unsigned long long)rmid_flips,(unsigned long long)rmid_cancels,
        (unsigned long long)rmid_skip_ready,(unsigned long long)rmid_skip_join,(unsigned long long)rmid_skip_busy,(unsigned long long)rmid_skip_streamline,
        (unsigned long long)rmid_skip_throttle,(unsigned long long)rmid_skip_gfx,(unsigned long long)rmid_skip_late,
        (long long)(rmid_s_last*1000.0),(long long)(rmid_s_sum*1000.0/(double)frames),
        (unsigned long long)rmid_mw_us,(unsigned long long)(rmid_mw_sum_us/frames),(unsigned long long)rmid_mw_max_us,
        (unsigned long long)rmid_slot10_us,(unsigned long long)(rmid_slot10_sum_us/frames),
        (unsigned long long)rmid_park_us,(unsigned long long)(rmid_park_sum_us/frames),(unsigned long long)rmid_park_max_us,
        (unsigned long long)rmid_flip_us,(unsigned long long)(rmid_flips?rmid_flip_sum_us/rmid_flips:0),
        (unsigned long long)rmid_draw_us,(unsigned long long)(rmid_draws?rmid_draw_sum_us/rmid_draws:0),
        (unsigned long long)rmid_draw_late,(unsigned long long)rmid_draw_late_us_max,(unsigned long long)rmid_early_done,rmid_cameras,
        (unsigned long long)rmid_waits,(unsigned long long)rmid_wait_ready,(unsigned long long)rmid_wait_done,(unsigned long long)rmid_wait_timeout,
        (unsigned long long)rmid_wait_foreign,rmid_sl_bytes[0]!=0,rmid_sl_bytes[1]!=0,rmid_sl_bytes[2]!=0,rmid_sl_bytes[3]!=0,
        (unsigned long long)rmid_tokens,(unsigned long long)rmid_token_errors,(long)rmid_failures,rmid_restored,
        (unsigned long long)rmid_skip_budget,(unsigned long long)rmid_skip_behind,(unsigned long long)InterlockedCompareExchange64(&rmid_busy_us,0,0),
        (unsigned long long)InterlockedCompareExchange64(&rmid_busy_mean_us,0,0),(unsigned long long)rmid_predict_us,(unsigned long long)rmid_busy_notes,
        (unsigned long long)(InterlockedCompareExchange64(&rmid_window_mean_us,0,0)>0?100000000ull/(uint64_t)InterlockedCompareExchange64(&rmid_window_mean_us,0,0):0),rmid_window_n,
        (unsigned long long)rmid_slack_frames,(unsigned long long)rmid_behind_frames,(unsigned long long)rmid_due_gap,(unsigned long long)rmid_anchor_gap,
        (unsigned long long)rf_us(InterlockedCompareExchange64(&rmid_unit,0,0)),(unsigned long long)rmid_front_frames,
        (unsigned long long)rmid_deferred_draws,(unsigned long long)rmid_deferred_forced,rmid_phases(),
        (unsigned long long)rf_us(rmid_period_ph[0]),(unsigned long long)rf_us(rmid_period_ph[1]));
    (void)rmid_skip_off;
    return n>0 && (size_t)n<capacity?n:0;
}
