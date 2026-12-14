//! What scan mode keeps (main thread): X4's functions, the pins' answers, the two sites' bits, the deep scan's
//! counters, why arming failed. The mode's flags, its ship per slot and its counters belong to pilot_stock (imports).
use core::ffi::c_int;

use x4::{CText, Cell};

use super::c_api::Functions;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// X4's can-scan, abort and finish (the deep scan's arming fills them; C tests fill fakes).
    pub functions: Cell<Functions>,
    /// The key case's pin: 0 unchecked, 1 holds, -1 failed.
    pub pins_checked: Cell<c_int>,
    /// The deep scan's pins: 0 unchecked, 1 holds, -1 failed.
    pub scan_pins_checked: Cell<c_int>,
    /// Bits of the sites that hold our jumps (PATCHED_TESTS, PATCHED_BODY).
    pub patched: Cell<c_int>,
    /// Deep-scan steps taken.
    pub scan_ticks: Cell<u64>,
    /// Deep scans finished.
    pub scan_finished: Cell<u64>,
    /// Deep scans aborted off target.
    pub scan_aborted: Cell<u64>,
    /// Deep scans lost with their target.
    pub scan_lost: Cell<u64>,
    /// Why arming the mode failed ("-" when it did not).
    pub why: Cell<CText>,
    /// Why arming the deep scan failed ("-" when it did not).
    pub scan_why: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    functions: Cell::new(Functions::NONE),
    pins_checked: Cell::new(0),
    scan_pins_checked: Cell::new(0),
    patched: Cell::new(0),
    scan_ticks: Cell::new(0),
    scan_finished: Cell::new(0),
    scan_aborted: Cell::new(0),
    scan_lost: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    scan_why: Cell::new(CText::of(c"-")),
};
