/* Render-only frames, DEFAULT OFF (native_gate_render_fps = N, stop reason 182; Windows gate,
 * protocols 4 and 5). The simulation keeps its fixed step (native_gate_tick_hz: dt = 1/hz, one
 * step per admitted frame, paced to real time); between two steps X4 draws extra frames in which
 * game time does not move and no simulation code runs. reports/LOCKSTEP-RENDER-FRAMES-20261101.txt.
 *
 * How X4 frames are built (X4 9.00, read in the binary). The main loop calls FrameTick 0xfa2d70
 * once per frame (the gate's hook sits on that call). FrameTick advances game, real and unpaused
 * time by dt only when dt > 0 (0xfa330f: comisd/jbe skips the whole block), publishes the view
 * cache index, flips the render lists, releases the MoveWorker (g_semSimStart) and draws the
 * previous frame's lists while the MoveWorker builds the next frame. With the gate's dt patch
 * (0xfa3302 nop'd) dt is the word 0x6adfc60, which only FrameTick reads (the other three
 * references write it from the movie-capture options). The MoveWorker frame (0xef4400): the
 * Gravidar publish (moved into the pathing kick by the gravidar module), the wait for
 * g_semSimStart, the pathing kick (path_release), the thread's game time, the camera view-block
 * reset, VBI slots 0..16 from g_VbiTable (a NULL entry is skipped, 0xef469b), the sound
 * accumulator (game time minus the last frame's: nothing at a zero difference), g_semSimDone,
 * then the mass traffic and region kicks (each only when its task's ready byte is set).
 *
 * A render-only frame is one more FrameTick between two steps, with:
 *   - the dt word 0.0 for that one call: no game, real or unpaused time advance (the native
 *     zero-dt path); put back to 1/hz before the call returns to the main loop;
 *   - every g_VbiTable entry except slot 10 (GameRender::Move: UI, character and camera render
 *     banks) set to NULL for the gap and put back by CAS before the next step: no universe
 *     update (3), input dispatch (4), UI and probe (6), animation (8), sound (9), jobs (11),
 *     Steam (14) or timers (1) run, so local input waits in X4's own queue for the next step's
 *     slot 4 (nothing is consumed, nothing is lost or seen twice) and the probe's frame stays
 *     once per step;
 *   - the pathing kick skipped (path_release returns at once: no pass, no join, no per-step
 *     gate work), the mass traffic and region ready bytes held at 0 so the frame's tail kicks
 *     start no pass (the stride's own mechanism, lockstep_mass_traffic.h), the Gravidar publish
 *     a no-op (gravidar module).
 * Slot 10 runs inside the render RNG split (its draws stay on the private render word), its
 * effect objects take IDs from the view lists (native_gate_runtime_ids_local) and its
 * presentation scope works per call (lockstep_pilot_present.h). The main thread draws and
 * presents as in any frame; X4's own frame limit (frameratelimit/frameratetarget) still holds.
 * Required (else no render-only frame, ready=0 missing=<what>): boot mode with the gate's dt word,
 * protocol 4 or 5, serial pathing (the pathing kick hook), the Gravidar move (radar serial), the
 * render RNG split, mass traffic and region pass 'sync', no portable or diagnostic transport.
 *
 * When: after the step's report is sealed and sent, the gate plans with the held permit and the
 * pace deadline of the next step (gate_pace_peek): a render-only frame starts no earlier than
 * one frame interval (1/min(native_gate_render_fps, X4's frame-rate target)) after the previous
 * frame and only while it is expected to end before the deadline (estimate: moving mean of the
 * measured frames). A missing permit after the deadline keeps the screen alive at the same rate
 * (counted late=, the step then waits for at most one frame). The step itself runs as before:
 * permit taken, pace hold, FrameTick with dt = 1/hz. Every gate entry still runs the gate's
 * checks; the per-step work (joins, created identities, the report, the digest) runs once.
 * Each gap entry checks that game, real and unpaused time, the dt word and the masked table are
 * as left (fail closed: stop 182, why=). Stop puts every entry, the dt word and the holds back. */
#define RF_STOP_REASON 182u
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
#define RF_ESTIMATE_MIN_US 3000          /* a frame's estimate fades to this while no frame is drawn (and measured) */
#define RF_ESTIMATE_FADE 64
#define RF_STARTED 0x10000u            /* rf_admit: a render-only frame ran, the gap is open */
enum {RF_PLAN_STEP,RF_PLAN_RENDER};
/* What the gate knows when it plans (performance counter units): the permit for the next step,
 * the step's pace deadline (due; now when nothing holds it), the previous frame's start, the
 * frame interval and the expected cost of one render-only frame. */
typedef struct {int held;int64_t now,due,last_start,interval,estimate,late_interval;} rf_plan_in;
/* Pure: STEP when the step is due (or nothing fits before it and the permit is here), RENDER
 * with the earliest start otherwise; late=1 when that frame does not fit before the deadline
 * (waiting for a permit). A late frame keeps late_interval from the previous frame when that is
 * the longer one (0: the interval): while the permit is missing the socket is only read between
 * two frames, so their spacing stays the 60 a second it was measured with whatever the cap. */
