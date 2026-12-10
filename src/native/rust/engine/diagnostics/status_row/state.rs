//! The cut counts (UI thread; the total Interlocked), in C's statics' types (tests read them by C name).
use core::ffi::c_char;

use x4::{AtomicI64, Cell};

use super::types::{NAME, NAMES};

/// The status row cut's state (C's srow_* statics).
#[repr(C, align(16))]
pub struct State {
    /// Rows cut, all methods (srow_cuts; Interlocked).
    pub cuts: AtomicI64,
    /// The methods cut, in the order of their first cut (srow_names).
    pub names: Cell<[[c_char; NAME]; NAMES]>,
    /// Each named method's cuts (srow_name_cuts).
    pub name_cuts: Cell<[u64; NAMES]>,
    /// Methods named (srow_name_count).
    pub name_count: Cell<u32>,
    /// Cuts of methods beyond the table (srow_unnamed).
    pub unnamed: Cell<u64>,
}

/// The one instance.
pub static STATE: State = State {
    cuts: AtomicI64::new(0),
    names: Cell::new([[0; NAME]; NAMES]),
    name_cuts: Cell::new([0; NAMES]),
    name_count: Cell::new(0),
    unnamed: Cell::new(0),
};
