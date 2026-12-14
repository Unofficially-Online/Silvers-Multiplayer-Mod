//! The render midstep's tuning and kinds (C's types.h: the constants of the Rust parts; the other X4 RVAs stay with
//! the kept C).
use core::ffi::c_int;

/// The rate window's longest, in step periods (C's RMID_RATE_MAX).
pub const RATE_MAX: u32 = 64;
/// Periods the rate window needs before it can say behind (C's RMID_RATE_MIN).
pub const RATE_MIN: u32 = 8;
/// The pass stride's phases kept apart (C's RMID_PHASES).
pub const PHASES: u32 = 4;
/// The last second's step rate this many percent under the tick rate: behind (C's RMID_BEHIND_PCT).
pub const BEHIND_PCT: u64 = 5;
/// A step whose own busy time is over this share of the tick, in percent: a stall step (C's RMID_STALL_PCT).
pub const STALL_PCT: u64 = 125;
/// 'even': the share of the session's step period the own work, the midstep and the margin fit in (RMID_SLACK_PCT).
pub const SLACK_PCT: u64 = 85;
/// 'front': the midstep's cost fits in this share of the session's step period (C's RMID_FRONT_PCT).
pub const FRONT_PCT: u64 = 8;
/// The midstep's cost assumed before one is measured, in us (C's RMID_COST_US).
pub const COST_US: u64 = 3000;
/// The room estimate's margin, in us (C's RMID_MARGIN_US).
pub const MARGIN_US: u64 = 1000;
/// Present intervals: 0.25 ms bins up to 100 ms, one more for the longer ones (C's RMID_BINS).
pub const BINS: usize = 400;
/// One bin's width in us (C's RMID_BIN_US).
pub const BIN_US: u64 = 250;
/// A step period of up to this many ticks is a period, a longer one a stall (render_frames' RF_PERIOD_TICKS).
pub const PERIOD_TICKS: u64 = 8;
/// X4's main-loop `call [WaitForSingleObject]` (ff 15 disp32) on its simulation semaphore, 16 ms, whose displacement
/// install re-points at our page (C's RMID_WAIT_SITE).
pub const WAIT_SITE: u32 = x4::data::main_loop::proposed::site::WAIT_CALL_SITE.rva;
/// The import slot that call reads originally (C's RMID_WAIT_IAT).
pub const WAIT_IAT: u32 = x4::data::import::global::WAIT_FOR_SINGLE_OBJECT.rva;
/// The handshake's resting state (C's RMID_IDLE; the kept C main part uses RMID_DRAWING).
pub const IDLE: c_int = 0;
/// The main thread parked in X4's frame wait, the MoveWorker free to build (C's RMID_PARKED).
pub const PARKED: c_int = 1;
/// The MoveWorker building the midstep's lists (C's RMID_RENDER).
pub const RENDER: c_int = 2;
/// The lists built, the main thread's turn to flip them (C's RMID_READY).
pub const READY: c_int = 3;
/// The MoveWorker's longest wait for the main thread's flip, in ms (C's RMID_FLIP_MS).
pub const FLIP_MS: u32 = 2000;
/// The gate's stop reason when the flip never came (C's RMID_STOP_REASON).
pub const STOP_REASON: u32 = 241;
/// X4's scratch the MoveWorker's frame zeroes before the camera pre-pass (C's RMID_SCRATCH, 5 x 16 bytes).
pub const SCRATCH: u32 = 0x391d150;
/// See SCRATCH (C's RMID_SCRATCH_BYTES).
pub const SCRATCH_BYTES: usize = 0x50;
/// The universe's camera array (C's RMID_CAMERAS).
pub const CAMERAS: usize = 0x2c0;
/// The universe's camera count (C's RMID_CAMERA_COUNT).
pub const CAMERA_COUNT: usize = 0x3c0;
/// At most this many cameras get the pre-pass (C's RMID_CAMERAS_MAX).
pub const CAMERAS_MAX: u32 = 64;
/// Windows' PAGE_READONLY: our page once it holds the pointer.
pub const PAGE_READONLY: u32 = 2;
/// CREATE_WAITABLE_TIMER_HIGH_RESOLUTION (C writes 0x00000002u).
pub const TIMER_HIGH_RESOLUTION: u32 = 2;
/// render_frames' margin of a frame's room, in us (its RF_MARGIN_US).
pub const RF_MARGIN_US: u64 = 1000;
/// The Lua status methods' buffers (`char out[2048]`, `[640]`, `[1024]`).
pub const STATUS_BYTES: usize = 2048;
/// See STATUS_BYTES.
pub const PRESENT_BYTES: usize = 640;
/// See STATUS_BYTES.
pub const PACE_BYTES: usize = 1024;

x4::c_enum!(
    /// render_frames' pacing (its RF_PACING_CLASSIC, _EVEN, _FRAMES, _FRONT), as the module reads it.
    pub Pacing: c_int { CLASSIC = 0, EVEN = 1, FRAMES = 2, FRONT = 3 }
);

x4::c_enum!(
    /// What a present ended (core/gate.c's RMID_PRESENT_STEP, _RENDER, _MID).
    pub Present: c_int { STEP = 0, RENDER = 1, MID = 2 }
);