static int rf_plan(const rf_plan_in *in,int64_t *at,int *late) {
    int64_t next=in->last_start+in->interval;if(next<in->now) next=in->now;
    *at=next;*late=0;
    if(next+in->estimate<=in->due) return RF_PLAN_RENDER;
    if(in->held) return RF_PLAN_STEP;
    if(in->late_interval>in->interval) {next=in->last_start+in->late_interval;if(next<in->now) next=in->now;*at=next;}
    *late=1;return RF_PLAN_RENDER;
}
/* ---- pacing (native_gate_render_pacing; docs/PIPELINING.md "Frames and steps") ----
 * 'even' (the gate's own value): the frame cap is also the display's refresh rate and, while the game window is not the
 * foreground window, RF_BACKGROUND_FPS; a render-only frame is drawn for the time its picture is shown (the next
 * render-only frame's start when one more fits before the step, else the step's due time); the midstep frame is drawn
 * from the presentation of its step's picture and placed in the middle of the hole it fills; the midstep stays on a PC
 * that is not the one holding the session back (lockstep_render_midstep.h).
 * 'classic': as before 4 Dec (the A/B): the cap is native_gate_render_fps and X4's own limit, a render-only frame is
 * drawn for its start + max(interval, estimate), the midstep from its step's FrameTick start at half the period.
 * 'frames': 'even', and the midstep also on the PC that holds the session back (frames before steps; a measurement). */
enum {RF_PACING_CLASSIC,RF_PACING_EVEN,RF_PACING_FRAMES,RF_PACING_FRONT};   /* 'front': 'even' with the front window's midstep on the PC that holds the session back (an option: it costs steps; lockstep_render_midstep.h) */
#define RF_BACKGROUND_FPS 60u
#define RF_REFRESH_MIN 50u               /* a display that reports less (0, 1, a remote session's) sets no cap */
#define RF_REFRESH_MS 2000u
/* 'even' / 'frames': a step period of up to this many ticks is a period (3.75 steps a second at 30 Hz), a longer one a
 * stall (a save, a load, a join). 'classic' keeps 2: below 15 steps a second it noted no period at all, so the midstep's
 * rule and the display clock ran on the last values from before the scene got slow. */
#define RF_PERIOD_TICKS 8
static int rf_pacing=RF_PACING_EVEN;
static unsigned rf_background_fps=RF_BACKGROUND_FPS,rf_refresh,rf_focused=1,rf_refresh_test;   /* rf_refresh_test (test only): the refresh rate to assume */
/* Pure: the frames a second for the configured cap, X4's limit (0: off), the display's refresh rate (0: unknown) and
 * the focus. */
static unsigned rf_cap(unsigned fps,unsigned x4_limit,unsigned refresh,int focused,unsigned background,int pacing) {
    if(x4_limit && x4_limit<fps) fps=x4_limit;
    if(pacing!=RF_PACING_CLASSIC) {
        if(refresh>=RF_REFRESH_MIN && refresh<fps) fps=refresh;
        if(!focused && background && background<fps) fps=background;
    }
    return fps?fps:1;
}
static unsigned rf_fps;
static char rf_reply[GATE_PERMIT_MAX];
static int rf_masked,rf_gap,rf_dt_zero,rf_held_traffic,rf_held_region,rf_restored=1,rf_failed;
static unsigned char *rf_table;
static void *rf_saved[RF_SLOTS];
static unsigned rf_masked_count;
static uint64_t rf_game_bits,rf_real_bits,rf_unpaused_bits;
static ULONGLONG rf_gap_started;
static LARGE_INTEGER rf_ft_begin;
static int64_t rf_last_start,rf_estimate,rf_frame_start,rf_interval,rf_gap_first; /* rf_gap_first: the gap's first render-only frame (lockstep_render_display.h) */
static int64_t rf_inputs_at;   /* the first look that held the step's permit after one that did not (the pacer's phase, gate_pace_slip) */
static int rf_inputs_missing;
static volatile LONG rf_ready_flag; /* the last boundary's rf_ready() (read in slot 10) */
static uint64_t rf_steps,rf_frames,rf_gap_frames,rf_last_gap,rf_max_gap,rf_hist[5],rf_late,rf_late_us_max,rf_not_ready,rf_holds;
static uint64_t rf_period_us,rf_period_sum_us,rf_period_max_us,rf_main_us,rf_main_sum_us,rf_mw_us,rf_mw_frames,rf_slot10_r_us,rf_slot10_step_us,rf_slot10_r_calls;
static int64_t rf_mw_started;
static unsigned rf_eff_fps,rf_x4_limit;
static int64_t rf_plan_due;   /* the step's due time as the planner saw it when it started the current render-only frame */
static volatile LONG64 rf_failures;
static const char *rf_stage="off",*rf_missing="unchecked",*rf_why="-";
/* What a render-only frame relies on in X4.exe 9.00 (checked once, before the first one). */
static const struct {unsigned rva,size;const char *sha;} rf_pin_table[]={
    {0xfa3304u,17u,"162af07c7a600edb4c7a1f47009becee5352b78352f17522013e7a0a9125139e"},  /* FrameTick: dt from the word, no advance at dt <= 0 */
    {0xef4681u,62u,"32056c7aba60c3f7345284bb1f620971c0120dc433c135ecf3367d04dc84db20"},  /* MoveWorker: slots 0..16, a NULL entry skipped */
    {0xef46bfu,28u,"924be6fc0dcb5d566e6582cf2a23670bdef8828ae2c55238c16832b79dfafaf4"}}; /* MoveWorker: sound step only on a later game time */
