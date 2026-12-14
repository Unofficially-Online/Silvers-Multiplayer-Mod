//! What swarm seed keeps: written on the UI thread at arming and at the stop.
use x4::{CText, Cell};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 while the site holds our byte.
    pub installed: Cell<i32>,
    /// Why the last arming refused ("-": none).
    pub why: Cell<CText>,
}

/// The one state.
pub static STATE: State = State { installed: Cell::new(0), why: Cell::new(CText::of(c"-")) };
