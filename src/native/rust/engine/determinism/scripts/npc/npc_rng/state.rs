//! What the interpreter entry keeps, all on the UI thread: the experiment's rows, keys and current row (a pointer
//! npc_speak and npc_enqueue follow), the counters, and the entry patch's words and flags (gate.c and the tests
//! read them by name).
use x4::Cell;

use super::types::{ExecKey, ExecSample, KEYS, LIMIT};

/// The rows, keys, counters and patch state (C's npc_rng.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The experiment's rows since the last drain (C's npc_exec_samples).
    pub samples: Cell<[ExecSample; LIMIT]>,
    /// The row of the keyed run going on now, NULL outside one (C's npc_exec_current).
    pub current: Cell<*mut ExecSample>,
    /// The experiment's keys (C's npc_exec_keys).
    pub keys: Cell<[ExecKey; KEYS]>,
    /// Rows in `samples` (C's npc_exec_count).
    pub count: Cell<u32>,
    /// Rows written since the start (C's npc_exec_calls).
    pub calls: Cell<u64>,
    /// X4's entry word (C's npc_exec_original_word).
    pub original_word: Cell<u64>,
    /// Our entry word: the jump to the slot's dispatch (C's npc_exec_patched_word).
    pub patched_word: Cell<u64>,
    /// 1 while our word is in X4's entry (C's npc_exec_installed).
    pub installed: Cell<i32>,
    /// The last restore found our word (C's npc_exec_restored).
    pub restored: Cell<i32>,
}

/// The one state.
pub static STATE: State = State {
    samples: Cell::new([ExecSample::ZERO; LIMIT]),
    current: Cell::new(core::ptr::null_mut()),
    keys: Cell::new([ExecKey::ZERO; KEYS]),
    count: Cell::new(0),
    calls: Cell::new(0),
    original_word: Cell::new(0),
    patched_word: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
};
