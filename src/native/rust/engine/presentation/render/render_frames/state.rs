//! What the render frames keep (C's file-scope variables, in C's order). The main thread unless noted: the
//! configuration on the UI thread before the start; the MoveWorker side (`mw_*`), slot 10's times (the frame
//! thread); `ready_flag` and `failures` interlocked (read by other threads and modules).
use core::ffi::{c_char, c_int, c_uint};

use x4::c::{LargeInteger, Opaque};
use x4::{Address, AtomicI32, AtomicI64, CText, Cell};

use super::types::{BACKGROUND_FPS, Pacing};

/// The reply buffer's size (core/net/wire/types.h's GATE_PERMIT_MAX).
pub const REPLY_BYTES: usize = 8192;
/// g_VbiTable's entries (C's RF_SLOTS).
pub const SLOTS: usize = 17;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// native_gate_render_pacing's mode.
    pub pacing: Cell<Pacing>,
    /// The cap behind other windows.
    pub background_fps: Cell<c_uint>,
    /// The display's refresh rate (0: unknown).
    pub refresh: Cell<c_uint>,
    /// The game window is in front (or there is none).
    pub focused: Cell<c_uint>,
    /// A test's display rate to assume (0: none).
    pub refresh_test: Cell<c_uint>,
    /// The frame cap; 0 off.
    pub fps: Cell<c_uint>,
    /// The gate's reply buffer of the gap (core/gate.c passes it to rf_admit).
    pub reply: Cell<[c_char; REPLY_BYTES]>,
    /// The table's entries are masked.
    pub masked: Cell<c_int>,
    /// A gap is open (render-only frames since the last step).
    pub gap: Cell<c_int>,
    /// The dt word holds 0.0.
    pub dt_zero: Cell<c_int>,
    /// The traffic pass is held by us.
    pub held_traffic: Cell<c_int>,
    /// The region pass is held by us.
    pub held_region: Cell<c_int>,
    /// The last restore put everything back.
    pub restored: Cell<c_int>,
    /// A failure happened.
    pub failed: Cell<c_int>,
    /// g_VbiTable as last masked.
    pub table: Cell<Address>,
    /// The table's entries before the mask (NULL: not masked by us).
    pub saved: Cell<[Opaque; SLOTS]>,
    /// Entries masked.
    pub masked_count: Cell<c_uint>,
    /// The game time's bits at the boundary.
    pub game_bits: Cell<u64>,
    /// The real time's bits at the boundary.
    pub real_bits: Cell<u64>,
    /// The unpaused real time's bits at the boundary.
    pub unpaused_bits: Cell<u64>,
    /// GetTickCount64 at the gap's start.
    pub gap_started: Cell<u64>,
    /// The step frame's begin (the boundary's ft_begin).
    pub ft_begin: Cell<LargeInteger>,
    /// The previous render-only frame's start.
    pub last_start: Cell<i64>,
    /// One render-only frame's measured cost.
    pub estimate: Cell<i64>,
    /// The current render-only frame's start.
    pub frame_start: Cell<i64>,
    /// The frame interval of this gap.
    pub interval: Cell<i64>,
    /// The gap's first render-only frame (render_display).
    pub gap_first: Cell<i64>,
    /// The first look that held the step's permit after one that did not (gate_pace_slip).
    pub inputs_at: Cell<i64>,
    /// A look of this gap found the permit missing.
    pub inputs_missing: Cell<c_int>,
    /// The last boundary's readiness (read in slot 10; interlocked).
    pub ready_flag: AtomicI32,
    /// Steps counted.
    pub steps: Cell<u64>,
    /// Render-only frames drawn.
    pub frames: Cell<u64>,
    /// Render-only frames of the current gap.
    pub gap_frames: Cell<u64>,
    /// The last step's gap.
    pub last_gap: Cell<u64>,
    /// The longest gap.
    pub max_gap: Cell<u64>,
    /// Gaps of 0, 1, 2, 3 and 4 or more frames.
    pub hist: Cell<[u64; 5]>,
    /// Late frames.
    pub late: Cell<u64>,
    /// The latest one, in microseconds.
    pub late_us_max: Cell<u64>,
    /// Boundaries that were not ready.
    pub not_ready: Cell<u64>,
    /// Pass holds taken.
    pub holds: Cell<u64>,
    /// The last render-only frame's period.
    pub period_us: Cell<u64>,
    /// The periods' sum.
    pub period_sum_us: Cell<u64>,
    /// The longest period.
    pub period_max_us: Cell<u64>,
    /// The last render-only FrameTick's own time on the main thread.
    pub main_us: Cell<u64>,
    /// Their sum.
    pub main_sum_us: Cell<u64>,
    /// The MoveWorker's time in the last render-only frame (the MoveWorker).
    pub mw_us: Cell<u64>,
    /// Render-only frames the MoveWorker ran (the frame thread).
    pub mw_frames: Cell<u64>,
    /// Slot 10's time in the last render-only frame (the frame thread).
    pub slot10_r_us: Cell<u64>,
    /// Slot 10's time in the last step's frame (the frame thread).
    pub slot10_step_us: Cell<u64>,
    /// Slot 10 calls in render-only frames (the frame thread).
    pub slot10_r_calls: Cell<u64>,
    /// The MoveWorker's render-only frame start (0: none open).
    pub mw_started: Cell<i64>,
    /// The cap in force.
    pub eff_fps: Cell<c_uint>,
    /// X4's own frame-rate limit (0: off).
    pub x4_limit: Cell<c_uint>,
    /// The step's due time as the planner saw it at the current frame's start.
    pub plan_due: Cell<i64>,
    /// Failures (interlocked).
    pub failures: AtomicI64,
    /// What happened last.
    pub stage: Cell<CText>,
    /// The first readiness gap ("unchecked", "-": none).
    pub missing: Cell<CText>,
    /// The first failure's reason ("-": none).
    pub why: Cell<CText>,
    /// The pins: 0 unchecked, 1 good, -1 bad.
    pub pins_checked: Cell<c_int>,
    /// GetTickCount64 at the last display look.
    pub display_looked: Cell<u64>,
    /// The display was looked at.
    pub display_have: Cell<c_int>,
    /// Looks that found a synced pass running (expected 0).
    pub pass_live: Cell<u64>,
    /// MoveWorker clock at the previous pathing kick.
    pub tls_last: Cell<f64>,
    /// Whether a previous kick was observed.
    pub tls_set: Cell<i32>,
    /// Kicks with a MoveWorker clock available.
    pub tls_steps: Cell<u64>,
    /// Kicks that needed the previous time restored.
    pub tls_fixed: Cell<u64>,
    /// QueryPerformanceFrequency, asked once (C's function-static in rf_freq).
    pub frequency: Cell<i64>,
}

