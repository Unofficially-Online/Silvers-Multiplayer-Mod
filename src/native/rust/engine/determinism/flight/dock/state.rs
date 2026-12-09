//! The module's state: whether the evaluator pins were checked.
use x4::Flag;

/// Everything the module keeps.
#[repr(C, align(16))]
pub struct State {
    /// The three evaluator functions matched their pins; set once by the first caller (census or UI thread).
    pub pins_verified: Flag,
}

/// The module's state.
pub static STATE: State = State { pins_verified: Flag::new(false) };
