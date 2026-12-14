//! Interrupt faults: what the AI observers could not record, counted and never fatal.
//! The observers only watch, so a failed read, a full table or an exception passing through must not end a
//! session. A full table counts as dropped until drained. Any other failure is counted per site, and the
//! first rows of each site name it (the INTERRUPT_FAULT_ROW rows).
//! On with the interrupt hooks: native_gate_interrupt_diag (on in every session).
//! Limits: with native_gate_interrupt_rng (excluded) a fault stops the gate, reason 68, alike on every client.
//! History: docs/native/history/interrupt_faults.md
mod c_api;
mod faults_count;
mod lua_export;
mod state;
mod status_write;

pub use faults_count::{fault, reset};
pub use state::STATE;
pub use status_write::{row, status};

/// How many rows of each fault site are kept.
pub const ROWS_PER_SITE: u32 = 4;

x4::c_enum! {
    /// Where an observer failed (a fault site; C passes any integer, so this is a number with names).
    pub Site: u32 {
        /// Fault site: the observer ran on the wrong thread.
        THREAD = 0,
        /// Fault site: a read of X4 failed.
        READ = 1,
        /// Fault site: the end of a run did not match.
        END = 2,
        /// Fault site: an exception passed through a run.
        UNWIND = 3,
        /// Fault site: an exception passed through an event handler.
        EVENT_UNWIND = 4,
        /// Fault site: a step row found no RNG word.
        STEP_RNG = 5,
        /// Fault site: a step row could not read.
        STEP_READ = 6,
        /// Fault site: a step row could not read after.
        STEP_AFTER = 7,
        /// Fault site: an exception passed through a step.
        STEP_UNWIND = 8,
        /// Fault site: an action row found no RNG word.
        ACTION_RNG = 9,
        /// Fault site: the nested action depth was off.
        ACTION_DEPTH = 10,
        /// Fault site: an action frame was unreadable.
        ACTION_FRAME = 11,
        /// Fault site: an action row could not read.
        ACTION_READ = 12,
        /// Fault site: an action row could not read after.
        ACTION_AFTER = 13,
        /// Fault site: an exception passed through an action.
        ACTION_UNWIND = 14,
        /// Fault site: an NPC row found no RNG word.
        NPC_RNG = 15,
        /// Fault site: an NPC script name was unreadable.
        NPC_NAME = 16,
        /// Fault site: the NPC action depth was off.
        NPC_DEPTH = 17,
        /// Fault site: an NPC frame was unreadable.
        NPC_FRAME = 18,
        /// Fault site: an NPC row could not read.
        NPC_READ = 19,
        /// Fault site: an NPC row could not read after.
        NPC_AFTER = 20,
        /// Fault site: an exception passed through an NPC action.
        NPC_UNWIND = 21,
    }
}

/// How many fault sites there are.
pub const SITES: usize = 22;
/// The most bytes of a script name a row keeps (its field holds one more, for the 0).
pub const SCRIPT_NAME_MAX: usize = 95;
/// How many rows the ring holds in all.
pub const RING: usize = SITES * ROWS_PER_SITE as usize;

/// The name each site carries in the rows, by site number.
pub const NAMES: [&str; SITES] = [
    "thread",
    "read",
    "end",
    "unwind",
    "event_unwind",
    "step_rng",
    "step_read",
    "step_after",
    "step_unwind",
    "action_rng",
    "action_depth",
    "action_frame",
    "action_read",
    "action_after",
    "action_unwind",
    "npc_rng",
    "npc_name",
    "npc_depth",
    "npc_frame",
    "npc_read",
    "npc_after",
    "npc_unwind",
];
