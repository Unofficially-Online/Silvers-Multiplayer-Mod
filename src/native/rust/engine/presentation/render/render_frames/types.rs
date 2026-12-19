//! The render frames' own numbers, the planner's input and its answer, the pacing modes (C's
//! presentation/render/render_frames/types.h). X4's numbers come from the facts (x4::data).
use core::ffi::{c_int, c_uint};

/// The stop reason of a render-only frame that went wrong (C's RF_STOP_REASON).
pub const STOP_REASON: c_uint = 182;

/// rf_quit_pay: no render-only kick was owed, or X4's pathing manager was not waiting for it (RF_QUIT_UNOWED).
pub const QUIT_UNOWED: i32 = 0;
/// rf_quit_pay: the owed kick's done token was given (RF_QUIT_PAID).
pub const QUIT_PAID: i32 = 1;
/// rf_quit_pay: the owed kick's ReleaseSemaphore failed (RF_QUIT_PAY_FAILED).
pub const QUIT_PAY_FAILED: i32 = 2;
/// The highest frame cap gate.render_frames accepts (C's RF_FPS_MAX).
pub const FPS_MAX: c_uint = 360;
/// How long the release of the pass holds waits for the MoveWorker to park, in ms (C's RF_PARK_MS).
pub const PARK_MS: u64 = 5000;
/// The margin a planned frame keeps before the step's due time, in microseconds (C's RF_MARGIN_US).
pub const MARGIN_US: i64 = 1000;
/// A frame's estimate fades to this many microseconds while no frame is drawn (C's RF_ESTIMATE_MIN_US).
pub const ESTIMATE_MIN_US: i64 = 3000;
/// The estimate's fade divisor per step without a frame (C's RF_ESTIMATE_FADE).
pub const ESTIMATE_FADE: i64 = 64;
/// rf_admit's answer: a render-only frame ran, the gap is open (C's RF_STARTED).
pub const STARTED: c_uint = 0x10000;
/// The cap behind other windows, and the late frames' spacing (C's RF_BACKGROUND_FPS).
pub const BACKGROUND_FPS: c_uint = 60;
/// A display reporting less than this sets no cap (C's RF_REFRESH_MIN).
pub const REFRESH_MIN: c_uint = 50;
/// How often the display is looked up, in ms (C's RF_REFRESH_MS).
pub const REFRESH_MS: u64 = 2000;
/// A step period of up to this many ticks is a period, a longer one a stall (C's RF_PERIOD_TICKS; read by
/// render_display's clock).
pub const PERIOD_TICKS: c_int = 8;
/// The Lua status method's buffer (`char out[3072]`).
pub const STATUS_BYTES: usize = 3072;
/// The Lua split method's buffer (`char out[160]`).
pub const SPLIT_BYTES: usize = 160;

x4::c_enum!(
    /// What the planner chose (C's RF_PLAN_STEP, RF_PLAN_RENDER).
    pub Plan: c_int { STEP = 0, RENDER = 1 }
);

x4::c_enum!(
    /// native_gate_render_pacing (C's RF_PACING_CLASSIC, _EVEN, _FRAMES, _FRONT).
    pub Pacing: c_int { CLASSIC = 0, EVEN = 1, FRAMES = 2, FRONT = 3 }
);

/// What the gate knows when it plans, in performance counter units (C's rf_plan_in): the permit for the next
/// step, now, the step's pace deadline (due), the previous frame's start, the frame interval, the expected cost
/// of one render-only frame and a late frame's interval (0: the interval).
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct PlanIn {
    /// The step's permit is here.
    pub held: c_int,
    /// Now.
    pub now: i64,
    /// The step's due time.
    pub due: i64,
    /// The previous render-only frame's start.
    pub last_start: i64,
    /// The frame interval.
    pub interval: i64,
    /// One render-only frame's expected cost (with the margin).
    pub estimate: i64,
    /// A late frame's interval when that is the longer one.
    pub late_interval: i64,
}
