//! What pilot fresh keeps. All on the main thread except the status row (UI thread) and the Lua switch.
use x4::state::{CText, Flag};
use x4::{Address, Cell};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Whether the fresh read is on; a fault or the probe turns it off (main thread; the Lua switch writes it).
    pub on: Flag,
    /// The controller of the last cursor read (NULL when its vtable was unreadable), written by the cursor step.
    pub controller: Cell<Address>,
    /// The vtable that controller had then.
    pub vtable: Cell<Address>,
    /// The step of the last cursor read.
    pub tick: Cell<u64>,
    /// Reports whose cursor was read again.
    pub read: Cell<u64>,
    /// Reports whose cursor bytes changed.
    pub changed: Cell<u64>,
    /// Reports left as they were.
    pub refused: Cell<u64>,
    /// Why it is off or what happened last ("-" or "fault"); NULL only in a test.
    pub why: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    on: Flag::new(true),
    controller: Cell::new(Address::NULL),
    vtable: Cell::new(Address::NULL),
    tick: Cell::new(0),
    read: Cell::new(0),
    changed: Cell::new(0),
    refused: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
};
