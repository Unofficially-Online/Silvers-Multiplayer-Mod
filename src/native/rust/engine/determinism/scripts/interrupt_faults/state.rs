//! What the module keeps.
use core::sync::atomic::AtomicI64;

use x4::Cell;

use super::{RING, SITES};

/// One recorded fault. Written by the thread that reserved its index, then published through `ready`.
#[repr(C)]
pub struct Fault {
    /// The row's index plus one once the other fields are complete (0: not yet).
    pub ready: AtomicI64,
    /// The gate's tick.
    pub tick: Cell<u64>,
    /// The caller's program counter (as an offset into X4's image, or 0).
    pub pc: Cell<u64>,
    /// The fault site.
    pub site: Cell<u32>,
    /// The actor slot.
    pub actor: Cell<u32>,
    /// The nesting depth.
    pub depth: Cell<u32>,
    /// The script's name (our copy, ended by 0).
    pub script: Cell<[u8; 96]>,
}

impl Fault {
    /// An empty row.
    const fn new() -> Self {
        Self {
            ready: AtomicI64::new(0),
            tick: Cell::new(0),
            pc: Cell::new(0),
            site: Cell::new(0),
            actor: Cell::new(0),
            depth: Cell::new(0),
            script: Cell::new([0; 96]),
        }
    }
}

/// The module's state (16-aligned: C reads the counters).
#[repr(C, align(16))]
pub struct State {
    /// The kept rows. Written by the faulting threads, read by the UI thread (Lua).
    pub ring: [Fault; RING],
    /// Faults seen per site (any thread, interlocked).
    pub counts: [AtomicI64; SITES],
    /// Rows handed out (any thread, interlocked).
    pub rows: AtomicI64,
    /// Faults seen in all (any thread, interlocked).
    pub total: AtomicI64,
    /// Rows the interrupt observer dropped (written by interrupt.h's thread).
    pub interrupt_dropped: Cell<u64>,
    /// Rows the interrupt step observer dropped (the UI thread).
    pub step_dropped: Cell<u64>,
    /// Rows the nested action observer dropped.
    pub nested_action_dropped: Cell<u64>,
    /// Rows the NPC action observer dropped.
    pub npc_action_dropped: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    ring: [const { Fault::new() }; RING],
    counts: [const { AtomicI64::new(0) }; SITES],
    rows: AtomicI64::new(0),
    total: AtomicI64::new(0),
    interrupt_dropped: Cell::new(0),
    step_dropped: Cell::new(0),
    nested_action_dropped: Cell::new(0),
    npc_action_dropped: Cell::new(0),
};
