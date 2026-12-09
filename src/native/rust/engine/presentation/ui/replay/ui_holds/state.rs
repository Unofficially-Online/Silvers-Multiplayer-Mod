//! What the UI holds module keeps: X4's hold function, the install, the holds X4 took before the arming and the
//! counters. The install is written on the UI thread (arming, the stop); `on` and the counters are interlocked;
//! the held table is guarded by the module's spin lock.
use x4::{AtomicI32, AtomicI64, Cell};

use super::types::{FREE, Held, KeepFn, NATIVE};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// X4's hold function: the image's, or a test's (uih_native_keep).
    pub native_keep: Cell<Option<KeepFn>>,
    /// Both sites are ours (uih_installed).
    pub installed: Cell<i32>,
    /// The wrapper keeps the UI's holds from the simulation (uih_on; interlocked).
    pub on: AtomicI32,
    /// Each site's five bytes as ours, for the uninstall (uih_patched).
    pub patched: Cell<[[u8; 5]; 2]>,
    /// Holds X4 took natively before the arming (uih_held; under `lock`).
    pub held: Cell<[Held; NATIVE]>,
    /// The spin lock over `held` (uih_lock).
    pub lock: AtomicI32,
    /// UI holds kept from the simulation (uih_adds).
    pub adds: AtomicI64,
    /// UI releases kept from the simulation (uih_drops).
    pub drops: AtomicI64,
    /// Holds passed to X4 (uih_passed_adds).
    pub passed_adds: AtomicI64,
    /// Releases passed to X4 (uih_passed_drops).
    pub passed_drops: AtomicI64,
    /// Components found in the UI's map at the arming (uih_native_count).
    pub native_count: Cell<u32>,
}

/// A counter's start value.
#[allow(clippy::declare_interior_mutable_const)]
const ZERO: AtomicI64 = AtomicI64::new(0);

/// The one state.
pub static STATE: State = State {
    native_keep: Cell::new(None),
    installed: Cell::new(0),
    on: AtomicI32::new(0),
    patched: Cell::new([[0; 5]; 2]),
    held: Cell::new([FREE; NATIVE]),
    lock: AtomicI32::new(0),
    adds: ZERO,
    drops: ZERO,
    passed_adds: ZERO,
    passed_drops: ZERO,
    native_count: Cell::new(0),
};

/// InterlockedIncrement64 of a counter.
pub fn bump(counter: &AtomicI64) {
    counter.fetch_add(1, x4::Ordering::SeqCst);
}

/// A counter's value as C's plain read of a volatile LONG64.
pub fn count(counter: &AtomicI64) -> i64 {
    counter.load(x4::Ordering::Relaxed)
}
