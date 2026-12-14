//! What the ship open module keeps: the switch, the six swapped entries, the counters and the tests' stand-in.
//! The switch and the entries on the UI thread (arming, the stop); the counters on any thread, interlocked.
use x4::c::Opaque;
use x4::{AtomicI64, Cell};

/// X4's "is the ship open" answer: (ship) -> yes/no (sopen_fn).
pub type OpenFn = extern "C" fn(Opaque) -> u8;
/// The six ship classes whose entry is swapped (SOPEN_VTABLES).
pub const VTABLES: usize = 6;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The switch (sopen_on).
    pub on: Cell<i32>,
    /// The six entries are ours (sopen_installed).
    pub installed: Cell<i32>,
    /// Which vtable entries are ours (sopen_swapped).
    pub swapped: Cell<[u8; VTABLES]>,
    /// Calls of the answer (sopen_calls).
    pub calls: AtomicI64,
    /// Yeses for a seated slot's ship (sopen_slot_answers).
    pub slot_answers: AtomicI64,
    /// Tests: in place of X4's slot-1147 function (sopen_original_override).
    pub original_override: Cell<Option<OpenFn>>,
}

/// The one state.
pub static STATE: State = State {
    on: Cell::new(0),
    installed: Cell::new(0),
    swapped: Cell::new([0; VTABLES]),
    calls: AtomicI64::new(0),
    slot_answers: AtomicI64::new(0),
    original_override: Cell::new(None),
};
