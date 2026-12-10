//! Gravidar deadlines' constants and its tick tally.

/// The keyed word's domain ("X4LGRDLN").
pub const DOMAIN: u64 = u64::from_be_bytes(*b"X4LGRDLN");
/// Slots of the first-Move table (a power of two).
pub const TABLE: usize = 4096;
/// The table refuses new sectors once three quarters are taken.
pub const TABLE_FULL: u32 = (TABLE / 4 * 3) as u32;
/// The gate's stop reason on a failure.
pub const STOP_REASON: u32 = 121;
/// A pass whose next deadline is this many seconds or more ahead was a low-attention one (5 s plus a draw).
pub const LOW_PASS_SECONDS: f64 = 5.0;
/// The boot phase in which the hook scopes Moves (frames admitted).
pub const BOOT_PHASE_ADMITTED: i32 = 3;
/// The idle value of the Gravidar worker's ready byte.
pub const WORKER_IDLE: u8 = 1;
/// An active unit's three scan times as its constructor leaves them.
pub const UNSET_SCAN_TIMES: [f64; 3] = [-1.0, -1.0, -1.0];

/// The sums of one tick, compared between clients in the status row (C's gdl_tally).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Tally {
    /// The tick.
    pub tick: u64,
    /// Moves of field sectors.
    pub calls: u64,
    /// Factor passes run.
    pub passes: u64,
    /// Moves on a keyed word.
    pub keyed: u64,
    /// Sum of the passes' mixes of the new deadline.
    pub dueset: u64,
    /// 1 while this is the current tick's tally.
    pub open: u32,
}

impl Tally {
    /// An empty tally (C's memset to 0).
    pub const ZERO: Tally = Tally { tick: 0, calls: 0, passes: 0, keyed: 0, dueset: 0, open: 0 };
}
