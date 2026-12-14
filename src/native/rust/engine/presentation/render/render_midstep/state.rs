//! What the render midstep keeps (C's state.h and presents.h variables, in C's order). The main thread unless
//! noted; the MoveWorker writes its side (the kept C worker part). C-owned, not here: rmid_installed (core/gate.c),
//! rmid_busy_mean_us (core/cpu_home.h), the stride phases' periods (c_kept_phases.h: core/gate.c rescales them),
//! rmid_fn and the pin table (c_shared.h: the tests put their own functions in), the conditions' Streamline bytes
//! and core/gate.c's rmid_open, period, unit, unit_gap, window_mean_us, s, present.
use core::ffi::{c_int, c_uint};

use x4::c::Opaque;
use x4::sync::SrwLock;
use x4::{Address, AtomicI32, AtomicI64, CText, Cell};

use super::types::{BINS, RATE_MAX};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// gate.render_midstep's switch (UI thread, before the start).
    pub armed: Cell<c_int>,
    /// The last restore put the site back (1 before any install).
    pub restored: Cell<c_int>,
    /// The pins: 0 unchecked, 1 good, -1 failed.
    pub pins_checked: Cell<c_int>,
    /// A failure happened.
    pub failed: Cell<c_int>,
    /// Midstep frames run (interlocked: the MoveWorker reads it).
    pub active: AtomicI32,
    /// The handshake's state (RMID_IDLE .. RMID_DRAWING; interlocked between the two threads).
    pub state: AtomicI32,
    /// Failures (interlocked).
    pub failures: AtomicI32,
    /// Our page near the wait site (its first 8 bytes point at rmid_wait).
    pub page: Cell<Address>,
    /// The MoveWorker's picture is built (auto-reset event).
    pub ready_event: Cell<Opaque>,
    /// The lists are flipped (auto-reset event).
    pub flipped_event: Cell<Opaque>,
    /// The high-resolution waitable timer (or a plain one).
    pub timer: Cell<Opaque>,
    /// "off", "armed", "running", "stopped", "failed".
    pub stage: Cell<CText>,
    /// The first failure's reason ("-": none).
    pub why: Cell<CText>,
    /// The last skip's reason ("-": none).
    pub skip: Cell<CText>,
    /// The step of the last midstep, one per step (MoveWorker; u64::MAX: none).
    pub tick: Cell<u64>,
    /// The step's FrameTick start (main thread, before the release).
    pub step_start: Cell<i64>,
    /// The draw's due time (performance counter).
    pub due: Cell<i64>,
    /// The MoveWorker's cost, a moving mean (performance counter units; core/gate.c reads it).
    pub estimate: Cell<i64>,
    /// Midsteps tried.
    pub steps: Cell<u64>,
    /// Midstep pictures built.
    pub frames: Cell<u64>,
    /// Midsteps cancelled.
    pub cancels: Cell<u64>,
    /// Skips: render-only frames not ready.
    pub skip_ready: Cell<u64>,
    /// Skips: a join catching up.
    pub skip_join: Cell<u64>,
    /// Skips: the main thread was not parked.
    pub skip_busy: Cell<u64>,
    /// Skips: Reflex or frame generation on.
    pub skip_streamline: Cell<u64>,
    /// Skips: X4 throttles (inactive or suspended).
    pub skip_throttle: Cell<u64>,
    /// Skips: X4's graphics change pending.
    pub skip_gfx: Cell<u64>,
    /// Skips: no room before the next step.
    pub skip_late: Cell<u64>,
    /// Skips: midstep frames off.
    pub skip_off: Cell<u64>,
    /// Adaptive: the last step's own busy time in us (interlocked; ui_frames.h reads it).
    pub busy_us: AtomicI64,
    /// The running step's midstep MoveWorker cost in us (interlocked; 0: none).
    pub step_mid_us: AtomicI64,
    /// Adaptive skips: a stall step ("budget").
    pub skip_budget: Cell<u64>,
    /// Adaptive skips: the session is behind ("behind").
    pub skip_behind: Cell<u64>,
    /// The room estimate in us (information only).
    pub predict_us: Cell<u64>,
    /// Step busy times noted.
    pub busy_notes: Cell<u64>,
    /// Pictures drawn by 'even' in the slack.
    pub slack_frames: Cell<u64>,
    /// Pictures drawn by 'frames' while behind.
    pub behind_frames: Cell<u64>,
    /// The due plan's hole rule hits.
    pub due_gap: Cell<u64>,
    /// The due plan's anchor rule hits.
    pub anchor_gap: Cell<u64>,
    /// Pictures drawn by the window in front ('front').
    pub front_frames: Cell<u64>,
    /// The last second's step periods in us (main thread).
    pub window: Cell<[u64; RATE_MAX as usize]>,
    /// Their sum.
    pub window_sum_us: Cell<u64>,
    /// Periods in the window.
    pub window_n: Cell<c_uint>,
    /// The window's next slot.
    pub window_at: Cell<c_uint>,
    /// The window's size (the tick rate, at most RATE_MAX).
    pub window_size: Cell<c_uint>,
    /// The MoveWorker's midstep time in us: the last.
    pub mw_us: Cell<u64>,
    /// The MoveWorker's midstep time: the sum.
    pub mw_sum_us: Cell<u64>,
    /// The MoveWorker's midstep time: the longest.
    pub mw_max_us: Cell<u64>,
    /// Slot 10's time in the midstep in us: the last.
    pub slot10_us: Cell<u64>,
    /// Slot 10's time in the midstep: the sum.
    pub slot10_sum_us: Cell<u64>,
    /// The main thread's park in X4's wait in us: the last.
    pub park_us: Cell<u64>,
    /// The park: the sum.
    pub park_sum_us: Cell<u64>,
    /// The park: the longest.
    pub park_max_us: Cell<u64>,
    /// Cameras the last pre-pass saw.
    pub cameras: Cell<c_uint>,
    /// The last picture's place between the steps (0..1).
    pub s_last: Cell<f64>,
    /// Their sum.
    pub s_sum: Cell<f64>,
    /// A flipped picture waits for its draw (main thread).
    pub draw_pending: Cell<c_int>,
    /// The step ended before its picture was due: the gate's waits draw it.
    pub deferred: Cell<c_int>,
    /// Deferred pictures drawn by the waits.
    pub deferred_draws: Cell<u64>,
    /// Deferred pictures drawn before the next FrameTick.
    pub deferred_forced: Cell<u64>,
    /// Steps begun (the stride phase counter).
    pub step_index: Cell<u64>,
    /// List flips.
    pub flips: Cell<u64>,
    /// Midstep draws.
    pub draws: Cell<u64>,
    /// Draws after their due time.
    pub draw_late: Cell<u64>,
    /// The latest draw's lateness in us.
    pub draw_late_us_max: Cell<u64>,
    /// The last flip's time in us.
    pub flip_us: Cell<u64>,
    /// The flips' time: the sum.
    pub flip_sum_us: Cell<u64>,
    /// The last draw's time in us.
    pub draw_us: Cell<u64>,
    /// The draws' time: the sum.
    pub draw_sum_us: Cell<u64>,
    /// Steps done before the picture's due time.
    pub early_done: Cell<u64>,
    /// X4's frame waits through us.
    pub waits: Cell<u64>,
    /// Waits that ended on the MoveWorker's picture.
    pub wait_ready: Cell<u64>,
    /// Waits that ended on X4's step done.
    pub wait_done: Cell<u64>,
    /// Waits that timed out.
    pub wait_timeout: Cell<u64>,
    /// Waits passed through (another handle or thread).
    pub wait_foreign: Cell<u64>,
    /// The last present's end (performance counter; main thread).
    pub last_present: Cell<i64>,
    /// Presents by kind (step, render-only, midstep).
    pub presents: Cell<[u64; 3]>,
    /// Present intervals by bin since the start.
    pub hist: Cell<[u64; BINS + 1]>,
    /// Present intervals by bin since the last RENDER_PRESENT row.
    pub hist_win: Cell<[u64; BINS + 1]>,
    /// The longest present interval in us.
    pub interval_max_us: Cell<u64>,
    /// The window's longest.
    pub interval_win_max_us: Cell<u64>,
    /// Present intervals noted.
    pub interval_n: Cell<u64>,
    /// The window's.
    pub interval_win_n: Cell<u64>,
    /// Their sum in us.
    pub interval_sum_us: Cell<u64>,
    /// The window's sum.
    pub interval_win_sum_us: Cell<u64>,
    /// Steps begun in the window.
    pub win_steps: Cell<u64>,
    /// Presents in the window.
    pub win_frames: Cell<u64>,
    /// Step periods: the sum in us.
    pub step_period_sum_us: Cell<u64>,
    /// Step periods: the count.
    pub step_period_n: Cell<u64>,
    /// Step periods: the longest.
    pub step_period_max_us: Cell<u64>,
    /// The last step's FrameTick start (performance counter).
    pub last_step_start: Cell<i64>,
    /// The main thread notes presents; the MoveWorker's probe reads and resets the window.
    pub present_lock: SrwLock,
    /// The last ended step's midstep MoveWorker cost in us (0: none; core/tick_rate.h's load).
    pub last_mid_us: Cell<u64>,
    /// Streamline's bytes 0, 3, 4 and 5 as last read (C's conditions.h; for the status).
    pub sl_bytes: Cell<[u8; 4]>,
    /// New frame tokens taken (main thread).
    pub tokens: Cell<u64>,
    /// slGetNewFrameToken missing or failing (main thread).
    pub token_errors: Cell<u64>,
}