static int rf_pins_checked;
static int rf_pins(void) {
    if(!rf_pins_checked) {
        int ok=1;
        for(unsigned i=0;ok && i<sizeof(rf_pin_table)/sizeof(*rf_pin_table);i++) ok=hash_ok(X4P(rf_pin_table[i].rva),rf_pin_table[i].size,rf_pin_table[i].sha);
        rf_pins_checked=ok?1:-1;
    }
    return rf_pins_checked==1;
}
static int rf_fail(const char *why) {if(!strcmp(rf_why,"-")) rf_why=why;rf_stage="failed";rf_failed=1;InterlockedIncrement64(&rf_failures);return 0;}
static int64_t rf_qpc(void) {LARGE_INTEGER n;QueryPerformanceCounter(&n);return n.QuadPart;}
static int64_t rf_freq(void) {static LARGE_INTEGER f;if(!f.QuadPart) QueryPerformanceFrequency(&f);return f.QuadPart;}
static uint64_t rf_us(int64_t ticks) {int64_t f=rf_freq();return ticks>0 && f?(uint64_t)(ticks*1000000/f):0;}
/* The game window's display (main thread): its refresh rate and whether the window is the foreground one; looked up
 * every RF_REFRESH_MS. No window (a test, a headless host): unknown, focused. */
static BOOL CALLBACK rf_window_of(HWND window,LPARAM out) {
    RECT r;
    if(!IsWindowVisible(window) || GetWindow(window,GW_OWNER) || !GetClientRect(window,&r) || r.right-r.left<320 || r.bottom-r.top<200) return TRUE;
    *(HWND*)out=window;return FALSE;
}
static ULONGLONG rf_display_looked;static int rf_display_have;
static void rf_display_look(void) {
    const ULONGLONG now=GetTickCount64();
    if(rf_display_have && now-rf_display_looked<RF_REFRESH_MS) return;
    rf_display_looked=now;rf_display_have=1;
    if(rf_refresh_test) {rf_refresh=rf_refresh_test;rf_focused=1;return;}   /* a test's display: that rate, the window in front */
    HWND window=NULL;EnumThreadWindows(GetCurrentThreadId(),rf_window_of,(LPARAM)&window);
    if(!window) {rf_refresh=0;rf_focused=1;return;}
    HWND front=GetForegroundWindow();DWORD pid=0;
    if(front) GetWindowThreadProcessId(front,&pid);
    rf_focused=front && pid==GetCurrentProcessId();
    MONITORINFOEXW info;memset(&info,0,sizeof(info));info.cbSize=sizeof(info);
    DEVMODEW mode;memset(&mode,0,sizeof(mode));mode.dmSize=sizeof(mode);
    HMONITOR monitor=MonitorFromWindow(window,MONITOR_DEFAULTTOPRIMARY);
    rf_refresh=monitor && GetMonitorInfoW(monitor,(MONITORINFO*)&info) && EnumDisplaySettingsW(info.szDevice,ENUM_CURRENT_SETTINGS,&mode)?
        (unsigned)mode.dmDisplayFrequency:0;
}
/* gate.render_pacing(mode[, background fps[, display Hz]]): before the start; afterwards the same values only. The
 * third argument is a test's (native_gate_render_display_test): the display's refresh rate to assume, the window taken
 * as the foreground one (a test client on a shared test PC is neither in front nor on the display a player has). */
static int rf_pacing_arm(int mode,double background,double display,int started) {
    if(mode!=RF_PACING_CLASSIC && mode!=RF_PACING_EVEN && mode!=RF_PACING_FRAMES && mode!=RF_PACING_FRONT) return 0;
    if(!isfinite(background) || floor(background)!=background || background<0 || background>RF_FPS_MAX) return 0;
    if(!isfinite(display) || floor(display)!=display || display<0 || display>1000 || (display>0 && display<RF_REFRESH_MIN)) return 0;
    const unsigned b=background>0?(unsigned)background:RF_BACKGROUND_FPS;
    if(started) return rf_pacing==mode && rf_background_fps==b && rf_refresh_test==(unsigned)display;
    rf_pacing=mode;rf_background_fps=b;rf_refresh_test=(unsigned)display;rf_display_have=0;return 1;
}
/* gate.render_frames(fps): before the start (after gate.tick_rate); afterwards only the same value. */
static int rf_configure(double fps,int started) {
    if(!isfinite(fps) || floor(fps)!=fps || fps<=(double)gate_tick_hz || fps>RF_FPS_MAX) return 0;
    if(started) return rf_fps==(unsigned)fps;
    rf_fps=(unsigned)fps;rf_stage="armed";return 1;
}
/* The frame interval: the configured cap, X4's own frame-rate limit when it is on and, with the pacing 'even', the
 * display's refresh rate and the background cap (rf_cap). */
static int64_t rf_frame_interval(void) {
    unsigned char enabled=0;uint32_t limit=0;
    if(read_local(X4P(RF_LIMIT_ENABLED),&enabled,1) && enabled && read_local(X4P(RF_LIMIT_FPS),&limit,4)) rf_x4_limit=limit?limit:60u;
    else rf_x4_limit=0;
    if(rf_pacing!=RF_PACING_CLASSIC && GetCurrentThreadId()==main_thread) rf_display_look();
    rf_eff_fps=rf_cap(rf_fps,rf_x4_limit,rf_refresh,(int)rf_focused,rf_background_fps,rf_pacing);
    return rf_freq()/(int64_t)rf_eff_fps;
}
/* When the picture the current render-only frame builds is shown (the next FrameTick's start; slot 10 reads it):
 * 'classic': its start + max(interval, estimate). 'even': that when one more render-only frame fits before the step is
 * due (the planner's rule); a late frame (the step already overdue, the frames go on until its permit comes): the next
 * late frame's start, 1/60 s on; else the step's due time, where its FrameTick starts (no earlier than this frame's own
 * end). */
