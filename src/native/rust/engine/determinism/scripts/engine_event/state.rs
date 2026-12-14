//! What engine event keeps. Install, owned check and restore (kept C part) and the repair pass: the frame
//! thread; the kept/removed counts: X4's simulation threads (interlocked).
use x4::{Address, AtomicI64, CText, Cell};

use super::types::RemoveFn;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The near page holding the stub (kept C allocates it once).
    pub page: Cell<Address>,
    /// The site's five bytes before the patch.
    pub original: Cell<[u8; 5]>,
    /// The site's five bytes with the call to the stub.
    pub patched: Cell<[u8; 5]>,
    /// 1 while the site is ours.
    pub installed: Cell<i32>,
    /// Why the module stands where it stands ("off", "-", "pins", "tree" ...).
    pub why: Cell<CText>,
    /// Removals skipped because the controller handed its agent on.
    pub kept: AtomicI64,
    /// Removals passed on to X4.
    pub removed: AtomicI64,
    /// Ships with a pathing agent seen by the last pass.
    pub ships: Cell<u64>,
    /// Bound ships without a pending refresh in the last pass.
    pub missing: Cell<u64>,
    /// Refresh events the last pass posted.
    pub posted: Cell<u64>,
    /// The tick of the last pass.
    pub repair_tick: Cell<u64>,
    /// Passes run.
    pub passes: Cell<u64>,
    /// Refresh events all passes posted.
    pub all: Cell<u64>,
    /// The slowest pass in microseconds.
    pub us: Cell<u64>,
    /// The tests' stand-in for X4's removal (None: X4's).
    pub remove_test: Cell<Option<RemoveFn>>,
}

/// The one state.
pub static STATE: State = State {
    page: Cell::new(Address::NULL),
    original: Cell::new([0; 5]),
    patched: Cell::new([0; 5]),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"off")),
    kept: AtomicI64::new(0),
    removed: AtomicI64::new(0),
    ships: Cell::new(0),
    missing: Cell::new(0),
    posted: Cell::new(0),
    repair_tick: Cell::new(0),
    passes: Cell::new(0),
    all: Cell::new(0),
    us: Cell::new(0),
    remove_test: Cell::new(None),
};