/// The one instance (C's file-scope statics and their initial values).
pub static STATE: State = State {
    armed: Cell::new(0),
    restored: Cell::new(1),
    pins_checked: Cell::new(0),
    failed: Cell::new(0),
    active: AtomicI32::new(0),
    state: AtomicI32::new(0),
    failures: AtomicI32::new(0),
    page: Cell::new(Address::NULL),
    ready_event: Cell::new(Opaque::NULL),
    flipped_event: Cell::new(Opaque::NULL),
    timer: Cell::new(Opaque::NULL),
    stage: Cell::new(CText::of(c"off")),
    why: Cell::new(CText::of(c"-")),
    skip: Cell::new(CText::of(c"-")),
    tick: Cell::new(u64::MAX),
    step_start: Cell::new(0),
    due: Cell::new(0),
    estimate: Cell::new(0),
    steps: Cell::new(0),
    frames: Cell::new(0),
    cancels: Cell::new(0),
    skip_ready: Cell::new(0),
    skip_join: Cell::new(0),
    skip_busy: Cell::new(0),
    skip_streamline: Cell::new(0),
    skip_throttle: Cell::new(0),
    skip_gfx: Cell::new(0),
    skip_late: Cell::new(0),
    skip_off: Cell::new(0),
    busy_us: AtomicI64::new(0),
    step_mid_us: AtomicI64::new(0),
    skip_budget: Cell::new(0),
    skip_behind: Cell::new(0),
    predict_us: Cell::new(0),
    busy_notes: Cell::new(0),
    slack_frames: Cell::new(0),
    behind_frames: Cell::new(0),
    due_gap: Cell::new(0),
    anchor_gap: Cell::new(0),
    front_frames: Cell::new(0),
    window: Cell::new([0; RATE_MAX as usize]),
    window_sum_us: Cell::new(0),
    window_n: Cell::new(0),
    window_at: Cell::new(0),
    window_size: Cell::new(0),
    mw_us: Cell::new(0),
    mw_sum_us: Cell::new(0),
    mw_max_us: Cell::new(0),
    slot10_us: Cell::new(0),
    slot10_sum_us: Cell::new(0),
    park_us: Cell::new(0),
    park_sum_us: Cell::new(0),
    park_max_us: Cell::new(0),
    cameras: Cell::new(0),
    s_last: Cell::new(0.0),
    s_sum: Cell::new(0.0),
    draw_pending: Cell::new(0),
    deferred: Cell::new(0),
    deferred_draws: Cell::new(0),
    deferred_forced: Cell::new(0),
    step_index: Cell::new(0),
    flips: Cell::new(0),
    draws: Cell::new(0),
    draw_late: Cell::new(0),
    draw_late_us_max: Cell::new(0),
    flip_us: Cell::new(0),
    flip_sum_us: Cell::new(0),
    draw_us: Cell::new(0),
    draw_sum_us: Cell::new(0),
    early_done: Cell::new(0),
    waits: Cell::new(0),
    wait_ready: Cell::new(0),
    wait_done: Cell::new(0),
    wait_timeout: Cell::new(0),
    wait_foreign: Cell::new(0),
    last_present: Cell::new(0),
    presents: Cell::new([0; 3]),
    hist: Cell::new([0; BINS + 1]),
    hist_win: Cell::new([0; BINS + 1]),
    interval_max_us: Cell::new(0),
    interval_win_max_us: Cell::new(0),
    interval_n: Cell::new(0),
    interval_win_n: Cell::new(0),
    interval_sum_us: Cell::new(0),
    interval_win_sum_us: Cell::new(0),
    win_steps: Cell::new(0),
    win_frames: Cell::new(0),
    step_period_sum_us: Cell::new(0),
    step_period_n: Cell::new(0),
    step_period_max_us: Cell::new(0),
    last_step_start: Cell::new(0),
    present_lock: SrwLock::new(),
    last_mid_us: Cell::new(0),
    sl_bytes: Cell::new([0; 4]),
    tokens: Cell::new(0),
    token_errors: Cell::new(0),
};
