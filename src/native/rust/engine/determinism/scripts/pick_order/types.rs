//! Pick order's limits, modes and row (C: determinism/scripts/pick_order/types.h).
use x4::data::node;
use x4::{AtomicI64, Cell};

/// The four copies of X4's pick function.
pub const TARGETS: usize = 4;
/// Rows of the window kept in the ring.
pub const RING: usize = 8192;
/// Entries a table may hold to be walked by us.
pub const MAX: usize = 1024;
/// Node chunks followed.
pub const CHUNKS: usize = 48;
/// Bytes of one node in a chunk.
pub const NODE_BYTES: usize = node::SELECTION_TABLE_NODE_SIZE as usize;
/// Ticks a row window spans at most.
pub const WINDOW_TICKS: u64 = 600;
/// The boot phase in which the session's frames are admitted.
pub const PHASE_ADMITTED: i32 = 3;
/// A table's pick mode: one weighted draw (modes 0-2 take the first key).
pub const PICK_WEIGHTED: i32 = 3;
/// A table's pick mode: a weighted draw, a second one when the first ran out.
pub const PICK_WEIGHTED_TWICE: i32 = 4;
/// C's 0xffffffff from po_pool / po_tree: the entries do not fit or the pool does not account for the size.
pub const NOT_HELD: u32 = u32::MAX;

x4::c_enum! {
    /// What the module does (native_gate_pick_order); C's po_mode.
    pub Mode: i32 {
        /// Not armed.
        OFF = 0,
        /// X4's walk order is used; both picks are computed and rowed.
        OBSERVE = 1,
        /// The default: the walk is in node-pool order.
        CANONICAL = 2,
    }
}

/// One row of the window (C's po_row_t): written by the picking thread, published by `ready` = its index.
#[repr(C)]
pub struct RowCells {
    /// The row's index when complete, -1 while being written.
    pub ready: AtomicI64,
    /// The gate tick it was written in.
    pub tick: Cell<u64>,
    /// The call site of the pick (RVA of the call), 0 when unknown.
    pub caller: Cell<u32>,
    /// Entries of the table.
    pub size: Cell<u32>,
    /// The table's total weight.
    pub total: Cell<u32>,
    /// The last draw.
    pub draw: Cell<u32>,
    /// Which of the four pick copies.
    pub target: Cell<u32>,
    /// The pool position of X4's pick (-1 none).
    pub native: Cell<u32>,
    /// The pool position of the canonical pick (-1 none).
    pub canon: Cell<u32>,
    /// The table's pick mode.
    pub mode: Cell<i32>,
    /// 1 when the two picks differ.
    pub moved: Cell<u8>,
}

x4::cell_struct!(RowCells { ready, tick, caller, size, total, draw, target, native, canon, mode, moved });

const _: () = assert!(size_of::<RowCells>() == 56);
