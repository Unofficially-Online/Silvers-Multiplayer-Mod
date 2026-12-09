//! What own predict's Rust parts keep: the four feel rules (set on the UI thread before the arming; read by the
//! kept C parts on the frame thread). The rest of the module's state is C-owned for now (c_shared.h).
use x4::Cell;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// native_gate_own_predict_stop: 1 on (the UI thread before the arming).
    pub stop_rule: Cell<i32>,
    /// native_gate_own_predict_turns: 1 on.
    pub turns_rule: Cell<i32>,
    /// native_gate_own_predict_zones: 1 on.
    pub zones_rule: Cell<i32>,
    /// native_gate_own_predict_smooth: 1 on.
    pub smooth_rule: Cell<i32>,
}

/// The one state.
pub static STATE: State = State {
    stop_rule: Cell::new(1),
    turns_rule: Cell::new(1),
    zones_rule: Cell::new(1),
    smooth_rule: Cell::new(1),
};
