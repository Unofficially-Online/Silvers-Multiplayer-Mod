//! What the NPC pilot keeps, on the UI thread: the rows, the context tokens and the counters; the counters
//! other threads raise are atomics. The thread's current scope and overflow depth are C thread-locals
//! (c_api.rs `c_vars`). C-named fields are test-visible.
use core::sync::atomic::AtomicI64;

use x4::Cell;

use super::types::{CONTEXTS, Context, LIMIT, Sample};

/// The rows, tokens and counters (C's npc_pilot.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The rows since the last drain (C's npc_pilots).
    pub samples: Cell<[Sample; LIMIT]>,
    /// The context tokens (C's npc_pilot_contexts).
    pub contexts: Cell<[Context; CONTEXTS]>,
    /// Rows in `samples` (C's npc_pilot_count).
    pub count: Cell<u32>,
    /// Tokens in `contexts` (C's npc_pilot_context_count).
    pub context_count: Cell<u32>,
    /// 1 once the pilot is watched (C's npc_pilot_enabled).
    pub enabled: Cell<i32>,
    /// Rows written since the start (C's npc_pilot_calls).
    pub calls: AtomicI64,
    /// Failures (C's npc_pilot_failures).
    pub failures: AtomicI64,
    /// Rows, tokens or depth over the limits (C's npc_pilot_overflows).
    pub overflows: AtomicI64,
    /// The pilot's runs on another thread (C's npc_pilot_foreign).
    pub foreign: AtomicI64,
    /// Runs whose entity has no saved ID (C's npc_pilot_unmapped).
    pub unmapped: AtomicI64,
    /// Runs whose context could not be read (C's npc_pilot_unreadable).
    pub unreadable: AtomicI64,
    /// Rows whose context retired during the run (C's npc_pilot_retired).
    pub retired: Cell<u64>,
    /// Rows whose end could not be read (C's npc_pilot_after_unresolved).
    pub after_unresolved: Cell<u64>,
    /// The start and end sequence (C's npc_pilot_sequence).
    pub sequence: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    samples: Cell::new([Sample::ZERO; LIMIT]),
    contexts: Cell::new([Context::ZERO; CONTEXTS]),
    count: Cell::new(0),
    context_count: Cell::new(0),
    enabled: Cell::new(0),
    calls: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    overflows: AtomicI64::new(0),
    foreign: AtomicI64::new(0),
    unmapped: AtomicI64::new(0),
    unreadable: AtomicI64::new(0),
    retired: Cell::new(0),
    after_unresolved: Cell::new(0),
    sequence: Cell::new(0),
};