static int64_t rf_present_estimate(void) {
    const int64_t ahead=rf_interval>rf_estimate?rf_interval:rf_estimate,next=rf_frame_start+ahead;
    if(rf_pacing==RF_PACING_CLASSIC) return next;
    if(rf_plan_due<=rf_frame_start) {   /* a late frame: the next one starts 1/60 s after this one (rf_plan's late spacing) */
        const int64_t gap=rf_freq()/(int64_t)RF_BACKGROUND_FPS;
        return gap>ahead?rf_frame_start+gap:next;
    }
    if(next+rf_estimate+(int64_t)RF_MARGIN_US*rf_freq()/1000000<=rf_plan_due) return next;
    const int64_t end=rf_frame_start+rf_estimate;
    return rf_plan_due>end?rf_plan_due:end;
}
/* Protocol 5 is on (lockstep_adaptive.h, included after this file). */
static int wire_adaptive;
/* Everything a render-only frame relies on; rf_missing names the first gap. */
static int rf_ready(void) {
    const char *missing=
        !rf_fps?"off":!stats.active?"inactive":!boot_mode || boot_phase!=3?"boot":!dt_installed?"dt_word":
        !wire_lookahead && !wire_adaptive?"lookahead":portable_wire_enabled || gd_enabled || portable_native_configured?"transport":
        !path_installed || !(path_options&1)?"serial_pathing":!gravidar_installed?"radar_serial":
        !render_rng_installed || render_rng_mode!=RENDER_RNG_SPLIT || !InterlockedCompareExchange(&render_rng_active,0,0)?"render_rng_split":
        !mt_installed || !InterlockedCompareExchange(&mt_active,0,0) || mt_traffic.mode!=MT_SYNC || mt_region.mode!=MT_SYNC?"pass_sync":
        !stats.issued?"first_step":!rf_pins()?"pins":NULL;
    rf_missing=missing?missing:"-";InterlockedExchange(&rf_ready_flag,!missing);return !missing;
}
/* ---- the slot table ---- */
static int rf_mask_apply(void) {
    unsigned char *table=NULL;int loading=1;
    if(!read_local(X4P(TABLE_RVA),&table,8) || !table || !read_local(table+RF_LOADING,&loading,4) || loading) return rf_fail("table");
    if(!read_local(table,rf_saved,sizeof(rf_saved)) || !rf_saved[RF_RENDER_SLOT]) return rf_fail("render_slot");
    rf_table=table;rf_masked_count=0;rf_masked=1;
    for(unsigned i=0;i<RF_SLOTS;i++) {
        if(i==RF_RENDER_SLOT || !rf_saved[i]) continue;
        if(InterlockedCompareExchangePointer((void*volatile*)(table+8*i),NULL,rf_saved[i])!=rf_saved[i]) {rf_saved[i]=NULL;return rf_fail("table_changed");}
        ++rf_masked_count;
    }
    return 1;
}
static int rf_mask_intact(void) {
    if(!rf_masked) return 1;
    void *now[RF_SLOTS];
    if(!read_local(rf_table,now,sizeof(now)) || now[RF_RENDER_SLOT]!=rf_saved[RF_RENDER_SLOT]) return 0;
    for(unsigned i=0;i<RF_SLOTS;i++) if(i!=RF_RENDER_SLOT && rf_saved[i] && now[i]) return 0;
    return 1;
}
/* Every masked entry back by CAS (MoveWorker past its slot loop); a foreign value stays. */
static int rf_mask_restore(void) {
    if(!rf_masked) return 1;
    int ok=1;
    for(unsigned i=0;i<RF_SLOTS;i++) {
        if(i==RF_RENDER_SLOT || !rf_saved[i]) continue;
        if(InterlockedCompareExchangePointer((void*volatile*)(rf_table+8*i),rf_saved[i],NULL)!=NULL) ok=0;
        else rf_saved[i]=NULL;
    }
    if(ok) {rf_masked=0;rf_masked_count=0;}
    return ok;
}
/* A synced pass that runs right now (not held, its ready byte 0). No extra frame starts beside one: the X4 code a frame
 * runs (slot 10, the map and UI pass) may ask live objects for their transforms, and U::PlayerController's transform at a
 * time (its vtable slot 6, 0xd8a680) keeps a time-keyed map (+0x2a0: lookup, insert 0xe7bc20 and clear 0xe4d8b0 without a
 * lock) that the gate's pass hooks reach through GetTransformRelativeTo (the 4 Dec crash in MassTrafficUpdateTask); the
 * display layers also swap pose blocks in the view bank the passes read. The frames' places rule it out (a render-only
 * frame after the gate tick's join with the kicks held, a midstep inside the next step before its kick); this is the
 * check at both: such a frame is not drawn, and the look is counted (pass_live, expected 0). */
