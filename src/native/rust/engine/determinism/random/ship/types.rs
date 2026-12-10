//! Ship's constants, X4's Move and the fixture sample (C: determinism/random/ship/types.h).
use x4::Cell;
use x4::c::Opaque;

/// The per-slot arrays' length (C's ACTOR_CAPACITY, registry's; compared with C at start).
pub const ACTOR_CAPACITY: usize = 30;
/// The seed domain of a fixture ship's Move ("SHIP_MOV").
pub const DOMAIN: u64 = 0x5348_4950_5f4d_4f56;
/// The admitted boot phase (C's `boot_phase == 3`).
pub const PHASE_ADMITTED: i32 = 3;
/// X4's Move of a ship (C's ship_fn).
pub type MoveFn = extern "C" fn(Opaque);

/// One fixture ship's Move calls in a tick and its word before and after (C's ship_sample): written by the UI
/// thread in the frame, read by gate.ship(actor).
#[repr(C)]
pub struct SampleCells {
    /// The tick of the calls counted.
    pub tick: Cell<u64>,
    /// Calls in that tick.
    pub calls: Cell<u64>,
    /// The thread's word as X4's Move began (0 without a word).
    pub rng_before: Cell<u64>,
    /// The thread's word as X4's Move returned (0 without a word).
    pub rng_after: Cell<u64>,
}
x4::cell_struct!(SampleCells { tick, calls, rng_before, rng_after });

impl SampleCells {
    /// An empty sample (C's zeroed static).
    pub const fn new() -> Self {
        Self { tick: Cell::new(0), calls: Cell::new(0), rng_before: Cell::new(0), rng_after: Cell::new(0) }
    }
}
