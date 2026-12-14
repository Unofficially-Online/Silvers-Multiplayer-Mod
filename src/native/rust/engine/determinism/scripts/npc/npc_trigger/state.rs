//! What the NPC trigger keeps, on the UI thread: the cause and execution rows, this tick's cause keys and the
//! counters; the three counters other threads raise are atomics. The thread's current execution, action context
//! and foreign depth are C thread-locals (c_api.rs `c_vars`). C-named fields are test-visible.
use core::sync::atomic::AtomicI64;

use x4::Cell;

use super::types::{CAUSE_KEYS, CAUSE_LIMIT, Cause, CauseKey, TRIGGER_LIMIT, Trigger};

/// The rows and counters (C's npc_trigger.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The cause rows since the last drain (C's npc_causes).
    pub causes: Cell<[Cause; CAUSE_LIMIT]>,
    /// The execution rows since the last drain (C's npc_triggers).
    pub triggers: Cell<[Trigger; TRIGGER_LIMIT]>,
    /// This tick's cause keys (C's npc_cause_keys).
    pub cause_keys: Cell<[CauseKey; CAUSE_KEYS]>,
    /// Rows in `causes` (C's npc_cause_count).
    pub cause_count: Cell<u32>,
    /// Rows in `triggers` (C's npc_trigger_count).
    pub trigger_count: Cell<u32>,
    /// Causes written since the start (C's npc_cause_calls).
    pub cause_calls: Cell<u64>,
    /// Executions written since the start (C's npc_trigger_calls).
    pub trigger_calls: Cell<u64>,
    /// The tick `cause_keys` belong to (C's npc_cause_key_tick).
    pub cause_key_tick: Cell<u64>,
    /// Named executions seen (C's npc_trigger_seen).
    pub seen: AtomicI64,
    /// MD or unreadable runs on another thread (C's npc_trigger_foreign_thread).
    pub foreign_thread: AtomicI64,
    /// Executions written without a key (C's npc_trigger_unsupported).
    pub unsupported: AtomicI64,
}

/// The one state.
pub static STATE: State = State {
    causes: Cell::new([Cause::ZERO; CAUSE_LIMIT]),
    triggers: Cell::new([Trigger::ZERO; TRIGGER_LIMIT]),
    cause_keys: Cell::new([CauseKey::ZERO; CAUSE_KEYS]),
    cause_count: Cell::new(0),
    trigger_count: Cell::new(0),
    cause_calls: Cell::new(0),
    trigger_calls: Cell::new(0),
    cause_key_tick: Cell::new(0),
    seen: AtomicI64::new(0),
    foreign_thread: AtomicI64::new(0),
    unsupported: AtomicI64::new(0),
};
