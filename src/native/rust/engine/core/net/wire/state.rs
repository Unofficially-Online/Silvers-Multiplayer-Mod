//! What the wire keeps: one byte whose ADDRESS is the stand-in own proposal; it has no other state.
use ::core::ffi::c_char;

use x4::Cell;

x4::hub! {
    /// The stand-in own proposal (C's gate_proposal_any): passed as the proposal, it skips the own-slot comparison
    /// (a joiner's early permits). Only its address matters; nobody writes it. A static, so that no compiler merges
    /// it with an empty text: a real empty proposal is still compared.
    pub static PROPOSAL_ANY: Cell<[c_char; 1]> = Cell::new([0]) => "gate_proposal_any";
}