static uint64_t rf_pass_live;
static int rf_pass_running(void) {
    for(int i=0;i<2;i++) {
        mt_pass *p=i?&mt_region:&mt_traffic;unsigned char *task;
        if(p->mode==MT_SYNC && !p->held && (task=mt_task(p)) && !mt_ready(p,task)) return 1;
    }
    return 0;
}
/* ---- the pass holds (MoveWorker parked in its frame-start wait, passes joined) ---- */
static void rf_hold(void) {
    if(mt_traffic.mode==MT_SYNC && mt_task(&mt_traffic) && !mt_traffic.held) {mt_hold(&mt_traffic);rf_held_traffic=1;++rf_holds;}
    if(mt_region.mode==MT_SYNC && mt_task(&mt_region) && !mt_region.held) {mt_hold(&mt_region);rf_held_region=1;++rf_holds;}
}
static int rf_release_holds(int wait) {
    if(!rf_held_traffic && !rf_held_region) return 1;
    if(wait) {
        /* The last render-only frame's tail kicks must have passed (found the bytes at 0). */
        ULONGLONG started=GetTickCount64();
        while(!mt_worker_parked()) {if(GetTickCount64()-started>=RF_PARK_MS) return rf_fail("worker_park");SwitchToThread();}
    }
    if(rf_held_traffic) {mt_unhold(&mt_traffic);rf_held_traffic=0;}
    if(rf_held_region) {mt_unhold(&mt_region);rf_held_region=0;}
    return 1;
}
/* ---- the dt word for one FrameTick ---- */
static int rf_dt_zero_set(void) {
    static const double zero=0.0;uint64_t z;memcpy(&z,&zero,8);
    if((uint64_t)InterlockedCompareExchange64((volatile LONG64*)(X4P(RF_DT_WORD)),(LONG64)z,(LONG64)fixed_dt_bits)!=fixed_dt_bits) return rf_fail("dt_word");
    rf_dt_zero=1;return 1;
}
static int rf_dt_back(void) {
    if(!rf_dt_zero) return 1;
    static const double zero=0.0;uint64_t z;memcpy(&z,&zero,8);
    if((uint64_t)InterlockedCompareExchange64((volatile LONG64*)(X4P(RF_DT_WORD)),(LONG64)fixed_dt_bits,(LONG64)z)!=z) return rf_fail("dt_word_back");
    rf_dt_zero=0;return 1;
}
/* Close the gap before a step (MoveWorker joined): holds back, then the table. */
static int rf_close_gap(void) {
    if(!rf_gap) return 1;
    int ok=rf_release_holds(1) && rf_mask_restore();
    if(!ok) return rf_fail("restore");
    rf_gap=0;rf_stage="step";return 1;
}
/* finish(): everything back, whatever thread stops (a foreign value is never overwritten). */
static void rf_restore(void) {
    InterlockedExchange(&rf_frame_open,0);
    int ok=rf_dt_back();
    if(!rf_release_holds(0)) ok=0;
    if(!rf_mask_restore()) ok=0;
    rf_gap=0;rf_restored=ok;
    if(rf_fps && strcmp(rf_stage,"failed")) rf_stage="stopped";
}
/* ---- the MoveWorker's thread time across render-only frames (frames-1, 9 Dec) ----
 * X4's MoveWorker frame runs TimerBase::SyncThreadGameTime 0x14b8e20 (TLS+0x328 = TLS+0x300, TLS+0x300 = the global game
 * time) after the pathing kick, in a render-only frame too. Game time does not move there, so a render-only frame leaves
 * TLS+0x328 equal to TLS+0x300: the thread's frame step (TLS+0x300 - TLS+0x328) is 0 until the next step's own sync. That
 * next step's pathing kick (path_release: the pathing pass's MoveWorker part, the stock and slot replays, the midstep, the
 * gate's step work) runs before that sync, so it saw a step of 0 on a PC that drew a render-only frame since the last step
 * and 1/hz on a PC that drew none: a number of frames, read by X4's code that runs there [F 9.00: TLS+0x328 is read by
 * PlayerController::GetTransform 0xd8a680 and GetVelocity 0xd8b3e0 (a step under 1e-7 answers the current pose, else the
 * blend between the last two), the cursor steering 0xd88a10, PlayerController::vfunc33 0xd97e80 (the smoothed throttle)].
 * Here, at each step's pathing kick on the MoveWorker, TLS+0x328 is put back to the time the thread held at the previous
 * step's kick when a render-only frame made it equal to the current one (time moved since then, by less than RF_TLS_SPAN):
 * the kick then sees what it sees on a PC that drew no render-only frame. X4's own sync after the kick sets TLS+0x328 from
 * TLS+0x300 as ever, so from there on nothing differs. Without native_gate_render_fps nothing is read or written.
 * Counted: tls=<steps seen>/<steps whose previous time was put back> (RENDER_FRAMES). */
#define RF_TLS_TIME 0x300u
#define RF_TLS_PREVIOUS 0x328u
#define RF_TLS_SPAN 1.0                  /* s: a longer gap since the last step's kick is no step (a load, a pause) */
static double rf_tls_last;
static int rf_tls_set;
static uint64_t rf_tls_steps,rf_tls_fixed;
/* Pure: the previous time a step's kick must see, from the thread's two words (now, previous) and the time it held at the
 * last step's kick (last; set: there was one). */
