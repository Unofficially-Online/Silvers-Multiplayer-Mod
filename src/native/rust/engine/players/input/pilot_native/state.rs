//! What pilot native's part 1 keeps of its own: the text of the last "controller changed" stop (frame thread);
//! the rest of the module state is kept C (c_shared.h).
use x4::Cell;
use x4::c::c_char;

/// The bytes of pnat_changed.
pub const CHANGED_BYTES: usize = 96;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// What stock_controller_changed found, for the stop's why text (frame thread; pilot_inputs' row reads it).
    pub changed: Cell<[c_char; CHANGED_BYTES]>,
}

/// The one instance.
pub static STATE: State = State { changed: Cell::new([0; CHANGED_BYTES]) };
