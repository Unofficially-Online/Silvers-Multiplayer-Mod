//! The census's state: the tables of one count, the counters and the test hooks. UI thread only (arming, counting
//! and rows).
use x4::data::{component, component_registry};
use x4::{Address, Cell};

/// Attention levels 0..11.
pub const LEVELS: usize = component::proposed::ATTENTION_LEVELS as usize;
/// Class table size (a power of two).
pub const CLASSES: usize = 2048;
/// Sector table size (a power of two).
pub const SECTORS: usize = 1024;
/// Class-by-sector table size (a power of two).
pub const PAIRS: usize = 16384;
/// Pairs count the levels from here up.
pub const PAIR_FIRST_LEVEL: usize = 5;
/// Levels a pair counts.
pub const PAIR_LEVELS: usize = LEVELS - PAIR_FIRST_LEVEL;
/// Parents whose sector is known (a power of two).
pub const CACHE: usize = 8192;

/// One class (a vtable) and its live components per level.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Class {
    /// The class's vtable address (0: empty slot).
    pub vtable: usize,
    /// Live components per attention level.
    pub levels: [u32; LEVELS],
}

/// One sector and its live components per level; `used` marks the table entry.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sector {
    /// The sector object.
    pub sector: Address,
    /// The sector's runtime ID.
    pub runtime: u64,
    /// Live components per attention level.
    pub levels: [u32; LEVELS],
    /// 1 when the slot holds a sector.
    pub used: i32,
}

/// One class in one sector and its live components per high level; `sector` is the sector's index + 1 (0: none).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pair {
    /// The sector's index + 1 (0: none).
    pub sector: u32,
    /// The class's vtable address (0: empty slot).
    pub vtable: usize,
    /// Live components per high level.
    pub levels: [u32; PAIR_LEVELS],
}

/// A parent whose sector index + 1 is known.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct CacheEntry {
    /// A parent object.
    pub parent: Address,
    /// Its sector's index + 1 (0: none).
    pub sector: u32,
}

/// An empty class entry.
pub const NO_CLASS: Class = Class { vtable: 0, levels: [0; LEVELS] };
/// An empty sector entry.
pub const NO_SECTOR: Sector = Sector { sector: Address::NULL, runtime: 0, levels: [0; LEVELS], used: 0 };
/// An empty pair entry.
pub const NO_PAIR: Pair = Pair { sector: 0, vtable: 0, levels: [0; PAIR_LEVELS] };
/// An empty cache entry.
pub const NO_ENTRY: CacheEntry = CacheEntry { parent: Address::NULL, sector: 0 };

/// Everything the census keeps.
#[repr(C, align(16))]
pub struct State {
    /// Class table, open addressed; a table more than half full counts into `full` instead.
    pub classes: Cell<[Class; CLASSES]>,
    /// Sector table, open addressed.
    pub sectors: Cell<[Sector; SECTORS]>,
    /// Class-by-sector table, open addressed.
    pub pairs: Cell<[Pair; PAIRS]>,
    /// Parents whose sector is known, by hash of the parent.
    pub cache: Cell<[CacheEntry; CACHE]>,
    /// Entries used in the class table.
    pub class_count: Cell<u32>,
    /// Entries used in the sector table.
    pub sector_count: Cell<u32>,
    /// Entries used in the pair table.
    pub pair_count: Cell<u32>,
    /// Ticks between counts; 0 is off. Set by arming.
    pub every: Cell<u32>,
    /// Used class entries, sorted for the rows.
    pub rows_class: Cell<[u32; CLASSES]>,
    /// Used pair entries, sorted for the rows.
    pub rows_pair: Cell<[u32; PAIRS]>,
    /// Every live component per level.
    pub levels: Cell<[u32; LEVELS]>,
    /// The last count's tick (u64::MAX before the first).
    pub tick: Cell<u64>,
    /// Live components counted.
    pub total: Cell<u64>,
    /// Failed reads.
    pub faults: Cell<u64>,
    /// Tables that were full: classes, sectors, pairs.
    pub full: Cell<[u64; 3]>,
    /// The last count's time in microseconds.
    pub micros: Cell<u64>,
    /// Counts made.
    pub runs: Cell<u64>,
    /// Tests: a synthetic registry; null: the engine's.
    pub registry: Cell<Address>,
    /// Tests shrink it: slots in a registry block.
    pub block_slots: Cell<u32>,
    /// Tests: their own sector vtable; 0: the image's.
    pub sector_vtable: Cell<usize>,
}

/// The module's state.
pub static STATE: State = State {
    classes: Cell::new([NO_CLASS; CLASSES]),
    sectors: Cell::new([NO_SECTOR; SECTORS]),
    pairs: Cell::new([NO_PAIR; PAIRS]),
    cache: Cell::new([NO_ENTRY; CACHE]),
    class_count: Cell::new(0),
    sector_count: Cell::new(0),
    pair_count: Cell::new(0),
    every: Cell::new(0),
    rows_class: Cell::new([0; CLASSES]),
    rows_pair: Cell::new([0; PAIRS]),
    levels: Cell::new([0; LEVELS]),
    tick: Cell::new(u64::MAX),
    total: Cell::new(0),
    faults: Cell::new(0),
    full: Cell::new([0; 3]),
    micros: Cell::new(0),
    runs: Cell::new(0),
    registry: Cell::new(Address::NULL),
    block_slots: Cell::new(1 << component_registry::proposed::BLOCK_SLOTS_SHIFT),
    sector_vtable: Cell::new(0),
};