static double rf_tls_previous(double now,double previous,double last,int set) {
    return set && previous==now && last<now && now-last<RF_TLS_SPAN?last:previous;
}
/* A step's pathing kick on the MoveWorker: tls = the thread's TLS block (slot 0), NULL: nothing. */
static void rf_tls_step_at(unsigned char *tls) {
    if(!rf_fps || !tls) return;
    double now,previous;memcpy(&now,tls+RF_TLS_TIME,8);memcpy(&previous,tls+RF_TLS_PREVIOUS,8);
    const double want=rf_tls_previous(now,previous,rf_tls_last,rf_tls_set);
    ++rf_tls_steps;
    if(memcmp(&want,&previous,8)) {memcpy(tls+RF_TLS_PREVIOUS,&want,8);++rf_tls_fixed;}
    rf_tls_last=now;rf_tls_set=1;
}
static void rf_tls_step(void) {
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    rf_tls_step_at(slots?(unsigned char*)slots[0]:NULL);
}
/* ---- MoveWorker side (forward-declared for path_release, mt_wait and the render wrapper) ---- */
/* The pathing kick of a render-only frame: no pass, no join, none of the per-step work. */
static BOOL rf_path_release(HANDLE semaphore,LONG count,LPLONG previous) {
    unsigned char *manager=*(unsigned char**)(X4P(0x6cf21c8));
    if(GetCurrentThreadId()!=ui_thread || !manager || count!=1 || previous || semaphore!=*(HANDLE*)(manager+0x18)) {
        rf_fail("pathing_kick");finish(RF_STOP_REASON);return ReleaseSemaphore(semaphore,count,previous);
    }
    rf_mw_started=rf_qpc();++rf_mw_frames;return TRUE;
}
/* The MoveWorker back in its frame-start wait (mt_wait): the render-only frame's own time. */
static void rf_worker_end(void) {
    if(!rf_mw_started) return;
    rf_mw_us=rf_us(rf_qpc()-rf_mw_started);rf_mw_started=0;
}
/* Slot 10's duration (render RNG wrapper): in a render-only frame, or in the step's frame. */
static void rf_slot10_done(int64_t ticks) {
    uint64_t us=rf_us(ticks);
    if(InterlockedCompareExchange(&rf_frame_open,0,0)) {rf_slot10_r_us=us;++rf_slot10_r_calls;}
    else rf_slot10_step_us=us;
}
/* ---- main thread ---- */
/* One render-only frame: masked table, held passes, dt 0 for this FrameTick only. */
static unsigned rf_render(tick_fn original,void *frame,unsigned char loading,int late,int64_t lateness) {
    if(!rf_gap) {
        rf_gap_frames=0;
        if(!rf_mask_apply()) {rf_mask_restore();return RF_STOP_REASON;}
        rf_hold();rf_gap=1;rf_stage="gap";
    }
    if(!rf_dt_zero_set()) return RF_STOP_REASON;
    if(late) {++rf_late;uint64_t us=rf_us(lateness);if(us>rf_late_us_max) rf_late_us_max=us;}
    rf_frame_start=rf_last_start=rf_qpc();
    if(!rf_gap_frames) rf_gap_first=rf_frame_start; /* the step's picture is presented by this FrameTick */
    InterlockedExchange(&rf_frame_open,1);
    gate_original_once(original,frame,loading);
    rmid_present_mark(RMID_PRESENT_RENDER);
    int64_t done=rf_qpc();rf_main_us=rf_us(done-rf_frame_start);rf_main_sum_us+=rf_main_us;
    if(!rf_dt_back()) return RF_STOP_REASON;
    ++rf_frames;++rf_gap_frames;
    return RF_STARTED;
}
/* The frame just run was render-only: account it and check that nothing moved. */
static int rf_after_frame(void) {
    InterlockedExchange(&rf_frame_open,0);
    int64_t now=rf_qpc(),period=now-rf_frame_start;
    rf_period_us=rf_us(period);rf_period_sum_us+=rf_period_us;if(rf_period_us>rf_period_max_us) rf_period_max_us=rf_period_us;
    /* A frame that hung (a load, another window) counts as three of the usual ones: one of 200 ms put the estimate past every
     * gap, no frame was drawn in one any more, and so none was ever measured again (the user's game, 6 Dec: 31 ms for good). */
    rf_estimate=rf_estimate?(7*rf_estimate+(period>3*rf_estimate?3*rf_estimate:period))/8:period;
    uint64_t game,real,unpaused;
    memcpy(&game,X4P(GAME_RVA),8);memcpy(&real,X4P(REAL_RVA),8);memcpy(&unpaused,X4P(RF_UNPAUSED),8);
    if(game!=rf_game_bits || real!=rf_real_bits || unpaused!=rf_unpaused_bits) return rf_fail("time_moved");
    if(*(uint64_t*)(X4P(RF_DT_WORD))!=fixed_dt_bits) return rf_fail("dt_word");
    if(!rf_mask_intact()) return rf_fail("table_changed");
    return 1;
}
/* The socket until 'at' (or the first datagram), without busy waiting longer than a spin. */
static void rf_poll(int64_t at) {
    int64_t left=at-rf_qpc();
    if(left<=0) return;
    uint64_t us=rf_us(left);
    if(us<=GATE_PACE_SPIN_US) {YieldProcessor();return;}
    fd_set readable;FD_ZERO(&readable);FD_SET(connection,&readable);
    struct timeval tv;us-=GATE_PACE_SPIN_US/2;tv.tv_sec=(long)(us/1000000);tv.tv_usec=(long)(us%1000000);
    select(0,&readable,NULL,NULL,&tv);
}
static int lookahead_held(uint64_t tick) {
    const lookahead_permit *e=&lookahead_permits[tick%LOOKAHEAD_RING];return e->used && e->tick==tick;
}
/* Protocol 5 (lockstep_adaptive.h, included after this file): the gap runs the same way over the adaptive permits (their
 * schedule, gap permits, epochs and pings stay that module's; a ping answered between two render-only frames reports how
 * long it waited unread, as between two steps). */
