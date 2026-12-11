//! What the NPC action rows keep, all on the UI thread: the rows, the current row and the speech owner (pointers
//! C neighbours and the tests follow; a test points them at its own record), the cue-name cache md/cue_name.h
//! fills, the counters and the reader switch. C-named fields are test-visible.
use x4::Cell;

use super::types::{Action, LIMIT, NAME_LIMIT, NameEntry};

/// The rows, cache and counters (C's npc_action.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The rows since the last drain (C's npc_actions).
    pub actions: Cell<[Action; LIMIT]>,
    /// The row of the action running now, NULL outside one (C's npc_current).
    pub current: Cell<*mut Action>,
    /// The row of the speech action that may ask for speech now (C's npc_speech_owner; npc_enqueue reads it).
    pub speech_owner: Cell<*mut Action>,
    /// The cue-name cache (C's npc_names; md/cue_name.h reads and writes it).
    pub names: Cell<[NameEntry; NAME_LIMIT]>,
    /// Rows in `actions` (C's npc_action_count).
    pub count: Cell<u32>,
    /// Rows written since the start (C's npc_action_calls).
    pub calls: Cell<u64>,
    /// 1: something drains the rows (C's npc_action_rows; native_gate_npc_lifecycle).
    pub rows: Cell<i32>,
}

/// The one state.
pub static STATE: State = State {
    actions: Cell::new([Action::ZERO; LIMIT]),
    current: Cell::new(core::ptr::null_mut()),
    speech_owner: Cell::new(core::ptr::null_mut()),
    names: Cell::new([NameEntry::ZERO; NAME_LIMIT]),
    count: Cell::new(0),
    calls: Cell::new(0),
    rows: Cell::new(0),
};
