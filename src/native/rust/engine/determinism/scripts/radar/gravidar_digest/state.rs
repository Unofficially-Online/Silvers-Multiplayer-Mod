//! The module's state and its record types. The UI thread arms, takes the digest each tick and reads the rows.
use x4::{AtomicI64, CText, Cell, Flag, OwnTable};

/// Nodes of one unit tree, at most.
pub const NODE_CAP: usize = 200_000;
/// Field sectors of the sector list, at most.
pub const SECTOR_CAP: usize = 4096;
/// Entries of the last-state table (a power of two).
pub const TABLE: usize = 131_072;
/// Rows kept.
pub const RING: usize = 32_768;
/// Most ticks of rows that may be asked for.
pub const ROW_TICKS_MAX: u32 = 1_000_000;

x4::c_enum! {
    /// What a change row describes.
    pub RowKind: u8 {
        /// An active radar unit: factor, class and the three scan times.
        ACTIVE = 0,
        /// A passive radar unit: factor and class.
        PASSIVE = 1,
        /// A field sector: attention and deadline.
        SECTOR = 2,
    }
}

/// The last state of one keyed unit or sector.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Last {
    /// The portable key (0: free slot).
    pub key: u64,
    /// Hash of the three scan times.
    pub times: u64,
    /// The radar factor bits (a sector: its attention).
    pub factor: u32,
    /// The class RVA (a sector: 1).
    pub extra: u32,
    /// The row kind.
    pub kind: u8,
    /// Explicit tail padding (the C struct's).
    pub pad: [u8; 7],
}

/// One change row.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct DigestRow {
    /// The tick of the change.
    pub tick: u64,
    /// The portable key.
    pub key: u64,
    /// The scan times (a sector: its deadline first).
    pub v: [u64; 3],
    /// The radar factor bits (a sector: its attention).
    pub factor: u32,
    /// The class RVA.
    pub extra: u32,
    /// The row kind.
    pub kind: u8,
    /// The key class.
    pub klass: u8,
    /// 1 for a first sighting.
    pub first: u8,
    /// Explicit tail padding (the C struct's).
    pub pad: [u8; 5],
}

/// An empty last-state entry.
pub const NO_LAST: Last = Last { key: 0, times: 0, factor: 0, extra: 0, kind: 0, pad: [0; 7] };
/// An empty row.
pub const NO_ROW: DigestRow =
    DigestRow { tick: 0, key: 0, v: [0; 3], factor: 0, extra: 0, kind: 0, klass: 0, first: 0, pad: [0; 5] };

x4::plain_struct!(Last { key, times, factor, extra, kind, pad });
x4::plain_struct!(DigestRow { tick, key, v, factor, extra, kind, klass, first, pad });

/// What the digest keeps.
#[repr(C, align(16))]
pub struct State {
    /// Armed (UI thread).
    pub armed: Flag,
    /// Ticks of rows for every change; 0: digests only.
    pub row_ticks: Cell<u32>,
    /// The tick of the last digest (UI thread, `frame_compute`); u64::MAX before the first.
    pub tick: Cell<u64>,
    /// Radar units counted this tick.
    pub units: Cell<u64>,
    /// Radar units without a portable key this tick.
    pub unmapped: Cell<u64>,
    /// Digest of the units' radar factors.
    pub factors: Cell<u64>,
    /// Digest of the active units' scan times.
    pub times: Cell<u64>,
    /// Digest of the units' classes.
    pub classes: Cell<u64>,
    /// Passive units counted.
    pub passive: Cell<u64>,
    /// Components in the pending-active and pending-removed source lists.
    pub active: Cell<[u64; 2]>,
    /// Digest of the keys in those two lists.
    pub active_digest: Cell<[u64; 2]>,
    /// Components of those two lists without a portable key.
    pub active_unmapped: Cell<[u64; 2]>,
    /// Field sectors counted.
    pub sectors: Cell<u64>,
    /// Field sectors without a portable key.
    pub sector_unmapped: Cell<u64>,
    /// Digest of the sectors' factor-pass deadlines.
    pub deadlines: Cell<u64>,
    /// Digest of the sectors' attention levels.
    pub attention: Cell<u64>,
    /// Last-state entries used.
    pub table_count: Cell<u64>,
    /// Lookups that found the table full.
    pub table_full: Cell<u64>,
    /// Rows dropped for a full table.
    pub row_drop: Cell<u64>,
    /// The last state of every keyed unit and sector (C's `gdig_table`, NULL until armed with rows).
    pub table: Cell<Option<OwnTable<Last, TABLE>>>,
    /// The change rows (C's `gdig_ring`, NULL until armed with rows).
    pub ring: Cell<Option<OwnTable<DigestRow, RING>>>,
    /// Rows written (Interlocked).
    pub rows: AtomicI64,
    /// How far the last frame got.
    pub stage: Cell<CText>,
}

/// The module's state.
pub static STATE: State = State {
    armed: Flag::new(false),
    row_ticks: Cell::new(0),
    tick: Cell::new(u64::MAX),
    units: Cell::new(0),
    unmapped: Cell::new(0),
    factors: Cell::new(0),
    times: Cell::new(0),
    classes: Cell::new(0),
    passive: Cell::new(0),
    active: Cell::new([0; 2]),
    active_digest: Cell::new([0; 2]),
    active_unmapped: Cell::new([0; 2]),
    sectors: Cell::new(0),
    sector_unmapped: Cell::new(0),
    deadlines: Cell::new(0),
    attention: Cell::new(0),
    table_count: Cell::new(0),
    table_full: Cell::new(0),
    row_drop: Cell::new(0),
    table: Cell::new(None),
    ring: Cell::new(None),
    rows: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};

/// One more of a counter.
pub fn count(counter: &Cell<u64>) {
    counter.set(counter.get().wrapping_add(1));
}
