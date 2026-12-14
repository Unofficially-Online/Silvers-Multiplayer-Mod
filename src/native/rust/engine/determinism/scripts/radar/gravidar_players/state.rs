//! What Gravidar players keeps: the pass list (MoveWorker writes, the radar thread's stubs read), the install (kept C
//! arming and restore through the C names), the counters (MoveWorker) and the scanned marks' counters.
use x4::{AtomicI32, CText, Cell, Flag};

use super::c_api::SectorTestFn;
use super::types::TableCells;

/// The list, the install and the counters (C's gravidar_players.h and scanned.h statics; the page stays C).
#[repr(C, align(16))]
pub struct State {
    /// The pass's list read by the stubs.
    pub table: TableCells,
    /// Run's two sites are ours (kept C arming and restore).
    pub installed: Flag,
    /// The restore put them back.
    pub restored: Flag,
    /// A site is being switched (interlocked; kept C).
    pub any: AtomicI32,
    /// Passes listed.
    pub passes: Cell<u64>,
    /// Sectors listed over all passes.
    pub extra: Cell<u64>,
    /// View points whose sector was player 1's or listed already.
    pub shared: Cell<u64>,
    /// View points without a sector in the list.
    pub nowhere: Cell<u64>,
    /// Failures (kept C).
    pub failures: Cell<u64>,
    /// The last pass's hash of the listed sectors' portable IDs.
    pub list: Cell<u64>,
    /// The last pass's count.
    pub last: Cell<u32>,
    /// Where arming or the restore stopped.
    pub stage: Cell<CText>,
    /// The measurement's period in ticks (0: always on; kept C arming sets it).
    pub every: Cell<u32>,
    /// The radar join's wait (us) by whether the pass had extra sectors (0 off, 1 on).
    pub wait_us: Cell<[u64; 2]>,
    /// Joins counted, by the same.
    pub wait_n: Cell<[u64; 2]>,
    /// Tests: the view points' sectors.
    pub sector_test: Cell<Option<SectorTestFn>>,
    /// Tests: the view points counted.
    pub points_test: Cell<u32>,
    /// The scanned marks are armed (native_gate_gravidar_scanned).
    pub scan_on: Flag,
    /// Zone sorts marked.
    pub scan_steps: Cell<u64>,
    /// Sectors marked over them.
    pub scan_sorted: Cell<u64>,
    /// Zone sorts left to X4's whole order.
    pub scan_all: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    table: TableCells {
        count: x4::AtomicU32::new(0),
        pos: x4::AtomicU32::new(0),
        own: Cell::new(0),
        index: Cell::new([0; super::types::MAX]),
    },
    installed: Flag::new(false),
    restored: Flag::new(false),
    any: AtomicI32::new(0),
    passes: Cell::new(0),
    extra: Cell::new(0),
    shared: Cell::new(0),
    nowhere: Cell::new(0),
    failures: Cell::new(0),
    list: Cell::new(0),
    last: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    every: Cell::new(0),
    wait_us: Cell::new([0; 2]),
    wait_n: Cell::new([0; 2]),
    sector_test: Cell::new(None),
    points_test: Cell::new(0),
    scan_on: Flag::new(false),
    scan_steps: Cell::new(0),
    scan_sorted: Cell::new(0),
    scan_all: Cell::new(0),
};
