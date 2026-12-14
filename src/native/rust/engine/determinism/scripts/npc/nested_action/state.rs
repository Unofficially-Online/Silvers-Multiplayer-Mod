//! What the nested action rows keep, all on the UI thread: the rows, the row of the action running now (a pointer
//! npc_action follows and a test aims at its own record) and the counters. The installation state is C's
//! (nested_action/c_shared.h).
use x4::Cell;

use super::types::{LIMIT, Sample};

/// The rows and counters (C's nested_action.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The rows since the last drain (C's nested_actions).
    pub actions: Cell<[Sample; LIMIT]>,
    /// The row of the action running now, NULL outside one (C's nested_current).
    pub current: Cell<*mut Sample>,
    /// Rows in `actions` (C's nested_action_count).
    pub count: Cell<u32>,
    /// Rows written since the start (C's nested_action_calls).
    pub calls: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    actions: Cell::new([Sample::ZERO; LIMIT]),
    current: Cell::new(core::ptr::null_mut()),
    count: Cell::new(0),
    calls: Cell::new(0),
};
