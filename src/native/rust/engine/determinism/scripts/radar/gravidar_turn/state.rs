//! What Gravidar turn keeps: the armed divisor and period (UI thread before the first admitted frame, the
//! stop), the shift now in X4's code and its write count (MoveWorker's ai_sched_frame), and the flag the
//! gate's copy helpers read on any thread (interlocked).
use x4::{AtomicI32, Cell};

use super::types::SHIFT_X4;

/// The arming and the shift (C's gravidar_turn.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The divisor of the turn, 20 or 40; 0 when not armed (C's gturn_divisor).
    pub divisor: Cell<u32>,
    /// The measurement's period in ticks, 0 none (C's gturn_every).
    pub every: Cell<u32>,
    /// 1 while a shift other than X4's is in the code (C's gturn_any; interlocked writes, plain reads).
    pub any: AtomicI32,
    /// The shift in X4's code now (C's gturn_now).
    pub now: Cell<u8>,
    /// Shift bytes written (C's gturn_writes).
    pub writes: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    divisor: Cell::new(0),
    every: Cell::new(0),
    any: AtomicI32::new(0),
    now: Cell::new(SHIFT_X4),
    writes: Cell::new(0),
};
