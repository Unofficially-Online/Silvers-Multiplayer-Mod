//! What pilot collect keeps in Rust: the counters (Interlocked; touches come on X4's simulation threads, sounds
//! wherever X4 plays them) and the tests' stand-ins. The kept C part owns the arming state (pkup_installed,
//! pkup_on, pkup_why), X4's functions (pkup_fn), the page and the swaps.
use x4::{AtomicI64, Cell};

use super::types::{DIAG_VALUES, EnterTestFn, KINDS, LeaveTestFn, TouchFn};

/// The module's counters (C's volatile LONG64 pkup_* counts).
#[repr(C)]
pub struct Counts {
    /// Touches run in a slot's scope, per kind.
    pub scoped: [AtomicI64; KINDS],
    /// Touches of a slot's ship whose scope could not open.
    pub refused: AtomicI64,
    /// Collect sounds played.
    pub played: AtomicI64,
    /// Collect sounds of another client's player, dropped.
    pub dropped: AtomicI64,
    /// A deployable's touches by player 1's ship [0] and by a slot's in its scope [1], by which of X4's own tests
    /// fail (1 the flag, 2 the owner, 4 the occupied ship).
    pub diag: [[AtomicI64; DIAG_VALUES]; 2],
}

/// The tests' stand-ins.
#[repr(C)]
pub struct Tests {
    /// In place of X4's handlers.
    pub touch: Cell<Option<TouchFn>>,
    /// In place of the scope's entry.
    pub enter: Cell<Option<EnterTestFn>>,
    /// In place of the scope's end.
    pub leave: Cell<Option<LeaveTestFn>>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The counters.
    pub counts: Counts,
    /// The tests' stand-ins.
    pub tests: Tests,
}

/// The one state of the module.
pub static STATE: State = State {
    counts: Counts {
        scoped: [const { AtomicI64::new(0) }; KINDS],
        refused: AtomicI64::new(0),
        played: AtomicI64::new(0),
        dropped: AtomicI64::new(0),
        diag: [const { [const { AtomicI64::new(0) }; DIAG_VALUES] }; 2],
    },
    tests: Tests { touch: Cell::new(None), enter: Cell::new(None), leave: Cell::new(None) },
};
