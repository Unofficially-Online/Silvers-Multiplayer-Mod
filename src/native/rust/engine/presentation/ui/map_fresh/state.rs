//! What map fresh keeps: the refresh counts (frame thread, interlocked) and the tests' hooks.
use core::sync::atomic::AtomicI64;

use x4::Cell;

use super::c_api::ObjectTest;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Places refreshed.
    pub added: AtomicI64,
    /// Places asked for that are not here (or no sector or highway).
    pub missing: AtomicI64,
    /// Faults caught while refreshing or measuring.
    pub faults: AtomicI64,
    /// Tests only: finds a place's object by runtime ID in place of the join's lookup.
    pub object_test: Cell<ObjectTest>,
    /// Tests only: a runtime ID's portable key in place of the world identity's.
    pub key_test: Cell<Option<extern "C" fn(u64) -> u64>>,
    /// The diagnostic row's pins: 0 not asked, 1 fine, -1 refused (mfresh_row's function-local static).
    pub row_pins: Cell<i32>,
}

/// The one state.
pub static STATE: State = State {
    added: AtomicI64::new(0),
    missing: AtomicI64::new(0),
    faults: AtomicI64::new(0),
    object_test: Cell::new(None),
    key_test: Cell::new(None),
    row_pins: Cell::new(0),
};