static uint64_t adapt_ready;
static unsigned adapt_drain(char *reply,size_t capacity);
static void adapt_resend(uint64_t completed,ULONGLONG now);
static int adapt_held(uint64_t tick);
static unsigned adapt_take(uint64_t tick);
static unsigned adapt_quiet_check(void);
static unsigned adapt_frame(const char *packet,size_t length,char *reply,size_t capacity);
static unsigned rf_wire_drain(char *reply,size_t capacity) {return wire_adaptive?adapt_drain(reply,capacity):lookahead_drain(reply,capacity);}
static void rf_wire_resend(ULONGLONG now) {if(wire_adaptive) adapt_resend(stats.completed,now);else lookahead_resend(stats.completed,now);}
static int rf_wire_held(uint64_t tick) {return wire_adaptive?adapt_held(tick):lookahead_held(tick);}
/* The step's permit taken: 0, else the stop reason. */
static unsigned rf_wire_take(uint64_t tick) {
    if(wire_adaptive) {
        unsigned taken=adapt_take(tick);
        if(taken==1) {if(!rf_gap_frames) ++adapt_ready;return 0;}
        if(taken) return taken-1;                          /* the schedule's own stop (190/191) */
    } else if(lookahead_take(tick)) {if(!rf_gap_frames) ++lookahead_ready;return 0;}
    rf_fail("permit");return RF_STOP_REASON;
}
/* The step's due time: its pace deadline, or now when nothing would hold it. */
static int64_t rf_due(int64_t now) {
    if(!gate_tick_pace) return now;
    int64_t deadline=gate_pace_peek(&gate_pace,now,rf_freq(),gate_tick_hz);
    return deadline && deadline>now?deadline:now;
}
/* Between a step's report and the next step: 0 = the permit for completed+1 is taken (step now),
 * RF_STARTED = a render-only frame ran, otherwise the stop reason. */
static unsigned rf_admit(tick_fn original,void *frame,unsigned char loading,char *reply,size_t capacity) {
    uint64_t want=stats.completed+1;int pass_marked=0;
    for(;;) {
        ULONGLONG ms=GetTickCount64();
        if(closed_window()) return 6;
        if(ms-rf_gap_started>timeout_ms) return 7;
        rmid_draw_due(0);   /* a midstep picture whose step ended before its due time (lockstep_render_midstep.h) */
        unsigned reason=rf_wire_drain(reply,capacity);
        if(reason) return reason;
        /* As the waits (lookahead_wait, adapt_wait): only while the step's permit is missing. With it held, the window's
         * later reports are in flight, not lost (a206r resent every one of them: 6,264 resends, 6,130 stale permits; a1d 337). */
        if(!rf_wire_held(want)) rf_wire_resend(ms);
        double drift=fabs(*(double*)(X4P(GAME_RVA))-stats.game);
        if(drift>stats.wait_game_delta) stats.wait_game_delta=drift;
        if(drift>0) return 5;
        int64_t now=rf_qpc(),at=0;int late=0;
        rf_plan_in in={rf_wire_held(want),now,rf_due(now),rf_last_start,rf_interval,rf_estimate+(int64_t)RF_MARGIN_US*rf_freq()/1000000,
            rf_pacing==RF_PACING_CLASSIC?0:rf_freq()/(int64_t)RF_BACKGROUND_FPS};
        /* Only a permit the gap waited for sets the phase: one held at the first look was in time, however late the look. */
        if(!in.held) rf_inputs_missing=1;else if(rf_inputs_missing && !rf_inputs_at) rf_inputs_at=now;
        int plan=rf_plan(&in,&at,&late);
        if(plan==RF_PLAN_STEP) {gate_pace_inputs_at=rf_inputs_at;return rf_wire_take(want);}
        if(at>now) {pass_marked=0;swatch_wait();rf_poll(at);swatch_waited();continue;}   /* lockstep_step_watch.h: a wait, never a hang */
        /* A gap opens only with both passes parked (rf_pass_running); inside a gap they are held. Waiting for X4's own pass
         * is this client's time, not the relay's: one stretch from the first look (where=pass), so a pass that never parks
         * leaves STEP_HANG lines (lockstep_step_watch.h). */
        if(!rf_gap && rf_pass_running()) {
            ++rf_pass_live;
            if(!pass_marked) {swatch_mark(SWATCH_PASS,(unsigned char)InterlockedCompareExchange(&swatch_loading,0,0));pass_marked=1;}
            rf_poll(now+rf_freq()/2000);continue;
        }
        rf_plan_due=in.due;
        return rf_render(original,frame,loading,late,at+in.estimate-in.due);
    }
}
/* At the step boundary (report built): seal and send it, then plan. Without the preconditions
 * this is lookahead_frame (protocol 5: adapt_frame) exactly. */