/// The one state.
pub static STATE: State = State {
    pacing: Cell::new(Pacing::EVEN),
    background_fps: Cell::new(BACKGROUND_FPS),
    refresh: Cell::new(0),
    focused: Cell::new(1),
    refresh_test: Cell::new(0),
    fps: Cell::new(0),
    reply: Cell::new([0; REPLY_BYTES]),
    masked: Cell::new(0),
    gap: Cell::new(0),
    dt_zero: Cell::new(0),
    held_traffic: Cell::new(0),
    held_region: Cell::new(0),
    restored: Cell::new(1),
    failed: Cell::new(0),
    table: Cell::new(Address::NULL),
    saved: Cell::new([Opaque::NULL; SLOTS]),
    masked_count: Cell::new(0),
    game_bits: Cell::new(0),
    real_bits: Cell::new(0),
    unpaused_bits: Cell::new(0),
    gap_started: Cell::new(0),
    ft_begin: Cell::new(LargeInteger(0)),
    last_start: Cell::new(0),
    estimate: Cell::new(0),
    frame_start: Cell::new(0),
    interval: Cell::new(0),
    gap_first: Cell::new(0),
    inputs_at: Cell::new(0),
    inputs_missing: Cell::new(0),
    ready_flag: AtomicI32::new(0),
    steps: Cell::new(0),
    frames: Cell::new(0),
    gap_frames: Cell::new(0),
    last_gap: Cell::new(0),
    max_gap: Cell::new(0),
    hist: Cell::new([0; 5]),
    late: Cell::new(0),
    late_us_max: Cell::new(0),
    not_ready: Cell::new(0),
    holds: Cell::new(0),
    period_us: Cell::new(0),
    period_sum_us: Cell::new(0),
    period_max_us: Cell::new(0),
    main_us: Cell::new(0),
    main_sum_us: Cell::new(0),
    mw_us: Cell::new(0),
    mw_frames: Cell::new(0),
    slot10_r_us: Cell::new(0),
    slot10_step_us: Cell::new(0),
    slot10_r_calls: Cell::new(0),
    mw_started: Cell::new(0),
    eff_fps: Cell::new(0),
    x4_limit: Cell::new(0),
    plan_due: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"off")),
    missing: Cell::new(CText::of(c"unchecked")),
    why: Cell::new(CText::of(c"-")),
    pins_checked: Cell::new(0),
    display_looked: Cell::new(0),
    display_have: Cell::new(0),
    pass_live: Cell::new(0),
    tls_last: Cell::new(0.0),
    tls_set: Cell::new(0),
    tls_steps: Cell::new(0),
    tls_fixed: Cell::new(0),
    frequency: Cell::new(0),
};
