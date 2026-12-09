//! Whether the per-ship hooks report updates to the construction fixture.
use x4::Ordering;

use super::state::{LEAN_MODE, OBSERVING};
use super::types::LeanMode;

/// Tells whether a reserved ship is observed (any thread): a plain read in lean mode, else C's locked read.
pub fn is_observing() -> bool {
    // C's locked read is InterlockedCompareExchange(&x, 0, 0): the same value as a SeqCst load (PORT.md 3.8).
    let order = if LEAN_MODE.get() != LeanMode::OFF { Ordering::Relaxed } else { Ordering::SeqCst };
    OBSERVING.load(order) != 0
}