static unsigned rf_boundary(tick_fn original,void *frame,unsigned char loading,const char *packet,size_t length,
                            char *reply,size_t capacity,LARGE_INTEGER ft_begin) {
    /* A joiner before its handover takes its steps as fast as they come, without render-only frames in between. */
    if(!rf_ready() || join_catching_up()) {++rf_not_ready;return wire_adaptive?adapt_frame(packet,length,reply,capacity):lookahead_frame(packet,length,reply,capacity);}
    if(wire_adaptive) {unsigned quiet=adapt_quiet_check();if(quiet) return quiet;}
    if(!lookahead_seal(stats.completed,packet,length,blob_proposal)) return 56;
    itime_mark(ITIME_SEND,stats.completed);
    lookahead_send_new(stats.completed,GetTickCount64());
    rf_interval=rf_frame_interval();
    if(!rf_estimate) rf_estimate=rf_interval/2; /* until the first frame is measured */
    rf_gap_started=GetTickCount64();rf_ft_begin=ft_begin;rf_gap_frames=0;rf_inputs_at=0;rf_inputs_missing=0;
    memcpy(&rf_game_bits,X4P(GAME_RVA),8);memcpy(&rf_real_bits,X4P(REAL_RVA),8);memcpy(&rf_unpaused_bits,X4P(RF_UNPAUSED),8);
    unsigned reason=rf_admit(original,frame,loading,reply,capacity);
    if(reason==RF_STARTED) return reason;
    if(!rf_close_gap() && !reason) reason=RF_STOP_REASON;
    return reason;
}
/* Counted once per admitted step (both paths). */
static void rf_step_counted(void) {
    if(!rf_fps) return;
    ++rf_steps;rf_last_gap=rf_gap_frames;if(rf_gap_frames>rf_max_gap) rf_max_gap=rf_gap_frames;
    ++rf_hist[rf_gap_frames<4?rf_gap_frames:4];
    if(!rf_gap_frames && rf_estimate>(int64_t)RF_ESTIMATE_MIN_US*rf_freq()/1000000) rf_estimate-=rf_estimate/RF_ESTIMATE_FADE;   /* none drawn: tried again in time */
    rf_gap_frames=0;
}
static int rf_status(char *out,size_t capacity) {
    uint64_t total=rf_steps+rf_frames;
    int n=snprintf(out,capacity,
        "fps=%u eff_fps=%u x4_limit=%u pacing=%s refresh=%u focused=%u background=%u ready=%d missing=%s stage=%s why=%s steps=%llu rframes=%llu per_step_x100=%llu "
        "hist=%llu/%llu/%llu/%llu/%llu last_gap=%llu max_gap=%llu period_us=%llu mean_period_us=%llu max_period_us=%llu "
        "main_us=%llu mw_us=%llu mw_frames=%llu slot10_r_us=%llu slot10_step_us=%llu est_us=%llu interval_us=%llu "
        "late=%llu late_us_max=%llu not_ready=%llu holds=%llu masked=%u failures=%lld restored=%d pass_live=%llu tls=%llu/%llu",
        rf_fps,rf_eff_fps,rf_x4_limit,rf_pacing==RF_PACING_CLASSIC?"classic":rf_pacing==RF_PACING_FRAMES?"frames":rf_pacing==RF_PACING_FRONT?"front":"even",rf_refresh,rf_focused,rf_background_fps,
        strcmp(rf_missing,"-")==0,rf_missing,rf_stage,rf_why,
        (unsigned long long)rf_steps,(unsigned long long)rf_frames,(unsigned long long)(rf_steps?total*100/rf_steps:0),
        (unsigned long long)rf_hist[0],(unsigned long long)rf_hist[1],(unsigned long long)rf_hist[2],(unsigned long long)rf_hist[3],(unsigned long long)rf_hist[4],
        (unsigned long long)rf_last_gap,(unsigned long long)rf_max_gap,(unsigned long long)rf_period_us,
        (unsigned long long)(rf_frames?rf_period_sum_us/rf_frames:0),(unsigned long long)rf_period_max_us,
        (unsigned long long)rf_main_us,(unsigned long long)rf_mw_us,(unsigned long long)rf_mw_frames,
        (unsigned long long)rf_slot10_r_us,(unsigned long long)rf_slot10_step_us,(unsigned long long)rf_us(rf_estimate),(unsigned long long)rf_us(rf_interval),
        (unsigned long long)rf_late,(unsigned long long)rf_late_us_max,(unsigned long long)rf_not_ready,(unsigned long long)rf_holds,rf_masked_count,
        (long long)rf_failures,rf_restored,(unsigned long long)rf_pass_live,(unsigned long long)rf_tls_steps,(unsigned long long)rf_tls_fixed);
    return n>0 && (size_t)n<capacity?n:0;
}
/* The split of the last step's MoveWorker frame (sim_us): slot 10 (render preparation: UI, character
 * and camera render banks) and the rest (universe update, UI and probe, input, sound, jobs), plus the
 * render-only frames of the gap before the current step. Needs the render RNG wrapper for slot10_us. */
static int rf_split(char *out,size_t capacity) {
    long long rest=(long long)gate_sim_us-(long long)rf_slot10_step_us;
    int n=snprintf(out,capacity,"slot10_us=%llu sim_rest_us=%lld rframes=%llu rframe_us=%llu",
        (unsigned long long)rf_slot10_step_us,rest,(unsigned long long)rf_last_gap,(unsigned long long)rf_period_us);
    return n>0 && (size_t)n<capacity?n:0;
}
