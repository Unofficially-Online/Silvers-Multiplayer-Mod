//! What worker layout keeps. Armed from the probe and restored at the stop on the UI thread, applied and checked by
//! the gate thread in path_release; `jolt_value` is read by Jolt's threads, `pending` across threads (Interlocked);
//! the tests set every field, and their own X4 functions.
use core::ffi::c_void;

use x4::{AtomicI32, CText, Cell, Flag};

use super::types::VECTORS;

/// X4's batch vector reserve (std::vector<Batch>::_Reallocate_exactly(vector, n)).
pub type ReserveFn = extern "C" fn(*mut c_void, u64);
/// X4's batch list constructor (list at element+8, element).
pub type CtorFn = extern "C" fn(*mut c_void, *mut c_void) -> *mut c_void;
/// X4's _Destroy_range(first, last) of batches.
pub type DestroyFn = extern "C" fn(*mut c_void, *mut c_void);

/// Worker layout's state (C's wlay_* variables).
#[repr(C, align(16))]
pub struct State {
    /// X4's reserve of a batch vector, set by the arm when NULL (the tests set their own).
    pub reserve: Cell<Option<ReserveFn>>,
    /// X4's batch list constructor, set by the arm when NULL.
    pub ctor: Cell<Option<CtorFn>>,
    /// X4's destroy of a batch range, set by the arm when NULL.
    pub destroy: Cell<Option<DestroyFn>>,
    /// The wanted worker count W (the arm).
    pub workers: Cell<u32>,
    /// The PC's own job thread count, read at the arm.
    pub native_workers: Cell<u32>,
    /// The batches per vector for W (the arm).
    pub layout: Cell<[u32; VECTORS]>,
    /// The batches per vector X4 had at the apply.
    pub native: Cell<[u32; VECTORS]>,
    /// Each vector's round-robin index X4 had at the apply (u32::MAX when unreadable).
    pub next: Cell<[u32; VECTORS]>,
    /// Test only: another PC's worker count to lay out first (0 = none).
    pub pc: Cell<u32>,
    /// Test only: the batches per vector for `pc` (zeros when none).
    pub pc_layout: Cell<[u32; VECTORS]>,
    /// 1 from the arm until the apply or the stop takes it (Interlocked; core/gate.c reads it).
    pub pending: AtomicI32,
    /// Armed: the Jolt entry is ours and the layout waits for or holds W.
    pub armed: Flag,
    /// The batches are laid out for W.
    pub applied: Flag,
    /// The Jolt entry holds ours.
    pub jolt: Flag,
    /// The last stop restored the entry and disarmed.
    pub restored: Flag,
    /// The gate's tick at the apply.
    pub pass_at_tick: Cell<u64>,
    /// Agents on X4's new-agent list at the apply (dealt at that pass, into the new layout).
    pub pending_agents: Cell<u64>,
    /// What the Jolt entry answers while armed; read by Jolt's threads.
    pub jolt_value: AtomicI32,
    /// The last step of the arm or the apply, or why it failed.
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    reserve: Cell::new(None),
    ctor: Cell::new(None),
    destroy: Cell::new(None),
    workers: Cell::new(0),
    native_workers: Cell::new(0),
    layout: Cell::new([0; VECTORS]),
    native: Cell::new([0; VECTORS]),
    next: Cell::new([0; VECTORS]),
    pc: Cell::new(0),
    pc_layout: Cell::new([0; VECTORS]),
    pending: AtomicI32::new(0),
    armed: Flag::new(false),
    applied: Flag::new(false),
    jolt: Flag::new(false),
    restored: Flag::new(false),
    pass_at_tick: Cell::new(0),
    pending_agents: Cell::new(0),
    jolt_value: AtomicI32::new(0),
    stage: Cell::new(CText::of(c"idle")),
};
