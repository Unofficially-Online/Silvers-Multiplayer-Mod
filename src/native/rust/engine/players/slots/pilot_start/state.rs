//! What pilot start keeps of its own: only the tests' stand-in for the world's identities. Every pending start is
//! pilot_slots' (pstart[]).
use x4::Cell;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// C tests: answers in place of the world's identities (saved ID -> runtime ID); None in a game.
    pub reverse_test: Cell<Option<extern "C" fn(u64) -> u64>>,
}

/// The one state.
pub static STATE: State = State { reverse_test: Cell::new(None) };
