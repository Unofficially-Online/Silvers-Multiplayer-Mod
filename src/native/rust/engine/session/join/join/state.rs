//! What the join keeps in Rust so far: PORD's switch and counts. The UI thread sets the switch (join/c_kept_lua.h); the
//! admission (main thread) walks and writes the count, the dropped orders and the joiner's classes; the status row
//! reads them.
use x4::Cell;
use x4::c::c_int;

use super::orders_walk::CLASSES;

/// The module's state (C's join_pord_* of session/join/join/path_orders.h).
#[repr(C, align(16))]
pub struct State {
    /// native_gate_join_porders: the joiner drops the Path orders its load queued.
    pub on: Cell<c_int>,
    /// The joiner's queued orders at the admission's end (all ones: the list was unreadable).
    pub count: Cell<u64>,
    /// Orders destroyed by the drop.
    pub dropped: Cell<u64>,
    /// The joiner's commonest order classes: vtables as 9.00 RVAs (0 = none).
    pub classes: Cell<[u32; CLASSES]>,
    /// How many orders of each class.
    pub class_counts: Cell<[u32; CLASSES]>,
}

/// The one state.
pub static STATE: State = State {
    on: Cell::new(0),
    count: Cell::new(0),
    dropped: Cell::new(0),
    classes: Cell::new([0; CLASSES]),
    class_counts: Cell::new([0; CLASSES]),
};
