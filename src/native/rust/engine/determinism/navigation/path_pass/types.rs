//! Path pass's X4 places and numbers (the macros of path_pass/types.h, compared with C in c_api.rs's constants) and
//! the records of path_parallel it reads in place (path_parallel's types; their C layouts checked here too).
use core::ffi::c_void;

use x4::Address;
use x4::data::{navigation_agent, pathing_manager, pathing_state, rw_lock};
use x4::image;

/// path_parallel's records, read in place in its tables (C's ppar_list, ppar_task, ppar_job).
pub use super::super::path_parallel::types::{Job, List, Task};

/// The call's bytes: `e8 rel32` (C's literal 5).
pub const CALL_BYTES: usize = 5;
/// The `call` opcode.
pub const CALL_OPCODE: u8 = 0xe8;
/// The events table's room (PPASS_EVENTS).
pub const EVENTS: usize = 4096;
/// The most batches path_parallel's table holds (PPAR_MAX_BATCHES).
pub const MAX_BATCHES: usize = 64;
/// The switch's tries before it gives up busy (C's literal 200).
pub const SWITCH_ATTEMPTS: u32 = 200;
/// Our page's bytes (C's VirtualAlloc of 0x1000).
pub const PAGE_BYTES: usize = 0x1000;

/// The manager's read/write lock {LONG readers; CRITICAL_SECTION +8; HANDLE event +0x30} (PPASS_M_LOCK).
pub const MANAGER_LOCK: usize = pathing_manager::READERS;
/// The lock's CRITICAL_SECTION (C's `l + 8`).
pub const LOCK_SECTION: usize = 8;
/// The lock's event (X4_OFF_RW_LOCK_EVENT).
pub const LOCK_EVENT: usize = rw_lock::EVENT;
/// The map of all agents by runtime ID: its header (PPASS_M_MAP).
pub const MAP: usize = pathing_manager::AGENTS;
/// The new agents' list {size, sentinel} (PPASS_M_NEW).
pub const NEW_AGENTS: usize = pathing_manager::NEW_AGENTS;
/// The first batch vector's begin; the second (kind 3) lies 0x18 further.
pub const BATCHES: usize = pathing_manager::BATCHES;
/// The first batch vector's end.
pub const BATCHES_END: usize = pathing_manager::BATCHES_END;
/// From one batch vector to the next {begin, end, capacity}.
pub const VECTOR_STRIDE: usize = 0x18;
/// One batch's bytes in a vector.
pub const BATCH_BYTES: usize = 0x20;
/// A batch's member count.
pub const BATCH_MEMBERS: usize = 8;
/// The pass's game time (double) in the manager (PPAR_M_TIME).
pub const PASS_TIME: usize = pathing_manager::PASS_TIME;

/// A map node's parent (and the header's root).
pub const NODE_PARENT: usize = 0;
/// A map node's left child.
pub const NODE_LEFT: usize = 8;
/// A map node's right child.
pub const NODE_RIGHT: usize = 0x10;
/// A map node's key (the runtime ID); the header's leftmost node.
pub const NODE_KEY: usize = 0x20;
/// A map node's agent; the header's size.
pub const NODE_AGENT: usize = 0x28;
/// The new agents' list: its sentinel; a node's next.
pub const LIST_NEXT: usize = 8;
/// A new agents' list node's Agent (X4_OFF_PATHING_LIST_NODE_AGENT).
pub const LIST_NODE_AGENT: usize = x4::data::pathing_list_node::proposed::AGENT;

/// The Agent's flight model (PPASS_MODEL).
pub const MODEL: usize = navigation_agent::FLIGHT_MODEL;
/// The flight model's kind: its vtable's slot at this byte offset.
pub const MODEL_KIND_SLOT: usize = 0x78;
/// The kind of the batches of the second vector.
pub const KIND3: i32 = 3;
/// The Agent's object (PPAR_OBJECT); its runtime ID at +8.
pub const OBJECT: usize = navigation_agent::COMPONENT;
/// The object's runtime ID.
pub const OBJECT_ID: usize = 8;
/// The first path vector {begin, end} (X4_OFF_NAVIGATION_AGENT_PATH_FIRST).
pub const PATH_FIRST: usize = navigation_agent::PATH_FIRST;
/// The first path vector's end (C's literal 0x6b0).
pub const PATH_FIRST_END: usize = 0x6b0;
/// The second path vector's begin (C's literal 0x6c0).
pub const PATH_SECOND: usize = 0x6c0;
/// The second path vector's end (C's literal 0x6c8).
pub const PATH_SECOND_END: usize = 0x6c8;
/// A path entry's bytes (PPASS_ENTRY).
pub const ENTRY: u32 = navigation_agent::proposed::PATH_ENTRY_SIZE;
/// One pathing-state bank's bytes (PPASS_STRIDE).
pub const STRIDE: u32 = pathing_state::BANK_SIZE;
/// The path point count in a bank (PPASS_COUNT_AT).
pub const COUNT_AT: usize = navigation_agent::BANK_PATH_POINT_COUNT;

/// X4's RunPass(manager) (ppass_fn).
pub type PassFn = extern "C" fn(*mut c_void);
/// X4's per-agent sync QueueWaypointEvents(agent, list) (ppass_agent_fn); AssignAgentToBatch(manager, agent).
pub type PairFn = extern "C" fn(*mut c_void, *mut c_void);
/// The flight model's kind (a virtual call on the model).
pub type KindFn = extern "C" fn(*mut c_void) -> i32;
/// X4's on-demand thread block set-up.
pub type InitFn = extern "C" fn();

/// Run's call of RunPass in the running image (C's `X4P(PPASS_CALL)`).
pub fn call_at() -> Address {
    image::address(pathing_manager::site::RUN_CALL_RUN_PASS.rva)
}

/// RunPass's entry in the running image (C's `X4P(PPASS_RUNPASS)`).
pub fn run_pass_at() -> Address {
    image::address(pathing_manager::function::RUN_PASS.rva)
}

/// One event of the key stage: the agent's runtime ID and its task (C's ppass_event).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Event {
    /// The agent's runtime ID (0: no object).
    pub key: u64,
    /// The task's index.
    pub task: u32,
    /// C's tail padding.
    pub pad: u32,
}

/// A list node's next (C's ppar_node: next, prev, X4's value; 0x40 bytes).
pub const NODE_NEXT: usize = 0;
/// A list node's previous.
pub const NODE_PREV: usize = 8;

/// The byte offset of task `i`'s list in path_parallel's task table.
pub const TASK_LIST: usize = core::mem::offset_of!(Task, list);
/// The byte offset of a list's size.
pub const LIST_SIZE: usize = core::mem::offset_of!(List, size);
