//! The render midstep's tuning and kinds (C's types.h: the part 1 constants; the X4 RVAs stay with the kept C).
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
