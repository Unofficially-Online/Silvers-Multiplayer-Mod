//! The hook's modes, the wants' table entry and its size.
use x4::Cell;

/// The calls run X4's function (C: MSPEC_OFF).
pub const MODE_OFF: i32 = 0;
/// A client-local kind 8 call is refused (C: MSPEC_BLOCK).
pub const MODE_BLOCK: i32 = 1;
/// The calls are counted and pass (C: MSPEC_OBSERVE).
pub const MODE_OBSERVE: i32 = 2;
/// The places of what the map asked for (C: MSPEC_WANTS).
pub const WANTS: usize = 64;
/// Ticks a want stays recent: a full table refuses a new one while its oldest is younger.
pub const WANT_RECENT_TICKS: u64 = 30;

/// A component the map asked for and the tick it last did (C's mspec_want).
#[repr(C)]
pub struct Want {
    /// The component's runtime ID; 0 for a free place.
    pub runtime: Cell<u64>,
    /// The tick of the last ask.
    pub tick: Cell<u64>,
}
x4::cell_struct!(Want { runtime, tick });

impl Want {
    /// A free place.
    pub const fn new() -> Self {
        Self { runtime: Cell::new(0), tick: Cell::new(0) }
    }
}
