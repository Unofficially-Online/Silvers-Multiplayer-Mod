//! What ship keeps: the fixture samples and counters (the UI thread in the frame), the install switches (boot and
//! stop); failures also on an unwind (interlocked, as creation_rng's reads), the medium/large counters atomic.
use x4::{AtomicI64, AtomicU64, Cell};

use super::types::{ACTOR_CAPACITY, MoveFn, SampleCells};

/// A test's stand-in for actor_all's scope around a medium or large ship's Move (C's ship_ml_scope_test).
pub type ScopeFn = extern "C" fn(Option<MoveFn>, x4::c::Opaque);

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The fixture ships' samples, by actor slot.
    pub samples: [SampleCells; ACTOR_CAPACITY],
    /// 1 while a small or extra-large entry holds ship_move.
    pub installed: Cell<i32>,
    /// 1 once the stop put X4's Move back in both.
    pub restored: Cell<i32>,
    /// 1: fixture ships keyed (boot option bit 11).
    pub seeded: Cell<i32>,
    /// Bit 0 the small entry, bit 1 the extra-large entry: ours.
    pub owned_slots: Cell<u32>,
    /// Fixture Moves keyed.
    pub calls: Cell<u64>,
    /// Threads without a word and unwound Moves (stop 34).
    pub failures: AtomicU64,
    /// 1 while a medium or large entry holds ship_ml_move.
    pub ml_installed: Cell<i32>,
    /// Bit 0 the medium entry, bit 1 the large entry: ours.
    pub ml_slots: Cell<u32>,
    /// Medium and large Moves through our entry.
    pub ml_calls: AtomicI64,
    /// Those run in actor_all's scope.
    pub ml_keyed: AtomicI64,
    /// Those of a fixture actor (X4's Move as before).
    pub ml_fixture: AtomicI64,
    /// Those outside an admitted frame or the UI thread (X4's Move).
    pub ml_native: AtomicI64,
    /// Tests: X4's Move (None: X4's own).
    pub ml_original_test: Cell<Option<MoveFn>>,
    /// Tests: actor_all's scope (None: actor_all_ship_execute).
    pub ml_scope_test: Cell<Option<ScopeFn>>,
}

/// The one state.
pub static STATE: State = State {
    samples: [const { SampleCells::new() }; ACTOR_CAPACITY],
    installed: Cell::new(0),
    restored: Cell::new(0),
    seeded: Cell::new(0),
    owned_slots: Cell::new(0),
    calls: Cell::new(0),
    failures: AtomicU64::new(0),
    ml_installed: Cell::new(0),
    ml_slots: Cell::new(0),
    ml_calls: AtomicI64::new(0),
    ml_keyed: AtomicI64::new(0),
    ml_fixture: AtomicI64::new(0),
    ml_native: AtomicI64::new(0),
    ml_original_test: Cell::new(None),
    ml_scope_test: Cell::new(None),
};
